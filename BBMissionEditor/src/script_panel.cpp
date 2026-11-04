#include "script_panel.h"
#include <QFileInfo>
#include <QScopedValueRollback>
#include <algorithm>

namespace bbmission
{
namespace
{
QByteArray recordKey(const bb::Block &block, int kind, int index)
{
    bb::Block record;
    if (kind)
        record.events.push_back(block.events[index]);
    else
        record.commands.push_back(block.commands[index]);
    return bb::blockSemantic(record);
}

QList<QByteArray> recordKeys(const bb::Block &block, int kind)
{
    QList<QByteArray> keys;
    const int count = int(kind ? block.events.size() : block.commands.size());
    for (int index = 0; index < count; ++index)
    {
        keys.append(recordKey(block, kind, index));
    }
    return keys;
}

int reorderedIndex(const bb::Block &before, const bb::Block &after, int kind, int index)
{
    const int oldCount = int(kind ? before.events.size() : before.commands.size());
    const int newCount = int(kind ? after.events.size() : after.commands.size());
    if (index < 0 || index >= oldCount || oldCount != newCount ||
        recordKey(before, kind, index) == recordKey(after, kind, index))
        return index;
    const auto oldKeys = recordKeys(before, kind), newKeys = recordKeys(after, kind);
    auto sortedOld = oldKeys, sortedNew = newKeys;
    std::sort(sortedOld.begin(), sortedOld.end());
    std::sort(sortedNew.begin(), sortedNew.end());
    if (sortedOld != sortedNew)
        return index; // Ordinary value edits do not relocate the open record.
    int occurrence = 0;
    for (int i = 0; i < index; ++i)
        occurrence += oldKeys[i] == oldKeys[index];
    for (int i = 0; i < newKeys.size(); ++i)
        if (newKeys[i] == oldKeys[index] && occurrence-- == 0)
            return i;
    return index;
}
} // namespace

ScriptPanel::ScriptPanel(MissionDocument &document, const QString &gameDirectory, QWidget *parent)
    : QDockWidget("Mission scripts", parent), document_(document), gameDirectory_(gameDirectory)
{
    setObjectName("missionScriptsDock");
    setMinimumHeight(260);
    editor_ = new bb::Editor(false);
    editor_->setObjectName("embeddedScriptEditor");
    editor_->menuBar()->hide();
    editor_->missionBox->hide();
    editor_->statusBar()->hide();
    for (auto action : editor_->findChildren<QAction *>())
        action->setShortcuts({});
    editor_->setGameDirectory(gameDirectory_, false);
    editor_->recordOverride =
        [this](const bb::Snapshot &, const bb::Snapshot &after, const QString &name)
    {
        QScopedValueRollback<bool> guard(recording_, true);
        try
        {
            document_.setScripts(after.chains, after.positions, name);
            return true;
        }
        catch (const std::exception &error)
        {
            emit errorReported(QString::fromUtf8(error.what()));
            return false;
        }
    };
    editor_->pickTileOverride = [this](QWidget *form, std::function<void(QPoint)> apply)
    { emit tilePickRequested(form, std::move(apply)); };
    editor_->showChecksOverride = [this] { emit checksRequested(); };
    editor_->cancelObjectPickOverride = [this] { emit pickCancelled(); };
    editor_->pickObjectOverride = [this](bb::Choice *field) { emit pickRequested(field); };
    editor_->revealTileOverride = [this](QPoint tile) { emit tileRequested(tile); };
    editor_->revealObjectOverride = [this](int slot) { emit objectRequested(slot); };
    editor_->historyOverride = [this](bool redo) { emit historyRequested(redo); };
    editor_->saveOverride = [this]
    {
        emit saveRequested();
        return !document_.dirty();
    };
    connect(document_.undoStack(), &QUndoStack::canUndoChanged, editor_->undoAction,
            &QAction::setEnabled);
    connect(document_.undoStack(), &QUndoStack::canRedoChanged, editor_->redoAction,
            &QAction::setEnabled);
    connect(&document_, &MissionDocument::changed, this, [this](int) { synchronize(); });
    setWidget(editor_);
    synchronize();
    editor_->undoAction->setEnabled(document_.undoStack()->canUndo());
    editor_->redoAction->setEnabled(document_.undoStack()->canRedo());
}
ScriptPanel::~ScriptPanel()
{
    editor_->recordOverride = {};
    editor_->historyOverride = {};
    editor_->saveOverride = {};
    editor_->revealObjectOverride = {};
    editor_->revealTileOverride = {};
    editor_->pickObjectOverride = {};
    editor_->cancelObjectPickOverride = {};
    editor_->showChecksOverride = {};
    editor_->pickTileOverride = {};
}
void ScriptPanel::prepareMissionLoad(const QString &gameDirectory)
{
    newMission_ = true;
    if (gameDirectory != gameDirectory_)
    {
        gameDirectory_ = gameDirectory;
        editor_->setGameDirectory(gameDirectory_, false);
    }
}
void ScriptPanel::synchronize()
{
    if (recording_ || !document_.map())
        return;
    const bool reset = newMission_ || editor_->documents.empty();
    const bool mapChanged =
        !reset && editor_->mission().source.first(editor_->mission().scriptStart) !=
                      document_.map()->scripts.source.first(document_.map()->scripts.scriptStart);
    const auto previousPositions = reset ? QMap<int, QPointF>{} : editor_->document().positions;
    const auto previous =
        reset ? std::array<bb::Chain, bb::ChainCount>{} : editor_->mission().chains;
    // Keep intermediate form/layout changes out of the viewport's paint cycle.
    const bool updatesEnabled = editor_->updatesEnabled();
    editor_->setUpdatesEnabled(false);
    const auto viewTransform = editor_->view->transform();
    const auto viewCenter = editor_->view->mapToScene(editor_->view->viewport()->rect().center());
    auto openForms = reset ? QMap<int, QPair<int, int>>{} : editor_->snapshot().editors;
    if (reset)
    {
        editor_->documents.clear();
        editor_->documentIndex = 0;
        auto projected = std::make_unique<bb::Document>();
        projected->mission = document_.map()->scripts;
        projected->savedSemantic = projected->mission.semantic();
        editor_->documents.push_back(std::move(projected));
        editor_->chainIndex = 0;
        QSignalBlocker block(editor_->chainBox);
        editor_->chainBox->setCurrentIndex(0);
    }
    else
    {
        editor_->mission() = document_.map()->scripts;
    }
    for (auto it = openForms.begin(); it != openForms.end(); ++it)
    {
        const int chain = it.key() / bb::BlockCount, block = it.key() % bb::BlockCount;
        it.value().second = reorderedIndex(previous[chain].blocks[block],
                                           editor_->mission().chains[chain].blocks[block],
                                           it.value().first, it.value().second);
    }
    // File identity belongs to the document, not to undoable mission snapshots.
    // Save As must survive later map edits and script Undo/Redo.
    if (!document_.sourcePath().isEmpty())
    {
        editor_->mission().name = QFileInfo(document_.sourcePath()).fileName();
        editor_->mission().path = document_.sourcePath();
    }
    editor_->document().positions = document_.graphPositions();
    bool sameNodes = !reset;
    // Removing an explicit position restores the automatic graph layout.
    for (auto it = previousPositions.cbegin(); it != previousPositions.cend(); ++it)
        if (!editor_->document().positions.contains(it.key()))
            sameNodes = false;
    for (int ch = 0; ch < bb::ChainCount && sameNodes; ++ch)
    {
        QSet<int> visible;
        if (editor_->chainIndex == 5 || editor_->chainIndex == ch)
        {
            const auto &chain = editor_->mission().chains[ch];
            visible = {31, qMin<int>(chain.current, 31)};
            for (int b = 0; b < bb::BlockCount; ++b)
            {
                const auto &block = chain.blocks[b];
                if (editor_->allBlocks->isChecked() || !block.commands.empty() ||
                    !block.events.empty())
                    visible.insert(b);
                for (const auto &event : block.events)
                    if (event.destination)
                        visible.insert(event.target());
            }
        }
        for (int b = 0; b < bb::BlockCount; ++b)
            if (bool(editor_->nodes[ch * bb::BlockCount + b]) != visible.contains(b))
                sameNodes = false;
    }
    if (sameNodes)
    {
        editor_->rebuilding = true;
        for (auto node : editor_->nodes)
        {
            if (!node)
                continue;
            const bool changed = bb::blockSemantic(previous[node->chainId].blocks[node->block]) !=
                                 bb::blockSemantic(node->data());
            const bool wasReady = node->ready;
            node->ready = false;
            const auto open = openForms.constFind(node->chainId * bb::BlockCount + node->block);
            if (open != openForms.cend())
            {
                node->kind = open.value().first;
                node->index = open.value().second;
            }
            node->syncRows();
            if (node->form && (changed || mapChanged))
                node->buildForm();
            const auto key = node->chainId * bb::BlockCount + node->block;
            if (editor_->document().positions.contains(key))
                node->setPos(editor_->document().positions.value(key));
            const bool current = editor_->mission().chains[node->chainId].current == node->block;
            node->title->setText(QString("BLOCK %1").arg(node->block) +
                                 (node->block == 31 ? "  BACKGROUND" : "") +
                                 (current ? "  • FILE CURRENT" : ""));
            node->setPen(QPen(QColor(current ? "#70dfb4" : "#607482"), current ? 3 : 1));
            node->ready = wasReady;
        }
        editor_->rebuilding = false;
        editor_->relink();
        editor_->changed();
    }
    else
        editor_->rebuild(reset);
    for (auto it = openForms.cbegin(); it != openForms.cend(); ++it)
    {
        if (sameNodes)
            break;
        if (it.key() < 0 || it.key() >= int(editor_->nodes.size()))
            continue;
        if (auto node = editor_->nodes[it.key()])
        {
            node->kind = it.value().first;
            node->index = it.value().second;
            node->buildForm();
        }
    }
    if (!reset)
    {
        editor_->view->setTransform(viewTransform);
        editor_->view->centerOn(viewCenter);
    }
    editor_->setUpdatesEnabled(updatesEnabled);
    newMission_ = false;
}
void ScriptPanel::focusReference(const ScriptObjectReference &reference)
{
    focusRecord(reference.chain, reference.block, reference.condition ? 1 : 0, reference.index);
}
void ScriptPanel::focusRecord(int chain, int block, int kind, int index)
{
    if (chain < 0 || chain >= bb::ChainCount || block < 0 || block >= bb::BlockCount)
        return;
    const auto &data = editor_->mission().chains[chain].blocks[block];
    if (kind >= 0 && (index < 0 || (kind == 0 ? index >= int(data.commands.size())
                                              : index >= int(data.events.size()))))
        return;
    const bool empty = data.commands.empty() && data.events.empty();
    if (chain != editor_->chainIndex || (empty && !editor_->allBlocks->isChecked()))
    {
        QSignalBlocker chainSignal(editor_->chainBox), emptySignal(editor_->allBlocks);
        editor_->chainIndex = chain;
        editor_->chainBox->setCurrentIndex(chain);
        if (empty)
        {
            editor_->allBlocks->setChecked(true);
            editor_->allBlocks->show();
        }
        editor_->rebuild(false);
    }
    const int key = chain * bb::BlockCount + block;
    if (!editor_->nodes[key])
        return;
    const auto request = ++navigationGeneration_;
    if (navigationRow_)
        navigationRow_->stopNavigationPulse();
    navigationRow_.clear();
    if (kind >= 0)
    {
        editor_->nodes[key]->openRecord(kind, index);
        editor_->scene->clearSelection();
    }
    else
    {
        editor_->scene->clearSelection();
        editor_->nodes[key]->setSelected(true);
    }
    const int generation = editor_->layoutGeneration;
    // Wait for the graph's deferred card layout and form creation before centering.
    QTimer::singleShot(
        0, this,
        [this, key, generation, kind, index, request]
        {
            QTimer::singleShot(
                0, this,
                [this, key, generation, kind, index, request]
                {
                    if (request != navigationGeneration_ ||
                        generation != editor_->layoutGeneration || !editor_->nodes[key])
                        return;
                    auto node = editor_->nodes[key];
                    // Keep the referenced row and its expanded properties in view together.
                    // Centering only the form used to hide the row that identifies the reference.
                    QRectF focus = node->sceneBoundingRect();
                    if (kind >= 0)
                    {
                        const auto &rows = kind ? node->eventRows : node->commandRows;
                        if (index < 0 || index >= int(rows.size()) || node->kind != kind ||
                            node->index != index)
                            return;
                        auto row = rows[index];
                        focus = node->proxy->mapRectToScene(node->proxy->subWidgetRect(row));
                        if (node->form)
                            focus = focus.united(node->proxy->mapRectToScene(
                                node->proxy->subWidgetRect(node->form)));
                    }
                    const auto available = editor_->view->viewport()->size();
                    const double scale = qBound(.45,
                                                qMin((available.width() - 48.) / focus.width(),
                                                     (available.height() - 48.) / focus.height()),
                                                1.0);
                    editor_->view->setTransform(QTransform::fromScale(scale, scale));
                    editor_->view->centerOn(focus.center());
                    setWindowTitle(QString("Mission scripts — Player %1 · Block %2%3")
                                       .arg(node->chainId)
                                       .arg(node->block)
                                       .arg(kind < 0 ? QString()
                                                     : QString(" · %1 %2")
                                                           .arg(kind ? "Event" : "Command")
                                                           .arg(index + 1)));
                    editor_->view->setFocus();
                    if (kind >= 0)
                    {
                        navigationRow_ = static_cast<bb::RecordButton *>(
                            kind ? node->eventRows[index] : node->commandRows[index]);
                        navigationRow_->pulseNavigation();
                    }
                });
        });
}
bool ScriptPanel::commitInputs()
{
    if (recording_)
        return true;
    if (!editor_->commitInputs())
    {
        emit errorReported("Correct the highlighted script input before continuing.");
        return false;
    }
    return true;
}
void ScriptPanel::markSaved(const QString &name, const QString &path)
{
    if (editor_->documents.empty())
        return;
    editor_->mission().name = name;
    editor_->mission().path = path;
    editor_->document().savedSemantic = editor_->mission().semantic();
    editor_->changed();
}
void ScriptPanel::closeEvent(QCloseEvent *event)
{
    if (!commitInputs())
    {
        event->ignore();
        return;
    }
    QDockWidget::closeEvent(event);
}
} // namespace bbmission
