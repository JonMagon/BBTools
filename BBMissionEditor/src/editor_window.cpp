#include "editor_window.h"
#include "actor_art.h"
#include "animal_art.h"
#include "bakery_art.h"
#include "building_art.h"
#include "combat_target.h"
#include "editor_icons.h"
#include "editor_support.h"
#include "firebomb.h"
#include "flagpost_art.h"
#include "generator_hints.h"
#include "growth_timer.h"
#include "held_item.h"
#include "inspector_help.h"
#include "local_server.h"
#include "object_copy_plan.h"
#include "object_countdown.h"
#include "object_disease.h"
#include "object_links.h"
#include "object_paste_spatial.h"
#include "object_stock.h"
#include "player_spells.h"
#include "projectile_art.h"
#include "recovery_store.h"
#include "saved_players.h"
#include "scenario_marker.h"
#include "scenario_preview.h"
#include "script_panel.h"
#include "spatial_rules.h"
#include "tables.hpp"
#include "terrain_materials.h"
#include "tile_brush.h"
#include "tileart.hpp"
#include "unit_classes.h"
#include "unit_jobs.h"
#include "unit_training.h"
#include "weather_art.h"
#include "wheat_stage.h"
#include <QClipboard>
#include <QMimeData>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace bbmission
{
namespace
{
const QMap<int, QString> &mushroomVariants()
{
    static const QMap<int, QString> variants{{0, "Healing"}, {1, "Intelligence"}, {2, "Edible"},
                                             {3, "Edible"},  {4, "Edible"},       {5, "Edible"},
                                             {6, "Poison"}};
    return variants;
}
const QMap<int, QString> &potionVariants()
{
    static const QMap<int, QString> variants{{84, "Red healing potion"},
                                             {85, "Green random-effect potion"},
                                             {86, "Blue intelligence potion"}};
    return variants;
}
QString cameraKey(const QByteArray &bytes)
{
    return "mapViews/v1/" +
           QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}
class PropertyNumber : public QSpinBox
{
  public:
    using QSpinBox::QSpinBox;

  protected:
    void wheelEvent(QWheelEvent *event) override
    {
        event->accept();
    }
};
class InspectorNumber : public PropertyNumber
{
  protected:
    void wheelEvent(QWheelEvent *event) override
    {
        // Scroll the inspector rather than modifying a value under the pointer.
        for (auto parent = parentWidget(); parent; parent = parent->parentWidget())
            if (auto area = qobject_cast<QScrollArea *>(parent))
            {
                QWheelEvent translated(
                    QPointF(area->viewport()->mapFromGlobal(event->globalPosition().toPoint())),
                    event->globalPosition(), event->pixelDelta(), event->angleDelta(),
                    event->buttons(), event->modifiers(), event->phase(), event->inverted(),
                    event->source());
                QApplication::sendEvent(area->viewport(), &translated);
                break;
            }
        event->accept();
    }
};
class InspectorSlider : public QSlider
{
  public:
    InspectorSlider() : QSlider(Qt::Horizontal) {}

  protected:
    void wheelEvent(QWheelEvent *event) override
    {
        // Scroll the inspector rather than modifying a value under the pointer.
        for (auto parent = parentWidget(); parent; parent = parent->parentWidget())
            if (auto area = qobject_cast<QScrollArea *>(parent))
            {
                QWheelEvent translated(
                    QPointF(area->viewport()->mapFromGlobal(event->globalPosition().toPoint())),
                    event->globalPosition(), event->pixelDelta(), event->angleDelta(),
                    event->buttons(), event->modifiers(), event->phase(), event->inverted(),
                    event->source());
                QApplication::sendEvent(area->viewport(), &translated);
                break;
            }
        event->accept();
    }
};
class PropertyElevation : public QDoubleSpinBox
{
  public:
    using QDoubleSpinBox::QDoubleSpinBox;

  protected:
    void wheelEvent(QWheelEvent *event) override
    {
        event->accept();
    }
};
class PaletteChoice : public QComboBox
{
  public:
    explicit PaletteChoice(QWidget *parent = nullptr) : QComboBox(parent)
    {
        setView(new bb::detail::ComboPopupView);
        setStyleSheet(bb::detail::comboPopupStyleSheet());
        setMaxVisibleItems(12);
    }

  protected:
    void paintEvent(QPaintEvent *) override
    {
        QStylePainter painter(this);
        QStyleOptionComboBox option;
        initStyleOption(&option);
        if (currentIndex() < 0 && !placeholderText().isEmpty())
        {
            option.currentText = placeholderText();
            auto muted = palette().color(QPalette::ButtonText);
            muted.setAlpha(160);
            option.palette.setColor(QPalette::ButtonText, muted);
        }
        painter.drawComplexControl(QStyle::CC_ComboBox, option);
        if (currentIndex() >= 0 &&
            !(model()->flags(model()->index(currentIndex(), modelColumn(), rootModelIndex())) &
              Qt::ItemIsEnabled))
        {
            option.state &= ~QStyle::State_Enabled;
            const auto muted = palette().color(QPalette::Disabled, QPalette::Text);
            option.palette.setColor(QPalette::Text, muted);
            option.palette.setColor(QPalette::ButtonText, muted);
            option.palette.setCurrentColorGroup(QPalette::Disabled);
        }
        painter.drawControl(QStyle::CE_ComboBoxLabel, option);
    }
    void wheelEvent(QWheelEvent *event) override
    {
        event->accept();
    }
};
} // namespace

EditorWindow::EditorWindow()
{
    setWindowTitle("BBMissionEditor");
    resize(1440, 900);
    setMinimumSize(800, 520);
    classes_ = QJsonDocument::fromJson(bb::readFile(":/catalog/classes.json")).object();
    units_ = QJsonDocument::fromJson(bb::readFile(":/catalog/catalog.json"))
                 .object()["units"]
                 .toObject();
    activities_ = QJsonDocument::fromJson(bb::readFile(":/catalog/activities.json")).array();
    states_ = QJsonDocument::fromJson(bb::readFile(":/catalog/states.json")).array();
    gameDirectory_ = preferences_.value("gameDirectory").toString();
    view_ = new MapView;
    cancelPickShortcut_ = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    cancelPickShortcut_->setEnabled(false);
    connect(cancelPickShortcut_, &QShortcut::activated, this, &EditorWindow::cancelObjectPick);
    setCentralWidget(view_);
    auto file = menuBar()->addMenu("&File");
    auto create =
        file->addAction("&New mission…", QKeySequence::New, this, &EditorWindow::newMissionDialog);
    create->setObjectName("newMission");
    file->addAction("&Open mission…", QKeySequence::Open, this, &EditorWindow::openDialog);
    file->addAction("Open &campaign mission…", this, &EditorWindow::openCampaign);
    recentMissions_ = file->addMenu("Recent missions");
    recentMissions_->setObjectName("recentMissions");
    refreshRecentMissions();
    saveAction_ = file->addAction("&Save", QKeySequence::Save, this, [this] { saveMission(); });
    saveAsAction_ =
        file->addAction("Save &As…", QKeySequence::SaveAs, this, [this] { saveMission(true); });
    saveAction_->setObjectName("saveMission");
    saveAction_->setEnabled(false);
    saveAsAction_->setEnabled(false);
    auto recover =
        file->addAction("Recover unsaved missions…", this, [this] { recoverUnsavedMissions(); });
    recover->setObjectName("recoverMissions");
    recover->setEnabled(false);
    auto edit = menuBar()->addMenu("&Edit");
    auto undo = new QAction("Undo", this);
    undo->setObjectName("undoMission");
    undo->setEnabled(false);
    connect(undo, &QAction::triggered, this, [this] { performHistory(false); });
    connect(document_.undoStack(), &QUndoStack::canUndoChanged, undo, &QAction::setEnabled);
    connect(document_.undoStack(), &QUndoStack::undoTextChanged, undo, [undo](const QString &text)
            { undo->setText(text.isEmpty() ? "Undo" : "Undo " + text); });
    undo->setShortcut(QKeySequence::Undo);
    edit->addAction(undo);
    auto redo = new QAction("Redo", this);
    redo->setObjectName("redoMission");
    redo->setEnabled(false);
    connect(redo, &QAction::triggered, this, [this] { performHistory(true); });
    connect(document_.undoStack(), &QUndoStack::canRedoChanged, redo, &QAction::setEnabled);
    connect(document_.undoStack(), &QUndoStack::redoTextChanged, redo, [redo](const QString &text)
            { redo->setText(text.isEmpty() ? "Redo" : "Redo " + text); });
    redo->setShortcuts({QKeySequence("Ctrl+Shift+Z"), QKeySequence("Ctrl+Y")});
    edit->addAction(redo);
    edit->addSeparator();
    copyObjectsAction_ = edit->addAction("Copy objects", this, &EditorWindow::copySelectedObjects);
    copyObjectsAction_->setObjectName("copyObjects");
    copyObjectsAction_->setShortcut(QKeySequence::Copy);
    copyObjectsAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    copyObjectsAction_->setEnabled(false);
    copyObjectsAction_->setToolTip(
        "Copy selected objects and their required companions as an independent snapshot.");
    view_->addAction(copyObjectsAction_);
    pasteObjectsAction_ = edit->addAction("Paste objects", this, &EditorWindow::pasteCopiedObjects);
    pasteObjectsAction_->setObjectName("pasteObjects");
    pasteObjectsAction_->setShortcut(QKeySequence::Paste);
    pasteObjectsAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pasteObjectsAction_->setEnabled(false);
    pasteObjectsAction_->setToolTip("Preview copied objects on the map, then click to place them.");
    view_->addAction(pasteObjectsAction_);
    connect(QApplication::clipboard(), &QClipboard::dataChanged, this,
            [this]
            {
                pasteObjectsAction_->setEnabled(
                    document_.map() && QApplication::clipboard()->mimeData() &&
                    QApplication::clipboard()->mimeData()->hasFormat(ObjectCopyMimeType));
            });
    connect(view_, &MapView::objectPasteCancelled, this, [this] { pastePlan_.reset(); });
    connect(view_, &MapView::objectPasteHovered, this, &EditorWindow::previewCopiedObjects);
    connect(view_, &MapView::objectPasteRequested, this,
            [this](QPoint tile)
            {
                if (!pastePlan_ || !document_.map())
                    return;
                try
                {
                    const auto plan = *pastePlan_;
                    const auto selection = view_->selectedObjects();
                    document_.pasteObjects(plan, tile - plan.anchorTile, selection);
                    view_->clearPlacementBrush();
                    statusBar()->showMessage(QString("Pasted %1 objects.").arg(plan.members.size()),
                                             6000);
                }
                catch (const std::exception &error)
                {
                    view_->setPreviewValid(false);
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
                }
            });
    deleteAction_ = edit->addAction("Delete object", this, &EditorWindow::deleteSelectedObject);
    deleteAction_->setObjectName("deleteObject");
    deleteAction_->setShortcut(QKeySequence(Qt::Key_Delete));
    deleteAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    deleteAction_->setToolTip("Delete selected supported objects atomically; Undo restores them.");
    deleteAction_->setEnabled(false);
    view_->addAction(deleteAction_);
    similarAction_ = edit->addAction("Place similar", this, &EditorWindow::placeSimilarObject);
    similarAction_->setObjectName("placeSimilarObject");
    similarAction_->setShortcut(QKeySequence("Ctrl+D"));
    similarAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    similarAction_->setEnabled(false);
    view_->addAction(similarAction_);
    file->addSeparator();
    file->addAction("Game &folder…", this, &EditorWindow::chooseGameDirectory);
    file->addSeparator();
    file->addAction("&Quit", QKeySequence::Quit, this, &QWidget::close);
    auto mission = menuBar()->addMenu("&Mission");
    auto settings = mission->addAction("Settings…", this, &EditorWindow::showWorldSettings);
    settings->setObjectName("editWorldSettings");
    settings->setEnabled(false);
    auto players = mission->addAction("Players…", this, &EditorWindow::editPlayers);
    players->setObjectName("editPlayers");
    players->setEnabled(false);
    auto spells =
        mission->addAction("Spell availability…", this, &EditorWindow::editSpellAvailability);
    spells->setObjectName("editSpellAvailability");
    spells->setEnabled(false);
    auto view = menuBar()->addMenu("&View");
    view->addAction("Fit map", QKeySequence(Qt::Key_F), view_, &MapView::fitMap);
    view->addAction("Actual size", QKeySequence("Ctrl+0"), this, [this] { view_->setZoom(1); });
    gridAction_ = view->addAction("Grid");
    gridAction_->setObjectName("toggleGrid");
    gridAction_->setShortcut(QKeySequence(Qt::Key_G));
    gridAction_->setCheckable(true);
    gridAction_->setChecked(true);
    connect(gridAction_, &QAction::toggled, view_, &MapView::setGridVisible);
    scriptsAction_ = view->addAction("Mission scripts…", QKeySequence("Ctrl+E"), this,
                                     &EditorWindow::showScripts);
    scriptsAction_->setObjectName("missionScriptsAction");
    scriptsAction_->setEnabled(false);
    checksAction_ = view->addAction("Mission checks", QKeySequence(Qt::Key_F7), this,
                                    &EditorWindow::showMissionChecks);
    checksAction_->setObjectName("missionChecksAction");
    checksAction_->setEnabled(false);
    auto toolsMenu = menuBar()->addMenu("&Tools");
    mcpAction_ = toolsMenu->addAction("Enable MCP server");
    mcpAction_->setObjectName("enableMcpServer");
    mcpAction_->setCheckable(true);
    mcpAction_->setToolTip("Allow local MCP clients to control this open editor. Remembers your "
                           "choice between launches. Disabling disconnects all clients.");
    connect(mcpAction_, &QAction::toggled, this,
            [this](bool enabled)
            {
                if (!mcpServer_)
                    mcpServer_ = std::make_unique<LocalMcpServer>(*this);
                QString error;
                if (enabled && !mcpServer_->start(error))
                {
                    QSignalBlocker blocker(mcpAction_);
                    mcpAction_->setChecked(false);
                    statusBar()->showMessage(error, 10000);
                    return;
                }
                if (!enabled)
                    mcpServer_->stop();
                preferences_.setValue("mcpEnabled", enabled);
                preferences_.sync();
                statusBar()->showMessage(
                    enabled ? "MCP enabled for this editor. Connect your MCP client now."
                            : "MCP disabled. All clients disconnected.",
                    6000);
            });
    auto help = menuBar()->addMenu("&Help");
    help->addAction("Controls", this,
                    [this]
                    {
                        QMessageBox::information(
                            this, "Controls",
                            "Mouse wheel: zoom at cursor\nLeft-drag empty space: pan; left-drag an "
                            "object: move it\nMiddle mouse or Space + drag: pan from anywhere\n"
                            "Left click / drag: select or move an object\nRoad brush: left-drag "
                            "adds; right-drag erases\nHeight brush: left-drag raises; right-drag "
                            "lowers\nP: place objects · S: "
                            "select\nCtrl+Z: Undo · Ctrl+Shift+Z: Redo\nEscape: clear "
                            "selection\n"
                            "F: fit entire map\nG: toggle grid\nCtrl+0: actual size");
                    });
    help->addAction(
        "About", this,
        [this]
        {
            auto dialog = new QDialog(this);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->setWindowTitle("About BBMissionEditor");
            auto layout = new QVBoxLayout(dialog);
            layout->setContentsMargins(20, 20, 20, 16);
            layout->setSpacing(16);

            auto heading = new QHBoxLayout;
            auto icon = new QLabel;
            icon->setPixmap(windowIcon().pixmap(96, 96));
            heading->addWidget(icon);
            auto introduction = new QVBoxLayout;
            auto title = new QLabel("BBMissionEditor");
            auto font = title->font();
            font.setPointSize(font.pointSize() + 6);
            font.setBold(true);
            title->setFont(font);
            introduction->addWidget(title);
            auto description = new QLabel("Beasts & Bumpkins Mission and Script Editor");
            description->setWordWrap(true);
            introduction->addWidget(description);
            heading->addLayout(introduction, 1);
            layout->addLayout(heading);

            auto details = new QGroupBox;
            auto fields = new QFormLayout(details);
            fields->setHorizontalSpacing(24);
            fields->setVerticalSpacing(10);
            fields->addRow("Version:", new QLabel(QCoreApplication::applicationVersion()));
            auto author = new QLabel("<a href=\"https://github.com/JonMagon\">Dmitry Sidorov</a>");
            author->setOpenExternalLinks(true);
            fields->addRow("Author:", author);
            auto email = new QLabel("<a href=\"mailto:jonmagon@gmail.com\">jonmagon@gmail.com</a>");
            email->setOpenExternalLinks(true);
            fields->addRow("E-mail:", email);
            layout->addWidget(details);

            auto buttons = new QDialogButtonBox(QDialogButtonBox::Close);
            buttons->setCenterButtons(true);
            connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
            layout->addWidget(buttons);
            dialog->setMinimumWidth(460);
            dialog->show();
        });
    auto tools = addToolBar("Map");
    tools->setObjectName("mapTools");
    tools->setMovable(false);
    tools->addAction(view->actions()[0]);
    tools->addAction(gridAction_);
    tools->addAction(saveAction_);
    tools->addAction(scriptsAction_);
    tools->addSeparator();
    tools->addAction(undo);
    tools->addAction(redo);
    tools->addSeparator();
    auto modes = new QActionGroup(this);
    selectAction_ = tools->addAction("Select / move");
    selectAction_->setObjectName("selectTool");
    selectAction_->setCheckable(true);
    selectAction_->setChecked(true);
    selectAction_->setShortcut(QKeySequence(Qt::Key_S));
    connect(selectAction_, &QAction::triggered, this,
            [this]
            {
                if (pastePlan_)
                    view_->clearPlacementBrush();
            });
    placeAction_ = tools->addAction("Place");
    placeAction_->setObjectName("placeTool");
    placeAction_->setCheckable(true);
    placeAction_->setShortcut(QKeySequence(Qt::Key_P));
    modes->addAction(selectAction_);
    modes->addAction(placeAction_);
    inspectTileAction_ = tools->addAction("Inspect tile");
    inspectTileAction_->setObjectName("inspectTileTool");
    inspectTileAction_->setCheckable(true);
    inspectTileAction_->setShortcut(QKeySequence(Qt::Key_T));
    inspectTileAction_->setToolTip("Inspect terrain cells without changing the mission (T).");
    modes->addAction(inspectTileAction_);
    view->addAction(inspectTileAction_);
    connect(inspectTileAction_, &QAction::toggled, this,
            [this](bool checked)
            {
                if (!checked)
                {
                    view_->setTileInspecting(false);
                    return;
                }
                if (!commitPropertyInputs())
                {
                    selectAction_->setChecked(true);
                    return;
                }
                cancelObjectPick();
                showTileInspector();
                view_->setTileInspecting(true);
                view_->setFocus();
                statusBar()->showMessage(
                    "Click a terrain cell to inspect it. Escape returns to selection.");
            });
    connect(view_, &MapView::tileInspected, this, &EditorWindow::inspectTile);
    connect(selectAction_, &QAction::toggled, this,
            [this](bool checked)
            {
                if (checked)
                {
                    cancelObjectPick();
                    view_->setTileInspecting(false);
                    view_->clearPlacementBrush();
                }
            });
    connect(placeAction_, &QAction::toggled, this,
            [this](bool checked)
            {
                if (checked)
                {
                    cancelObjectPick();
                    updatePlacementBrush();
                }
            });
    connect(view_, &MapView::placementCancelled, this, [this] { selectAction_->setChecked(true); });

    roadBrushAction_ = tools->addAction("Road brush");
    roadBrushAction_->setObjectName("roadBrushTool");
    roadBrushAction_->setCheckable(true);
    roadBrushAction_->setShortcut(QKeySequence(Qt::Key_R));
    roadBrushAction_->setToolTip(
        "Left-drag: add roads. Right-drag: erase roads (R). One stroke is one Undo.");
    modes->addAction(roadBrushAction_);
    view->addAction(roadBrushAction_);
    connect(
        roadBrushAction_, &QAction::toggled, this,
        [this](bool checked)
        {
            if (checked && !commitPropertyInputs())
            {
                selectAction_->setChecked(true);
                return;
            }
            if (checked)
                cancelObjectPick();
            updateTileBrush();
            if (checked)
            {
                view_->setFocus();
                statusBar()->showMessage(
                    "Left-drag: add roads. Right-drag: erase. Release to apply; Escape cancels.");
            }
        });
    terrainBrushAction_ = tools->addAction("Terrain brush");
    terrainBrushAction_->setObjectName("terrainBrushTool");
    terrainBrushAction_->setCheckable(true);
    terrainBrushAction_->setShortcut(QKeySequence(Qt::Key_B));
    terrainBrushAction_->setToolTip(
        "Paint terrain (B). Ctrl+click samples a material. One stroke is one Undo.");
    modes->addAction(terrainBrushAction_);
    view->addAction(terrainBrushAction_);
    terrainBrushMaterial_ = new PaletteChoice;
    terrainBrushMaterial_->setObjectName("terrainBrushMaterial");
    for (const auto &material : terrainMaterials)
        terrainBrushMaterial_->addItem(QString::fromLatin1(material.name), material.texture);
    terrainBrushMaterial_->setIconSize({40, 28});
    auto terrainMaterialAction = tools->addWidget(terrainBrushMaterial_);
    terrainMaterialAction->setVisible(false);
    terrainBrushRadius_ = new PropertyNumber;
    terrainBrushRadius_->setObjectName("terrainBrushRadius");
    terrainBrushRadius_->setRange(0, MaximumTerrainBrushRadius);
    terrainBrushRadius_->setPrefix("Radius ");
    terrainBrushRadius_->setSuffix(" cells");
    terrainBrushRadius_->setKeyboardTracking(false);
    terrainBrushRadius_->setToolTip(
        "Circular terrain brush radius. 0: one cell. [ / ]: smaller / larger.");
    auto terrainRadiusAction = tools->addWidget(terrainBrushRadius_);
    terrainRadiusAction->setVisible(false);
    auto smallerBrush = new QAction("Smaller terrain brush", this);
    auto largerBrush = new QAction("Larger terrain brush", this);
    smallerBrush->setObjectName("smallerTerrainBrush");
    largerBrush->setObjectName("largerTerrainBrush");
    smallerBrush->setShortcut(QKeySequence(Qt::Key_BracketLeft));
    largerBrush->setShortcut(QKeySequence(Qt::Key_BracketRight));
    for (auto action : {smallerBrush, largerBrush})
    {
        action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        action->setEnabled(false);
        view_->addAction(action);
    }
    connect(smallerBrush, &QAction::triggered, terrainBrushRadius_, &QSpinBox::stepDown);
    connect(largerBrush, &QAction::triggered, terrainBrushRadius_, &QSpinBox::stepUp);
    connect(terrainBrushRadius_, &QSpinBox::valueChanged, this,
            [this]
            {
                if (terrainBrushAction_->isChecked())
                    updateTileBrush();
            });
    connect(terrainBrushAction_, &QAction::toggled, this,
            [terrainRadiusAction, smallerBrush, largerBrush](bool checked)
            {
                terrainRadiusAction->setVisible(checked);
                smallerBrush->setEnabled(checked);
                largerBrush->setEnabled(checked);
            });
    connect(
        terrainBrushAction_, &QAction::toggled, this,
        [this, terrainMaterialAction](bool checked)
        {
            terrainMaterialAction->setVisible(checked);
            if (checked && !commitPropertyInputs())
            {
                selectAction_->setChecked(true);
                return;
            }
            if (checked)
                cancelObjectPick();
            updateTileBrush();
            if (checked)
            {
                view_->setFocus();
                statusBar()->showMessage(
                    "Drag to paint terrain. Ctrl+click: sample material. Escape: cancel stroke.");
            }
        });
    connect(view_, &MapView::terrainSampleRequested, this,
            [this](QPoint tile)
            {
                const auto map = document_.map();
                if (!terrainBrushAction_->isChecked() || !map)
                    return;
                if (tile.x() < 0 || tile.y() < 0 || tile.x() >= map->header.width ||
                    tile.y() >= map->header.height)
                {
                    statusBar()->showMessage("Move onto the map to sample terrain.", 4000);
                    return;
                }
                const int texture = map->rows[tile.y()].tiles[tile.x()].texture;
                const auto material = terrainMaterialForTexture(texture);
                if (!material)
                {
                    statusBar()->showMessage(
                        QString("Texture %1 has no supported terrain brush.").arg(texture), 5000);
                    return;
                }
                terrainBrushMaterial_->setCurrentIndex(
                    terrainBrushMaterial_->findData(material->texture));
                statusBar()->showMessage(QString("Sampled %1 at (%2, %3).")
                                             .arg(QString::fromLatin1(material->name))
                                             .arg(tile.x())
                                             .arg(tile.y()),
                                         4000);
            });
    connect(terrainBrushMaterial_, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (terrainBrushAction_->isChecked())
                    updateTileBrush();
            });
    heightBrushAction_ = tools->addAction("Height brush");
    heightBrushAction_->setObjectName("heightBrushTool");
    heightBrushAction_->setCheckable(true);
    heightBrushAction_->setShortcut(QKeySequence(Qt::Key_H));
    heightBrushAction_->setToolTip(
        "Left-drag: raise terrain; right-drag: lower terrain (H). One stroke is one Undo.");
    modes->addAction(heightBrushAction_);
    view->addAction(heightBrushAction_);
    connect(heightBrushAction_, &QAction::toggled, this,
            [this](bool checked)
            {
                if (checked && !commitPropertyInputs())
                {
                    selectAction_->setChecked(true);
                    return;
                }
                if (checked)
                    cancelObjectPick();
                updateTileBrush();
                if (checked)
                {
                    view_->setFocus();
                    statusBar()->showMessage(
                        "Left-drag: raise terrain; right-drag: lower terrain. Escape cancels.");
                }
            });
    connect(view_, &MapView::tileStrokeHovered, this,
            [this](const QList<QPoint> &tiles)
            {
                const bool terrain = terrainBrushAction_->isChecked();
                const bool height = heightBrushAction_->isChecked();
                if (!terrain && !height && !roadBrushAction_->isChecked())
                    return;
                QString error, operation;
                if (terrain)
                {
                    error = document_.terrainEditError(
                        tiles, terrainBrushMaterial_->currentData().toInt());
                    operation = terrainBrushMaterial_->currentText();
                }
                else if (height)
                {
                    error = document_.terrainHeightStrokeError(tiles, !view_->tileBrushErasing());
                    operation = view_->tileBrushErasing() ? "Lower terrain" : "Raise terrain";
                }
                else
                {
                    const bool present = !view_->tileBrushErasing();
                    error = document_.roadStrokeError(tiles, present);
                    operation = present ? "Add road" : "Erase road";
                }
                view_->setTileStrokeValid(error.isEmpty());
                statusBar()->showMessage(
                    error.isEmpty() ? QString("%1 · %2 cells · release to apply; Escape cancels.")
                                          .arg(operation)
                                          .arg(tiles.size())
                                    : error);
            });
    connect(view_, &MapView::tileStrokeRequested, this,
            [this](const QList<QPoint> &tiles)
            {
                const bool terrain = terrainBrushAction_->isChecked();
                const bool height = heightBrushAction_->isChecked();
                const bool road = roadBrushAction_->isChecked();
                const int texture = terrainBrushMaterial_->currentData().toInt();
                const bool raise = !view_->tileBrushErasing();
                const bool present = !view_->tileBrushErasing();
                if ((!terrain && !height && !road) || !commitPropertyInputs())
                    return;
                try
                {
                    if (terrain)
                        document_.paintTerrain(tiles, texture);
                    else if (height)
                        document_.stampTerrainStroke(tiles, raise);
                    else
                        document_.setRoads(tiles, present);
                    statusBar()->showMessage("Stroke applied. Ctrl+Z: Undo.", 5000);
                }
                catch (const std::exception &error)
                {
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
                }
            });

    tools->setMinimumHeight(
        std::max({tools->sizeHint().height(), terrainBrushMaterial_->sizeHint().height() + 8,
                  terrainBrushRadius_->sizeHint().height() + 8}));
    auto placementDock = new QDockWidget("Place objects", this);
    placementDock->setObjectName("placementPalette");
    auto placementPanel = new QWidget;
    auto placementLayout = new QVBoxLayout(placementPanel);
    auto paletteSearch = new QLineEdit;
    paletteSearch->setObjectName("placementSearch");
    paletteSearch->setPlaceholderText("Search object class");
    paletteSearch->setClearButtonEnabled(true);
    placementLayout->addWidget(paletteSearch);
    palette_ = new QListWidget;
    palette_->setObjectName("placementClasses");
    palette_->setIconSize({40, 40});
    palette_->setSpacing(1);
    for (int cls : creatableObjectClasses)
    {
        const auto name = classes_[QString::number(cls)].toObject()["label"].toString();
        auto item = new QListWidgetItem(QString("%1 · %2").arg(cls).arg(name), palette_);
        item->setData(Qt::UserRole, cls);
        if (cls == 83)
            palette_->setCurrentItem(item);
    }
    placementLayout->addWidget(palette_);
    placementFields_ = new QFormLayout;
    placementPlayer_ = new PaletteChoice;
    placementPlayer_->setObjectName("placementPlayer");
    for (int player = 0; player < 5; ++player)
        placementPlayer_->addItem(
            player == 4 ? "Player 4 (neutral)" : QString("Player %1").arg(player), player);
    placementPlayer_->setCurrentIndex(placementPlayer_->findData(0));
    placementFields_->addRow("Owner", placementPlayer_);
    updatePlacementOwner(83);
    placementSubtype_ = new PaletteChoice;
    placementSubtype_->setObjectName("placementSubtype");
    placementFields_->addRow("Unit type", placementSubtype_);
    updatePlacementSubtypes(0);
    placementVariant_ = new PaletteChoice;
    placementVariant_->setObjectName("placementVariant");
    placementVariant_->setIconSize({28, 32});
    placementVariantLabel_ = new QLabel("Variant");
    placementFields_->addRow(placementVariantLabel_, placementVariant_);
    updatePlacementVariants(83);
    placementLayout->addLayout(placementFields_);
    startingVillage_ = new QCheckBox("Starting village");
    startingVillage_->setObjectName("placeStartingVillage");
    startingVillage_->setToolTip(
        "Include a village flag (+2, −3) and water spring (−1, +2). "
        "The campfire creates four residents and a hut. All eight objects share one Undo.");
    startingVillage_->hide();
    placementLayout->addWidget(startingVillage_);
    connect(startingVillage_, &QCheckBox::toggled, this, [this] { updatePlacementBrush(); });
    auto placementHint = new QLabel("Choose a class, then click the map. Green preview: valid. "
                                    "Red: rejected. Escape returns to selection.");
    placementHint->setWordWrap(true);
    placementLayout->addWidget(placementHint);
    placementPanel->setMinimumWidth(220);
    placementDock->setWidget(placementPanel);
    addDockWidget(Qt::LeftDockWidgetArea, placementDock);
    connect(paletteSearch, &QLineEdit::textChanged, this,
            [this](const QString &text)
            {
                for (int i = 0; i < palette_->count(); ++i)
                    palette_->item(i)->setHidden(
                        !palette_->item(i)->text().contains(text, Qt::CaseInsensitive));
            });
    auto choosePlacementClass = [this](QListWidgetItem *item)
    {
        if (!item)
            return;
        const int cls = item->data(Qt::UserRole).toInt();
        updatePlacementVariants(cls);
        updatePlacementOwner(cls);
        updatePlacementSubtypes(cls);
        placeAction_->setChecked(true);
        updatePlacementBrush();
    };
    connect(palette_, &QListWidget::itemClicked, this, choosePlacementClass);
    connect(palette_, &QListWidget::currentItemChanged, this, choosePlacementClass);
    connect(placementPlayer_, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (palette_->currentItem())
                    placementOwners_[palette_->currentItem()->data(Qt::UserRole).toInt()] =
                        placementPlayer_->currentData().toInt();
                updatePlacementBrush();
            });
    connect(placementVariant_, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (placementVariant_->currentIndex() >= 0)
                    placementVariants_[placementVariantClass_] =
                        placementVariant_->currentData().toInt();
                updatePlacementBrush();
            });
    connect(placementSubtype_, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (palette_->currentItem())
                {
                    const int cls = palette_->currentItem()->data(Qt::UserRole).toInt();
                    const int subtype = placementSubtype_->currentData().toInt();
                    if (isPlacementSubtype(cls, subtype))
                        placementSubtypes_[cls] = subtype;
                }
                updatePlacementBrush();
            });
    connect(view_, &MapView::placementHovered, this,
            [this](QPointF point)
            {
                if (!palette_->currentItem())
                    return;
                const int cls = palette_->currentItem()->data(Qt::UserRole).toInt();
                const int subtype =
                    cls == 103 || cls == 104 ? placementSubtype_->currentData().toInt() : 0;
                const auto owner = placementPlayer_->currentData().toInt();
                const auto error =
                    cls == 143 && startingVillage_->isChecked()
                        ? document_.villagePlacementError(point, owner)
                        : document_.placementError(cls, point, owner, subtype, placementVariant());
                view_->setPreviewValid(error.isEmpty());
                statusBar()->showMessage(
                    error.isEmpty() ? QString("Place at (%1, %2)").arg(point.x()).arg(point.y())
                                    : error);
            });
    connect(view_, &MapView::placementRequested, this,
            [this](QPointF point)
            {
                if (!palette_->currentItem() || !commitPropertyInputs())
                    return;
                try
                {
                    const int cls = palette_->currentItem()->data(Qt::UserRole).toInt();
                    const int subtype =
                        cls == 103 || cls == 104 ? placementSubtype_->currentData().toInt() : 0;
                    const auto owner = placementPlayer_->currentData().toInt();
                    const int slot =
                        cls == 143 && startingVillage_->isChecked()
                            ? document_.createVillage(point, owner)
                            : document_.create(cls, point, owner, subtype, placementVariant());
                    statusBar()->showMessage(QString("Created %1").arg(objectName(slot)), 6000);
                }
                catch (const std::exception &error)
                {
                    view_->setPreviewValid(false);
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
                }
            });
    connect(view_, &MapView::objectContextRequested, this,
            [this](int slot, QPoint globalPosition)
            {
                if (!commitPropertyInputs() || !map_ || slot <= 0 ||
                    slot >= int(map_->objects.size()) || !map_->objects[slot].present)
                    return;
                const auto group = view_->selectedObjects();
                const bool grouped = group.size() > 1 && group.contains(slot);
                if (!grouped)
                    view_->selectObject(slot, false);
                QMenu menu(this);
                menu.setObjectName("mapObjectMenu");
                auto title = menu.addAction(
                    grouped ? QString("%1 objects selected").arg(group.size()) : objectName(slot));
                title->setEnabled(false);
                menu.addSeparator();
                menu.addAction(copyObjectsAction_);
                menu.addAction(similarAction_);
                menu.addAction(deleteAction_);
                menu.exec(globalPosition);
            });
    connect(view_, &MapView::movementPreviewCancelled, this, &EditorWindow::updateMovementEditor);
    connect(view_, &MapView::movementHovered, this,
            [this](int slot, QPointF point)
            {
                try
                {
                    if (!document_.map())
                        return;
                    auto preview = *document_.map();
                    if (point.x() < 0 || point.y() < 0 || point.x() >= preview.header.width ||
                        point.y() >= preview.header.height)
                        throw std::runtime_error("Choose a position inside the map");
                    const auto group = view_->selectedObjects();
                    if (group.size() > 1)
                    {
                        const auto delta = point - preview.loadedObjectPosition(slot);
                        preview.moveObjects(group, qint32(std::llround(delta.x() * 65536)),
                                            qint32(std::llround(delta.y() * 65536)));
                        view_->setPreviewValid(true);
                        statusBar()->showMessage(QString("Move %1 objects by (%2, %3)")
                                                     .arg(group.size())
                                                     .arg(delta.x())
                                                     .arg(delta.y()));
                        return;
                    }
                    if (preview.loadedObjectPosition(slot) != point)
                        preview.moveObject(slot, qint32(std::llround(point.x() * 65536)),
                                           qint32(std::llround(point.y() * 65536)));
                    view_->setPreviewValid(true);
                    const auto &unit = preview.objects[slot].disk;
                    if (unit.objectClass == 81 && (unit.destinationX || unit.destinationY))
                        view_->setTurretAim(QPoint(unit.destinationX, unit.destinationY),
                                            preview.loadedObjectPosition(slot),
                                            qFromLittleEndian(unit.positionZ) / 65536.);
                    if (unit.objectClass == 103 || unit.objectClass == 104)
                        view_->setUnitRoute(preview.savedUnitMovementRoute(slot),
                                            preview.loadedObjectPosition(slot),
                                            qFromLittleEndian(unit.positionZ) / 65536.);
                    statusBar()->showMessage(
                        QString("Move #%1 to (%2, %3)").arg(slot).arg(point.x()).arg(point.y()));
                }
                catch (const std::exception &error)
                {
                    view_->setPreviewValid(false);
                    updateMovementEditor();
                    statusBar()->showMessage(QString::fromUtf8(error.what()));
                }
            });
    connect(view_, &MapView::actorRotationRequested, this,
            [this](int slot, int heading)
            {
                if (!commitPropertyInputs())
                    return;
                try
                {
                    document_.setActorHeading(slot, heading);
                }
                catch (const std::exception &error)
                {
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 6000);
                }
            });
    connect(view_, &MapView::movementRequested, this,
            [this](int slot, QPointF point)
            {
                if (!commitPropertyInputs())
                    return;
                try
                {
                    const auto group = view_->selectedObjects();
                    if (group.size() > 1)
                        document_.moveObjects(group,
                                              point - document_.map()->loadedObjectPosition(slot));
                    else
                        document_.move(slot, point);
                }
                catch (const std::exception &error)
                {
                    updateMovementEditor();
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
                }
            });
    connect(&document_, &MissionDocument::changed, this, &EditorWindow::refreshMap);
    connect(&document_, &MissionDocument::selectionRequested, view_, &MapView::selectObjects);
    connect(&document_, &MissionDocument::dirtyChanged, this, [this](bool) { updateTitle(); });
    auto dock = new QDockWidget("Mission objects", this);
    dock->setObjectName("missionObjects");
    auto panel = new QWidget;
    auto layout = new QVBoxLayout(panel);
    missionInfo_ = new QLabel("Create a new mission or open a MIS/campaign mission.");
    missionInfo_->setWordWrap(true);
    layout->addWidget(missionInfo_);
    search_ = new QLineEdit;
    search_->setObjectName("objectSearch");
    search_->setPlaceholderText("Search name, class or #slot");
    search_->setClearButtonEnabled(true);
    search_->setToolTip("Search by name, class or unit type; use #9 for the exact slot. Enter "
                        "locates the first result.");
    layout->addWidget(search_);
    auto filters = new QHBoxLayout;
    objectOwnerFilter_ = new PaletteChoice;
    objectOwnerFilter_->setObjectName("objectOwnerFilter");
    objectOwnerFilter_->addItem("All players", -1);
    for (int player = 0; player < 5; ++player)
        objectOwnerFilter_->addItem(
            player == 4 ? "Player 4 (neutral)" : QString("Player %1").arg(player), player);
    objectOwnerFilter_->setToolTip("Filter objects by owner.");
    objectUnitFilter_ = new PaletteChoice;
    objectUnitFilter_->setObjectName("objectUnitFilter");
    objectUnitFilter_->addItem("All objects", -1);
    objectUnitFilter_->addItem("All unit types", 0);
    for (int unit = 1; unit <= 33; ++unit)
        objectUnitFilter_->addItem(units_[QString::number(unit)].toString(), unit);
    objectUnitFilter_->setToolTip(
        "Filter villagers and creatures by unit type. Generator settings are not included.");
    objectUnitFilter_->setMaxVisibleItems(16);
    for (auto filter : {objectOwnerFilter_, objectUnitFilter_})
    {
        filter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        filter->setMinimumContentsLength(9);
        filters->addWidget(filter, 1);
        connect(filter, &QComboBox::currentIndexChanged, this, &EditorWindow::filterObjectList);
    }
    resetObjectFilters_ = new QPushButton("Reset");
    resetObjectFilters_->setObjectName("resetObjectFilters");
    resetObjectFilters_->setToolTip("Clear the search and both object filters.");
    resetObjectFilters_->setEnabled(false);
    filters->addWidget(resetObjectFilters_);
    objectUnitFilter_->setIconSize({16, 16});
    const int filterHeight =
        std::max(objectOwnerFilter_->sizeHint().height(), resetObjectFilters_->sizeHint().height());
    for (auto widget :
         {static_cast<QWidget *>(objectOwnerFilter_), static_cast<QWidget *>(objectUnitFilter_),
          static_cast<QWidget *>(resetObjectFilters_)})
        widget->setFixedHeight(filterHeight);
    connect(resetObjectFilters_, &QPushButton::clicked, this,
            [this]
            {
                {
                    QSignalBlocker searchBlock(search_), ownerBlock(objectOwnerFilter_),
                        unitBlock(objectUnitFilter_);
                    search_->clear();
                    objectOwnerFilter_->setCurrentIndex(0);
                    objectUnitFilter_->setCurrentIndex(0);
                }
                filterObjectList();
            });
    layout->addLayout(filters);
    objectSearchSummary_ = new QLabel("0 objects");
    objectSearchSummary_->setObjectName("objectSearchSummary");
    auto resultNavigation = new QHBoxLayout;
    resultNavigation->addWidget(objectSearchSummary_, 1);
    previousObjectAction_ =
        view->addAction("Previous matching object", this, [this] { navigateObjectResults(-1); });
    nextObjectAction_ =
        view->addAction("Next matching object", this, [this] { navigateObjectResults(1); });
    previousObjectAction_->setObjectName("previousObjectResult");
    nextObjectAction_->setObjectName("nextObjectResult");
    previousObjectAction_->setShortcut(QKeySequence("Shift+F3"));
    nextObjectAction_->setShortcut(QKeySequence("F3"));
    previousObjectAction_->setIcon(style()->standardIcon(QStyle::SP_ArrowBack));
    nextObjectAction_->setIcon(style()->standardIcon(QStyle::SP_ArrowForward));
    for (auto action : {previousObjectAction_, nextObjectAction_})
    {
        action->setEnabled(false);
        action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        action->setToolTip(action->text() + " (" +
                           action->shortcut().toString(QKeySequence::NativeText) + ")");
        auto button = new QToolButton;
        button->setDefaultAction(action);
        resultNavigation->addWidget(button);
        search_->addAction(action);
        view_->addAction(action);
    }
    layout->addLayout(resultNavigation);
    objectList_ = new QListWidget;
    objectList_->setObjectName("missionObjects");
    objectList_->setIconSize({24, 24});
    objectList_->addAction(deleteAction_);
    objectList_->addAction(similarAction_);
    objectList_->addAction(copyObjectsAction_);
    objectList_->addAction(pasteObjectsAction_);
    objectList_->addAction(previousObjectAction_);
    objectList_->addAction(nextObjectAction_);
    objectList_->setMinimumWidth(280);
    layout->addWidget(objectList_);
    auto generalPanel = new QWidget;
    auto generalLayout = new QVBoxLayout(generalPanel);
    propertyEditors_ = new QWidget;
    auto editorFields = new QFormLayout(propertyEditors_);
    editorFields->setContentsMargins(0, 0, 0, 0);
    positionX_ = new QLabel;
    positionY_ = new QLabel;
    positionX_->setObjectName("objectPositionX");
    positionY_->setObjectName("objectPositionY");
    for (auto position : {positionX_, positionY_})
    {
        position->setTextInteractionFlags(Qt::TextSelectableByMouse);
        position->setToolTip("Move the object on the map to change its position.");
    }
    editorFields->addRow("Position X", positionX_);
    editorFields->addRow("Position Y", positionY_);
    ownerEditor_ = new PaletteChoice;
    ownerEditor_->setObjectName("objectOwner");
    for (int player = 0; player < 5; ++player)
        ownerEditor_->addItem(player == 4 ? "Player 4 (neutral)" : QString("Player %1").arg(player),
                              player);
    ownerEditor_->setToolTip(
        "Transfers the object and any directly linked companion to this player.");
    editorFields->addRow("Owner", ownerEditor_);
    residentFirstName_ = new QLineEdit;
    residentFirstName_->setObjectName("residentFirstName");
    residentSurname_ = new QLineEdit;
    residentSurname_->setObjectName("residentSurname");
    for (auto field : {residentFirstName_, residentSurname_})
    {
        field->setMaxLength(12); // Display an unterminated legacy field unchanged.
        field->setToolTip("Up to 11 Latin-1 characters. Empty names are allowed. The surname is "
                          "also used by the original game's marriage and birth logic.");
        connect(field, &QLineEdit::editingFinished, this, [this] { editResidentName(); });
    }
    editorFields->addRow("First name", residentFirstName_);
    editorFields->addRow("Surname", residentSurname_);
    editorFields->setRowVisible(residentFirstName_, false);
    editorFields->setRowVisible(residentSurname_, false);
    villageNameEditor_ = new QLineEdit;
    villageNameEditor_->setObjectName("objectVillageName");
    villageNameEditor_->setMaxLength(32);
    villageNameEditor_->setToolTip("Village name stored by this flagpost. Up to 31 Latin-1 "
                                   "characters; independent of the player's name.");
    editorFields->addRow("Village name", villageNameEditor_);
    editorFields->setRowVisible(villageNameEditor_, false);
    connect(villageNameEditor_, &QLineEdit::editingFinished, this, [this] { editVillageName(); });
    subtypeEditor_ = new PaletteChoice;
    subtypeEditor_->setObjectName("objectSubtype");
    editorFields->addRow("Unit type", subtypeEditor_);
    elevationEditor_ = new PropertyElevation;
    elevationEditor_->setObjectName("objectElevation");
    elevationEditor_->setDecimals(5);
    elevationEditor_->setRange(-32768, 32767.99998);
    elevationEditor_->setSingleStep(0.25);
    elevationEditor_->setKeyboardTracking(false);
    elevationEditor_->setToolTip(
        "Object height in world units. This does not raise or lower the terrain.");
    addInspectorHelpRow(editorFields, "Elevation", elevationEditor_, elevationEditor_->toolTip());
    stateEditor_ = new QStackedWidget;
    stateEditor_->setObjectName("objectState");
    stateChoice_ = new PaletteChoice;
    stateChoice_->setObjectName("objectStateChoice");
    stateNumber_ = new PropertyNumber;
    stateNumber_->setObjectName("objectStateNumber");
    stateNumber_->setRange(0, 255);
    stateNumber_->setKeyboardTracking(false);
    stateEditor_->addWidget(stateChoice_);
    stateEditor_->addWidget(stateNumber_);
    stateEditor_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    stateEditor_->setFixedHeight(
        qMax(stateChoice_->sizeHint().height(), stateNumber_->sizeHint().height()));
    stateEditor_->setToolTip("Class-specific state byte. Changing it does not start an activity or "
                             "rebuild construction/collision state.");
    addInspectorHelpRow(editorFields, "State (raw)", stateEditor_, stateEditor_->toolTip());
    wheatWitheringSlider_ = new InspectorSlider;
    wheatWitheringSlider_->setObjectName("wheatWitheringProgressSlider");
    wheatWitheringSlider_->setRange(0, wheatWitheringEnd - 1);
    editorFields->addRow(wheatWitheringSlider_);
    wheatWitheringSlider_->hide();
    connect(wheatWitheringSlider_, &QSlider::valueChanged, this,
            [this](int progress)
            {
                stateNumber_->setValue(progress);
                if (!wheatWitheringSlider_->isSliderDown())
                    editSelectedProperty(ObjectProperty::State, progress);
            });
    connect(wheatWitheringSlider_, &QSlider::sliderReleased, this, [this]
            { editSelectedProperty(ObjectProperty::State, wheatWitheringSlider_->value()); });
    connect(stateNumber_, &QSpinBox::valueChanged, this,
            [this](int progress)
            {
                QSignalBlocker block(wheatWitheringSlider_);
                wheatWitheringSlider_->setValue(progress);
            });
    invulnerable_ = new QCheckBox("Enabled");
    invulnerable_->setObjectName("objectInvulnerable");
    invulnerable_->setToolTip(
        "Original invulnerability flag: blocks incoming damage through TakeDamage. It does not "
        "replace health or prevent explicit object deletion.");
    addInspectorHelpRow(editorFields, "Damage immunity", invulnerable_, invulnerable_->toolTip());
    connect(invulnerable_, &QCheckBox::clicked, this, [this](bool enabled)
            { editSelectedProperty(ObjectProperty::Invulnerable, enabled ? 1 : 0); });

    springWater_ = new PaletteChoice;
    springWater_->setObjectName("springWaterLevel");
    springWater_->setToolTip(
        "Saved spring fill level: 0 is empty, 3 is full. Only a full spring supplies water. "
        "Changing this also updates the spring terrain appearance.");
    addInspectorHelpRow(editorFields, "Water level", springWater_, springWater_->toolTip());
    editorFields->setRowVisible(springWater_, false);
    springTimeout_ = new InspectorNumber;
    springTimeout_->setObjectName("springReservationTimeout");
    springTimeout_->setRange(1, 256);
    springTimeout_->setKeyboardTracking(false);
    springTimeout_->setSuffix(" slow updates");
    springTimeout_->setToolTip(
        "Remaining slow updates before AI can choose this spring again. The game decrements "
        "the timeout only while the spring is full. Refilling releases the reservation. "
        "Changing this timeout does not assign a visitor.");
    addInspectorHelpRow(editorFields, "Reservation timeout", springTimeout_,
                        springTimeout_->toolTip());
    editorFields->setRowVisible(springTimeout_, false);
    connect(springWater_, &QComboBox::activated, this,
            [this](int index)
            {
                if (updatingInspector_ || selectedSlot_ < 0 || !commitScriptInputs())
                    return;
                const int level = springWater_->itemData(index).toInt();
                try
                {
                    document_.setSpringWaterLevel(selectedSlot_, level);
                }
                catch (const std::exception &error)
                {
                    updatePropertyEditors();
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
                }
            });
    connect(springTimeout_, &QSpinBox::editingFinished, this, [this] { editSpringTimeout(); });
    activityEditor_ = new PaletteChoice;
    activityEditor_->setObjectName("objectActivity");
    generalLayout->addWidget(propertyEditors_);
    stockGroup_ = new QGroupBox("Stored output");
    stockGroup_->setObjectName("objectStockGroup");
    auto stockLayout = new QFormLayout(stockGroup_);
    stockEditor_ = new InspectorNumber;
    stockEditor_->setObjectName("objectStock");
    stockEditor_->setRange(0, 127);
    stockEditor_->setKeyboardTracking(false);
    stockEditor_->setToolTip("Stored finished product, not the building's input materials. "
                             "Initial stock accepts 0–127. Production adds cap stock at 24; wells "
                             "replenish only up to 20. "
                             "Existing larger values are preserved until explicitly changed.");
    stockLabel_ = new InspectorHelpLabel("Output", stockEditor_->toolTip(), stockEditor_);
    stockLayout->addRow(stockLabel_, stockEditor_);
    setInspectorHelp(stockLayout, stockEditor_, stockEditor_->toolTip());
    stockGroup_->hide();
    generalLayout->addWidget(stockGroup_);
    connect(stockEditor_, &QSpinBox::editingFinished, this, [this] { editStock(); });
    trapTriggerGroup_ = new QGroupBox("Trap trigger");
    trapTriggerGroup_->setObjectName("trapTriggerGroup");
    auto trapTriggerLayout = new QFormLayout(trapTriggerGroup_);
    trapLauncher_ = new PaletteChoice;
    trapLauncher_->setObjectName("trapLauncher");
    addInspectorHelpRow(trapTriggerLayout, "Launcher", trapLauncher_,
                        "Launcher activated when an enemy resident touches this armed trigger. "
                        "The trigger's owner determines who is an enemy; the launcher may have "
                        "another owner. None leaves the trigger disconnected.");
    pickTrapLauncher_ = new QPushButton("Pick from map");
    pickTrapLauncher_->setObjectName("pickTrapLauncher");
    trapTriggerLayout->addRow(pickTrapLauncher_);
    auto triggerHint = new QLabel("Armed triggers activate an idle linked launcher on contact with "
                                  "enemy residents. The trigger's Owner determines which residents "
                                  "activate it; launcher ownership may differ.");
    triggerHint->setWordWrap(true);
    trapTriggerLayout->addRow(triggerHint);
    trapTriggerGroup_->hide();
    generalLayout->addWidget(trapTriggerGroup_);
    connect(trapLauncher_, &QComboBox::activated, this,
            [this] { editTrapLauncher(trapLauncher_->currentData().toInt()); });
    connect(pickTrapLauncher_, &QPushButton::clicked, this,
            [this] { startInspectorTargetPick(InspectorPickKind::TrapLauncher); });
    boltTrapGroup_ = new QGroupBox("Bolt-trap launcher");
    boltTrapGroup_->setObjectName("boltTrapGroup");
    auto boltTrapLayout = new QFormLayout(boltTrapGroup_);
    boltTrapStatus_ = new QLabel;
    boltTrapStatus_->setObjectName("boltTrapStatus");
    boltTrapStatus_->setWordWrap(true);
    boltTrapFacing_ = new PaletteChoice;
    boltTrapFacing_->setObjectName("boltTrapFacing");
    boltTrapLayout->addRow("Status", boltTrapStatus_);
    addInspectorHelpRow(boltTrapLayout, "Facing", boltTrapFacing_,
                        "Direction of the launcher and its linked bolt.");
    boltTrapAmmunition_ = new PaletteChoice;
    boltTrapAmmunition_->setObjectName("boltTrapAmmunition");
    addInspectorHelpRow(boltTrapLayout, "Configuration", boltTrapAmmunition_,
                        "Saved ammunition and firing state of the launcher.");
    connect(boltTrapAmmunition_, &QComboBox::activated, this,
            [this]
            {
                if (updatingInspector_ || !map_ || selectedSlot_ <= 0 ||
                    !boltTrapAmmunition_->isEnabled() || !commitPropertyInputs())
                    return;
                try
                {
                    document_.setBoltTrapAmmunition(
                        selectedSlot_, BoltTrapAmmo(boltTrapAmmunition_->currentData().toInt()));
                }
                catch (const std::exception &error)
                {
                    updateBoltTrapEditor();
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
                }
            });
    boltTrapGroup_->hide();
    generalLayout->addWidget(boltTrapGroup_);
    connect(boltTrapFacing_, &QComboBox::activated, this,
            [this]
            {
                if (updatingInspector_ || !map_ || selectedSlot_ <= 0 ||
                    !boltTrapFacing_->isEnabled() || !commitPropertyInputs())
                    return;
                try
                {
                    document_.setBoltTrapDirection(selectedSlot_,
                                                   boltTrapFacing_->currentData().toInt());
                }
                catch (const std::exception &error)
                {
                    updateBoltTrapEditor();
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
                }
            });
    lookoutDirectionGroup_ = new QGroupBox("Look direction");
    lookoutDirectionGroup_->setObjectName("lookoutDirectionGroup");
    auto lookoutLayout = new QFormLayout(lookoutDirectionGroup_);
    lookoutFacing_ = new PaletteChoice;
    lookoutFacing_->setObjectName("lookoutFacing");
    lookoutFacing_->setToolTip("Set the current direction and stop the saved turn. The lookout's "
                               "AI can choose another direction after loading.");
    lookoutTurnTarget_ = new PaletteChoice;
    lookoutTurnTarget_->setObjectName("lookoutTurnTarget");
    addInspectorHelpRow(lookoutLayout, "Facing", lookoutFacing_, lookoutFacing_->toolTip());
    addInspectorHelpRow(lookoutLayout, "Turn toward", lookoutTurnTarget_,
                        "Direction the lookout will turn toward when the game resumes.");
    lookoutDirectionGroup_->hide();
    generalLayout->addWidget(lookoutDirectionGroup_);
    connect(lookoutFacing_, &QComboBox::activated, this,
            [this] { editLookoutDirection(LookoutDirectionEdit::Facing); });
    connect(lookoutTurnTarget_, &QComboBox::activated, this,
            [this] { editLookoutDirection(LookoutDirectionEdit::TurnTarget); });
    turretAimGroup_ = new QGroupBox("Turret aim");
    turretAimGroup_->setObjectName("turretAimGroup");
    auto turretAimLayout = new QFormLayout(turretAimGroup_);
    turretAimTile_ = new QLabel;
    turretAimTile_->setObjectName("turretAimTile");
    turretAimTile_->setWordWrap(true);
    addInspectorHelpRow(turretAimLayout, "Target tile", turretAimTile_,
                        "The turret fires at a fixed tile after reloading and turning. This does "
                        "not track an object or create a movement route. Choosing a tile clears "
                        "any physical combat target. Reload time and current facing are retained.");
    turretAimPick_ = new QPushButton("Pick tile");
    turretAimPick_->setObjectName("pickTurretAim");
    turretAimClear_ = new QPushButton("Clear aim");
    turretAimClear_->setObjectName("clearTurretAim");
    turretAimLayout->addRow(turretAimPick_, turretAimClear_);
    turretAimGroup_->hide();
    generalLayout->addWidget(turretAimGroup_);
    connect(turretAimPick_, &QPushButton::clicked, this,
            [this]
            {
                const int slot = selectedSlot_;
                startTilePick(turretAimGroup_,
                              [this, slot](QPoint tile) { document_.setTurretAim(slot, tile); });
                if (tilePickForm_ == turretAimGroup_)
                    inspectorPickSlot_ = slot;
            });
    connect(turretAimClear_, &QPushButton::clicked, this,
            [this]
            {
                if (!commitPropertyInputs())
                    return;
                try
                {
                    document_.setTurretAim(selectedSlot_, std::nullopt);
                }
                catch (const std::exception &error)
                {
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 6000);
                }
            });
    firebombGroup_ = new QGroupBox("Fireball launcher");
    firebombGroup_->setObjectName("firebombGroup");
    auto firebombLayout = new QFormLayout(firebombGroup_);
    firebombStatus_ = new QLabel;
    firebombStatus_->setObjectName("firebombStatus");
    firebombStatus_->setWordWrap(true);
    firebombLayout->addRow("Status", firebombStatus_);
    firebombReload_ = new InspectorNumber;
    firebombReload_->setObjectName("firebombReload");
    firebombReload_->setRange(0, 255);
    firebombReload_->setSpecialValueText("Ready");
    firebombReload_->setSuffix(" updates");
    firebombReload_->setKeyboardTracking(false);
    addInspectorHelpRow(
        firebombLayout, "Reload", firebombReload_,
        "Object updates until a replacement fireball is created. Ready completes the reload now. "
        "The previous fireball stays in the world. A combat target starts firing after reload; "
        "changing reload time does not launch a shot or replay its animation.");
    firebombReloadSlider_ = new InspectorSlider;
    firebombReloadSlider_->setObjectName("firebombReloadSlider");
    firebombReloadSlider_->setRange(0, 255);
    firebombReloadSlider_->setToolTip(firebombReload_->toolTip());
    firebombLayout->addRow(firebombReloadSlider_);
    firebombGroup_->hide();
    generalLayout->addWidget(firebombGroup_);
    connect(firebombReload_, &QSpinBox::editingFinished, this, [this] { editFirebombReload(); });
    connect(firebombReload_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                QSignalBlocker block(firebombReloadSlider_);
                firebombReloadSlider_->setValue(value);
            });
    connect(firebombReloadSlider_, &QSlider::valueChanged, this,
            [this](int value)
            {
                firebombReload_->setValue(value);
                if (!firebombReloadSlider_->isSliderDown())
                    editFirebombReload();
            });
    connect(firebombReloadSlider_, &QSlider::sliderReleased, this,
            [this] { editFirebombReload(); });
    objectCountdownGroup_ = new QGroupBox;
    objectCountdownGroup_->setObjectName("objectCountdownGroup");
    auto countdownLayout = new QFormLayout(objectCountdownGroup_);
    objectCountdown_ = new InspectorNumber;
    objectCountdown_->setObjectName("objectCountdown");
    objectCountdown_->setKeyboardTracking(false);
    objectCountdown_->setSuffix(" updates");
    objectCountdownSlider_ = new InspectorSlider;
    objectCountdownSlider_->setObjectName("objectCountdownSlider");
    addInspectorHelpRow(countdownLayout, "Remaining", objectCountdown_,
                        "Remaining object updates for this object's saved timer.");
    countdownLayout->addRow(objectCountdownSlider_);
    objectCountdownGroup_->hide();
    generalLayout->addWidget(objectCountdownGroup_);
    connect(objectCountdown_, &QSpinBox::editingFinished, this, [this] { editObjectCountdown(); });
    connect(objectCountdown_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                QSignalBlocker block(objectCountdownSlider_);
                objectCountdownSlider_->setValue(value);
            });
    connect(objectCountdownSlider_, &QSlider::valueChanged, this,
            [this](int value)
            {
                objectCountdown_->setValue(value);
                if (!objectCountdownSlider_->isSliderDown())
                    editObjectCountdown();
            });
    connect(objectCountdownSlider_, &QSlider::sliderReleased, this,
            [this] { editObjectCountdown(); });
    growthGroup_ = new QGroupBox("Growth");
    growthGroup_->setObjectName("growthGroup");
    auto growthLayout = new QFormLayout(growthGroup_);
    growthTarget_ = new QLabel;
    growthTarget_->setObjectName("growthTarget");
    growthCountdown_ = new InspectorNumber;
    growthCountdown_->setObjectName("growthCountdown");
    growthCountdown_->setRange(1, 256);
    growthCountdown_->setSuffix(" slow updates");
    growthCountdown_->setKeyboardTracking(false);
    growthCountdown_->setToolTip(
        "Remaining slow updates before the game creates the adult object at the same position. "
        "Changing this also sets the normal birth pose for chicks and calves.");
    growthPose_ = new QLabel;
    growthPose_->setObjectName("growthBirthPose");
    growthLayout->addRow("Grows into", growthTarget_);
    addInspectorHelpRow(growthLayout, "Remaining", growthCountdown_, growthCountdown_->toolTip());
    addInspectorHelpRow(growthLayout, "Birth pose", growthPose_,
                        "Maturation pose saved for chicks and calves. Editing Remaining chooses "
                        "the normal early or late pose for that countdown.");
    growthGroup_->hide();
    generalLayout->addWidget(growthGroup_);
    connect(growthCountdown_, &QSpinBox::editingFinished, this, [this] { editGrowthCountdown(); });
    animalProductionGroup_ = new QGroupBox("Animal production");
    animalProductionGroup_->setObjectName("animalProductionGroup");
    auto animalProductionLayout = new QFormLayout(animalProductionGroup_);
    animalProductionMode_ = new PaletteChoice;
    animalProductionMode_->setObjectName("animalProductionMode");
    animalProductionCountdown_ = new InspectorNumber;
    animalProductionCountdown_->setObjectName("animalProductionCountdown");
    animalProductionCountdown_->setRange(1, 255);
    animalProductionCountdown_->setSuffix(" slow updates");
    animalProductionCountdown_->setKeyboardTracking(false);
    animalProductionHint_ = new QLabel;
    animalProductionHint_->setWordWrap(true);
    addInspectorHelpRow(animalProductionLayout, "State", animalProductionMode_,
                        "Saved availability of this animal's milk or eggs.");
    addInspectorHelpRow(animalProductionLayout, "Remaining", animalProductionCountdown_,
                        "Remaining slow updates until this animal's product becomes available.");
    animalProductionLayout->addRow(animalProductionHint_);
    animalProductionGroup_->hide();
    generalLayout->addWidget(animalProductionGroup_);
    connect(
        animalProductionMode_, &QComboBox::activated, this,
        [this](int index)
        {
            if (updatingInspector_ || !map_ || selectedSlot_ < 0 || !commitScriptInputs())
                return;
            const auto &object = map_->objects[selectedSlot_].disk;
            const auto mode = AnimalProductionMode(animalProductionMode_->itemData(index).toInt());
            const int updates = object.timer ? object.timer : object.objectClass == 110 ? 15 : 20;
            try
            {
                document_.setAnimalProduction(selectedSlot_, mode, updates);
            }
            catch (const std::exception &error)
            {
                updateAnimalProductionEditor();
                statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
            }
        });
    connect(animalProductionCountdown_, &QSpinBox::editingFinished, this,
            [this] { editAnimalProductionCountdown(); });
    corpseAppearanceGroup_ = new QGroupBox("Corpse appearance");
    corpseAppearanceGroup_->setObjectName("corpseAppearanceGroup");
    auto corpseLayout = new QVBoxLayout(corpseAppearanceGroup_);
    corpseAppearanceChoice_ = new PaletteChoice;
    corpseAppearanceChoice_->setObjectName("corpseAppearanceChoice");
    corpseAppearanceChoice_->setView(new bb::detail::ComboPopupView);
    corpseAppearanceChoice_->setStyleSheet(bb::detail::comboPopupStyleSheet());
    corpseAppearanceHint_ = new QLabel;
    corpseAppearanceHint_->setWordWrap(true);
    corpseLayout->addWidget(corpseAppearanceChoice_);
    corpseLayout->addWidget(corpseAppearanceHint_);
    generalLayout->addWidget(corpseAppearanceGroup_);
    corpseAppearanceGroup_->hide();
    connect(corpseAppearanceChoice_, &QComboBox::activated, this,
            [this](int index)
            {
                if (updatingInspector_ || !commitPropertyInputs() || selectedSlot_ < 0)
                    return;
                try
                {
                    document_.setCorpseAppearance(selectedSlot_,
                                                  corpseAppearanceChoice_->itemData(index).toInt());
                }
                catch (const std::exception &error)
                {
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
                    updateCorpseAppearanceEditor();
                }
            });
    generalLayout->addStretch();
    objectStatsPanel_ = new QWidget;
    objectStatsPanel_->setObjectName("objectStatsPanel");
    auto statsLayout = new QVBoxLayout(objectStatsPanel_);
    statsLayout->setContentsMargins(0, 0, 0, 0);
    for (auto group : {StatGroup::Vitals, StatGroup::Needs, StatGroup::Attributes})
    {
        auto box = new QGroupBox(group == StatGroup::Vitals  ? "Health and age"
                                 : group == StatGroup::Needs ? "Needs"
                                                             : "Character");
        box->setLayout(new QFormLayout);
        statGroups_[group] = box;
        statsLayout->addWidget(box);
    }
    for (const auto &spec : objectStatSpecs())
    {
        auto field = new InspectorNumber;
        field->setObjectName(QString::fromLatin1(spec.widgetName));
        field->setRange(int(spec.minimum), int(spec.maximum));
        field->setKeyboardTracking(false);
        const bool withHelp = spec.id != ObjectStat::Health &&
                              spec.id != ObjectStat::MaximumHealth && spec.id != ObjectStat::Age &&
                              spec.id != ObjectStat::Food && spec.id != ObjectStat::Water &&
                              spec.id != ObjectStat::Speed;
        field->setToolTip(withHelp ? inspectorHint(QString::fromUtf8(spec.description))
                                   : QString{});
        statEditors_[spec.id] = field;
        auto fields = static_cast<QFormLayout *>(statGroups_[spec.group]->layout());
        if (withHelp)
        {
            auto label = new InspectorHelpLabel(QString::fromLatin1(spec.label),
                                                QString::fromUtf8(spec.description), field);
            fields->addRow(label, field);
            field->setAccessibleDescription(QString::fromUtf8(spec.description));
        }
        else
            fields->addRow(QString::fromLatin1(spec.label), field);
        // Wealth spans signed 32-bit values; a linear slider would conceal
        // useful small changes. Keep its precise numeric editor alone.
        if (spec.id != ObjectStat::Wealth)
        {
            auto slider = new InspectorSlider;
            slider->setObjectName(field->objectName() + "Slider");
            slider->setFocusPolicy(Qt::StrongFocus);
            statSliders_[spec.id] = slider;
            fields->addRow(slider);
            connect(field, &QSpinBox::valueChanged, slider,
                    [slider](int value)
                    {
                        QSignalBlocker block(slider);
                        slider->setValue(value);
                    });
            connect(slider, &QSlider::valueChanged, this,
                    [this, slider, field, id = spec.id](int value)
                    {
                        field->setValue(value);
                        if (!slider->isSliderDown())
                            editSelectedStat(id, value);
                    });
            connect(slider, &QSlider::sliderReleased, this,
                    [this, slider, id = spec.id] { editSelectedStat(id, slider->value()); });
        }
        connect(field, &QSpinBox::editingFinished, this,
                [this, field, id = spec.id] { editSelectedStat(id, field->value()); });
    }
    diseaseEditor_ = new PaletteChoice;
    diseaseEditor_->setObjectName("objectDisease");
    diseaseEditor_->setToolTip(
        "Saved illness of villagers/livestock, or infection carried by a corpse. "
        "The game handles later effects after loading. Health is edited separately.");
    diseaseEditor_->setView(new bb::detail::ComboPopupView);
    diseaseEditor_->setStyleSheet(bb::detail::comboPopupStyleSheet());
    diseaseEditor_->setMaxVisibleItems(5);
    static_cast<QFormLayout *>(statGroups_[StatGroup::Vitals]->layout())
        ->addRow("Disease", diseaseEditor_);
    connect(diseaseEditor_, &QComboBox::activated, this,
            [this](int index)
            {
                editSelectedProperty(ObjectProperty::Disease,
                                     diseaseEditor_->itemData(index).toInt());
            });
    objectStatsPanel_->hide();
    propertyHint_ = new QLabel;
    propertyHint_->setWordWrap(true);
    propertyHint_->hide();
    combatGroup_ = new QGroupBox("Combat");
    combatGroup_->setObjectName("combatGroup");
    auto combatLayout = new QVBoxLayout(combatGroup_);
    combatTarget_ = new PaletteChoice;
    combatTarget_->setView(new bb::detail::ComboPopupView);
    combatTarget_->setStyleSheet(bb::detail::comboPopupStyleSheet());
    combatTarget_->setMaxVisibleItems(12);
    combatTarget_->setObjectName("combatTarget");
    combatTarget_->setToolTip("Saved combat target, using the original SetTarget transition. The "
                              "game handles pursuit and attack animations.");
    combatLayout->addWidget(combatTarget_);
    pickCombatTarget_ = new QPushButton("Pick from map");
    pickCombatTarget_->setObjectName("pickCombatTarget");
    combatLayout->addWidget(pickCombatTarget_);
    auto combatHint = new QLabel(
        "Choose a combat target or No combat target. Work orders use separate action fields.");
    combatHint->setWordWrap(true);
    combatLayout->addWidget(combatHint);
    connect(combatTarget_, &QComboBox::activated, this,
            [this](int index) { editCombatTarget(combatTarget_->itemData(index).toInt()); });
    connect(pickCombatTarget_, &QPushButton::clicked, this, &EditorWindow::startCombatPick);
    combatGroup_->hide();
    resourceCargoGroup_ = new QGroupBox("Resource cargo");
    resourceCargoGroup_->setObjectName("resourceCargoGroup");
    auto cargoLayout = new QVBoxLayout(resourceCargoGroup_);
    resourceCargoChoice_ = new PaletteChoice;
    resourceCargoChoice_->setObjectName("resourceCargoChoice");
    resourceCargoChoice_->setView(new bb::detail::ComboPopupView);
    resourceCargoChoice_->setStyleSheet(bb::detail::comboPopupStyleSheet());
    for (const auto &spec : resourceCargoSpecs())
        resourceCargoChoice_->addItem(QString::fromLatin1(spec.label), int(spec.type));
    auto cargoFields = new QFormLayout;
    cargoLayout->addLayout(cargoFields);
    addInspectorHelpRow(cargoFields, "Carries", resourceCargoChoice_,
                        "Resources carried for delivery. Changing cargo does not issue an order "
                        "or drop a held artifact. Tools, prisoners and corpses require their own "
                        "actions.");
    releasePrisoner_ = new QPushButton("Release prisoner");
    releasePrisoner_->setObjectName("releasePrisoner");
    cargoLayout->addWidget(releasePrisoner_);
    connect(releasePrisoner_, &QPushButton::clicked, this,
            [this]
            {
                if (!commitPropertyInputs() || selectedSlot_ < 0)
                    return;
                try
                {
                    document_.releasePrisoner(selectedSlot_);
                    statusBar()->showMessage("Prisoner released. Ctrl+Z: Undo.", 5000);
                }
                catch (const std::exception &error)
                {
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
                    updateResourceCargoEditor();
                }
            });
    resourceCargoHint_ = new QLabel;
    resourceCargoHint_->setObjectName("resourceCargoHint");
    resourceCargoHint_->setWordWrap(true);
    cargoLayout->addWidget(resourceCargoHint_);
    connect(resourceCargoChoice_, &QComboBox::activated, this, [this](int index)
            { editResourceCargo(ResourceCargo(resourceCargoChoice_->itemData(index).toInt())); });
    resourceCargoGroup_->hide();
    heldItemGroup_ = new QGroupBox("Held artifact");
    heldItemGroup_->setObjectName("heldItemGroup");
    auto heldLayout = new QVBoxLayout(heldItemGroup_);
    heldItemChoice_ = new PaletteChoice;
    heldItemChoice_->setObjectName("heldItemChoice");
    heldItemChoice_->setView(new bb::detail::ComboPopupView);
    heldItemChoice_->setStyleSheet(bb::detail::comboPopupStyleSheet());
    heldItemChoice_->setMaxVisibleItems(12);
    heldLayout->addWidget(heldItemChoice_);
    auto heldButtons = new QHBoxLayout;
    pickHeldItem_ = new QPushButton("Pick from map");
    pickHeldItem_->setObjectName("pickHeldItem");
    dropHeldItem_ = new QPushButton("Drop item");
    dropHeldItem_->setObjectName("dropHeldItem");
    heldButtons->addWidget(pickHeldItem_);
    heldButtons->addWidget(dropHeldItem_);
    heldLayout->addLayout(heldButtons);
    auto heldHint =
        new QLabel("Assign an existing artifact. Gold and potions are consumed, not held. "
                   "Drop returns the artifact to the unit's position.");
    heldHint->setWordWrap(true);
    heldLayout->addWidget(heldHint);
    connect(heldItemChoice_, &QComboBox::activated, this,
            [this](int index) { editHeldItem(heldItemChoice_->itemData(index).toInt()); });
    connect(dropHeldItem_, &QPushButton::clicked, this, [this] { editHeldItem(0); });
    connect(pickHeldItem_, &QPushButton::clicked, this,
            [this] { startInspectorTargetPick(InspectorPickKind::HeldItem); });
    heldItemGroup_->hide();
    objectLinksGroup_ = new QGroupBox("Object links");
    objectLinksGroup_->setObjectName("objectLinksGroup");
    auto linksLayout = new QVBoxLayout(objectLinksGroup_);
    objectLinksHint_ = new QLabel;
    objectLinksHint_->setWordWrap(true);
    linksLayout->addWidget(objectLinksHint_);
    objectLinksTree_ = new QTreeWidget;
    objectLinksTree_->setObjectName("objectLinks");
    objectLinksTree_->setHeaderLabels({"Relation", "Object"});
    objectLinksTree_->setRootIsDecorated(false);
    objectLinksTree_->setAlternatingRowColors(true);
    objectLinksTree_->setMaximumHeight(180);
    objectLinksTree_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    objectLinksTree_->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    linksLayout->addWidget(objectLinksTree_);
    connect(objectLinksTree_, &QTreeWidget::itemActivated, this,
            [this](QTreeWidgetItem *item, int) { followObjectLink(item); });
    objectLinksGroup_->hide();
    referencesHint_ = new QLabel;
    referencesHint_->setWordWrap(true);
    referencesHint_->setObjectName("scriptReferencesHint");
    scriptReferences_ = new QListWidget;
    scriptReferences_->setObjectName("objectScriptReferences");
    scriptReferences_->setMaximumHeight(130);
    scriptReferences_->hide();
    scriptReferences_->setToolTip("Double-click a reference to open its command or condition.");
    connect(scriptReferences_, &QListWidget::itemActivated, this,
            [this](QListWidgetItem *item)
            {
                // Copy before committing fields: that commit may rebuild this list.
                const ScriptObjectReference reference{
                    selectedSlot_, item->data(Qt::UserRole).toInt(),
                    item->data(Qt::UserRole + 1).toInt(), item->data(Qt::UserRole + 2).toBool(),
                    item->data(Qt::UserRole + 3).toInt()};
                openScriptReference(reference);
            });
    propertyEditors_->setEnabled(false);
    inspectorDock_ = new QDockWidget("Object inspector", this);
    inspectorDock_->setObjectName("objectInspectorDock");
    inspectorDock_->setMinimumSize(280, 230);
    auto inspectorRoot = new QWidget;
    auto inspectorLayout = new QVBoxLayout(inspectorRoot);
    inspectorLayout->setContentsMargins(8, 8, 8, 8);
    inspectorEmpty_ = new QLabel("Select an object on the map or in the list.");
    inspectorEmpty_->setObjectName("objectInspectorEmpty");
    inspectorEmpty_->setWordWrap(true);
    inspectorEmpty_->setAlignment(Qt::AlignCenter);
    inspectorLayout->addWidget(inspectorEmpty_, 1);
    inspectorHeader_ = new QWidget;
    inspectorHeader_->hide();
    auto header = new QHBoxLayout(inspectorHeader_);
    header->setContentsMargins(0, 0, 0, 0);
    inspectorImage_ = new QLabel;
    inspectorImage_->setObjectName("objectInspectorImage");
    inspectorImage_->setFixedSize(56, 64);
    inspectorImage_->setAlignment(Qt::AlignCenter);
    inspectorImage_->hide();
    header->addWidget(inspectorImage_);
    auto names = new QVBoxLayout;
    inspectorName_ = new QLabel("Select an object on the map or in the list.");
    inspectorName_->setObjectName("objectInspectorName");
    inspectorName_->setTextFormat(Qt::PlainText);
    inspectorName_->setWordWrap(true);
    auto titleFont = inspectorName_->font();
    titleFont.setBold(true);
    inspectorName_->setFont(titleFont);
    inspectorMeta_ = new QLabel;
    inspectorMeta_->setObjectName("objectInspectorMeta");
    inspectorMeta_->setTextFormat(Qt::PlainText);
    inspectorMeta_->setWordWrap(true);
    inspectorMeta_->hide();
    names->addWidget(inspectorName_);
    names->addWidget(inspectorMeta_);
    header->addLayout(names, 1);
    inspectorLayout->addWidget(inspectorHeader_);
    groupProperties_ = new QGroupBox("Group properties");
    groupProperties_->setObjectName("groupProperties");
    groupProperties_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto groupForm = new QFormLayout(groupProperties_);
    groupOwner_ = new PaletteChoice;
    groupOwner_->setObjectName("groupOwner");
    groupOwner_->setPlaceholderText("Mixed owners");
    for (int player = 0; player < 5; ++player)
        groupOwner_->addItem(player == 4 ? "Player 4 (neutral)" : QString("Player %1").arg(player),
                             player);
    groupOwner_->setToolTip("Transfers all selected objects and their directly linked companions. "
                            "Other saved links are preserved.");
    groupForm->addRow("Owner", groupOwner_);
    groupStat_ = new PaletteChoice;
    groupStat_->setObjectName("groupStat");
    groupForm->addRow("Parameter", groupStat_);
    groupStatRow_ = new QWidget;
    auto groupValueLayout = new QHBoxLayout(groupStatRow_);
    groupValueLayout->setContentsMargins(0, 0, 0, 0);
    groupStatValue_ = new QLineEdit;
    groupStatValue_->setObjectName("groupStatValue");
    groupStatApply_ = new QPushButton("Apply to all");
    groupStatApply_->setObjectName("groupStatApply");
    groupValueLayout->addWidget(groupStatValue_, 1);
    groupValueLayout->addWidget(groupStatApply_);
    groupForm->addRow("Value", groupStatRow_);
    groupStatHint_ = new QLabel;
    groupStatHint_->setWordWrap(true);
    groupForm->addRow(groupStatHint_);
    connect(groupStat_, &QComboBox::activated, this, [this] { refreshGroupStat(); });
    connect(groupStatValue_, &QLineEdit::textChanged, this, &EditorWindow::updateGroupStatApply);
    connect(groupStatValue_, &QLineEdit::returnPressed, this, &EditorWindow::applyGroupStat);
    connect(groupStatApply_, &QPushButton::clicked, this, &EditorWindow::applyGroupStat);
    groupPropertiesScroll_ = new QScrollArea;
    groupPropertiesScroll_->setObjectName("groupPropertiesScroll");
    groupPropertiesScroll_->setWidgetResizable(true);
    groupPropertiesScroll_->setFrameShape(QFrame::NoFrame);
    groupPropertiesScroll_->setAlignment(Qt::AlignTop);
    groupPropertiesScroll_->setWidget(groupProperties_);
    inspectorLayout->addWidget(groupPropertiesScroll_, 1);
    groupPropertiesScroll_->hide();
    connect(groupOwner_, &QComboBox::activated, this,
            [this](int index)
            {
                if (updatingInspector_ || index < 0)
                    return;
                const auto group = view_->selectedObjects();
                const int owner = groupOwner_->itemData(index).toInt();
                if (!commitPropertyInputs())
                {
                    showObject(-1);
                    return;
                }
                try
                {
                    document_.setObjectsOwner(group, owner);
                    statusBar()->showMessage(
                        QString("Changed owner of %1 selected objects to player %2.")
                            .arg(group.size())
                            .arg(owner),
                        6000);
                }
                catch (const std::exception &error)
                {
                    showObject(-1);
                    statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
                }
            });
    incomingOrdersGroup_ = new QGroupBox("Targeted by");
    incomingOrdersGroup_->setObjectName("incomingOrdersGroup");
    auto incomingLayout = new QVBoxLayout(incomingOrdersGroup_);
    incomingOrdersList_ = new QListWidget;
    incomingOrdersList_->setObjectName("incomingOrders");
    incomingOrdersList_->setMaximumHeight(100);
    incomingOrdersList_->setToolTip("Current incoming orders. Sources are highlighted on the map. "
                                    "Double-click to locate a source.");
    incomingLayout->addWidget(incomingOrdersList_);
    connect(incomingOrdersList_, &QListWidget::itemActivated, this,
            &EditorWindow::locateListedObject);
    incomingOrdersGroup_->hide();
    inspectorLayout->addWidget(incomingOrdersGroup_);
    inspectorTabs_ = new QTabWidget;
    inspectorTabs_->setObjectName("objectInspectorTabs");
    inspectorTabs_->setDocumentMode(true);
    auto scrollPage = [](QWidget *content, const char *name)
    {
        auto scroll = new QScrollArea;
        scroll->setObjectName(QString::fromLatin1(name));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidget(content);
        return scroll;
    };
    inspectorTabs_->addTab(scrollPage(generalPanel, "generalInspectorScroll"), "General");
    statsLayout->setContentsMargins(8, 8, 8, 8);
    statsLayout->addStretch();
    inspectorTabs_->addTab(scrollPage(objectStatsPanel_, "objectInspectorScroll"), "Stats");
    auto behaviorPanel = new QWidget;
    auto behaviorLayout = new QVBoxLayout(behaviorPanel);
    workOrdersGroup_ = new QGroupBox("Work orders");
    workOrdersGroup_->setObjectName("workOrdersGroup");
    auto workLayout = new QVBoxLayout(workOrdersGroup_);
    workOrderChoice_ = new PaletteChoice;
    workOrderChoice_->setObjectName("workOrderChoice");
    workOrderChoice_->setView(new bb::detail::ComboPopupView);
    workOrderChoice_->setStyleSheet(bb::detail::comboPopupStyleSheet());
    workOrderChoice_->addItem("Harvest wheat", int(InspectorPickKind::Wheat));
    workOrderChoice_->addItem("Harvest apples", int(InspectorPickKind::Apples));
    workOrderChoice_->addItem("Lead cow", int(InspectorPickKind::CowFollow));
    workOrderChoice_->addItem("Release cow", int(InspectorPickKind::CowRelease));
    workLayout->addWidget(workOrderChoice_);
    pickWorkTarget_ = new QPushButton("Choose target on map…");
    pickWorkTarget_->setObjectName("pickWorkTarget");
    workLayout->addWidget(pickWorkTarget_);
    workOrdersHint_ = new QLabel;
    workOrdersHint_->setObjectName("workOrdersHint");
    workOrdersHint_->setWordWrap(true);
    workLayout->addWidget(workOrdersHint_);
    connect(
        pickWorkTarget_, &QPushButton::clicked, this, [this]
        { startInspectorTargetPick(InspectorPickKind(workOrderChoice_->currentData().toInt())); });
    connect(workOrderChoice_, &QComboBox::currentIndexChanged, this,
            [this]
            {
                if (inspectorPickSlot_ >= 0)
                    cancelObjectPick();
                updateWorkOrders();
            });
    behaviorLayout->addWidget(workOrdersGroup_);
    workOrdersGroup_->hide();
    movementGroup_ = new QGroupBox("Movement");
    movementGroup_->setObjectName("movementGroup");
    auto movementLayout = new QVBoxLayout(movementGroup_);
    moveTo_ = new QPushButton("Move to…");
    moveTo_->setObjectName("pickMovementTarget");
    movementLayout->addWidget(moveTo_);
    holdAfterMove_ = new QCheckBox("Hold position after arrival");
    holdAfterMove_->setObjectName("holdAfterMove");
    holdAfterMove_->setChecked(true);
    holdAfterMove_->setToolTip(
        "Checked: assign Stand still, as the game's manual move command. Unchecked: keep the "
        "assigned job. Stand still also prevents seeking food and water. This applies to ground "
        "movement; object actions keep the assigned job.");
    movementLayout->addWidget(holdAfterMove_);
    connect(moveTo_, &QPushButton::clicked, this,
            [this]
            {
                if (selectedSlot_ <= 0 || !map_)
                    return;
                const int slot = selectedSlot_;
                const bool hold = holdAfterMove_->isChecked() && holdAfterMove_->isEnabled();
                startTilePick(
                    movementGroup_,
                    [this, slot, hold](QPoint tile)
                    {
                        try
                        {
                            document_.orderUnitToTile(slot, tile, hold);
                            statusBar()->showMessage("Movement order saved. The unit follows the "
                                                     "cyan route after loading. Ctrl+Z: Undo.",
                                                     6000);
                        }
                        catch (const std::exception &error)
                        {
                            statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
                        }
                    });
                movementOrderSlot_ = tilePickForm_ == movementGroup_ ? slot : -1;
            });
    stopMovement_ = new QPushButton("Stop movement");
    stopMovement_->setObjectName("stopMovement");
    movementHint_ = new QLabel;
    movementHint_->setObjectName("unitMovementHint");
    movementHint_->setWordWrap(true);
    movementLayout->addWidget(stopMovement_);
    movementLayout->addWidget(movementHint_);
    movementGroup_->hide();
    connect(
        stopMovement_, &QPushButton::clicked, this,
        [this]
        {
            if (!commitPropertyInputs() || selectedSlot_ <= 0)
                return;
            try
            {
                document_.stopUnitMovement(selectedSlot_);
                statusBar()->showMessage(
                    "Movement stopped. Assigned job and combat target are preserved. Ctrl+Z: Undo.",
                    6000);
            }
            catch (const std::exception &error)
            {
                statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
                updateMovementEditor();
            }
        });
    behaviorFields_ = new QFormLayout;
    addInspectorHelpRow(behaviorFields_, "Current activity", activityEditor_,
                        "Saved activity of this object. Resident actions use the work, movement "
                        "and combat controls.");
    jobEditor_ = new PaletteChoice;
    jobEditor_->setObjectName("objectJob");
    jobEditor_->setView(new bb::detail::ComboPopupView);
    jobEditor_->setStyleSheet(bb::detail::comboPopupStyleSheet());
    jobEditor_->setMaxVisibleItems(12);
    addInspectorHelpRow(behaviorFields_, "Assigned job", jobEditor_,
                        QString::fromUtf8(unitJobDescription(0)));
    behaviorLayout->addLayout(behaviorFields_);
    createGateEditor();
    behaviorLayout->insertWidget(0, gateGroup_);
    connect(jobEditor_, &QComboBox::activated, this,
            [this](int index) { editSelectedJob(jobEditor_->itemData(index).toInt()); });
    generatorGroup_ = new QGroupBox("Generation");
    generatorGroup_->setObjectName("generatorSettings");
    auto generatorLayout = new QVBoxLayout(generatorGroup_);
    generatorFields_ = new QFormLayout;
    generatorLayout->addLayout(generatorFields_);
    generatorClass_ = new PaletteChoice;
    generatorClass_->setObjectName("generatorClass");
    generatorSubtype_ = new PaletteChoice;
    generatorSubtype_->setObjectName("generatorSubtype");
    generatorFields_->addRow("Creates", generatorClass_);
    generatorFields_->addRow("Unit type", generatorSubtype_);
    generatorOrdersAvailability_ = new QLabel("Orders for spawned units become available when "
                                              "Creates is 103 · villager or 104 · creature.");
    generatorOrdersAvailability_->setObjectName("generatorOrdersAvailability");
    generatorOrdersAvailability_->setWordWrap(true);
    generatorFields_->addRow(generatorOrdersAvailability_);
    const std::array<std::pair<const char *, const char *>, 7> generatorFields{
        {{"period", "Period (slow updates)"},
         {"populationLimit", "Population limit"},
         {"emissionLimit", "Total emission limit"},
         {"emitted", "Already emitted"},
         {"timer", "Current timer"},
         {"destinationX", "Destination X"},
         {"destinationY", "Destination Y"}}};
    for (const auto &[key, label] : generatorFields)
    {
        auto field = new InspectorNumber;
        field->setRange(0, 255);
        field->setKeyboardTracking(false);
        field->setObjectName(QString("generator_%1").arg(key));
        generatorNumbers_[key] = field;
        addInspectorHelpRow(generatorFields_, QString::fromLatin1(label), field,
                            generatorFieldHint(QString::fromLatin1(key)));
        connect(field, &QSpinBox::editingFinished, this, [this] { editGenerator(); });
    }
    generatorOrdersGroup_ = new QGroupBox("Orders for spawned units");
    generatorOrdersFields_ = new QFormLayout(generatorOrdersGroup_);
    generatorOrdersFields_->setRowWrapPolicy(QFormLayout::WrapLongRows);
    auto addOrderChoice = [this](const char *name, const char *label, const char *hint)
    {
        auto choice = new PaletteChoice;
        choice->setObjectName(name);
        addInspectorHelpRow(generatorOrdersFields_, QString::fromLatin1(label), choice,
                            QString::fromLatin1(hint));
        connect(choice, &QComboBox::activated, this, [this] { editGeneratorOrders(); });
        return choice;
    };
    generatorTarget_ = new PaletteChoice;
    generatorTarget_->setObjectName("generatorTarget");
    connect(generatorTarget_, &QComboBox::activated, this, [this] { editGeneratorOrders(); });
    auto targetRow = new QWidget;
    auto targetLayout = new QHBoxLayout(targetRow);
    targetLayout->setContentsMargins(0, 0, 0, 0);
    targetLayout->addWidget(generatorTarget_, 1);
    pickGeneratorTarget_ = new QPushButton("Pick from map");
    pickGeneratorTarget_->setObjectName("pickGeneratorTarget");
    targetLayout->addWidget(pickGeneratorTarget_);
    generatorOrdersFields_->insertRow(0, "Target object", targetRow);
    connect(pickGeneratorTarget_, &QPushButton::clicked, this,
            [this] { startInspectorTargetPick(InspectorPickKind::Generator); });
    generatorTargetMode_ = addOrderChoice(
        "generatorTargetMode", "Target mode",
        "Target order gives newly generated units a forced order and may leave them idle when "
        "no target is set. Combat target provides a fallback destination while the AI looks for "
        "enemies. Initial destination is applied afterward.");
    generatorTargetMode_->addItem("Target order", false);
    generatorTargetMode_->addItem("Combat target", true);
    generatorPlayerFilter_ = addOrderChoice(
        "generatorPlayerFilter", "Prey player",
        "Restricts automatic creature prey searches to the chosen player. Default follows the "
        "creature's normal owner rules; some searches still allow cows regardless of this filter.");
    generatorClassFilter_ = addOrderChoice(
        "generatorClassFilter", "Prey class",
        "Filters automatic prey searches by object class. Default uses the creature's normal "
        "prey classes. Trees cannot be selected as an explicit prey class.");
    generatorUnitFilter_ = addOrderChoice(
        "generatorUnitFilter", "Prey unit type",
        "Filters automatic prey searches by unit type. Any unit type removes this restriction. "
        "This does not change the type of creature produced.");
    generatorLayout->addWidget(generatorOrdersGroup_);
    generatorHint_ = new QLabel;
    generatorHint_->setWordWrap(true);
    generatorLayout->addWidget(generatorHint_);
    connect(generatorClass_, &QComboBox::activated, this,
            [this]
            {
                const int cls = generatorClass_->currentData().toInt();
                if (cls == 103 || cls == 104)
                {
                    const int subtype = generatorSubtype_->currentData().toInt();
                    if (unitClassForSubtype(subtype) != cls)
                    {
                        QSignalBlocker block(generatorSubtype_);
                        generatorSubtype_->clear();
                        generatorSubtype_->addItem(cls == 103 ? "Male peasant" : "Zombie",
                                                   cls == 103 ? 1 : 18);
                    }
                }
                editGenerator();
            });
    connect(generatorSubtype_, &QComboBox::activated, this, [this] { editGenerator(); });
    behaviorLayout->addWidget(generatorGroup_);
    behaviorLayout->addWidget(movementGroup_);
    behaviorLayout->addWidget(resourceCargoGroup_);
    behaviorLayout->addWidget(combatGroup_);
    behaviorLayout->addWidget(heldItemGroup_);
    behaviorLayout->addStretch();
    inspectorTabs_->addTab(scrollPage(behaviorPanel, "behaviorInspectorScroll"), "Behavior");
    auto linksPanel = new QWidget;
    auto linksPageLayout = new QVBoxLayout(linksPanel);
    objectLinksTree_->setMaximumHeight(QWIDGETSIZE_MAX);
    scriptReferences_->setMaximumHeight(QWIDGETSIZE_MAX);
    linksPageLayout->addWidget(objectLinksGroup_, 2);
    linksPageLayout->addWidget(referencesHint_);
    linksPageLayout->addWidget(scriptReferences_, 1);
    inspectorTabs_->addTab(scrollPage(linksPanel, "linksInspectorScroll"), "Links");
    inspectorLayout->addWidget(inspectorTabs_, 1);
    inspectorLayout->addWidget(propertyHint_);

    inspectorTabs_->hide();
    preferredInspectorTab_ = qBound(0, preferences_.value("objectInspectorTab", 0).toInt(), 3);
    connect(inspectorTabs_, &QTabWidget::currentChanged, this,
            [this](int index)
            {
                if (updatingInspector_ || index < 0)
                    return;
                preferredInspectorTab_ = index;
                if (inspectorPickSlot_ >= 0 && index != 2)
                    cancelObjectPick();
            });
    connect(inspectorDock_, &QDockWidget::visibilityChanged, this,
            [this](bool visible)
            {
                if (!visible && inspectorPickSlot_ >= 0)
                    cancelObjectPick();
            });
    inspectorDock_->setWidget(inspectorRoot);
    view->addSeparator();
    view->addAction(dock->toggleViewAction());
    view->addAction(inspectorDock_->toggleViewAction());
    connect(
        ownerEditor_, &QComboBox::activated, this, [this](int index)
        { editSelectedProperty(ObjectProperty::Owner, ownerEditor_->itemData(index).toInt()); });
    connect(subtypeEditor_, &QComboBox::activated, this,
            [this](int index)
            {
                editSelectedProperty(ObjectProperty::Subtype,
                                     subtypeEditor_->itemData(index).toInt());
            });
    connect(elevationEditor_, &QDoubleSpinBox::editingFinished, this,
            [this]
            {
                editSelectedProperty(ObjectProperty::Elevation,
                                     qint64(std::llround(elevationEditor_->value() * 65536)));
            });
    connect(
        stateChoice_, &QComboBox::activated, this, [this](int index)
        { editSelectedProperty(ObjectProperty::State, stateChoice_->itemData(index).toInt()); });
    connect(stateNumber_, &QSpinBox::editingFinished, this,
            [this] { editSelectedProperty(ObjectProperty::State, stateNumber_->value()); });
    connect(activityEditor_, &QComboBox::activated, this,
            [this](int index)
            {
                editSelectedProperty(ObjectProperty::Activity,
                                     activityEditor_->itemData(index).toInt());
            });
    dock->setWidget(panel);
    addDockWidget(Qt::RightDockWidgetArea, dock);
    addDockWidget(Qt::RightDockWidgetArea, inspectorDock_);
    splitDockWidget(dock, inspectorDock_, Qt::Vertical);
    resizeDocks({dock, inspectorDock_}, {280, 500}, Qt::Vertical);
    connect(search_, &QLineEdit::textChanged, this, &EditorWindow::filterObjectList);
    connect(search_, &QLineEdit::returnPressed, this,
            [this]
            {
                for (int i = 0; i < objectList_->count(); ++i)
                    if (!objectList_->item(i)->isHidden())
                    {
                        locateListedObject(objectList_->item(i));
                        return;
                    }
                statusBar()->showMessage("No objects match this search.", 5000);
            });
    connect(objectList_, &QListWidget::itemClicked, this, &EditorWindow::locateListedObject);
    connect(objectList_, &QListWidget::itemActivated, this, &EditorWindow::locateListedObject);
    auto findObject = view->addAction("Find object", QKeySequence::Find, this,
                                      [this, dock]
                                      {
                                          dock->show();
                                          dock->raise();
                                          search_->setFocus();
                                          search_->selectAll();
                                      });
    findObject->setObjectName("findObject");
    connect(view_, &MapView::actorOrderDragRequested, this,
            [this](int slot)
            {
                if (slot == selectedSlot_ && moveTo_->isEnabled())
                    moveTo_->click();
            });
    connect(view_, &MapView::tilePicked, this, &EditorWindow::completeTilePick);
    connect(
        view_, &MapView::tilePickHovered, this,
        [this](QPoint tile)
        {
            if (tilePickForm_ == movementGroup_ && movementOrderSlot_ > 0 && map_)
            {
                try
                {
                    const int target = view_->tilePickObject();
                    if (target > 0 && target != movementOrderSlot_)
                    {
                        const auto label = map_->contextualAction(movementOrderSlot_, target,
                                                                  view_->tilePickForceAttack());
                        if (label == "Gate controls")
                        {
                            view_->setUnitRoute({});
                            view_->setOrderTarget(target, "Gate controls");
                            view_->setTileHoverFeedback(true, false);
                            movementHint_->setText(
                                "Gate switching is a direct player control. Select the gate and "
                                "use Behavior → Passage mode. To walk through it, target ground "
                                "beyond the gate; automatic gates open on villager contact.");
                            statusBar()->showMessage(movementHint_->text());
                            return;
                        }
                        auto candidate = *map_;
                        candidate.orderContextualObject(movementOrderSlot_, target,
                                                        view_->tilePickForceAttack());
                        const auto &actor = candidate.objects[movementOrderSlot_].disk;
                        view_->setUnitRoute(label == "Attack" ? QList<QPoint>{}
                                                              : candidate.savedUnitMovementRoute(
                                                                    movementOrderSlot_),
                                            candidate.loadedObjectPosition(movementOrderSlot_),
                                            qFromLittleEndian(actor.positionZ) / 65536.);
                        view_->setOrderTarget(target, label);
                        view_->setTileHoverFeedback(true);
                        movementHint_->setText(label + " · " + objectName(target) +
                                               (view_->orderDragActive()
                                                    ? ". Release to assign; Escape cancels."
                                                    : ". Click to assign; Escape cancels."));
                        statusBar()->showMessage(movementHint_->text());
                        return;
                    }
                    view_->setOrderTarget(-1, {});
                    view_->setTileHoverFeedback(false);
                    const auto route = map_->unitMovementRoute(movementOrderSlot_, tile);
                    const auto &actor = map_->objects[movementOrderSlot_].disk;
                    const auto origin =
                        actor.activity == 7
                            ? QPointF(actor.goalX +
                                          qFromLittleEndian(actor.destinationFractionX) / 65536.,
                                      actor.goalY +
                                          qFromLittleEndian(actor.destinationFractionY) / 65536.)
                            : map_->loadedObjectPosition(movementOrderSlot_);
                    view_->setUnitRoute(route, origin, qFromLittleEndian(actor.positionZ) / 65536.);
                    movementHint_->setText(
                        QString(
                            view_->orderDragActive()
                                ? "Destination (%1, %2) · %3 steps. Release to set; Escape cancels."
                                : "Destination (%1, %2) · %3 steps. Click to set; Escape cancels.")
                            .arg(route.back().x())
                            .arg(route.back().y())
                            .arg(route.size() - 1));
                    if (map_->objects[movementOrderSlot_].disk.activity == 7)
                        movementHint_->setText(
                            QString("Attack snaps to tile (%1, %2) before this route. ")
                                .arg(route.front().x())
                                .arg(route.front().y()) +
                            movementHint_->text());
                    statusBar()->showMessage(movementHint_->text());
                }
                catch (const std::exception &error)
                {
                    view_->setUnitRoute({});
                    view_->setOrderTarget(-1, {});
                    view_->setTileHoverFeedback(false, false);
                    movementHint_->setText(QString::fromUtf8(error.what()));
                    statusBar()->showMessage(movementHint_->text());
                }
                return;
            }
            statusBar()->showMessage(
                tile.x() < 0
                    ? "Pick a tile inside the map. Escape cancels."
                    : QString("Pick tile (%1, %2). Escape cancels.").arg(tile.x()).arg(tile.y()));
        });
    connect(view_, &MapView::objectPicked, this, &EditorWindow::completeObjectPick);
    connect(view_, &MapView::objectPickingCancelled, this, &EditorWindow::cancelObjectPick);
    connect(&document_, &MissionDocument::changed, this, [this](int) { cancelObjectPick(); });
    connect(view_, &MapView::objectSelected, this, &EditorWindow::showObject);
    zoom_ = new QLabel;
    statusBar()->addPermanentWidget(zoom_);
    connect(view_, &MapView::zoomChanged, this,
            [this](double scale) { zoom_->setText(QString("%1%").arg(qRound(scale * 100))); });
    statusBar()->showMessage(
        "Wheel: zoom · Left-drag empty space: pan · Left-drag object: move · Click: select");
    const auto icon = [this](QAction *action, const QString &theme, QStyle::StandardPixmap fallback)
    {
        action->setIcon(QIcon::fromTheme(theme, style()->standardIcon(fallback)));
        action->setIconVisibleInMenu(true);
    };
    icon(create, "document-new", QStyle::SP_FileIcon);
    icon(file->actions()[1], "document-open", QStyle::SP_DialogOpenButton);
    icon(file->actions()[2], "folder-open", QStyle::SP_DirOpenIcon);
    icon(saveAction_, "document-save", QStyle::SP_DialogSaveButton);
    icon(saveAsAction_, "document-save-as", QStyle::SP_DialogSaveButton);
    icon(undo, "edit-undo", QStyle::SP_ArrowBack);
    icon(redo, "edit-redo", QStyle::SP_ArrowForward);
    icon(deleteAction_, "edit-delete", QStyle::SP_TrashIcon);
    icon(similarAction_, "edit-copy", QStyle::SP_FileDialogNewFolder);
    icon(copyObjectsAction_, "edit-copy", QStyle::SP_FileIcon);
    icon(pasteObjectsAction_, "edit-paste", QStyle::SP_FileIcon);
    icon(settings, "document-properties", QStyle::SP_FileDialogDetailedView);
    icon(players, "system-users", QStyle::SP_ComputerIcon);
    icon(checksAction_, "dialog-ok-apply", QStyle::SP_DialogApplyButton);
    for (auto pair :
         {qMakePair(selectAction_, QString("select")), qMakePair(placeAction_, QString("place")),
          qMakePair(roadBrushAction_, QString("road")),
          qMakePair(terrainBrushAction_, QString("terrain")),
          qMakePair(heightBrushAction_, QString("height")), qMakePair(gridAction_, QString("grid")),
          qMakePair(scriptsAction_, QString("scripts")),
          qMakePair(view->actions()[0], QString("fit"))})
    {
        pair.first->setIcon(editorToolIcon(pair.second));
        pair.first->setIconVisibleInMenu(true);
    }
    for (auto action : file->actions())
    {
        if (action->text().contains("folder", Qt::CaseInsensitive) && action->icon().isNull())
            icon(action, "folder", QStyle::SP_DirIcon);
        if (action->text().contains("Quit"))
            icon(action, "application-exit", QStyle::SP_DialogCloseButton);
    }
    for (auto action : help->actions())
        icon(action, action->text() == "About" ? "help-about" : "help-contents",
             QStyle::SP_DialogHelpButton);
    tools->setIconSize({20, 20});
    tools->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    tools->setMinimumHeight(std::max({tools->minimumHeight(), tools->sizeHint().height(),
                                      terrainBrushMaterial_->iconSize().height() + 20}));
    for (auto menu : {file, edit, mission, view, help})
        for (auto action : menu->actions())
            if (!action->isSeparator() && action->icon().isNull())
                icon(action, "view-list-details", QStyle::SP_FileDialogDetailedView);
    restoreGeometry(preferences_.value("windowGeometry").toByteArray());
    restoreState(preferences_.value("windowState").toByteArray());
    if (preferences_.value("mcpEnabled", false).toBool())
        setMcpEnabled(true);
}
bool EditorWindow::setMcpEnabled(bool enabled)
{
    mcpAction_->setChecked(enabled);
    return mcpAction_->isChecked();
}
bool EditorWindow::mcpEnabled() const
{
    return mcpAction_->isChecked();
}
EditorWindow::~EditorWindow()
{
    if (mcpServer_)
        mcpServer_->stop();
    // Widgets are destroyed by QMainWindow after the document member. A focused
    // spinbox may emit editingFinished during teardown, so detach its callbacks.
    for (auto field : statEditors_)
        disconnect(field, nullptr, this, nullptr);
    for (auto slider : statSliders_)
        disconnect(slider, nullptr, this, nullptr);
    disconnect(wheatWitheringSlider_, nullptr, this, nullptr);
    disconnect(gateDelay_, nullptr, this, nullptr);
    disconnect(springTimeout_, nullptr, this, nullptr);
    disconnect(animalProductionCountdown_, nullptr, this, nullptr);
    disconnect(growthCountdown_, nullptr, this, nullptr);
    disconnect(objectCountdown_, nullptr, this, nullptr);
    disconnect(objectCountdownSlider_, nullptr, this, nullptr);
    view_->setObjectPickValidator({});
    // Focus loss during child teardown may cancel an active order drag.
    disconnect(view_, nullptr, this, nullptr);
    disconnect(villageNameEditor_, nullptr, this, nullptr);
    disconnect(residentFirstName_, nullptr, this, nullptr);
    disconnect(residentSurname_, nullptr, this, nullptr);
    disconnect(stockEditor_, nullptr, this, nullptr);
    if (worldSettingsDock_)
        disconnect(worldSettingsDock_, nullptr, this, nullptr);
    if (worldSettingsPanel_)
        for (auto field : worldSettingsPanel_->findChildren<QWidget *>())
            disconnect(field, nullptr, this, nullptr);
    disconnect(inspectorTabs_, nullptr, this, nullptr);
    disconnect(inspectorDock_, nullptr, this, nullptr);
    for (auto field : generatorGroup_->findChildren<QWidget *>())
        disconnect(field, nullptr, this, nullptr);
}
void EditorWindow::setGameDirectory(const QString &directory)
{
    // Validate before replacing the current path or persisted settings.
    assets::Sprites validation(directory.toStdString());
    gameDirectory_ = QFileInfo(directory).absoluteFilePath();
    preferences_.setValue("gameDirectory", gameDirectory_);
}
void EditorWindow::chooseGameDirectory()
{
    const auto directory = QFileDialog::getExistingDirectory(
        this, "Game folder containing beasts.exe and video.box", gameDirectory_);
    if (directory.isEmpty())
        return;
    try
    {
        setGameDirectory(directory);
        statusBar()->showMessage("Game folder: " + gameDirectory_, 8000);
    }
    catch (const std::exception &error)
    {
        QMessageBox::warning(this, "Game folder", error.what());
    }
}
void EditorWindow::newMissionDialog()
{
    if (gameDirectory_.isEmpty())
        chooseGameDirectory();
    if (gameDirectory_.isEmpty())
        return;
    QDialog dialog(this);
    dialog.setObjectName("newMissionDialog");
    dialog.setWindowTitle("New mission");
    auto layout = new QVBoxLayout(&dialog);
    auto description = new QLabel("192 × 192 grass tiles, five players and empty mission scripts.");
    description->setWordWrap(true);
    layout->addWidget(description);
    auto form = new QFormLayout;
    auto title = new QLineEdit("Untitled mission");
    title->setObjectName("newMissionTitle");
    title->setMaxLength(63);
    form->addRow("Title", title);
    auto seed = new QSpinBox;
    seed->setObjectName("newMissionSeed");
    seed->setRange(0, std::numeric_limits<int>::max());
    seed->setValue(1);
    form->addRow("Terrain seed", seed);
    layout->addLayout(form);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("Create");
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    title->selectAll();
    if (dialog.exec() != QDialog::Accepted)
        return;
    try
    {
        createMission({title->text(), quint32(seed->value())});
    }
    catch (const std::exception &error)
    {
        QMessageBox::warning(this, "New mission", QString::fromUtf8(error.what()));
    }
}

void EditorWindow::showWorldSettings()
{
    // Opening a panel must remain possible while another form has invalid input.
    if (!document_.map())
        return;
    if (!worldSettingsDock_)
    {
        worldSettingsDock_ = new QDockWidget("Mission settings", this);
        worldSettingsDock_->setObjectName("worldSettingsDock");
        worldSettingsPanel_ = new QWidget;
        auto layout = new QVBoxLayout(worldSettingsPanel_);
        auto form = new QFormLayout;
        worldTitle_ = new QLineEdit;
        worldTitle_->setObjectName("worldTitle");
        worldTitle_->setMaxLength(64);
        worldTitle_->setToolTip("Mission title, up to 63 Latin-1 characters. Village names are "
                                "edited on their flagposts.");
        form->addRow("Mission title", worldTitle_);
        worldTick_ = new QLineEdit;
        worldTick_->setObjectName("worldTick");
        worldTick_->setValidator(
            new QRegularExpressionValidator(QRegularExpression("[0-9]{1,10}"), worldTick_));
        worldTick_->setToolTip("Saved world clock (0–4294967295). Existing script start times are "
                               "preserved; editing the clock does not simulate ticks.");
        form->addRow("World tick", worldTick_);
        worldSeason_ = new PaletteChoice;
        worldSeason_->setObjectName("worldSeason");
        worldSeason_->addItems({"Spring", "Summer", "Autumn", "Winter"});
        worldSeason_->setToolTip("Derived from the world tick. Changing season preserves the year "
                                 "and position within the season (2880 ticks each).");
        form->addRow("Season", worldSeason_);
        worldPhase_ = new PaletteChoice;
        worldPhase_->setObjectName("worldPhase");
        worldPhase_->addItems({"Day", "Night"});
        worldPhase_->setToolTip(
            "Changing phase moves to day or night start within the current season.");
        form->addRow("Day / night", worldPhase_);
        worldTechnology_ = new PaletteChoice;
        worldTechnology_->setObjectName("worldTechnology");
        worldTechnology_->addItem("0 · Build bar hidden", 0);
        for (int level = 1; level <= 5; ++level)
            worldTechnology_->addItem(QString::number(level), level);
        worldTechnology_->setToolTip(
            "The original editor uses levels 1–5 to limit available buildings. "
            "Existing byte values are preserved; level 0 "
            "hides the original build bar.");
        form->addRow("Technology level", worldTechnology_);
        worldDisease_ = new InspectorNumber;
        worldDisease_->setObjectName("worldDisease");
        worldDisease_->setRange(0, 255);
        worldDisease_->setKeyboardTracking(false);
        worldDisease_->setToolTip(
            "Threshold for certain random disease and fire events. "
            "The game compares a roll from 0–99 with this value when an eligible event is checked. "
            "0 disables these checks; 100 or more always passes their chance test. "
            "This is not a per-tick infection probability or a switch for all sources of disease.");
        form->addRow("Disease / fire threshold", worldDisease_);
        worldBackground_ = new PaletteChoice;
        worldBackground_->setObjectName("worldBriefingBackground");
        worldBackground_->setToolTip(
            "Background image stored in the mission. No background removes the image only; "
            "it does not disable the briefing. Text and videos are separate game resources.");
        form->addRow("Briefing background", worldBackground_);
        connect(worldBackground_, &QComboBox::activated, this, [this] { commitWorldSettings(); });
        layout->addLayout(form);
        worldClock_ = new QLabel;
        worldClock_->setObjectName("worldClock");
        worldClock_->setWordWrap(true);
        layout->addWidget(worldClock_);
        auto cameraGroup = new QGroupBox("Player's starting view");
        auto cameraLayout = new QVBoxLayout(cameraGroup);
        initialViewLabel_ = new QLabel;
        initialViewLabel_->setObjectName("initialViewPosition");
        initialViewLabel_->setWordWrap(true);
        cameraLayout->addWidget(initialViewLabel_);
        auto pick = new QPushButton("Pick from map");
        pick->setObjectName("pickInitialView");
        cameraLayout->addWidget(pick);
        auto use = new QPushButton("Use current view");
        use->setObjectName("useCurrentInitialView");
        cameraLayout->addWidget(use);
        auto show = new QPushButton("Show saved view");
        show->setObjectName("showInitialView");
        cameraLayout->addWidget(show);
        auto hint = new QLabel(
            "This is the camera saved in the MIS, separate from the editor's window and zoom.");
        hint->setWordWrap(true);
        cameraLayout->addWidget(hint);
        layout->addWidget(cameraGroup);
        worldSettingsError_ = new QLabel;
        worldSettingsError_->setObjectName("worldSettingsError");
        worldSettingsError_->setStyleSheet("color:#d94747");
        worldSettingsError_->setWordWrap(true);
        layout->addWidget(worldSettingsError_);
        layout->addStretch();
        connect(worldTitle_, &QLineEdit::editingFinished, this, [this] { commitWorldSettings(); });
        connect(worldTick_, &QLineEdit::editingFinished, this, [this] { commitWorldSettings(); });
        connect(worldTechnology_, &QComboBox::activated, this, [this] { commitWorldSettings(); });
        connect(worldDisease_, &QSpinBox::editingFinished, this, [this] { commitWorldSettings(); });
        connect(worldSeason_, &QComboBox::activated, this,
                [this](int season)
                {
                    if (!commitWorldSettings())
                    {
                        refreshWorldSettings();
                        return;
                    }
                    const auto tick = quint64(document_.map()->scripts.tick);
                    const quint64 changed =
                        tick / 11520 * 11520 + quint64(season) * 2880 + tick % 2880;
                    if (changed > std::numeric_limits<quint32>::max())
                    {
                        worldSettingsError_->setText(
                            "The selected season exceeds the native clock range.");
                        return;
                    }
                    worldTick_->setText(QString::number(changed));
                    commitWorldSettings();
                });
        connect(worldPhase_, &QComboBox::activated, this,
                [this](int night)
                {
                    if (!commitWorldSettings())
                    {
                        refreshWorldSettings();
                        return;
                    }
                    const auto tick = quint64(document_.map()->scripts.tick);
                    const quint64 changed = tick / 2880 * 2880 + (night ? 2240 : 0);
                    if (changed > std::numeric_limits<quint32>::max())
                    {
                        worldSettingsError_->setText(
                            "The selected time exceeds the native clock range.");
                        return;
                    }
                    worldTick_->setText(QString::number(changed));
                    commitWorldSettings();
                });
        connect(pick, &QPushButton::clicked, this,
                [this]
                {
                    startTilePick(worldSettingsPanel_,
                                  [this](QPoint tile)
                                  {
                                      try
                                      {
                                          document_.setInitialView(tile);
                                      }
                                      catch (const std::exception &error)
                                      {
                                          worldSettingsError_->setText(
                                              QString::fromUtf8(error.what()));
                                      }
                                  });
                });
        connect(use, &QPushButton::clicked, this,
                [this]
                {
                    if (!commitPropertyInputs())
                        return;
                    try
                    {
                        const auto center = view_->mapToScene(view_->viewport()->rect().center());
                        document_.setInitialView(QPoint(qRound(center.x()), qRound(center.y())),
                                                 false);
                    }
                    catch (const std::exception &error)
                    {
                        worldSettingsError_->setText(QString::fromUtf8(error.what()));
                    }
                });
        connect(show, &QPushButton::clicked, this,
                [this]
                {
                    if (!commitPropertyInputs())
                        return;
                    const auto center = document_.map()->initialView();
                    view_->markTile(view_->tileAtScene(center));
                    view_->centerOn(center);
                });
        connect(worldSettingsDock_, &QDockWidget::visibilityChanged, this,
                [this](bool visible)
                {
                    if (!visible && tilePickForm_ == worldSettingsPanel_)
                        cancelObjectPick();
                });
        auto scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidget(worldSettingsPanel_);
        worldSettingsDock_->setWidget(scroll);
        addDockWidget(Qt::RightDockWidgetArea, worldSettingsDock_);
        tabifyDockWidget(inspectorDock_, worldSettingsDock_);
        restoreDockWidget(worldSettingsDock_);
        refreshWorldSettings();
    }
    worldSettingsDock_->show();
    worldSettingsDock_->raise();
}
void EditorWindow::refreshWorldSettings()
{
    if (!worldSettingsPanel_ || !document_.map())
        return;
    QScopedValueRollback<bool> guard(updatingWorldSettings_, true);
    const auto settings = document_.map()->worldSettings();
    worldTitle_->setText(settings.title);
    worldTick_->setText(QString::number(settings.tick));
    {
        QSignalBlocker block(worldTechnology_);
        while (worldTechnology_->count() > 6)
            worldTechnology_->removeItem(6);
        if (worldTechnology_->findData(settings.technology) < 0)
        {
            worldTechnology_->addItem(QString("%1 · Stored value").arg(settings.technology),
                                      settings.technology);
            auto model = qobject_cast<QStandardItemModel *>(worldTechnology_->model());
            if (model)
                model->item(worldTechnology_->count() - 1)->setEnabled(false);
        }
        worldTechnology_->setCurrentIndex(worldTechnology_->findData(settings.technology));
    }
    worldDisease_->setValue(settings.diseaseChance.value_or(0));
    worldBackground_->clear();
    if (settings.briefingBackground)
    {
        for (size_t index = 0; index < briefingBackgroundFiles.size(); ++index)
            worldBackground_->addItem(
                QString("%1 · %2").arg(index).arg(briefingBackgroundFiles[index]), int(index));
        worldBackground_->addItem("No background", NoBriefingBackground);
        const int saved = *settings.briefingBackground;
        if (worldBackground_->findData(saved) < 0)
            worldBackground_->addItem(QString("No background (saved value %1)").arg(saved), saved);
        worldBackground_->setCurrentIndex(worldBackground_->findData(saved));
        worldBackground_->setEnabled(true);
    }
    else
    {
        worldBackground_->addItem("Random on load (legacy MIS)");
        worldBackground_->setEnabled(false);
    }
    worldSeason_->setCurrentIndex(seasonForTick(settings.tick));
    worldPhase_->setCurrentIndex(nightForTick(settings.tick) ? 1 : 0);
    worldClock_->setText(QString("Year %1 · %2 / 2880 ticks into this season")
                             .arg(yearForTick(settings.tick))
                             .arg(settings.tick % 2880));
    const auto center = document_.map()->initialView();
    const auto tile = view_->tileAtScene(center);
    initialViewLabel_->setText(QString("Near tile (%1, %2) · saved center (%3, %4)")
                                   .arg(tile.x())
                                   .arg(tile.y())
                                   .arg(center.x())
                                   .arg(center.y()));
    worldSettingsError_->clear();
}
bool EditorWindow::commitWorldSettings()
{
    if (updatingWorldSettings_ || !worldSettingsPanel_ || !document_.map())
        return true;
    QScopedValueRollback<bool> guard(updatingWorldSettings_, true);
    bool ok = false;
    const auto tick = worldTick_->text().toULongLong(&ok);
    if (!ok || tick > std::numeric_limits<quint32>::max())
    {
        worldSettingsError_->setText("World tick must be 0–4294967295.");
        return false;
    }
    worldDisease_->interpretText();
    try
    {
        document_.setWorldSettings(
            {worldTitle_->text(), quint32(tick), worldTechnology_->currentData().toInt(),
             worldDisease_->value(),
             worldBackground_->isEnabled()
                 ? std::optional<int>(worldBackground_->currentData().toInt())
                 : std::nullopt});
        refreshWorldSettings();
        return true;
    }
    catch (const std::exception &error)
    {
        worldSettingsError_->setText(QString::fromUtf8(error.what()));
        return false;
    }
}

void EditorWindow::editPlayers()
{
    if (!map_ || !commitPropertyInputs() || !commitScriptInputs())
        return;
    QDialog dialog(this);
    dialog.setObjectName("playerSettingsDialog");
    dialog.setWindowTitle("Players");
    auto layout = new QVBoxLayout(&dialog);
    auto hint = new QLabel(
        "Player 0 is the local player. Player 4 is neutral and is not configurable here.");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto grid = new QGridLayout;
    layout->addLayout(grid);
    const QStringList headings{"Player", "Name", "Gold", "Color", "Control"};
    for (int column = 0; column < headings.size(); ++column)
        grid->addWidget(new QLabel(headings[column]), 0, column);
    std::array<QLineEdit *, 4> names;
    std::array<QSpinBox *, 4> gold;
    std::array<QComboBox *, 4> colors, controls;
    for (int id = 0; id < 4; ++id)
    {
        const auto settings = map_->playerSettings(id);
        grid->addWidget(new QLabel(QString("Player %1").arg(id)), id + 1, 0);
        names[id] = new QLineEdit(settings.name);
        names[id]->setObjectName(QString("playerName%1").arg(id));
        names[id]->setMaxLength(64);
        names[id]->setMinimumWidth(180);
        names[id]->setToolTip("Up to 63 Latin-1 characters. Independent of the village name.");
        grid->addWidget(names[id], id + 1, 1);
        gold[id] = new QSpinBox;
        gold[id]->setObjectName(QString("playerGold%1").arg(id));
        gold[id]->setRange(std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
        gold[id]->setValue(settings.gold);
        gold[id]->setMinimumWidth(120);
        grid->addWidget(gold[id], id + 1, 2);
        colors[id] = new QComboBox;
        colors[id]->setObjectName(QString("playerColor%1").arg(id));
        for (int color = 0; color <= 4; ++color)
            colors[id]->addItem(QString("Color %1").arg(color), color);
        if (colors[id]->findData(settings.color) < 0)
            colors[id]->addItem(QString("Unknown (%1)").arg(settings.color), settings.color);
        colors[id]->setCurrentIndex(colors[id]->findData(settings.color));
        colors[id]->setToolTip("Updates this player's existing objects and future placements.");
        colors[id]->setFocusPolicy(Qt::StrongFocus);
        grid->addWidget(colors[id], id + 1, 3);
        controls[id] = new QComboBox;
        controls[id]->setObjectName(QString("playerControl%1").arg(id));
        controls[id]->addItem("Computer", false);
        controls[id]->addItem("Human", true);
        controls[id]->setCurrentIndex(settings.humanControlled || id == 0 ? 1 : 0);
        controls[id]->setEnabled(id != 0);
        controls[id]->setToolTip(
            id == 0 ? "The original game forces player 0 to human control on load."
                    : "Human control disables the player's strategic computer AI.");
        grid->addWidget(controls[id], id + 1, 4);
    }
    auto restrictionsGroup = new QGroupBox("Player restrictions");
    auto restrictionsGrid = new QGridLayout(restrictionsGroup);
    layout->addWidget(restrictionsGroup);
    const QStringList restrictionLabels{"Ban building", "Ban attacks on human players",
                                        "Ban attacks on computer players"};
    std::array<std::array<QCheckBox *, 3>, 4> restrictions;
    for (int id = 0; id < 4; ++id)
    {
        restrictionsGrid->addWidget(new QLabel(QString("Player %1").arg(id)), 0, id + 1);
        const auto mask = map_->playerSettings(id).restrictions.value_or(0);
        for (int bit = 0; bit < 3; ++bit)
        {
            if (id == 0)
                restrictionsGrid->addWidget(new QLabel(restrictionLabels[bit]), bit + 1, 0);
            auto check = new QCheckBox;
            check->setObjectName(QString("playerRestriction%1_%2").arg(id).arg(bit));
            check->setChecked(mask & (1 << bit));
            restrictions[id][bit] = check;
            restrictionsGrid->addWidget(check, bit + 1, id + 1);
        }
    }
    auto specialPage = new QGroupBox("Special rules");
    auto specialLayout = new QVBoxLayout(specialPage);
    auto specialGrid = new QGridLayout;
    specialLayout->addLayout(specialGrid);
    layout->addWidget(specialPage);
    const QStringList specialLabels{"Exploding cows", "Farting", "Burping", "Possession"};
    std::array<std::array<QCheckBox *, 4>, 4> specialRules;
    for (int id = 0; id < 4; ++id)
    {
        specialGrid->addWidget(new QLabel(QString("Player %1").arg(id)), 0, id + 1);
        const auto mask = map_->playerSettings(id).specialRules.value_or(0);
        for (int bit = 0; bit < 4; ++bit)
        {
            if (id == 0)
                specialGrid->addWidget(new QLabel(specialLabels[bit]), bit + 1, 0);
            auto check = new QCheckBox;
            check->setObjectName(QString("playerSpecialRule%1_%2").arg(id).arg(bit));
            check->setChecked(mask & (1 << bit));
            specialRules[id][bit] = check;
            specialGrid->addWidget(check, bit + 1, id + 1);
        }
    }
    auto specialHint = new QLabel("Original mission flags for each player. Effects take place "
                                  "during gameplay; toggling a flag does not simulate them.");
    specialHint->setWordWrap(true);
    specialLayout->addWidget(specialHint);
    specialLayout->addStretch();
    auto error = new QLabel;
    error->setObjectName("playerSettingsError");
    error->setWordWrap(true);
    error->setStyleSheet("color:#d94747");
    layout->addWidget(error);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog,
            [&]
            {
                std::array<PlayerSettings, 4> players;
                for (int id = 0; id < 4; ++id)
                {
                    int mask = 0;
                    for (int bit = 0; bit < 3; ++bit)
                        if (restrictions[id][bit]->isChecked())
                            mask |= 1 << bit;
                    int specialMask = 0;
                    for (int bit = 0; bit < 4; ++bit)
                        if (specialRules[id][bit]->isChecked())
                            specialMask |= 1 << bit;
                    players[id] = {names[id]->text(),
                                   gold[id]->value(),
                                   colors[id]->currentData().toInt(),
                                   controls[id]->currentData().toBool(),
                                   mask,
                                   std::nullopt,
                                   specialMask};
                }
                try
                {
                    document_.setPlayers(players);
                    dialog.accept();
                }
                catch (const std::exception &exception)
                {
                    error->setText(QString::fromUtf8(exception.what()));
                }
            });
    dialog.exec();
}

void EditorWindow::createMission(const NewMissionOptions &options, bool discardChanges)
{
    if (gameDirectory_.isEmpty())
        throw std::runtime_error("Choose the game folder first (File → Game folder)");
    // Validate the request and assets before the discard/save prompt.
    NativeMap::createNew(options);
    auto artwork = std::make_unique<assets::Sprites>(gameDirectory_.toStdString());
    artwork->setTime(0, false);
    if (!discardChanges && !confirmDiscard())
        return;
    rememberMapCamera();
    resetObjectFilters_->click();
    inspectedTile_.reset();
    selectAction_->setChecked(true);
    art_ = std::move(artwork);
    thumbnailCache_.clear();
    missionName_ = "Untitled.MIS";
    renderedPrefix_.clear();
    if (scriptPanel_)
        scriptPanel_->prepareMissionLoad(gameDirectory_);
    cameraPending_ = false;
    ++cameraGeneration_;
    map_ = nullptr;
    document_.newMission(options);
    showWorldSettings();
    if (palette_->currentItem())
        updatePlacementOwner(palette_->currentItem()->data(Qt::UserRole).toInt());
    updatePlacementBrush();
    statusBar()->showMessage(
        "New mission created. Place objects and add mission scripts, then Save As.", 8000);
}

void EditorWindow::openDialog()
{
    if (gameDirectory_.isEmpty())
        chooseGameDirectory();
    if (gameDirectory_.isEmpty())
        return;
    const auto file = QFileDialog::getOpenFileName(
        this, "Open mission", gameDirectory_,
        "Mission files (*.mis *.MIS);;Mission backups (*.mis.bak *.MIS.bak);;All files (*)");
    if (file.isEmpty())
        return;
    try
    {
        openMission(file);
    }
    catch (const std::exception &error)
    {
        QMessageBox::warning(this, "Open mission", error.what());
    }
}
void EditorWindow::openCampaign()
{
    if (gameDirectory_.isEmpty())
        chooseGameDirectory();
    if (gameDirectory_.isEmpty())
        return;
    try
    {
        const auto entries =
            bb::readBox(bb::readFile(QDir(gameDirectory_).filePath("missions.box")));
        QStringList names;
        for (int n = 1; n <= 30; ++n)
        {
            const auto name = QString("M%1.MIS").arg(n);
            if (entries.contains(name.toLower()))
                names << name;
        }
        if (names.isEmpty())
            throw std::runtime_error("No campaign missions found in missions.box");
        bool ok = false;
        const auto name =
            QInputDialog::getItem(this, "Campaign mission", "Mission", names, 0, false, &ok);
        if (ok)
            openMission(name, true);
    }
    catch (const std::exception &error)
    {
        QMessageBox::warning(this, "Campaign mission", error.what());
    }
}
void EditorWindow::openMission(const QString &filename, bool campaign, bool discardChanges)
{
    if (gameDirectory_.isEmpty())
        throw std::runtime_error("Choose the game folder first (File → Game folder)");
    QByteArray bytes;
    const bool diskFile = !campaign && QFileInfo::exists(filename);
    const bool explicitPath =
        QFileInfo(filename).isAbsolute() || filename.contains('/') || filename.contains('\\');
    if (!campaign && !diskFile && explicitPath)
        throw std::runtime_error(QString("Mission file not found: %1").arg(filename).toStdString());
    if (filename.isEmpty())
        throw std::runtime_error("Choose a mission file or campaign name");
    if (diskFile)
        bytes = bb::readFile(filename);
    else
    {
        const auto entries =
            bb::readBox(bb::readFile(QDir(gameDirectory_).filePath("missions.box")));
        bytes = entries.value(QFileInfo(filename).fileName().toLower());
        if (bytes.isEmpty())
            throw std::runtime_error(
                QString("Campaign mission not found: %1").arg(filename).toStdString());
    }
    // Validate before asking to discard a previous draft.
    const auto parsed = NativeMap::parse(bytes, QFileInfo(filename).fileName());
    if (parsed.serialize() != bytes)
        throw std::runtime_error("Mission failed lossless round-trip validation");
    auto artwork = std::make_unique<assets::Sprites>(gameDirectory_.toStdString());
    artwork->setTime(seasonForTick(parsed.scripts.tick), nightForTick(parsed.scripts.tick));
    if (!discardChanges && !confirmDiscard())
        return;
    rememberMapCamera();
    resetObjectFilters_->click();
    inspectedTile_.reset();
    selectAction_->setChecked(true);
    art_ = std::move(artwork);
    thumbnailCache_.clear();
    missionName_ = QFileInfo(filename).fileName();
    renderedPrefix_.clear();
    if (scriptPanel_)
        scriptPanel_->prepareMissionLoad(gameDirectory_);
    document_.load(bytes, missionName_, diskFile ? filename : QString{});
    showWorldSettings();
    rememberRecentMission(filename, !diskFile);
    cameraPending_ = true;
    const auto generation = ++cameraGeneration_;
    QTimer::singleShot(0, this, [this, generation] { restoreMapCamera(generation); });
}
void EditorWindow::rememberRecentMission(const QString &filename, bool campaign)
{
    const auto location = campaign ? QFileInfo(filename).fileName().toUpper()
                                   : QFileInfo(filename).absoluteFilePath();
    const QJsonObject entry{{"location", location}, {"campaign", campaign}};
    const auto saved =
        QJsonDocument::fromJson(preferences_.value("recentMissions").toByteArray()).array();
    QJsonArray entries{entry};
    for (const auto &value : saved)
    {
        const auto previous = value.toObject();
        if (previous.isEmpty() || previous.value("location").toString().isEmpty() ||
            previous == entry)
            continue;
        entries.append(previous);
        if (entries.size() == 10)
            break;
    }
    preferences_.setValue("recentMissions", QJsonDocument(entries).toJson(QJsonDocument::Compact));
    refreshRecentMissions();
}
void EditorWindow::refreshRecentMissions()
{
    recentMissions_->clear();
    const auto entries =
        QJsonDocument::fromJson(preferences_.value("recentMissions").toByteArray()).array();
    for (const auto &value : entries)
    {
        const auto entry = value.toObject();
        const auto location = entry.value("location").toString();
        if (location.isEmpty())
            continue;
        const bool campaign = entry.value("campaign").toBool();
        const auto label = campaign ? QString("Campaign · %1").arg(location) : location;
        auto action = recentMissions_->addAction(QString(label).replace("&", "&&"));
        action->setIcon(QIcon::fromTheme(campaign ? "folder-games" : "document-open",
                                         style()->standardIcon(QStyle::SP_FileIcon)));
        action->setData(entry);
        action->setToolTip(campaign ? "Open from the selected game folder's missions.box"
                                    : location);
        connect(action, &QAction::triggered, this,
                [this, location, campaign]
                {
                    try
                    {
                        if (!campaign && !QFileInfo::exists(location))
                            throw std::runtime_error(QString("Mission file no longer exists: %1")
                                                         .arg(location)
                                                         .toStdString());
                        openMission(location, campaign);
                    }
                    catch (const std::exception &error)
                    {
                        QMessageBox::warning(this, "Open recent mission",
                                             QString::fromUtf8(error.what()));
                    }
                });
        if (recentMissions_->actions().size() == 10)
            break;
    }
    const bool populated = !recentMissions_->actions().isEmpty();
    recentMissions_->setEnabled(populated);
    if (populated)
    {
        recentMissions_->addSeparator();
        auto clear = recentMissions_->addAction("Clear recent missions");
        clear->setObjectName("clearRecentMissions");
        connect(clear, &QAction::triggered, this,
                [this]
                {
                    preferences_.remove("recentMissions");
                    refreshRecentMissions();
                });
    }
}
void EditorWindow::rememberMapCamera()
{
    if (!document_.map() || cameraPending_)
        return;
    const auto center = view_->mapToScene(view_->viewport()->rect().center());
    const auto zoom = view_->transform().m11();
    if (!std::isfinite(zoom) || zoom < .001 || zoom > 6 || !std::isfinite(center.x()) ||
        !std::isfinite(center.y()))
        return;
    const QJsonObject camera{
        {"zoom", zoom}, {"x", center.x()}, {"y", center.y()}, {"grid", gridAction_->isChecked()}};
    preferences_.setValue(cameraKey(document_.contentIdentity()),
                          QJsonDocument(camera).toJson(QJsonDocument::Compact));
}
void EditorWindow::restoreMapCamera(quint64 generation)
{
    if (generation != cameraGeneration_ || !document_.map())
        return;
    const auto camera =
        QJsonDocument::fromJson(
            preferences_.value(cameraKey(document_.contentIdentity())).toByteArray())
            .object();
    const double zoom = camera["zoom"].toDouble(-1);
    const QPointF center(camera["x"].toDouble(), camera["y"].toDouble());
    const bool valid = camera["zoom"].isDouble() && camera["x"].isDouble() &&
                       camera["y"].isDouble() && camera["grid"].isBool() && std::isfinite(zoom) &&
                       zoom >= .001 && zoom <= 6 && std::isfinite(center.x()) &&
                       std::isfinite(center.y()) && view_->scene()->sceneRect().contains(center);
    gridAction_->setChecked(valid ? camera["grid"].toBool() : true);
    if (valid)
        view_->restoreCamera(zoom, center);
    else
        view_->fitMap();
    cameraPending_ = false;
}
void EditorWindow::refreshMap(int selectedSlot)
{
    if (pastePlan_)
        view_->clearPlacementBrush();
    pasteObjectsAction_->setEnabled(
        document_.map() && QApplication::clipboard()->mimeData() &&
        QApplication::clipboard()->mimeData()->hasFormat(ObjectCopyMimeType));
    const auto group = view_->selectedObjects();
    const bool first = map_ == nullptr;
    map_ = document_.map();
    if (!map_ || !art_)
        return;
    const int season = seasonForTick(map_->scripts.tick);
    const bool night = nightForTick(map_->scripts.tick);
    const bool lightingChanged = art_->season() != season || art_->night() != night;
    if (lightingChanged)
    {
        art_->setTime(season, night);
        thumbnailCache_.clear();
    }
    const auto prefix = map_->prefixHash();
    if (prefix != renderedPrefix_ || lightingChanged)
    {
        renderedPrefix_ = prefix;
        {
            QSignalBlocker block(view_);
            view_->setMap(*map_, *art_, first);
            view_->setGridVisible(gridAction_->isChecked());
            rebuildObjectList();
            if (group.size() > 1 && group.contains(selectedSlot))
                view_->selectObjects(group);
            else if (selectedSlot >= 0)
                view_->selectObject(selectedSlot, false);
        }
        showObject(view_->selectedObjects().size() > 1 ? -1 : selectedSlot);
        updatePlacementBrush();
    }
    updateScriptReferences();
    refreshTileInspector();
    refreshMissionChecks();
    checksAction_->setEnabled(true);
    scriptsAction_->setEnabled(true);
    saveAsAction_->setEnabled(true);
    updateTitle();
    refreshWorldSettings();
}

QIcon EditorWindow::objectThumbnail(int objectClass, int subtype, int frame, int color,
                                    int activity, int heading, int state, int water,
                                    int animationCounter, quint32 flags, int timer)
{
    const bool restoreNight = art_ && art_->night();
    if (restoreNight)
        art_->setTime(art_->season(), false);
    const auto restoreLighting = qScopeGuard(
        [this, restoreNight]
        {
            if (restoreNight)
                art_->setTime(art_->season(), true);
        });

    if (objectClass == 171)
        return QIcon(generatorMarker());
    const int savedFrame = frame;
    frame = scenarioPreviewFrame(objectClass, frame, activity, heading, state,
                                 art_ ? art_->season() : 0, animationCounter);
    const char *file = objectClass == 103 || objectClass == 104
                           ? actorFile(subtype)
                           : assets::classSprite(quint8(objectClass));
    file = scenarioPreviewSprite(objectClass, activity, file, state);
    if (objectClass == 160)
        file = activity == 85 ? "pot_gren.mfb" : activity == 86 ? "pot_blue.mfb" : "pot_red.mfb";
    if (objectClass == 144)
    {
        const auto spring = assets::tileSprite(45 + (water >= 0 && water <= 3 ? water : 0),
                                               art_ ? art_->season() : 0);
        file = spring.mfb;
        frame = spring.frame;
    }
    if (frame < 0 && art_ && file)
        if (const auto sheet = art_->mfb(file))
            frame = sheet->frameCount() - 1;
    const bool constructionSite = spatialRules[quint8(objectClass)].finishedClass != 0;
    const auto key = QString("%1:%2:%3:%4:%5:%6:%7:%8:%9:%10:%11")
                         .arg(objectClass)
                         .arg(file ? file : "missing")
                         .arg(frame)
                         .arg(color)
                         .arg(constructionSite)
                         .arg(activity)
                         .arg(state)
                         .arg(heading)
                         .arg(animationCounter)
                         .arg(flags)
                         .arg(timer);
    if (thumbnailCache_.contains(key))
        return thumbnailCache_.value(key);
    QPixmap canvas(48, 48);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    assets::Image image;
    bool rendered = false;
    if (art_ && file && art_->rgba(file, frame, color, image) && !image.empty())
    {
        auto pixels = QImage(image.rgba.data(), image.w, image.h, QImage::Format_RGBA8888).copy();
        if (hasAnimalLayers(objectClass))
        {
            bb::MapObjectDisk object{};
            object.objectClass = quint8(objectClass);
            object.frame = quint8(savedFrame);
            object.state = quint8(state);
            object.heading = quint8(heading);
            object.activity = quint8(activity);
            object.animationCounter = quint8(animationCounter);
            object.playerColor = quint8(color);
            object.flags = qToLittleEndian(flags);
            pixels = animalPreview(*art_, object, true).image.toImage();
        }
        if (hasBuildingLayers(objectClass))
        {
            bb::MapObjectDisk object{};
            object.objectClass = quint8(objectClass);
            object.playerColor = quint8(color);
            object.frame = quint8(frame);
            object.state = quint8(state);
            object.activity = quint8(activity);
            object.heading = quint8(heading);
            object.animationCounter = quint8(animationCounter);
            object.flags = qToLittleEndian(flags);
            object.timer = quint8(timer);
            pixels = buildingPreview(*art_, object).image.toImage();
        }
        if (hasProjectileLayers(objectClass))
        {
            bb::MapObjectDisk object{};
            object.objectClass = quint8(objectClass);
            object.playerColor = quint8(color);
            object.animationCounter = quint8(animationCounter);
            pixels = projectilePreview(*art_, object).image.toImage();
        }
        if (objectClass == 98)
            pixels = flagpostPreview(*art_, color, animationCounter).image.toImage();
        if (hasWeatherLayers(objectClass))
        {
            bb::MapObjectDisk object{};
            object.objectClass = quint8(objectClass);
            object.playerColor = quint8(color);
            object.frame = quint8(savedFrame);
            object.state = quint8(state);
            object.activity = quint8(activity);
            pixels = weatherPreview(*art_, object).image.toImage();
        }
        QRect visible;
        for (int y = 0; y < pixels.height(); ++y)
            for (int x = 0; x < pixels.width(); ++x)
                if (qAlpha(pixels.pixel(x, y)))
                    visible = visible.united(QRect(x, y, 1, 1));
        if (!visible.isEmpty())
        {
            pixels = pixels.copy(visible);
            const double scale = std::min({44. / pixels.width(), 44. / pixels.height(), 3.});
            pixels = pixels.scaled(std::max(1, int(pixels.width() * scale)),
                                   std::max(1, int(pixels.height() * scale)), Qt::KeepAspectRatio,
                                   Qt::FastTransformation);
            if (constructionSite)
                painter.setOpacity(0.5);
            painter.drawImage(QPoint((48 - pixels.width()) / 2, 46 - pixels.height()), pixels);
            painter.setOpacity(1);
            rendered = true;
        }
    }
    if (!rendered)
    {
        painter.setPen(QColor("#ffd15e"));
        auto font = painter.font();
        font.setPixelSize(28);
        painter.setFont(font);
        painter.drawText(canvas.rect(), Qt::AlignCenter, "?");
    }
    painter.end();
    const QIcon icon(canvas);
    thumbnailCache_.insert(key, icon);
    return icon;
}
void EditorWindow::updatePlacementVariants(int objectClass)
{
    if (placementVariantClass_ != objectClass)
    {
        QSignalBlocker block(placementVariant_);
        placementVariant_->clear();
        if (objectClass == 78)
        {
            for (const auto &stage : wheatStages)
                placementVariant_->addItem(QString::fromLatin1(stage.label), int(stage.stage));
            placementVariant_->setCurrentIndex(
                placementVariant_->findData(placementVariants_.value(78, 0)));
        }
        else if (objectClass == 83 || objectClass == 160)
        {
            const auto &variants = objectClass == 83 ? mushroomVariants() : potionVariants();
            for (auto it = variants.cbegin(); it != variants.cend(); ++it)
                placementVariant_->addItem(QString("%1 · %2").arg(it.key()).arg(it.value()),
                                           it.key());
            const int saved = placementVariants_.value(objectClass, objectClass == 83 ? 0 : 84);
            placementVariant_->setCurrentIndex(placementVariant_->findData(saved));
        }
        else if (objectClass == 72)
        {
            placementVariant_->addItem("Armed", 0);
            placementVariant_->addItem("Disabled", 1);
            placementVariant_->setCurrentIndex(
                placementVariant_->findData(placementVariants_.value(72, 0)));
        }
        else if (objectClass == 58)
        {
            for (int i = 0; i < int(corpseAppearances.size()); ++i)
                placementVariant_->addItem(QString::fromLatin1(corpseAppearances[i].label), i);
            placementVariant_->setCurrentIndex(
                placementVariant_->findData(placementVariants_.value(58, 0)));
        }
        else if (objectClass == 226)
        {
            placementVariant_->addItem("Wasps · population 3", int(GeneratorPreset::WaspHive));
            placementVariant_->addItem("Native defaults (unconfigured)",
                                       int(GeneratorPreset::NativeDefaults));
            placementVariant_->setCurrentIndex(placementVariant_->findData(
                placementVariants_.value(226, int(GeneratorPreset::WaspHive))));
        }
        placementVariantClass_ = objectClass;
    }
    const bool supported = objectClass == 78 || objectClass == 83 || objectClass == 160 ||
                           objectClass == 226 || objectClass == 58 || objectClass == 72;
    placementVariantLabel_->setText(objectClass == 78    ? "Crop stage"
                                    : objectClass == 72  ? "Trigger"
                                    : objectClass == 58  ? "Corpse appearance"
                                    : objectClass == 83  ? "Mushroom variant"
                                    : objectClass == 226 ? "Hive preset"
                                                         : "Potion color");
    placementVariant_->setToolTip(
        objectClass == 226
            ? "Wasps: creates wasps with population limit 3 and period 16 slow updates; replaces "
              "losses. "
              "Native defaults leaves the hive unconfigured. Uses the selected Owner."
        : objectClass == 78
            ? "Withering starts from freshly sown wheat with 36 object updates remaining. "
              "The first game update derives its withered pose. Edit its progress after placement."
            : QString{});
    placementVariant_->setVisible(supported);
    placementVariantLabel_->setVisible(supported);
}
ObjectVariant EditorWindow::placementVariant() const
{
    ObjectVariant variant;
    if (placementVariantClass_ == 58)
    {
        const auto &appearance =
            corpseAppearances.at(size_t(placementVariant_->currentData().toInt()));
        variant.activity = appearance.activity;
        variant.state = appearance.state;
    }
    if (placementVariantClass_ == 83 || placementVariantClass_ == 72)
        variant.state = placementVariant_->currentData().toInt();
    else if (placementVariantClass_ == 160 || placementVariantClass_ == 78)
        variant.activity = placementVariant_->currentData().toInt();
    else if (placementVariantClass_ == 226)
        variant.generatorPreset = GeneratorPreset(placementVariant_->currentData().toInt());
    return variant;
}
void EditorWindow::updatePaletteThumbnails()
{
    if (!art_ || !map_)
        return;
    const int color = savedPlayerColor(map_->afterObjects, placementPlayer_->currentData().toInt());
    const int selected =
        palette_->currentItem() ? palette_->currentItem()->data(Qt::UserRole).toInt() : -1;
    for (int i = 0; i < palette_->count(); ++i)
    {
        auto item = palette_->item(i);
        const int cls = item->data(Qt::UserRole).toInt();
        const int subtype = cls == selected ? placementSubtype_->currentData().toInt()
                                            : placementSubtypes_.value(cls, cls == 104 ? 23 : 1);
        const int state = cls == 83   ? placementVariants_.value(83, 0)
                          : cls == 78 ? int(WheatStage::Ripe)
                                      : objectCreationFrame(cls);
        const auto &corpse = corpseAppearances.at(size_t(placementVariants_.value(58, 0)));
        const int activity = cls == 160  ? placementVariants_.value(160, 84)
                             : cls == 58 ? corpse.activity
                                         : 0;
        item->setIcon(
            objectThumbnail(cls, subtype, state, color, activity, 0, cls == 58 ? corpse.state : 0));
        auto description = item->text();
        if (cls == 103 || cls == 104)
            description +=
                QString("\nPreview: %1").arg(units_[QString::number(subtype)].toString());
        if (cls == 83)
            description += "\nVariant: " + mushroomVariants().value(state);
        if (cls == 160)
            description += "\nColor: " + potionVariants().value(activity);
        if (cls == 143)
            description +=
                "\nCreates two men, two women and a hut. These remain independent of the campfire.";
        item->setToolTip(description);
    }
    for (int i = 0; i < placementVariant_->count(); ++i)
    {
        const int value = placementVariant_->itemData(i).toInt();
        placementVariant_->setItemIcon(
            i, objectThumbnail(selected, 0,
                               selected == 78   ? wheatPlacementFrame(WheatStage(value))
                               : selected == 83 ? value
                                                : 0,
                               color, selected == 160 ? value : 0));
    }
    for (int i = 0; i < terrainBrushMaterial_->count(); ++i)
    {
        const auto ref =
            assets::tileSprite(quint8(terrainBrushMaterial_->itemData(i).toInt()), art_->season());
        const auto key = QString("terrain:%1:%2")
                             .arg(art_->season())
                             .arg(terrainBrushMaterial_->itemData(i).toInt());
        if (!thumbnailCache_.contains(key))
        {
            assets::Image image;
            if (ref.valid() && art_->rgba(ref.mfb, ref.frame, 0, image) && !image.empty())
            {
                const auto pixels =
                    QImage(image.rgba.data(), image.w, image.h, QImage::Format_RGBA8888).copy();
                thumbnailCache_.insert(
                    key, QIcon(QPixmap::fromImage(pixels).scaled(48, 32, Qt::KeepAspectRatio,
                                                                 Qt::FastTransformation)));
            }
        }
        terrainBrushMaterial_->setItemIcon(i, thumbnailCache_.value(key));
    }
    objectUnitFilter_->setIconSize({16, 16});
    for (int i = 2; i < objectUnitFilter_->count(); ++i)
        objectUnitFilter_->setItemIcon(i,
                                       objectThumbnail(103, objectUnitFilter_->itemData(i).toInt(),
                                                       0, savedPlayerColor(map_->afterObjects, 4)));
    placementSubtype_->setIconSize({24, 32});
    for (int i = 0; i < placementSubtype_->count(); ++i)
        placementSubtype_->setItemIcon(
            i, objectThumbnail(103, placementSubtype_->itemData(i).toInt(), 0, color));
}
void EditorWindow::updateTileBrush()
{
    view_->setTerrainSamplingEnabled(terrainBrushAction_->isChecked());
    if (roadBrushAction_->isChecked())
        view_->setRoadBrush(true);
    else if (terrainBrushAction_->isChecked())
        view_->setTileBrush(true, QColor("#69ed8a"), terrainBrushRadius_->value());
    else if (heightBrushAction_->isChecked())
        view_->setHeightBrush(true);
    else
        view_->setTileBrush(false);
}
void EditorWindow::updatePlacementOwner(int objectClass, int preferred)
{
    // M1–M3 use neutral creatures, mushrooms and generators. Trees, spring
    // water, cows and most loose items belong to player0 in those missions.
    const int initial =
        objectClass == 104 || objectClass == 83 || objectClass == 171 || objectClass == 226 ? 4 : 0;
    const int owner = preferred >= 0 ? preferred : placementOwners_.value(objectClass, initial);
    QSignalBlocker block(placementPlayer_);
    placementPlayer_->setCurrentIndex(placementPlayer_->findData(owner));
    if (preferred >= 0)
        placementOwners_[objectClass] = owner;
}
void EditorWindow::updatePlacementSubtypes(int objectClass, int preferred)
{
    QSignalBlocker blocker(placementSubtype_);
    placementSubtype_->clear();
    const bool actor = objectClass == 103 || objectClass == 104;
    placementSubtype_->setEnabled(actor);
    placementFields_->setRowVisible(placementSubtype_, actor);
    if (!actor)
        return;
    for (int type = 1; type <= 33; ++type)
        if (isPlacementSubtype(objectClass, type))
            placementSubtype_->addItem(
                QString("%1 · %2").arg(type).arg(units_[QString::number(type)].toString()), type);
    const int value = preferred >= 0
                          ? preferred
                          : placementSubtypes_.value(objectClass, objectClass == 103 ? 1 : 23);
    if (isPlacementSubtype(objectClass, value))
        placementSubtypes_[objectClass] = value;
    placementSubtype_->setCurrentIndex(placementSubtype_->findData(value));
}
void EditorWindow::updatePlacementBrush()
{
    updatePaletteThumbnails();
    const bool campfire =
        palette_->currentItem() && palette_->currentItem()->data(Qt::UserRole).toInt() == 143;
    startingVillage_->setVisible(campfire);
    if (!placeAction_->isChecked() || !art_ || !map_ || !palette_->currentItem())
        return;
    const int cls = palette_->currentItem()->data(Qt::UserRole).toInt();
    const bool actor = cls == 103 || cls == 104;
    placementSubtype_->setEnabled(actor);
    const int owner = placementPlayer_->currentData().toInt();
    const auto variant = placementVariant();
    view_->setPlacementBrush(cls, actor ? placementSubtype_->currentData().toInt() : 0,
                             savedPlayerColor(map_->afterObjects, owner), *art_,
                             cls == 83 ? variant.state
                             : cls == 78
                                 ? wheatPlacementFrame(WheatStage(variant.activity.value_or(0)))
                                 : objectCreationFrame(cls),
                             variant.activity.value_or(0), variant.state);
}
void EditorWindow::updateTitle()
{
    setWindowTitle((missionName_.isEmpty() ? QString("Untitled") : missionName_) +
                   "[*] — BBMissionEditor");
    setWindowModified(document_.dirty());
    if (const auto current = document_.map())
    {
        missionInfo_->setText(QString("%1 · %2 × %3 · %4 objects\n%5")
                                  .arg(missionName_)
                                  .arg(current->header.width)
                                  .arg(current->header.height)
                                  .arg(view_->objectCount())
                                  .arg(current->scripts.title));
    }
    saveAction_->setEnabled(document_.map() != nullptr);
    findChild<QAction *>("editPlayers")->setEnabled(document_.map() != nullptr);
    findChild<QAction *>("editSpellAvailability")->setEnabled(document_.map() != nullptr);
    findChild<QAction *>("editWorldSettings")->setEnabled(document_.map() != nullptr);
}
bool EditorWindow::saveMission(bool saveAs)
{
    if (!commitPropertyInputs())
        return false;
    if (!document_.map())
        return false;
    auto filename = document_.sourcePath();
    const bool recoveredBackup = filename.endsWith(".mis.bak", Qt::CaseInsensitive);
    if (recoveredBackup)
    {
        filename.chop(8);
        filename += ".recovered.MIS";
    }
    if (saveAs || filename.isEmpty() || recoveredBackup)
    {
        filename = QFileDialog::getSaveFileName(this, "Save mission",
                                                filename.isEmpty() ? missionName_ : filename,
                                                "Mission (*.MIS *.mis)");
        if (filename.isEmpty())
            return false;
        if (QFileInfo(filename).suffix().isEmpty())
            filename += ".MIS";
    }
    try
    {
        document_.save(filename);
        rememberRecentMission(filename, false);
        rememberMapCamera();
        missionName_ = QFileInfo(filename).fileName();
        if (scriptPanel_)
            scriptPanel_->markSaved(missionName_, document_.sourcePath());
        updateTitle();
        statusBar()->showMessage("Saved " + filename, 6000);
        return true;
    }
    catch (const std::exception &error)
    {
        QMessageBox::warning(this, "Save mission", QString::fromUtf8(error.what()));
        return false;
    }
}
bool EditorWindow::confirmDiscard()
{
    if (!commitPropertyInputs())
        return false;
    if (!document_.dirty())
        return true;
    const auto answer = QMessageBox::question(
        this, "Unsaved mission", "Save changes to the mission?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Save)
        return saveMission();
    return answer == QMessageBox::Discard;
}

QString EditorWindow::objectName(int slot) const
{
    const auto cls = map_->objects[slot].disk.objectClass;
    auto name = classes_[QString::number(cls)].toObject()["label"].toString();
    if (cls == 98 && qFromLittleEndian(map_->objects[slot].disk.inUse))
        name += " · " + map_->villageName(slot);
    const auto personal = residentDisplayName(map_->objects[slot].disk);
    if (!personal.isEmpty())
        name += " · " + personal;
    return QString("#%1 %2 [class %3]").arg(slot).arg(name.isEmpty() ? "unnamed" : name).arg(cls);
}
void EditorWindow::rebuildObjectList()
{
    objectList_->clear();
    for (int slot = 0; slot < int(map_->objects.size()); ++slot)
    {
        if (!map_->objects[slot].present)
            continue;
        const auto object = map_->loadedObjectDisk(slot);
        const bool actor = object.objectClass == 103 || object.objectClass == 104;
        auto item =
            new QListWidgetItem(objectThumbnail(object.objectClass, object.unitType,
                                                actor                      ? 0
                                                : object.objectClass == 83 ? object.state
                                                                           : object.frame,
                                                object.playerColor, object.activity, object.heading,
                                                object.state, object.water, object.animationCounter,
                                                qFromLittleEndian(object.flags), object.timer),
                                objectName(slot), objectList_);
        item->setData(Qt::UserRole, slot);
        if (actor)
            item->setText(item->text() + " · " +
                          units_[QString::number(object.unitType)].toString("Unknown unit type"));
        if (qFromLittleEndian(object.flags) & 0x1000000)
            item->setText(item->text() + " · carried");
        item->setToolTip(item->text() + QString("\nOwner: Player %1%2")
                                            .arg(object.owner)
                                            .arg(object.owner == 4 ? " (neutral)" : ""));
    }
    filterObjectList();
}
void EditorWindow::filterObjectList()
{
    const auto query = search_->text().trimmed();
    const bool exactSlot = query.startsWith('#');
    bool validSlot = false;
    const auto slot = exactSlot ? query.mid(1).toLongLong(&validSlot) : -1;
    const int owner = objectOwnerFilter_->currentData().toInt();
    const int unit = objectUnitFilter_->currentData().toInt();
    const bool filtered = !query.isEmpty() || owner >= 0 || unit >= 0;
    resetObjectFilters_->setEnabled(filtered);
    int visible = 0;
    for (int i = 0; i < objectList_->count(); ++i)
    {
        auto item = objectList_->item(i);
        const auto &object = map_->objects[item->data(Qt::UserRole).toInt()].disk;
        const bool textMatches =
            exactSlot ? validSlot && slot >= 0 && item->data(Qt::UserRole).toLongLong() == slot
                      : item->text().contains(query, Qt::CaseInsensitive);
        const bool actor = object.objectClass == 103 || object.objectClass == 104;
        const bool matches = textMatches && (owner < 0 || object.owner == owner) &&
                             (unit < 0 || (actor && (unit == 0 || object.unitType == unit)));
        item->setHidden(!matches);
        visible += matches;
    }
    previousObjectAction_->setEnabled(visible > 0);
    nextObjectAction_->setEnabled(visible > 0);
    objectSearchSummary_->setText(
        !filtered      ? QString("%1 objects").arg(visible)
        : visible == 0 ? QString("No matches · %1 objects total").arg(objectList_->count())
                       : QString("%1 of %2 objects").arg(visible).arg(objectList_->count()));
}
void EditorWindow::navigateObjectResults(int direction)
{
    if (!commitPropertyInputs())
        return;
    QList<QListWidgetItem *> results;
    int current = -1;
    for (int i = 0; i < objectList_->count(); ++i)
    {
        auto item = objectList_->item(i);
        if (item->isHidden())
            continue;
        if (item->data(Qt::UserRole).toInt() == selectedSlot_)
            current = results.size();
        results.push_back(item);
    }
    if (results.isEmpty())
        return;
    const int count = results.size();
    const int next =
        current < 0 ? (direction > 0 ? 0 : count - 1) : (current + direction + count) % count;
    locateListedObject(results[next]);
}
void EditorWindow::locateListedObject(QListWidgetItem *item)
{
    if (!item || item->isHidden())
        return;
    // Committing another field may rebuild the object list.
    const int slot = item->data(Qt::UserRole).toInt();
    if (!commitPropertyInputs() || !map_ || slot < 0 || slot >= int(map_->objects.size()) ||
        !map_->objects[slot].present)
        return;
    cancelObjectPick();
    selectAction_->setChecked(true);
    view_->selectObject(slot);
    statusBar()->showMessage(QString("Located %1").arg(objectName(slot)), 4000);
}
void EditorWindow::refreshGroupStat()
{
    const auto group = view_->selectedObjects();
    const ObjectStatSpec *chosen = nullptr;
    if (map_ && group.size() > 1 && groupStat_->currentIndex() >= 0)
        for (const auto &spec : objectStatSpecs())
            if (int(spec.id) == groupStat_->currentData().toInt())
                chosen = &spec;
    auto form = static_cast<QFormLayout *>(groupProperties_->layout());
    form->setRowVisible(groupStat_, chosen != nullptr);
    form->setRowVisible(groupStatRow_, chosen != nullptr);
    groupStatHint_->setVisible(chosen != nullptr);
    if (!chosen)
    {
        groupStatValues_.clear();
        groupStatId_.reset();
        groupStatApply_->setEnabled(false);
        return;
    }
    QMap<int, qint64> values;
    groupStatMinimum_ = chosen->minimum;
    groupStatMaximum_ = chosen->maximum;
    for (int slot : group)
    {
        const auto &object = map_->objects[slot].disk;
        values[slot] = chosen->read(object);
        if (chosen->id == ObjectStat::Health)
            groupStatMaximum_ =
                qMin<qint64>(groupStatMaximum_, qFromLittleEndian(object.maximumHealth));
        if (chosen->id == ObjectStat::MaximumHealth)
            groupStatMinimum_ = qMax<qint64>(groupStatMinimum_, qFromLittleEndian(object.health));
    }
    const bool retainDraft =
        groupStatId_ == chosen->id && groupStatValues_ == values && groupStatValue_->isModified();
    groupStatValues_ = values;
    groupStatId_ = chosen->id;
    const auto first = values.first();
    bool mixed = false;
    for (auto value : values)
        mixed |= value != first;
    if (!retainDraft)
        groupStatValue_->setText(mixed ? QString{} : QString::number(first));
    groupStatValue_->setPlaceholderText(mixed ? "Mixed values" : "Enter value");
    groupStatValue_->setToolTip(QString::fromUtf8(chosen->description));
    groupStatHint_->setText(QString("Common range: %1–%2. %3")
                                .arg(groupStatMinimum_)
                                .arg(groupStatMaximum_)
                                .arg(QString::fromUtf8(chosen->description)));
    updateGroupStatApply();
}
void EditorWindow::updateGroupStatApply()
{
    bool valid = false;
    const auto value = groupStatValue_->text().toLongLong(&valid);
    valid &= groupStatId_.has_value() && value >= groupStatMinimum_ && value <= groupStatMaximum_;
    bool changed = false;
    for (auto saved : groupStatValues_)
        changed |= saved != value;
    groupStatApply_->setEnabled(valid && changed);
}
void EditorWindow::applyGroupStat()
{
    if (!groupStatApply_->isEnabled() || !groupStatId_)
        return;
    const auto group = view_->selectedObjects();
    const auto stat = *groupStatId_;
    const auto value = groupStatValue_->text().toLongLong();
    if (!commitPropertyInputs())
        return;
    try
    {
        document_.setObjectsStat(group, stat, value);
        statusBar()->showMessage(
            QString("Updated parameter for %1 selected objects.").arg(group.size()), 6000);
    }
    catch (const std::exception &error)
    {
        refreshGroupStat();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
    }
}
void EditorWindow::showObject(int slot)
{
    const bool newSelection = selectedSlot_ != slot;
    if (newSelection && tilePickForm_ == movementGroup_)
        cancelObjectPick();
    QScopedValueRollback<bool> guard(updatingInspector_, true);
    if (inspectorPickSlot_ >= 0 && slot != inspectorPickSlot_)
        cancelObjectPick();
    groupProperties_->hide();
    groupPropertiesScroll_->hide();
    inspectorEmpty_->hide();
    inspectorHeader_->show();
    inspectorImage_->show();
    inspectorMeta_->show();
    propertyHint_->show();
    combatGroup_->hide();
    firebombGroup_->hide();
    turretAimGroup_->hide();
    objectCountdownGroup_->hide();
    heldItemGroup_->hide();
    resourceCargoGroup_->hide();
    stockGroup_->hide();
    corpseAppearanceGroup_->hide();
    gateGroup_->hide();
    positionX_->clear();
    movementGroup_->hide();
    workOrdersGroup_->hide();
    positionY_->clear();
    objectLinksTree_->clear();
    objectLinksGroup_->hide();
    incomingOrdersGroup_->hide();
    incomingOrdersList_->clear();
    objectList_->setCurrentItem(nullptr);
    selectedSlot_ = -1;
    deleteAction_->setEnabled(false);
    similarAction_->setEnabled(false);
    copyObjectsAction_->setEnabled(false);
    scriptReferences_->clear();
    scriptReferences_->hide();
    referencesHint_->clear();
    if (!map_ || slot < 0 || slot >= int(map_->objects.size()) || !map_->objects[slot].present)
    {
        view_->setUnitRoute({});
        view_->setOrderTarget(-1, {});
        view_->clearIncomingOrders();
        propertyEditors_->setEnabled(false);
        objectStatsPanel_->hide();
        inspectorTabs_->hide();
        inspectorImage_->clear();
        inspectorImage_->hide();
        const auto group = view_->selectedObjects();
        const int count = group.size();
        inspectorEmpty_->setVisible(count <= 1);
        inspectorHeader_->setVisible(count > 1);
        if (map_ && count > 1)
        {
            inspectorImage_->hide();
            int owner = map_->objects[group.front()].disk.owner;
            for (int selected : group)
                if (map_->objects[selected].disk.owner != owner)
                {
                    owner = -1;
                    break;
                }
            groupOwner_->setPlaceholderText(
                owner >= 0 && owner > 4 ? QString("Invalid owner %1").arg(owner) : "Mixed owners");
            groupOwner_->setCurrentIndex(groupOwner_->findData(owner));
            const auto previousStat = groupStat_->currentData();
            {
                QSignalBlocker block(groupStat_);
                groupStat_->clear();
                for (const auto &spec : objectStatSpecs())
                {
                    bool applies = true;
                    for (int selected : group)
                        applies &= objectStatApplies(map_->objects[selected].disk, spec);
                    if (applies)
                        groupStat_->addItem(QString::fromLatin1(spec.label), int(spec.id));
                }
                if (const int index = groupStat_->findData(previousStat); index >= 0)
                    groupStat_->setCurrentIndex(index);
            }
            refreshGroupStat();
            groupProperties_->show();
            groupPropertiesScroll_->show();
        }
        if (count <= 1)
        {
            groupStatValues_.clear();
            groupStatId_.reset();
        }
        deleteAction_->setEnabled(count > 1);
        copyObjectsAction_->setEnabled(count > 1);
        deleteAction_->setText(count > 1 ? "Delete selected objects" : "Delete object");
        inspectorName_->setText(count > 1 ? QString("%1 objects selected").arg(count)
                                          : "Select an object on the map or in the list.");
        inspectorMeta_->setText(
            count > 1
                ? "Drag a selected object to move the group. Shift-click to add or remove objects."
                : QString());
        inspectorMeta_->setVisible(count > 1);
        propertyHint_->setText(
            count > 1
                ? "Changes apply to the whole selection. Enter a value and choose Apply to all."
                : QString());
        propertyHint_->setVisible(count > 1);
        return;
    }
    groupStatValues_.clear();
    groupStatId_.reset();
    selectedSlot_ = slot;
    if (newSelection)
    {
        inspectorDock_->show();
        inspectorDock_->raise();
    }
    deleteAction_->setEnabled(true);
    copyObjectsAction_->setEnabled(true);
    deleteAction_->setText("Delete object");
    similarAction_->setEnabled(canPlaceSimilar(slot));
    similarAction_->setToolTip(
        similarAction_->isEnabled()
            ? "Place a fresh object with the same class, owner, unit type and supported variant. "
              "Other parameters use placement defaults."
            : "This class, owner, unit type or variant is not supported for placement yet.");
    for (int i = 0; i < objectList_->count(); ++i)
    {
        if (objectList_->item(i)->data(Qt::UserRole).toInt() == slot)
        {
            objectList_->setCurrentItem(objectList_->item(i));
            objectList_->scrollToItem(objectList_->item(i));
            break;
        }
    }
    const auto &object = map_->objects[slot].disk;
    const auto point = map_->loadedObjectPosition(slot);
    positionX_->setText(QString::number(point.x(), 'f', 4));
    positionY_->setText(QString::number(point.y(), 'f', 4));
    updatePropertyEditors();
    updateObjectLinks();
    updateCombatEditor();
    updateHeldItemEditor();
    updateResourceCargoEditor();
    updateCorpseAppearanceEditor();
    updateAnimalProductionEditor();
    updateGrowthEditor();
    updateObjectCountdownEditor();
    updateFirebombEditor();
    updateTurretAimEditor();
    updateJobEditor();
    updateGateEditor();
    updateMovementEditor();
    updateWorkOrders();
    updateScriptReferences();
    updateInspectorHeader();
    const bool behavior =
        object.objectClass == 103 || object.objectClass == 104 || object.objectClass == 171 ||
        object.objectClass == 191 || object.objectClass == 226 || object.objectClass == 199 ||
        object.objectClass == 169 || object.objectClass == 210 || object.objectClass == 160 ||
        object.objectClass == 78 || object.objectClass == 67 || object.activity != 0;
    inspectorTabs_->setTabVisible(1, !objectStatsPanel_->isHidden());
    inspectorTabs_->setTabVisible(2, behavior);
    if (newSelection)
        inspectorTabs_->setCurrentIndex(
            inspectorTabs_->isTabVisible(preferredInspectorTab_) ? preferredInspectorTab_ : 0);
    inspectorTabs_->show();
}
void EditorWindow::updateInspectorHeader()
{
    const auto object = map_->loadedObjectDisk(selectedSlot_);
    const bool actor = object.objectClass == 103 || object.objectClass == 104;
    const auto label =
        actor ? units_[QString::number(object.unitType)].toString("Unknown unit type")
              : classes_[QString::number(object.objectClass)].toObject()["label"].toString(
                    "Unnamed object");
    const auto personal = residentDisplayName(object);
    inspectorName_->setText(QString("#%1 · %2")
                                .arg(selectedSlot_)
                                .arg(personal.isEmpty() ? label : personal + " · " + label));
    inspectorMeta_->setText(
        QString("Class %1 · Player %2").arg(object.objectClass).arg(object.owner));
    inspectorImage_->setPixmap(objectThumbnail(object.objectClass, object.unitType,
                                               actor                      ? 0
                                               : object.objectClass == 83 ? object.state
                                                                          : object.frame,
                                               object.playerColor, object.activity, object.heading,
                                               object.state, object.water, object.animationCounter,
                                               qFromLittleEndian(object.flags), object.timer)
                                   .pixmap(56, 56));
}
void EditorWindow::updateGeneratorEditor()
{
    QScopedValueRollback<bool> guard(updatingInspector_, true);
    generatorGroup_->hide();
    if (!map_ || selectedSlot_ < 0)
        return;
    const auto settings = map_->generatorSettings(selectedSlot_);
    if (!settings)
        return;
    const bool tomb = map_->objects[selectedSlot_].disk.objectClass == 191;
    const bool unit = settings->objectClass == 103 || settings->objectClass == 104;
    QSignalBlocker classBlock(generatorClass_), subtypeBlock(generatorSubtype_);
    generatorClass_->clear();
    for (int cls = 0; cls < 256; ++cls)
        generatorClass_->addItem(
            QString("%1 · %2").arg(cls).arg(
                classes_[QString::number(cls)].toObject()["label"].toString("Unnamed class")),
            cls);
    generatorClass_->setCurrentIndex(generatorClass_->findData(settings->objectClass));
    generatorClass_->setEnabled(!tomb);
    generatorSubtype_->clear();
    for (int type = 1; type <= 33; ++type)
        if (unitClassForSubtype(type) == settings->objectClass)
            generatorSubtype_->addItem(QString("%1 · %2").arg(type).arg(
                                           units_[QString::number(type)].toString("Unknown unit")),
                                       type);
    if (generatorSubtype_->findData(settings->subtype) < 0)
        generatorSubtype_->addItem(QString("Stored (%1)").arg(settings->subtype),
                                   settings->subtype);
    generatorSubtype_->setCurrentIndex(generatorSubtype_->findData(settings->subtype));
    generatorSubtype_->setEnabled(!tomb && unit);
    generatorFields_->setRowVisible(generatorSubtype_, unit);
    const QMap<QString, int> values{{"period", settings->period},
                                    {"populationLimit", settings->populationLimit},
                                    {"emissionLimit", settings->emissionLimit},
                                    {"emitted", settings->emitted},
                                    {"timer", settings->timer},
                                    {"destinationX", settings->destinationX},
                                    {"destinationY", settings->destinationY}};
    for (auto it = generatorNumbers_.cbegin(); it != generatorNumbers_.cend(); ++it)
    {
        QSignalBlocker block(it.value());
        it.value()->setValue(values[it.key()]);
        const bool emission = it.key() == "emissionLimit" || it.key() == "emitted";
        const bool destination = it.key().startsWith("destination");
        generatorFields_->setRowVisible(it.value(), (!emission || !tomb) && (!destination || unit));
    }
    for (const auto key : {"period", "populationLimit", "timer"})
        setInspectorHelp(generatorFields_, generatorNumbers_[key], generatorFieldHint(key, tomb));
    if (!tomb && settings->objectClass == 110)
        setInspectorHelp(generatorFields_, generatorNumbers_["populationLimit"],
                         "Counts cows and calves owned by this generator's player. If that owner "
                         "is not Player 0, Player 0's cattle are counted too. Zero stops this "
                         "generator.");
    generatorHint_->setText(
        tomb ? "Night only. Creates neutral zombies; the population limit counts zombies of all "
               "players."
             : "Population cap is shared with other objects of the same owner and generated type. "
               "For cows it includes calves, and player 0's cattle when owned by another player. "
               "Activity 0 enables this generator; activity 1 disables it.");
    updateGeneratorOrders();
    generatorGroup_->show();
}
bool EditorWindow::editGenerator()
{
    if (updatingInspector_ || !map_ || selectedSlot_ < 0)
        return true;
    auto settings = map_->generatorSettings(selectedSlot_);
    if (!settings)
        return true;
    auto value = [this](const QString &key)
    {
        auto field = generatorNumbers_[key];
        field->interpretText();
        return field->value();
    };
    settings->objectClass = generatorClass_->currentData().toInt();
    settings->subtype = generatorSubtype_->currentData().toInt();
    settings->period = value("period");
    settings->populationLimit = value("populationLimit");
    settings->emissionLimit = value("emissionLimit");
    settings->emitted = value("emitted");
    settings->timer = value("timer");
    settings->destinationX = value("destinationX");
    settings->destinationY = value("destinationY");
    try
    {
        document_.setGeneratorSettings(selectedSlot_, *settings);
        return true;
    }
    catch (const std::exception &error)
    {
        updateGeneratorEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
        return false;
    }
}
void EditorWindow::updateGeneratorOrders()
{
    const auto settings = map_->generatorSettings(selectedSlot_).value();
    const auto orders = map_->generatorOrders(selectedSlot_).value();
    const bool unit = settings.objectClass == 103 || settings.objectClass == 104;
    generatorOrdersGroup_->show();
    generatorOrdersGroup_->setEnabled(unit);
    generatorOrdersAvailability_->setVisible(!unit);
    QSignalBlocker targetBlock(generatorTarget_), modeBlock(generatorTargetMode_),
        playerBlock(generatorPlayerFilter_), classBlock(generatorClassFilter_),
        unitBlock(generatorUnitFilter_);
    generatorTarget_->clear();
    generatorTarget_->addItem("No target", 0);
    for (int slot = 1; slot < int(map_->objects.size()); ++slot)
        if (map_->objects[slot].present && qFromLittleEndian(map_->objects[slot].disk.inUse))
            generatorTarget_->addItem(objectName(slot), slot);
    if (generatorTarget_->findData(orders.targetSlot) < 0)
        generatorTarget_->addItem("Unresolved saved target", orders.targetSlot);
    generatorTarget_->setCurrentIndex(generatorTarget_->findData(orders.targetSlot));
    generatorTargetMode_->setCurrentIndex(orders.combatTarget ? 1 : 0);
    auto populate = [](QComboBox *choice, const QMap<int, QString> &values, int saved)
    {
        choice->clear();
        for (auto it = values.cbegin(); it != values.cend(); ++it)
            choice->addItem(it.value(), it.key());
        if (choice->findData(saved) < 0)
            choice->addItem(QString("Stored (%1)").arg(saved), saved);
        choice->setCurrentIndex(choice->findData(saved));
    };
    QMap<int, QString> players{{0, "Native owner rules"}};
    for (int id = 0; id <= 4; ++id)
        players[id + 1] = QString("Player %1%2").arg(id).arg(id == 4 ? " (neutral)" : "");
    populate(generatorPlayerFilter_, players, orders.playerFilter);
    QMap<int, QString> classes{{0, "Default prey classes"}};
    for (int cls = 1; cls <= 255; ++cls)
        classes[cls] = QString("%1 · %2").arg(cls).arg(
            classes_[QString::number(cls)].toObject()["label"].toString("Unnamed class"));
    populate(generatorClassFilter_, classes, orders.classFilter);
    QMap<int, QString> types{{0, "Any unit type"}};
    for (int type = 1; type <= 33; ++type)
        types[type] = QString("%1 · %2").arg(type).arg(
            units_[QString::number(type)].toString("Unknown unit"));
    populate(generatorUnitFilter_, types, orders.unitFilter);
    for (auto field : {generatorPlayerFilter_, generatorClassFilter_, generatorUnitFilter_})
        generatorOrdersFields_->setRowVisible(field, settings.objectClass == 104);
}
bool EditorWindow::editGeneratorOrders()
{
    if (updatingInspector_ || selectedSlot_ < 0 || !map_)
        return true;
    if (!commitScriptInputs())
        return false;
    GeneratorOrders orders{
        generatorTarget_->currentData().toInt(), generatorTargetMode_->currentData().toBool(),
        generatorPlayerFilter_->currentData().toInt(), generatorClassFilter_->currentData().toInt(),
        generatorUnitFilter_->currentData().toInt()};
    if (!orders.targetSlot && sender() == generatorTarget_)
        orders.combatTarget = false;
    try
    {
        document_.setGeneratorOrders(selectedSlot_, orders);
        return true;
    }
    catch (const std::exception &error)
    {
        updateGeneratorOrders();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
        return false;
    }
}
void EditorWindow::updateJobEditor()
{
    QSignalBlocker blocker(jobEditor_);
    jobEditor_->clear();
    const auto &object = map_->objects[selectedSlot_].disk;
    const bool actor = object.objectClass == 103 || object.objectClass == 104;
    behaviorFields_->setRowVisible(jobEditor_, actor);
    if (!actor)
        return;
    const auto addJob = [this](int job)
    {
        jobEditor_->addItem(QString("%1 · %2").arg(job).arg(QString::fromLatin1(unitJobLabel(job))),
                            job);
        jobEditor_->setItemData(jobEditor_->count() - 1, QString::fromUtf8(unitJobDescription(job)),
                                Qt::ToolTipRole);
    };
    addJob(0);
    const auto jobs = unitJobsForSubtype(object.unitType);
    for (int i = 0; i < jobs.count; ++i)
        addJob(int(jobs.jobs[i]));
    if (jobEditor_->findData(object.job) < 0)
    {
        jobEditor_->addItem(QString("%1 · Stored job (%2)")
                                .arg(object.job)
                                .arg(QString::fromLatin1(unitJobLabel(object.job))),
                            object.job);
        if (auto model = qobject_cast<QStandardItemModel *>(jobEditor_->model()))
            model->item(jobEditor_->count() - 1)->setEnabled(false);
    }
    jobEditor_->setCurrentIndex(jobEditor_->findData(object.job));
    jobEditor_->setEnabled(object.unitType <= 33 && (jobs.count > 0 || object.job != 0));
    setInspectorHelp(behaviorFields_, jobEditor_,
                     QString::fromUtf8(unitJobDescription(object.job)));
}
bool EditorWindow::editSelectedJob(int job)
{
    if (updatingInspector_)
        return true;
    if (!commitPropertyInputs() || selectedSlot_ < 0)
        return false;
    try
    {
        document_.setObjectJob(selectedSlot_, job);
        statusBar()->showMessage("Assigned job updated. The AI uses it for its next decision.",
                                 5000);
        return true;
    }
    catch (const std::exception &error)
    {
        updateJobEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
        return false;
    }
}
void EditorWindow::updateResourceCargoEditor()
{
    if (!map_ || selectedSlot_ < 0 || map_->objects[selectedSlot_].disk.objectClass != 103)
    {
        resourceCargoGroup_->hide();
        return;
    }
    const auto &unit = map_->objects[selectedSlot_].disk;
    QSignalBlocker blocker(resourceCargoChoice_);
    resourceCargoChoice_->clear();
    for (const auto &spec : resourceCargoSpecs())
        resourceCargoChoice_->addItem(QString::fromLatin1(spec.label), int(spec.type));
    const auto spec = resourceCargoSpec(unit.carriedResource);
    if (!spec)
        resourceCargoChoice_->addItem(unit.carriedResource == 13 ? "Prisoner transport"
                                      : unit.carriedResource == 14
                                          ? "Corpse transport"
                                          : QString("Stored resource %1").arg(unit.carriedResource),
                                      int(unit.carriedResource));
    resourceCargoChoice_->setCurrentIndex(
        resourceCargoChoice_->findData(int(unit.carriedResource)));
    const auto error = resourceCargoEditError(unit);
    resourceCargoChoice_->setEnabled(error.isEmpty());
    releasePrisoner_->setVisible(unit.carriedResource == 13);
    const auto releaseError = map_->prisonerReleaseError(selectedSlot_);
    releasePrisoner_->setEnabled(releaseError.isEmpty());
    releasePrisoner_->setToolTip(releaseError.isEmpty()
                                     ? "Release and pardon the prisoner, as when no prison is "
                                       "available. Undo restores both units."
                                     : releaseError);
    auto hint = error.isEmpty() ? QString::fromLatin1(spec->description) : error;
    if (error.isEmpty() && unit.carriedResource && unit.owner != 4 &&
        unit.job == quint8(UnitJob::StandStill))
        hint += "\nStand still prevents automatic delivery. Change Assigned job to enable it.";
    resourceCargoHint_->setText(hint);
    resourceCargoGroup_->show();
}
void EditorWindow::updateBoltTrapEditor()
{
    boltTrapGroup_->hide();
    if (!map_ || selectedSlot_ <= 0 || map_->objects[selectedSlot_].disk.objectClass != 70)
        return;
    const auto &object = map_->objects[selectedSlot_].disk;
    const int child = map_->boltTrapProjectileSlot(selectedSlot_);
    QString status;
    if (object.activity == 22)
        status = "Spent";
    else if (object.activity == 21)
        status = "Firing";
    else if (object.activity != 0)
        status = QString("Saved activity (%1)").arg(object.activity);
    else if (child > 0 && map_->objects[child].disk.objectClass == 71 &&
             map_->objects[child].disk.activity == 0)
        status = "Loaded";
    else
        status = "Idle";
    if (!child)
        status += " — no linked bolt";
    else if (child < 0 || map_->objects[child].disk.objectClass != 71)
        status += " — unrecognized projectile link";
    else if (map_->objects[child].disk.activity == 23)
        status += " — linked bolt in flight";
    else if (map_->objects[child].disk.activity != 0)
        status += QString(" — linked bolt activity %1").arg(map_->objects[child].disk.activity);
    boltTrapStatus_->setText(status);
    {
        QSignalBlocker blockAmmo(boltTrapAmmunition_);
        boltTrapAmmunition_->clear();
        boltTrapAmmunition_->addItem("Loaded", int(BoltTrapAmmo::Loaded));
        boltTrapAmmunition_->addItem("Spent", int(BoltTrapAmmo::Spent));
        boltTrapAmmunition_->addItem("Fire on first update", int(BoltTrapAmmo::FireOnFirstUpdate));
        const auto ammo = map_->boltTrapAmmunition(selectedSlot_);
        if (ammo)
            boltTrapAmmunition_->setCurrentIndex(boltTrapAmmunition_->findData(int(*ammo)));
        else
        {
            boltTrapAmmunition_->addItem("Saved configuration", -1);
            boltTrapAmmunition_->setCurrentIndex(boltTrapAmmunition_->count() - 1);
            if (auto model = qobject_cast<QStandardItemModel *>(boltTrapAmmunition_->model()))
                model->item(boltTrapAmmunition_->currentIndex())->setEnabled(false);
        }
        const auto ammoError = map_->boltTrapAmmunitionError(selectedSlot_);
        boltTrapAmmunition_->setEnabled(ammoError.isEmpty());
        setInspectorHelp(
            static_cast<QFormLayout *>(boltTrapGroup_->layout()), boltTrapAmmunition_,
            ammoError.isEmpty()
                ? "Author the saved charge. Loading retains earlier flying bolts; Spent removes "
                  "unused "
                  "stationary ammo. Existing resident reload orders remain assigned."
                : ammoError);
    }
    QSignalBlocker block(boltTrapFacing_);
    boltTrapFacing_->clear();
    const QStringList directions{"South-west", "North-west", "North-east", "South-east"};
    for (int i = 0; i < 4; ++i)
        boltTrapFacing_->addItem(
            objectThumbnail(70, 0, i, object.playerColor, object.activity, i * 64), directions[i],
            i);
    boltTrapFacing_->setCurrentIndex(object.heading >> 6);
    boltTrapFacing_->setIconSize({40, 32});
    const auto error = map_->boltTrapDirectionError(selectedSlot_);
    boltTrapFacing_->setEnabled(error.isEmpty());
    setInspectorHelp(
        static_cast<QFormLayout *>(boltTrapGroup_->layout()), boltTrapFacing_,
        error.isEmpty()
            ? "Turn the launcher and its linked bolt. A flying bolt keeps its current velocity."
            : error);
    boltTrapGroup_->show();
}
void EditorWindow::updateTrapTriggerEditor()
{
    trapTriggerGroup_->hide();
    if (!map_ || selectedSlot_ <= 0 || map_->objects[selectedSlot_].disk.objectClass != 72)
        return;
    QSignalBlocker block(trapLauncher_);
    trapLauncher_->clear();
    trapLauncher_->addItem("None", 0);
    for (int i = 1; i < int(map_->objects.size()); ++i)
    {
        const auto &entry = map_->objects[i];
        if (entry.present && qFromLittleEndian(entry.disk.inUse) && entry.disk.objectClass == 70 &&
            qFromLittleEndian(entry.disk.health) > 0 &&
            !(qFromLittleEndian(entry.disk.flags) & 0x1000))
            trapLauncher_->addItem(objectName(i), i);
    }
    const int current = map_->trapLauncherSlot(selectedSlot_);
    if (trapLauncher_->findData(current) < 0)
    {
        trapLauncher_->addItem(current > 0 ? "Saved link: " + objectName(current)
                                           : "Unresolved saved launcher",
                               current);
        if (auto model = qobject_cast<QStandardItemModel *>(trapLauncher_->model()))
            model->item(trapLauncher_->count() - 1)->setEnabled(false);
    }
    trapLauncher_->setCurrentIndex(trapLauncher_->findData(current));
    const bool editable = !(qFromLittleEndian(map_->objects[selectedSlot_].disk.flags) & 0x1000);
    trapLauncher_->setEnabled(editable);
    pickTrapLauncher_->setEnabled(editable);
    trapTriggerGroup_->show();
}
void EditorWindow::editTrapLauncher(int slot)
{
    if (updatingInspector_ || !map_ || selectedSlot_ <= 0 || !commitPropertyInputs())
        return;
    try
    {
        document_.setTrapLauncher(selectedSlot_, slot);
    }
    catch (const std::exception &error)
    {
        updateTrapTriggerEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
    }
}
void EditorWindow::updateLookoutDirectionEditor()
{
    lookoutDirectionGroup_->hide();
    if (!map_ || selectedSlot_ <= 0 || map_->objects[selectedSlot_].disk.objectClass != 221)
        return;
    const auto &object = map_->objects[selectedSlot_].disk;
    const QMap<int, QString> directions{
        {0, "South-west"}, {64, "North-west"}, {128, "North-east"}, {192, "South-east"}};
    const auto populate = [&](QComboBox *field, int heading, bool current)
    {
        QSignalBlocker block(field);
        field->clear();
        for (auto i = directions.cbegin(); i != directions.cend(); ++i)
            field->addItem(objectThumbnail(221, 0, i.key() / 32, object.playerColor, 0, i.key()),
                           i.value(), i.key());
        if (field->findData(heading) < 0)
        {
            field->addItem(current ? "Turning" : QString("Saved direction (%1)").arg(heading),
                           heading);
            if (auto model = qobject_cast<QStandardItemModel *>(field->model()))
                model->item(field->count() - 1)->setEnabled(false);
        }
        field->setCurrentIndex(field->findData(heading));
        field->setIconSize({28, 32});
    };
    populate(lookoutFacing_, object.heading, true);
    populate(lookoutTurnTarget_, object.generatorMaximum, false);
    const auto facingError = lookoutDirectionError(object, LookoutDirectionEdit::Facing);
    const auto targetError = lookoutDirectionError(object, LookoutDirectionEdit::TurnTarget);
    lookoutFacing_->setEnabled(facingError.isEmpty());
    lookoutTurnTarget_->setEnabled(targetError.isEmpty());
    setInspectorHelp(
        static_cast<QFormLayout *>(lookoutDirectionGroup_->layout()), lookoutTurnTarget_,
        targetError.isEmpty()
            ? "The post turns toward this direction after loading. Its current pose stays "
              "unchanged until the next update. The AI can choose another direction later."
            : targetError);
    lookoutDirectionGroup_->setToolTip(facingError);
    lookoutDirectionGroup_->show();
}
void EditorWindow::editLookoutDirection(LookoutDirectionEdit edit)
{
    auto field = edit == LookoutDirectionEdit::Facing ? lookoutFacing_ : lookoutTurnTarget_;
    if (updatingInspector_ || !map_ || selectedSlot_ <= 0 || !field->isEnabled() ||
        !commitPropertyInputs())
        return;
    try
    {
        document_.setLookoutDirection(selectedSlot_, field->currentData().toInt(), edit);
    }
    catch (const std::exception &error)
    {
        updateLookoutDirectionEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
    }
}
void EditorWindow::updateTurretAimEditor()
{
    turretAimGroup_->hide();
    if (!map_ || selectedSlot_ <= 0)
        return;
    const auto &source = map_->objects[selectedSlot_].disk;
    if (source.objectClass != 81)
        return;
    const bool hasAim = source.destinationX || source.destinationY;
    turretAimTile_->setText(
        hasAim ? QString("(%1, %2)").arg(source.destinationX).arg(source.destinationY)
               : "No target tile");
    const int dx = int(source.destinationX) - source.tileX;
    const int dy = int(source.destinationY) - source.tileY;
    if (hasAim && (dx < -32 || dx > 31 || dy < -32 || dy > 31))
        turretAimTile_->setText(turretAimTile_->text() +
                                "\nOutside native aiming range. Pick a nearer tile or clear aim.");
    const bool enabled = !source.activity && !source.insideBuildingPointer &&
                         !(qFromLittleEndian(source.flags) & 0x1001000);
    turretAimPick_->setEnabled(enabled);
    turretAimClear_->setEnabled(enabled && (hasAim || source.targetPointer));
    turretAimGroup_->setToolTip(enabled ? QString{}
                                        : "Aim editing is unavailable in this saved phase.");
    turretAimGroup_->show();
}
void EditorWindow::updateFirebombEditor()
{
    firebombGroup_->hide();
    if (!map_ || selectedSlot_ < 1 || map_->objects[selectedSlot_].disk.objectClass != 67)
        return;
    const auto &o = map_->objects[selectedSlot_].disk;
    QSignalBlocker number(firebombReload_), slider(firebombReloadSlider_);
    firebombStatus_->setText(o.activity == 58        ? "Firing"
                             : o.activity            ? "Unsupported saved phase"
                             : o.timer               ? "Reloading"
                             : o.linkedObjectPointer ? "Ready"
                                                     : "Ready · no linked fireball");
    firebombReload_->setValue(o.timer);
    firebombReloadSlider_->setValue(o.timer);
    const auto error = firebombReloadError(*map_, selectedSlot_);
    firebombReload_->setEnabled(error.isEmpty());
    firebombReloadSlider_->setEnabled(error.isEmpty());
    auto form = static_cast<QFormLayout *>(firebombGroup_->layout());
    form->setRowVisible(firebombReload_, !o.activity);
    form->setRowVisible(firebombReloadSlider_, !o.activity);
    firebombGroup_->setToolTip(error);
    firebombGroup_->show();
}
bool EditorWindow::editFirebombReload()
{
    if (updatingInspector_ || !map_ || selectedSlot_ < 1 || firebombGroup_->isHidden() ||
        !firebombReload_->isEnabled())
        return true;
    if (!commitScriptInputs())
        return false;
    try
    {
        document_.setFirebombReload(selectedSlot_, firebombReload_->value());
        return true;
    }
    catch (const std::exception &error)
    {
        updateFirebombEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
        return false;
    }
}
void EditorWindow::updateObjectCountdownEditor()
{
    objectCountdownGroup_->hide();
    if (!map_ || selectedSlot_ < 0)
        return;
    const auto &object = map_->objects[selectedSlot_].disk;
    const auto spec = objectCountdownSpec(object.objectClass);
    if (!spec || ((object.objectClass == 55 || object.objectClass == 56) && object.activity != 91))
        return;
    QSignalBlocker numberBlock(objectCountdown_), sliderBlock(objectCountdownSlider_);
    objectCountdownGroup_->setTitle(QString::fromLatin1(spec->title));
    objectCountdownGroup_->setToolTip(QString::fromLatin1(spec->description));
    setInspectorHelp(static_cast<QFormLayout *>(objectCountdownGroup_->layout()), objectCountdown_,
                     QString::fromLatin1(spec->description));
    objectCountdownSlider_->setToolTip(objectCountdown_->toolTip());
    objectCountdown_->setSpecialValueText(object.objectClass == 221  ? "Off"
                                          : object.objectClass == 81 ? "Ready"
                                                                     : QString{});
    objectCountdown_->setRange(spec->minimum, spec->maximum);
    objectCountdownSlider_->setRange(spec->minimum, spec->maximum);
    const auto error = objectCountdownEditError(object);
    objectCountdown_->setEnabled(error.isEmpty());
    objectCountdownSlider_->setEnabled(error.isEmpty());
    objectCountdown_->setValue(objectCountdownRemaining(object));
    objectCountdownSlider_->setValue(objectCountdownRemaining(object));
    if (!error.isEmpty())
        objectCountdownGroup_->setToolTip(error);
    objectCountdownGroup_->show();
}
bool EditorWindow::editObjectCountdown()
{
    if (updatingInspector_ || !map_ || selectedSlot_ < 0 || !objectCountdownGroup_->isVisible() ||
        !objectCountdown_->isEnabled())
        return true;
    if (!commitScriptInputs())
        return false;
    try
    {
        document_.setObjectCountdown(selectedSlot_, objectCountdown_->value());
        return true;
    }
    catch (const std::exception &error)
    {
        updateObjectCountdownEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
        return false;
    }
}
void EditorWindow::updateGrowthEditor()
{
    growthGroup_->hide();
    if (!map_ || selectedSlot_ < 0)
        return;
    const auto &object = map_->objects[selectedSlot_].disk;
    const int target = growthTargetClass(object.objectClass);
    if (target < 0)
        return;
    QSignalBlocker block(growthCountdown_);
    growthCountdown_->setValue(growthUpdatesRemaining(object));
    growthTarget_->setText(classes_[QString::number(target)].toObject()["label"].toString(
        QString("Class %1").arg(target)));
    static_cast<QFormLayout *>(growthGroup_->layout())
        ->setRowVisible(growthPose_, object.objectClass != 134);
    growthPose_->setText(object.frame == 0   ? "Early stage"
                         : object.frame == 1 ? "Late stage"
                                             : QString("Stored pose %1").arg(object.frame));
    const auto error = growthTimerEditError(object);
    growthCountdown_->setEnabled(error.isEmpty());
    growthGroup_->setToolTip(error);
    growthGroup_->show();
}
bool EditorWindow::editGrowthCountdown()
{
    if (updatingInspector_ || !map_ || selectedSlot_ < 0 || !growthGroup_->isVisible() ||
        !growthCountdown_->isEnabled())
        return true;
    if (!commitScriptInputs())
        return false;
    try
    {
        document_.setGrowthTimer(selectedSlot_, growthCountdown_->value());
        return true;
    }
    catch (const std::exception &error)
    {
        updateGrowthEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
        return false;
    }
}
void EditorWindow::updateAnimalProductionEditor()
{
    animalProductionGroup_->hide();
    if (!map_ || selectedSlot_ < 0)
        return;
    const auto &object = map_->objects[selectedSlot_].disk;
    if (object.objectClass != 110 && object.objectClass != 111)
        return;
    QSignalBlocker modeBlock(animalProductionMode_), countdownBlock(animalProductionCountdown_);
    animalProductionGroup_->setTitle(object.objectClass == 110 ? "Milk production"
                                                               : "Egg production");
    animalProductionMode_->clear();
    animalProductionMode_->addItem(object.objectClass == 110 ? "Milk available" : "Egg ready",
                                   int(AnimalProductionMode::Ready));
    animalProductionMode_->addItem(object.objectClass == 110 ? "Recovering" : "Producing next egg",
                                   int(AnimalProductionMode::Recovering));
    if (object.objectClass == 111)
        animalProductionMode_->addItem("No egg (timer stopped)", int(AnimalProductionMode::Paused));
    const auto mode = animalProductionMode(object);
    animalProductionMode_->setCurrentIndex(animalProductionMode_->findData(int(mode)));
    animalProductionCountdown_->setValue(object.timer ? object.timer : 1);
    static_cast<QFormLayout *>(animalProductionGroup_->layout())
        ->setRowVisible(animalProductionCountdown_, mode == AnimalProductionMode::Recovering);
    const auto error = animalProductionEditError(object);
    animalProductionMode_->setEnabled(error.isEmpty());
    animalProductionCountdown_->setEnabled(error.isEmpty());
    auto productionFields = static_cast<QFormLayout *>(animalProductionGroup_->layout());
    setInspectorHelp(productionFields, animalProductionMode_,
                     object.objectClass == 110
                         ? "Milk available lets a resident milk this cow. Recovering delays "
                           "availability; normal milking starts a 15-slow-update cooldown. Editing "
                           "availability does not assign a milker or change movement orders."
                         : "Egg ready makes an egg available for collection. Collection normally "
                           "starts a 20-slow-update countdown. No egg (timer stopped) does not "
                           "produce another egg until production is resumed.");
    setInspectorHelp(productionFields, animalProductionCountdown_,
                     object.objectClass == 110
                         ? "Remaining slow updates until milk becomes available again."
                         : "Remaining slow updates until the next egg is ready for collection.");
    animalProductionHint_->setText(
        !error.isEmpty() ? error
        : object.objectClass == 110
            ? "Milking starts a 15-slow-update cooldown. Availability edits only this timer; it "
              "does not end milking or assign a resident."
            : "Collection starts a 20-slow-update countdown. Ready includes a visible egg; a "
              "stopped timer with no egg does not produce another egg.");
    animalProductionGroup_->show();
}
bool EditorWindow::editAnimalProductionCountdown()
{
    if (updatingInspector_ || !map_ || selectedSlot_ < 0 || !animalProductionGroup_->isVisible() ||
        !animalProductionCountdown_->isEnabled() ||
        animalProductionMode_->currentData().toInt() != int(AnimalProductionMode::Recovering))
        return true;
    if (!commitScriptInputs())
        return false;
    try
    {
        document_.setAnimalProduction(selectedSlot_, AnimalProductionMode::Recovering,
                                      animalProductionCountdown_->value());
        return true;
    }
    catch (const std::exception &error)
    {
        updateAnimalProductionEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
        return false;
    }
}
void EditorWindow::updateCorpseAppearanceEditor()
{
    if (!map_ || selectedSlot_ <= 0 || map_->objects[selectedSlot_].disk.objectClass != 58)
    {
        corpseAppearanceGroup_->hide();
        return;
    }
    const auto object = map_->loadedObjectDisk(selectedSlot_);
    QSignalBlocker blocker(corpseAppearanceChoice_);
    corpseAppearanceChoice_->clear();
    for (int i = 0; i < int(corpseAppearances.size()); ++i)
        corpseAppearanceChoice_->addItem(QString::fromLatin1(corpseAppearances[size_t(i)].label),
                                         i);
    const int current = corpseAppearanceIndex(object.activity, object.state);
    if (current < 0)
        corpseAppearanceChoice_->addItem(
            QString("Saved activity %1 / state %2").arg(object.activity).arg(object.state), -1);
    corpseAppearanceChoice_->setCurrentIndex(corpseAppearanceChoice_->findData(current));
    const auto error = corpseAppearanceEditError(object);
    corpseAppearanceChoice_->setEnabled(error.isEmpty());
    corpseAppearanceHint_->setText(
        error.isEmpty() ? "Animation progress, decay timer, disease and transport links are "
                          "preserved. This does not restart the death animation."
                        : error);
    corpseAppearanceGroup_->show();
}
void EditorWindow::updateMovementEditor()
{
    view_->setUnitRoute({});
    view_->setTurretAim();
    view_->setOrderTarget(-1, {});
    if (map_ && selectedSlot_ > 0 && map_->objects[selectedSlot_].disk.objectClass == 81)
    {
        movementGroup_->hide();
        const auto &source = map_->objects[selectedSlot_].disk;
        if (source.destinationX || source.destinationY)
            view_->setTurretAim(QPoint(source.destinationX, source.destinationY),
                                map_->loadedObjectPosition(selectedSlot_),
                                qFromLittleEndian(source.positionZ) / 65536.);
        return;
    }
    if (map_ && selectedSlot_ > 0 && map_->objects[selectedSlot_].disk.objectClass == 67)
    {
        movementGroup_->hide();
        const auto pointer = qFromLittleEndian(map_->objects[selectedSlot_].disk.targetPointer);
        const auto base = qFromLittleEndian(map_->objectArray.savedBase);
        if (pointer >= base && (pointer - base) % sizeof(bb::MapObjectDisk) == 0)
        {
            const auto target = (pointer - base) / sizeof(bb::MapObjectDisk);
            if (target > 0 && target < map_->objects.size() && map_->objects[target].present)
                view_->setOrderTarget(int(target), "Attack");
        }
        return;
    }
    if (!map_ || selectedSlot_ <= 0 ||
        (map_->objects[selectedSlot_].disk.objectClass != 103 &&
         map_->objects[selectedSlot_].disk.objectClass != 104))
    {
        movementGroup_->hide();
        return;
    }
    const auto &unit = map_->objects[selectedSlot_].disk;
    const auto error = map_->stopUnitMovementError(selectedSlot_);
    const auto orderError = map_->unitMovementOrderError(selectedSlot_);
    moveTo_->setEnabled(orderError.isEmpty());
    moveTo_->setToolTip(orderError);
    holdAfterMove_->setEnabled(unit.owner != 4 && unitJobAllowed(unit.unitType, 22));
    holdAfterMove_->setVisible(holdAfterMove_->isEnabled());
    const auto route = map_->savedUnitMovementRoute(selectedSlot_);
    view_->setUnitRoute(route, map_->loadedObjectPosition(selectedSlot_),
                        qFromLittleEndian(unit.positionZ) / 65536.);
    stopMovement_->setEnabled(error.isEmpty() &&
                              (unit.going || unit.action || unit.goingToPointer || unit.velocityX ||
                               unit.velocityY || unit.targetVelocityX || unit.targetVelocityY ||
                               unit.actionTargetPointer));
    movementHint_->setText(
        unit.going ? QString("Destination (%1, %2). Cyan line shows the remaining route. Move to "
                             "changes the goal; Stop movement cancels travel.")
                         .arg(unit.goalX)
                         .arg(unit.goalY)
                   : "Drag the small arrow beside the selected resident onto a tile or building, "
                     "then release to assign an order. Move to also starts destination picking. "
                     "Hold position applies to ground movement only.");
    if (!orderError.isEmpty())
        movementHint_->setText(orderError);
    else if (unit.activity)
        movementHint_->setText("Move to interrupts the current activity and replaces its order. "
                               "Existing cargo is kept. Pick a destination to preview the route.");
    if (unit.activity == 7 && orderError.isEmpty())
        movementHint_->setText("Move to interrupts this attack. The unit first snaps to its saved "
                               "attack position, then follows the new route.");
    if (!holdAfterMove_->isEnabled() && orderError.isEmpty())
        movementHint_->setText(movementHint_->text() +
                               " This unit keeps its assigned job and active AI.");
    if (unit.insideBuildingPointer && orderError.isEmpty() &&
        (qFromLittleEndian(map_->rows[unit.tileY].tiles[unit.tileX].flags) & 0x100000))
        movementHint_->setText("Currently inside a building. " + movementHint_->text());
    stopMovement_->setToolTip(error);
    quint32 pointer = qFromLittleEndian(unit.goingToPointer);
    QString action;
    if (!pointer && qFromLittleEndian(unit.targetPointer))
    {
        pointer = qFromLittleEndian(unit.targetPointer);
        action = "Attack";
    }
    if (!pointer && unit.action)
        pointer = qFromLittleEndian(unit.actionTargetPointer);
    if (!pointer && unit.activity)
        pointer = qFromLittleEndian(unit.workObjectPointer ? unit.workObjectPointer
                                                           : unit.reachedObjectPointer);
    const quint32 base = qFromLittleEndian(map_->objectArray.savedBase);
    if (pointer >= base && (pointer - base) % sizeof(bb::MapObjectDisk) == 0)
    {
        const auto target = size_t((pointer - base) / sizeof(bb::MapObjectDisk));
        if (target > 0 && target < map_->objects.size() && map_->objects[target].present)
        {
            const auto &object = map_->objects[target].disk;
            if (action.isEmpty())
            {
                switch (unit.action)
                {
                case 2:
                    action = trainingOrderLabel(unit, object);
                    if (action.isEmpty())
                        action = "Work / train";
                    break;
                case 3:
                    action = "Meet spouse";
                    break;
                case 6:
                    action = "Lead cow";
                    break;
                case 7:
                    action = object.objectClass == 70 ? "Reload" : "Build";
                    break;
                case 8:
                    action = "Consume";
                    break;
                case 9:
                    action = object.objectClass == 214 ? "Rejuvenate" : "Pick up / activate";
                    break;
                case 10:
                    action = "Release cow";
                    break;
                case 11:
                    action = "Attend wedding";
                    break;
                case 12:
                    action = "Heal";
                    break;
                case 13:
                    action = "Preach";
                    break;
                case 14:
                    action = "Repair";
                    break;
                case 15:
                    action = "Demolish";
                    break;
                case 16:
                    action = unitJobAllowed(unit.unitType, int(UnitJob::Military)) ? "Guard"
                                                                                   : "Approach";
                    break;
                case 17:
                    action = "Arrest";
                    break;
                default:
                    action = "Visit / use";
                    break;
                }
                if (object.objectClass == 78)
                    action = "Harvest wheat";
                if (object.objectClass == 79)
                    action = "Harvest apples";
                if (object.objectClass == 143)
                    action = "Rest by campfire";
                if (object.objectClass == 144)
                    action = object.water == 3 && !object.state ? "Drink" : "Visit spring";
                if ((object.objectClass == 114 || object.objectClass == 115 ||
                     object.objectClass == 116) &&
                    (unit.action == 7 || unit.activity == 9 || unit.activity == 10 ||
                     unit.activity == 11))
                    action = "Build";
                const bool buildingWork = unit.activity == 116 || unit.activity == 117 ||
                                          unit.action == 14 || unit.action == 15;
                if (unit.activity == 116)
                    action = "Repair";
                if (unit.activity == 117)
                    action = "Demolish";
                if (!buildingWork && object.objectClass == 53 && unit.carriedResource == 6)
                    action = "Deliver grain";
                if (!buildingWork && object.objectClass == 54 && unit.carriedResource == 10)
                    action = "Deliver apples";
                if (!buildingWork && object.objectClass == 51 && unit.carriedResource == 19)
                    action = "Deliver milk";
                if (unit.action == 16)
                    action = unitJobAllowed(unit.unitType, int(UnitJob::Military)) ? "Guard"
                                                                                   : "Approach";
            }
            view_->setOrderTarget(int(target), action);
        }
    }
    const auto combatPointer = qFromLittleEndian(unit.targetPointer);
    if (combatPointer && action != "Attack" && combatPointer >= base &&
        (combatPointer - base) % sizeof(bb::MapObjectDisk) == 0)
    {
        const auto combatSlot = (combatPointer - base) / sizeof(bb::MapObjectDisk);
        if (combatSlot > 0 && combatSlot < map_->objects.size() &&
            map_->objects[combatSlot].present)
            view_->setAdditionalCombatTarget(int(combatSlot));
    }
    movementGroup_->show();
}
bool EditorWindow::editResourceCargo(ResourceCargo cargo)
{
    if (!commitPropertyInputs() || selectedSlot_ < 0)
        return false;
    try
    {
        document_.setResourceCargo(selectedSlot_, cargo);
        statusBar()->showMessage("Resource cargo updated. Ctrl+Z: Undo.", 5000);
        return true;
    }
    catch (const std::exception &error)
    {
        updateResourceCargoEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
        return false;
    }
}
void EditorWindow::updateHeldItemEditor()
{
    QSignalBlocker blocker(heldItemChoice_);
    heldItemChoice_->clear();
    if (!map_ || selectedSlot_ < 0 ||
        (map_->objects[selectedSlot_].disk.objectClass != 103 &&
         map_->objects[selectedSlot_].disk.objectClass != 104))
    {
        heldItemGroup_->hide();
        return;
    }
    const int current = map_->heldItemSlot(selectedSlot_);
    heldItemChoice_->addItem("No held item", 0);
    for (int slot = 1; slot < int(map_->objects.size()); ++slot)
    {
        const auto &entry = map_->objects[size_t(slot)];
        if (entry.present && qFromLittleEndian(entry.disk.inUse) &&
            isHeldArtifactClass(entry.disk.objectClass) &&
            (slot == current || !(qFromLittleEndian(entry.disk.flags) & 0x1000000)))
            heldItemChoice_->addItem(objectThumbnail(entry.disk.objectClass, 0, entry.disk.frame,
                                                     entry.disk.playerColor),
                                     objectName(slot), slot);
    }
    if (heldItemChoice_->findData(current) < 0)
        heldItemChoice_->addItem("Unavailable saved held item", current);
    heldItemChoice_->setCurrentIndex(heldItemChoice_->findData(current));
    dropHeldItem_->setEnabled(current > 0);
    heldItemGroup_->show();
}
bool EditorWindow::editHeldItem(int slot)
{
    if (!commitPropertyInputs() || selectedSlot_ < 0)
        return false;
    try
    {
        document_.setHeldItem(selectedSlot_, slot);
        statusBar()->showMessage(slot ? "Held artifact assigned. Ctrl+Z: Undo."
                                      : "Artifact dropped. Ctrl+Z: Undo.",
                                 5000);
        return true;
    }
    catch (const std::exception &error)
    {
        updateHeldItemEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
        return false;
    }
}
void EditorWindow::updateWorkOrders()
{
    if (!map_ || selectedSlot_ <= 0 || map_->objects[selectedSlot_].disk.objectClass != 103)
    {
        workOrdersGroup_->hide();
        return;
    }
    const int slot = selectedSlot_;
    const auto &object = map_->objects[slot].disk;
    const auto gatherError = map_->gatheringOrderError(slot);
    const auto cowError = map_->cowOrderError(slot);
    if (auto model = qobject_cast<QStandardItemModel *>(workOrderChoice_->model()))
        for (int i = 0; i < model->rowCount(); ++i)
        {
            const auto kind = InspectorPickKind(workOrderChoice_->itemData(i).toInt());
            const bool cow =
                kind == InspectorPickKind::CowFollow || kind == InspectorPickKind::CowRelease;
            model->item(i)->setEnabled((cow ? cowError : gatherError).isEmpty());
        }
    const auto kind = InspectorPickKind(workOrderChoice_->currentData().toInt());
    const bool cow = kind == InspectorPickKind::CowFollow || kind == InspectorPickKind::CowRelease;
    const auto error = cow ? cowError : gatherError;
    pickWorkTarget_->setEnabled(error.isEmpty());
    pickWorkTarget_->setToolTip(error);
    workOrdersHint_->setText(
        error.isEmpty()
            ? "Choose an order and pick its target on the map. The order runs after loading "
              "the mission; the assigned job is kept."
            : error);
    const quint32 target = qFromLittleEndian(object.actionTargetPointer);
    const quint32 base = qFromLittleEndian(map_->objectArray.savedBase);
    const quint64 index = target >= base ? quint64(target - base) / sizeof(bb::MapObjectDisk) : 0;
    if (target >= base && (target - base) % sizeof(bb::MapObjectDisk) == 0 && index > 0 &&
        index < map_->objects.size() && map_->objects[index].present &&
        map_->objects[index].disk.objectClass == 78)
    {
        if (object.activity == 6)
            workOrdersHint_->setText("Harvesting " + objectName(int(index)) +
                                     ". Grain is delivered after harvesting if the assigned "
                                     "job allows it and a bakery is available.");
        else if (object.action == 5 && object.goingToPointer)
            workOrdersHint_->setText("Harvest order: " + objectName(int(index)) +
                                     ". The cyan line shows the saved route. Harvesting starts "
                                     "on arrival in the game.");
    }
    if (target >= base && (target - base) % sizeof(bb::MapObjectDisk) == 0 && index > 0 &&
        index < map_->objects.size() && map_->objects[index].present &&
        map_->objects[index].disk.objectClass == 79 && object.action == 5 && object.goingToPointer)
        workOrdersHint_->setText("Apple harvest order: " + objectName(int(index)) +
                                 ". The cyan line shows the saved route. Apples are delivered "
                                 "to a brewery after gathering.");
    if (object.activity == 5 && object.carriedResource == 10)
        workOrdersHint_->setText(
            "Gathering apples. The consumed tree has been removed; the game creates its "
            "regrowth object when gathering finishes. Delivery needs a brewery and active AI.");
    if (target >= base && (target - base) % sizeof(bb::MapObjectDisk) == 0 && index > 0 &&
        index < map_->objects.size() && map_->objects[index].present &&
        map_->objects[index].disk.objectClass == 110 && object.goingToPointer &&
        (object.action == 6 || object.action == 10))
        workOrdersHint_->setText(
            (object.action == 6 ? "Lead cow order: " : "Release cow order: ") +
            objectName(int(index)) +
            ". The resident approaches the cow after loading; the assigned job is kept.");
    workOrdersGroup_->show();
}
void EditorWindow::updateCombatEditor()
{
    QSignalBlocker blocker(combatTarget_);
    combatTarget_->clear();
    if (!map_ || selectedSlot_ < 0 ||
        (map_->objects[selectedSlot_].disk.objectClass != 103 &&
         map_->objects[selectedSlot_].disk.objectClass != 104 &&
         map_->objects[selectedSlot_].disk.objectClass != 67))
    {
        combatGroup_->hide();
        return;
    }
    const auto &source = map_->objects[selectedSlot_].disk;
    combatGroup_->setTitle(source.objectClass == 67 ? "Firing target" : "Combat");
    combatTarget_->setToolTip(
        source.objectClass == 67
            ? "Physical target for the next shot. Reload and the current "
              "firing phase are preserved. "
              "Already launched fireballs keep their trajectories."
            : "Saved combat target, using the original SetTarget transition. "
              "Does not cancel the saved movement or object action. The game handles pursuit "
              "and attack animations.");
    const quint32 pointer = qFromLittleEndian(source.targetPointer);
    const quint32 base = qFromLittleEndian(map_->objectArray.savedBase);
    int current = 0;
    if (pointer)
        current = pointer >= base && (pointer - base) % sizeof(bb::MapObjectDisk) == 0 &&
                          (pointer - base) / sizeof(bb::MapObjectDisk) < map_->objects.size()
                      ? int((pointer - base) / sizeof(bb::MapObjectDisk))
                      : -1;
    combatTarget_->addItem("No combat target", 0);
    for (int i = 1; i < int(map_->objects.size()); ++i)
    {
        const auto &entry = map_->objects[i];
        if (i != selectedSlot_ && entry.present && qFromLittleEndian(entry.disk.inUse) &&
            !(qFromLittleEndian(entry.disk.flags) & 0x1000) &&
            qFromLittleEndian(entry.disk.health) > 0 &&
            qFromLittleEndian(entry.disk.maximumHealth) > 0)
            combatTarget_->addItem(objectName(i), i);
    }
    if (combatTarget_->findData(current) < 0)
        combatTarget_->addItem(current < 0 ? "Invalid saved combat target"
                                           : QString("#%1 · unavailable saved target").arg(current),
                               current);
    combatTarget_->setCurrentIndex(combatTarget_->findData(current));
    if (!source.attackStyle)
        if (auto model = qobject_cast<QStandardItemModel *>(combatTarget_->model()))
            for (int i = 1; i < model->rowCount(); ++i)
                model->item(i)->setEnabled(false);
    pickCombatTarget_->setEnabled(source.attackStyle && source.activity != 115);
    combatTarget_->setEnabled(source.activity != 115);
    combatGroup_->show();
}
bool EditorWindow::editCombatTarget(int slot)
{
    if (!commitPropertyInputs() || selectedSlot_ < 0)
        return false;
    try
    {
        document_.setCombatTarget(selectedSlot_, slot);
        statusBar()->showMessage(
            slot ? QString("Combat target set to #%1.").arg(slot) : "Combat target cleared.", 5000);
        return true;
    }
    catch (const std::exception &error)
    {
        updateCombatEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
        return false;
    }
}
void EditorWindow::startCombatPick()
{
    startInspectorTargetPick(InspectorPickKind::Combat);
}
void EditorWindow::startInspectorTargetPick(InspectorPickKind kind)
{
    const bool generator = kind == InspectorPickKind::Generator;
    const bool held = kind == InspectorPickKind::HeldItem;
    const bool launcher = kind == InspectorPickKind::TrapLauncher;
    const bool wheat = kind == InspectorPickKind::Wheat;
    const bool apples = kind == InspectorPickKind::Apples;
    const bool cow = kind == InspectorPickKind::CowFollow || kind == InspectorPickKind::CowRelease;
    const bool follow = kind == InspectorPickKind::CowFollow;
    if (inspectorPickSlot_ >= 0 && inspectorPickKind_ == kind)
    {
        cancelObjectPick();
        return;
    }
    if (!commitPropertyInputs() || selectedSlot_ < 0)
        return;
    cancelObjectPick();
    selectAction_->setChecked(true);
    inspectorPickSlot_ = selectedSlot_;
    inspectorPickKind_ = kind;
    pickButton_ = (cow || apples || wheat) ? pickWorkTarget_
                  : launcher               ? pickTrapLauncher_
                  : held                   ? pickHeldItem_
                  : generator              ? pickGeneratorTarget_
                                           : pickCombatTarget_;
    pickButton_->setCheckable(true);
    pickButton_->setChecked(true);
    pickButton_->setText("Picking… · Esc");
    view_->setObjectPickValidator(
        [this, source = selectedSlot_, generator, held, wheat, apples, cow, follow,
         launcher](int target)
        {
            try
            {
                if (!document_.map())
                    return QString("Open a mission first");
                if (cow || apples || wheat)
                {
                    view_->setOrderTarget(-1, {});
                    view_->setUnitRoute({});
                }
                auto candidate = *document_.map();
                if (cow)
                    candidate.orderCowFollow(source, target, follow);
                else if (apples)
                    candidate.orderAppleHarvest(source, target);
                else if (wheat)
                    candidate.orderWheatHarvest(source, target);
                else if (launcher)
                    candidate.setTrapLauncher(source, target);
                else if (held)
                    candidate.setHeldItem(source, target);
                else if (generator)
                {
                    auto orders = candidate.generatorOrders(source);
                    if (!orders)
                        return QString("Select a generator first");
                    orders->targetSlot = target;
                    candidate.setGeneratorOrders(source, *orders);
                }
                else
                    changeCombatTarget(candidate, source, target);
                if (cow || apples || wheat)
                {
                    const auto &actor = candidate.objects[source].disk;
                    view_->setUnitRoute(candidate.savedUnitMovementRoute(source),
                                        candidate.loadedObjectPosition(source),
                                        qFromLittleEndian(actor.positionZ) / 65536.);
                    view_->setOrderTarget(target, workOrderChoice_->currentText());
                }
                return QString{};
            }
            catch (const std::exception &error)
            {
                return QString::fromUtf8(error.what());
            }
        });
    view_->setObjectPicking(true);
    cancelPickShortcut_->setEnabled(true);
    view_->setFocus();
    statusBar()->showMessage(cow        ? (follow ? "Pick a cow to lead. Esc cancels."
                                                  : "Pick a following cow to release. Esc cancels.")
                             : apples   ? "Pick an apple tree. Esc or right click cancels."
                             : wheat    ? "Pick ripe wheat. Esc or right click cancels."
                             : launcher ? "Pick a bolt-trap launcher. Esc or right click cancels."
                             : held     ? "Pick a carried artifact. Esc or right click cancels."
                             : generator
                                 ? "Pick a target for generated units. Esc or right click cancels."
                                 : "Pick a combat target. Esc or right click cancels.");
}
void EditorWindow::updateObjectLinks()
{
    objectLinksTree_->clear();
    if (!map_ || selectedSlot_ < 0)
    {
        objectLinksGroup_->hide();
        return;
    }
    const auto orders = incomingOrders(*map_, selectedSlot_);
    incomingOrdersList_->clear();
    for (const auto &order : orders)
    {
        auto row = new QListWidgetItem(order.action + " · " + objectName(order.source),
                                       incomingOrdersList_);
        row->setData(Qt::UserRole, order.source);
        row->setToolTip(row->text() + "\nDouble-click to locate this source.");
    }
    incomingOrdersGroup_->setTitle(QString("Targeted by (%1)").arg(orders.size()));
    incomingOrdersGroup_->setVisible(!orders.isEmpty());
    view_->setIncomingOrders(*map_, selectedSlot_, orders);
    const auto links = objectLinks(*map_, selectedSlot_);
    for (const auto &link : links)
    {
        const auto name = link.present ? objectName(*link.slot)
                          : link.slot  ? QString("#%1 · not present").arg(*link.slot)
                                       : "Invalid saved link";
        auto row = new QTreeWidgetItem(objectLinksTree_, {link.role, name});
        if (link.role == "Going to")
            row->setToolTip(0,
                            "Current travel destination; the active route leads to this object.");
        else if (link.role == "Home")
            row->setToolTip(0, "Assigned home or rest location. This does not mean the resident is "
                               "travelling there.");
        else if (link.role == "Reached object")
            row->setToolTip(0, "Last object reached. This link can remain after travel finishes.");
        else if (link.role == "Action target")
            row->setToolTip(
                0, "Target of an explicit saved order; travel and arrival are tracked separately.");
        if (link.present)
        {
            row->setData(0, Qt::UserRole, *link.slot);
            row->setToolTip(1, "Double-click or press Enter to locate this object on the map.");
            row->setForeground(1, palette().link());
        }
        else
        {
            row->setForeground(1, QColor("#bd6666"));
            row->setToolTip(1, "The saved reference does not point to a present object.");
        }
    }
    objectLinksHint_->setText(
        links.isEmpty() ? "No saved object links."
                        : "Saved links (read-only). Double-click an object to locate it.");
    objectLinksTree_->setVisible(!links.isEmpty());
    objectLinksGroup_->show();
}
void EditorWindow::followObjectLink(QTreeWidgetItem *item)
{
    if (!item || !item->data(0, Qt::UserRole).isValid())
        return;
    const int slot = item->data(0, Qt::UserRole).toInt();
    if (!commitPropertyInputs())
        return;
    const auto map = document_.map();
    if (!map || slot <= 0 || slot >= int(map->objects.size()) || !map->objects[slot].present)
    {
        statusBar()->showMessage("The linked object is no longer present.", 5000);
        return;
    }
    cancelObjectPick();
    selectAction_->setChecked(true);
    if (view_->transform().m11() < .5)
        view_->setZoom(.7);
    view_->selectObject(slot);
    view_->setFocus();
    statusBar()->showMessage(QString("Located linked object #%1.").arg(slot), 4000);
}
void EditorWindow::updateScriptReferences()
{
    scriptReferences_->clear();
    if (!map_ || selectedSlot_ < 0)
    {
        referencesHint_->clear();
        scriptReferences_->hide();
        return;
    }
    const auto references = scriptObjectReferences(map_->scripts);
    for (const auto &reference : references.locations)
    {
        if (reference.slot != selectedSlot_)
            continue;
        auto item = new QListWidgetItem(QString("Chain %1 · Block %2 · %3 %4")
                                            .arg(reference.chain)
                                            .arg(reference.block)
                                            .arg(reference.condition ? "Condition" : "Command")
                                            .arg(reference.index + 1),
                                        scriptReferences_);
        item->setData(Qt::UserRole, reference.chain);
        item->setData(Qt::UserRole + 1, reference.block);
        item->setData(Qt::UserRole + 2, reference.condition);
        item->setData(Qt::UserRole + 3, reference.index);
        item->setToolTip(reference.description() + "\nDouble-click to open.");
    }
    auto text = QString("Script references: %1").arg(scriptReferences_->count());
    if (!references.unverified.isEmpty())
        text += "\nSome script packets could not be checked: " + references.unverified;
    referencesHint_->setText(text);
    scriptReferences_->setVisible(scriptReferences_->count() > 0);
}
void EditorWindow::openScriptReference(ScriptObjectReference reference)
{
    if (!commitPropertyInputs())
        return;
    if (!document_.map() ||
        !scriptObjectReferences(document_.map()->scripts).locations.contains(reference))
    {
        statusBar()->showMessage("The script reference changed. Select it again.", 6000);
        return;
    }
    showScripts();
    scriptPanel_->focusReference(reference);
}
void EditorWindow::startObjectPick(bb::Choice *field)
{
    QPointer<bb::Choice> target = field;
    if (!commitPropertyInputs() || !target)
        return;
    if (pickTarget_ == target)
    {
        cancelObjectPick();
        return;
    }
    cancelObjectPick();
    selectAction_->setChecked(true);
    pickTarget_ = target;
    for (auto button : target->parentWidget()->findChildren<QPushButton *>())
        if (button->objectName().startsWith("pickMapObject:"))
        {
            pickButton_ = button;
            button->setCheckable(true);
            button->setChecked(true);
            button->setText("Picking… · Esc");
            break;
        }
    pickTargetDestroyed_ = connect(target, &QObject::destroyed, this,
                                   [this]
                                   {
                                       if (pickTarget_.isNull())
                                           cancelObjectPick();
                                   });
    view_->setObjectPicking(true);
    cancelPickShortcut_->setEnabled(true);
    view_->setFocus();
    statusBar()->showMessage("Pick an object on the map. Escape cancels.");
}
void EditorWindow::cancelObjectPick()
{
    const bool movementPicking = movementOrderSlot_ > 0;
    const bool workPicking =
        inspectorPickSlot_ >= 0 && (inspectorPickKind_ == InspectorPickKind::Wheat ||
                                    inspectorPickKind_ == InspectorPickKind::Apples ||
                                    inspectorPickKind_ == InspectorPickKind::CowFollow ||
                                    inspectorPickKind_ == InspectorPickKind::CowRelease);
    movementOrderSlot_ = -1;
    const bool active = cancelPickShortcut_->isEnabled();
    inspectorPickSlot_ = -1;
    inspectorPickKind_ = InspectorPickKind::Combat;
    disconnect(pickTargetDestroyed_);
    pickTargetDestroyed_ = {};
    pickTarget_.clear();
    if (pickButton_)
    {
        pickButton_->setChecked(false);
        pickButton_->setText(pickButton_->objectName() == "pickMovementTarget" ? "Move to…"
                             : pickButton_->objectName() == "pickWorkTarget"
                                 ? "Choose target on map…"
                             : pickButton_->objectName() == "pickScriptTile" ? "Pick tile"
                             : pickButton_->objectName() == "pickTurretAim"  ? "Pick tile"
                                                                             : "Pick from map");
        pickButton_.clear();
    }
    tilePickForm_.clear();
    tilePickApply_ = {};
    view_->setTilePicking(false);
    cancelPickShortcut_->setEnabled(false);
    view_->setObjectPicking(false);
    if (movementPicking || workPicking)
        updateMovementEditor();
    if (active)
        statusBar()->showMessage("Map picking cancelled.", 4000);
}
void EditorWindow::startTilePick(QWidget *sourceForm, std::function<void(QPoint)> apply)
{
    QPointer<QWidget> form = sourceForm;
    if (!commitPropertyInputs() || !form || !apply)
        return;
    if (tilePickForm_ == form)
    {
        cancelObjectPick();
        return;
    }
    cancelObjectPick();
    selectAction_->setChecked(true);
    tilePickForm_ = form;
    pickButton_ = form->findChild<QPushButton *>("pickScriptTile");
    if (!pickButton_ && form == worldSettingsPanel_)
        pickButton_ = form->findChild<QPushButton *>("pickInitialView");
    if (!pickButton_ && form == movementGroup_)
        pickButton_ = moveTo_;
    if (!pickButton_ && form == turretAimGroup_)
        pickButton_ = turretAimPick_;
    if (pickButton_)
    {
        pickButton_->setCheckable(true);
        pickButton_->setChecked(true);
        pickButton_->setText("Picking… · Esc");
    }
    tilePickApply_ = std::move(apply);
    view_->setTilePicking(true);
    cancelPickShortcut_->setEnabled(true);
    view_->setFocus();
    statusBar()->showMessage(
        sourceForm == movementGroup_
            ? "Pick ground or an object. Alt: ground only; Ctrl: attack. Escape cancels."
            : "Pick a tile on the map. Escape cancels.");
}
void EditorWindow::completeTilePick(QPoint tile)
{
    if (tilePickForm_ == turretAimGroup_ && document_.map())
        try
        {
            auto candidate = *document_.map();
            changeTurretAim(candidate, inspectorPickSlot_, tile);
        }
        catch (const std::exception &error)
        {
            statusBar()->showMessage(QString::fromUtf8(error.what()), 6000);
            return;
        }
    const int source = movementOrderSlot_;
    const int target = view_->tilePickObject();
    const bool forceAttack = view_->tilePickForceAttack();
    if (tilePickForm_ == movementGroup_ && source > 0 && target > 0 && target != source &&
        document_.map())
    {
        try
        {
            auto candidate = *document_.map();
            candidate.orderContextualObject(source, target, forceAttack);
        }
        catch (const std::exception &error)
        {
            statusBar()->showMessage(QString::fromUtf8(error.what()), 6000);
            return; // Keep the picker active; never degrade an object order into movement.
        }
        cancelObjectPick();
        try
        {
            document_.orderContextualObject(source, target, forceAttack);
        }
        catch (const std::exception &error)
        {
            statusBar()->showMessage(QString::fromUtf8(error.what()), 6000);
        }
        return;
    }
    if (tilePickForm_ == movementGroup_ && source > 0 && document_.map())
        try
        {
            document_.map()->unitMovementRoute(source, tile);
        }
        catch (const std::exception &error)
        {
            statusBar()->showMessage(QString::fromUtf8(error.what()), 6000);
            return;
        }
    auto form = tilePickForm_;
    auto apply = tilePickApply_;
    cancelObjectPick();
    if (!form || !apply || !document_.map() || tile.x() < 0 || tile.y() < 0 ||
        tile.x() >= document_.map()->header.width || tile.y() >= document_.map()->header.height)
        return;
    bool active = form == worldSettingsPanel_ || form == movementGroup_ || form == turretAimGroup_;
    if (scriptPanel_)
        for (auto node : scriptPanel_->editor()->nodes)
            active |= node && node->form == form;
    if (!active)
        return;
    apply(tile);
    if (form == movementGroup_ && map_ && selectedSlot_ > 0)
    {
        const auto &unit = map_->objects[selectedSlot_].disk;
        view_->markTile({unit.goalX, unit.goalY});
    }
    else
        view_->markTile(tile);
    if (form)
        if (auto field = form->findChild<QLineEdit *>("Tile X"))
        {
            field->setFocus();
            field->selectAll();
        }
    statusBar()->showMessage(QString("Picked tile (%1, %2).").arg(tile.x()).arg(tile.y()), 4000);
}
void EditorWindow::completeObjectPick(int slot)
{
    if (inspectorPickSlot_ >= 0)
    {
        const int source = inspectorPickSlot_;
        const auto kind = inspectorPickKind_;
        const bool generator = kind == InspectorPickKind::Generator;
        cancelObjectPick();
        if (selectedSlot_ != source)
            return;
        if (kind == InspectorPickKind::CowFollow || kind == InspectorPickKind::CowRelease)
        {
            try
            {
                const bool follow = kind == InspectorPickKind::CowFollow;
                document_.orderCowFollow(source, slot, follow);
                const auto &unit = document_.map()->objects[source].disk;
                statusBar()->showMessage(
                    unit.goingToPointer
                        ? "Cow order saved. The resident approaches the cow after loading. Ctrl+Z: "
                          "Undo."
                        : "Cow order applied using the native arrival transition. Ctrl+Z: Undo.",
                    6000);
                pickWorkTarget_->setFocus();
            }
            catch (const std::exception &error)
            {
                statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
            }
        }
        else if (kind == InspectorPickKind::Apples)
        {
            try
            {
                document_.orderAppleHarvest(source, slot);
                pickWorkTarget_->setFocus();
                const auto &unit = document_.map()->objects[source].disk;
                statusBar()->showMessage(
                    unit.activity == 5 ? "Apple gathering started in the saved state. Ctrl+Z: Undo."
                    : unit.goingToPointer ? "Apple harvest order saved. The peasant approaches the "
                                            "tree after loading. Ctrl+Z: Undo."
                                          : "The game stopped the same-tile order: the tree was "
                                            "not a reached object. Ctrl+Z: Undo.",
                    8000);
            }
            catch (const std::exception &error)
            {
                statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
            }
        }
        else if (kind == InspectorPickKind::Wheat)
        {
            try
            {
                document_.orderWheatHarvest(source, slot);
                pickWorkTarget_->setFocus();
                const auto &unit = document_.map()->objects[source].disk;
                statusBar()->showMessage(
                    unit.activity == 6 ? "Harvest started in the saved state. Ctrl+Z: Undo."
                    : unit.goingToPointer
                        ? "Harvest order saved. The peasant approaches the wheat after loading. "
                          "Ctrl+Z: Undo."
                        : "The game stopped this same-tile order without starting harvest: the "
                          "wheat was not a reached object. Ctrl+Z: Undo.",
                    8000);
            }
            catch (const std::exception &error)
            {
                statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
            }
        }
        else if (kind == InspectorPickKind::TrapLauncher)
        {
            editTrapLauncher(slot);
            trapLauncher_->setFocus();
        }
        else if (kind == InspectorPickKind::HeldItem)
        {
            if (editHeldItem(slot))
                heldItemChoice_->setFocus();
        }
        else if (generator)
        {
            try
            {
                auto orders = document_.map()->generatorOrders(source);
                if (!orders)
                    return;
                orders->targetSlot = slot;
                document_.setGeneratorOrders(source, *orders);
                generatorTarget_->setFocus();
                statusBar()->showMessage(QString("Generated-unit target set to #%1.").arg(slot),
                                         4000);
            }
            catch (const std::exception &error)
            {
                statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
            }
        }
        else if (editCombatTarget(slot))
            combatTarget_->setFocus();
        return;
    }
    auto target = pickTarget_;
    cancelObjectPick();
    if (!target || !scriptPanel_ || !document_.map() || slot <= 0 ||
        slot >= int(document_.map()->objects.size()) || !document_.map()->objects[slot].present)
        return;
    bool active = false;
    for (auto node : scriptPanel_->editor()->nodes)
        active |= node && node->form && node->form->isAncestorOf(target);
    if (!active)
        return;
    target->lineEdit()->setText(QString::number(slot));
    target->lineEdit()->setModified(true);
    if (target->commit())
    {
        view_->selectObject(slot, false);
        if (target)
        {
            target->setFocus();
            target->lineEdit()->selectAll();
        }
        statusBar()->showMessage(QString("Picked object #%1.").arg(slot), 4000);
    }
}
bool EditorWindow::canPlaceSimilar(int slot) const
{
    if (!map_ || slot <= 0 || slot >= int(map_->objects.size()) || !map_->objects[slot].present)
        return false;
    const auto object = map_->loadedObjectDisk(slot);
    if ((object.objectClass == 83 && object.state > 6) ||
        (object.objectClass == 78 && object.activity > 3) ||
        (object.objectClass == 58 && corpseAppearanceIndex(object.activity, object.state) < 0) ||
        (object.objectClass == 160 && (object.activity < 84 || object.activity > 86)) ||
        object.owner > 4 ||
        ((object.objectClass == 103 || object.objectClass == 104) &&
         !isPlacementSubtype(object.objectClass, object.unitType)))
        return false;
    for (int i = 0; i < palette_->count(); ++i)
        if (palette_->item(i)->data(Qt::UserRole).toInt() == object.objectClass)
            return true;
    return false;
}
void EditorWindow::pasteCopiedObjects()
{
    if (!document_.map() || !art_ || !QApplication::clipboard()->mimeData() ||
        !commitPropertyInputs())
        return;
    try
    {
        auto plan =
            decodeObjectCopyPlan(QApplication::clipboard()->mimeData()->data(ObjectCopyMimeType));
        bool external = false;
        for (const auto &link : plan.links)
            external |= !link.internal && plan.members.contains(link.sourceSlot);
        if (external)
        {
            QMessageBox question(
                QMessageBox::Question, "Referenced objects",
                "This copy refers to objects outside the selected group. Include those objects "
                "and their required companions in the paste?",
                QMessageBox::Cancel, this);
            auto include =
                question.addButton("Include referenced objects", QMessageBox::AcceptRole);
            question.exec();
            if (question.clickedButton() != include)
                return;
            plan = includeReferencedObjects(plan);
        }
        view_->clearPlacementBrush();
        selectAction_->setChecked(true);
        cancelObjectPick();
        pastePlan_ = std::move(plan);
        view_->beginObjectPaste();
    }
    catch (const std::exception &error)
    {
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
    }
}
void EditorWindow::previewCopiedObjects(QPoint tile)
{
    if (!pastePlan_ || !document_.map() || !art_)
        return;
    ObjectPasteRecords prepared;
    try
    {
        const auto delta = tile - pastePlan_->anchorTile;
        // Use the actual operation on a private candidate: preview and commit
        // must agree on saved-phase, footprint and reference validation.
        auto candidate = *document_.map();
        candidate.pasteObjects(*pastePlan_, delta, &prepared);
        view_->showObjectPastePreview(prepared, *art_);
        view_->setPreviewValid(true);
        statusBar()->showMessage(
            QString("Paste %1 objects at (%2, %3). Click to place; Esc cancels.")
                .arg(pastePlan_->members.size())
                .arg(tile.x())
                .arg(tile.y()));
    }
    catch (const std::exception &error)
    {
        if (prepared.destination)
            view_->showObjectPastePreview(prepared, *art_);
        else
            view_->clearObjectPastePreview();
        view_->setPreviewValid(false);
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
    }
}
void EditorWindow::copySelectedObjects()
{
    if (!document_.map() || !commitPropertyInputs())
        return;
    try
    {
        auto selection = view_->selectedObjects();
        if (selection.isEmpty() && selectedSlot_ > 0)
            selection.append(selectedSlot_);
        const auto plan = planObjectCopy(*document_.map(), selection);
        const auto bytes = encodeObjectCopyPlan(plan);
        auto mime = std::make_unique<QMimeData>();
        mime->setData(ObjectCopyMimeType, bytes);
        QApplication::clipboard()->setMimeData(mime.release());
        statusBar()->showMessage(
            QString("Copied %1 objects (%2 selected, including required companions).")
                .arg(plan.members.size())
                .arg(plan.selected.size()),
            6000);
    }
    catch (const std::exception &error)
    {
        statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
    }
}
void EditorWindow::placeSimilarObject()
{
    if (!commitPropertyInputs() || !canPlaceSimilar(selectedSlot_))
        return;
    const int source = selectedSlot_;
    const auto object = map_->loadedObjectDisk(source);
    startingVillage_->setChecked(false);
    cancelObjectPick();
    if (auto search = findChild<QLineEdit *>("placementSearch"))
        search->clear();
    {
        QSignalBlocker ownerSignal(placementPlayer_), subtypeSignal(placementSubtype_);
        for (int i = 0; i < palette_->count(); ++i)
            if (palette_->item(i)->data(Qt::UserRole).toInt() == object.objectClass)
            {
                palette_->setCurrentRow(i);
                break;
            }
        {
            QSignalBlocker variantSignal(placementVariant_);
            const int variant = object.objectClass == 58
                                    ? corpseAppearanceIndex(object.activity, object.state)
                                : object.objectClass == 72 ? int(object.state != 0)
                                : object.objectClass == 83 ? object.state
                                : object.objectClass == 226
                                    ? placementVariants_.value(226, int(GeneratorPreset::WaspHive))
                                    : object.activity;
            placementVariant_->setCurrentIndex(placementVariant_->findData(variant));
            if (placementVariant_->currentIndex() >= 0)
                placementVariants_[object.objectClass] = variant;
        }
        updatePlacementOwner(object.objectClass, object.owner);
        updatePlacementSubtypes(object.objectClass, object.unitType);
    }
    if (auto dock = findChild<QDockWidget *>("placementPalette"))
    {
        dock->show();
        dock->raise();
    }
    placeAction_->setChecked(true);
    updatePlacementBrush();
    view_->setFocus();
    statusBar()->showMessage(QString("Place similar to #%1: placement defaults, a new slot and no "
                                     "copied links. Click to place; Escape cancels.")
                                 .arg(source),
                             10000);
}
void EditorWindow::deleteSelectedObject()
{
    if (!commitPropertyInputs())
        return;
    const auto group = view_->selectedObjects();
    if (group.isEmpty() && selectedSlot_ < 0)
        return;
    const int slot = selectedSlot_;
    try
    {
        if (group.size() > 1)
        {
            document_.removeObjects(group);
            statusBar()->showMessage(
                QString("Deleted %1 selected objects and their companions. Undo restores them.")
                    .arg(group.size()),
                6000);
        }
        else
        {
            document_.remove(slot >= 0 ? slot : group.front());
            statusBar()->showMessage(QString("Deleted object #%1. Undo restores it.")
                                         .arg(slot >= 0 ? slot : group.front()),
                                     6000);
        }
    }
    catch (const std::exception &error)
    {
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
    }
}
bool EditorWindow::editSelectedProperty(ObjectProperty property, qint64 value)
{
    if (updatingInspector_)
        return true;
    if (!commitScriptInputs())
        return false;
    if (selectedSlot_ < 0)
        return true;
    const int slot = selectedSlot_;
    try
    {
        const int before = document_.undoStack()->index();
        document_.setObjectProperty(slot, property, value);
        if (document_.undoStack()->index() != before)
            statusBar()->showMessage(QString("Updated object #%1").arg(slot), 4000);
        return true;
    }
    catch (const std::exception &error)
    {
        updatePropertyEditors();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
        return false;
    }
}
bool EditorWindow::editSelectedStat(ObjectStat stat, qint64 value)
{
    if (updatingInspector_)
        return true;
    if (!commitScriptInputs())
        return false;
    if (selectedSlot_ < 0)
        return true;
    try
    {
        document_.setObjectStat(selectedSlot_, stat, value);
        return true;
    }
    catch (const std::exception &error)
    {
        updateStatEditors();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
        return false;
    }
}
void EditorWindow::updateStatEditors()
{
    if (!map_ || selectedSlot_ < 0)
    {
        objectStatsPanel_->hide();
        return;
    }
    const auto &object = map_->objects[selectedSlot_].disk;
    QSet<StatGroup> visible;
    for (const auto &spec : objectStatSpecs())
    {
        auto field = statEditors_[spec.id];
        QSignalBlocker blocker(field);
        const auto value = spec.read(object);
        const bool applies = objectStatApplies(object, spec);
        auto fields = static_cast<QFormLayout *>(statGroups_[spec.group]->layout());
        fields->setRowVisible(field, applies);
        if (auto slider = statSliders_.value(spec.id))
            fields->setRowVisible(slider, applies);
        if (spec.id == ObjectStat::Fitness)
            if (auto label = qobject_cast<QLabel *>(fields->labelForField(field)))
                label->setText(object.objectClass == 103 || object.objectClass == 104
                                   ? "Fitness"
                                   : "Damage resistance");
        if (!applies)
            continue;
        visible.insert(spec.group);
        qint64 minimum = spec.minimum, maximum = spec.maximum;
        if (spec.id == ObjectStat::Health)
            maximum = qFromLittleEndian(object.maximumHealth);
        if (spec.id == ObjectStat::MaximumHealth)
            minimum = qMax<qint64>(minimum, qFromLittleEndian(object.health));
        // Display unusual stored values faithfully; loading never clamps the file.
        field->setRange(int(qMin(minimum, value)), int(qMax(maximum, value)));
        field->setValue(int(value));
        if (auto slider = statSliders_.value(spec.id))
        {
            QSignalBlocker sliderBlock(slider);
            slider->setRange(field->minimum(), field->maximum());
            slider->setValue(int(value));
            slider->setToolTip(field->toolTip());
        }
    }
    {
        QSignalBlocker block(diseaseEditor_);
        auto fields = static_cast<QFormLayout *>(statGroups_[StatGroup::Vitals]->layout());
        const bool applies = objectDiseaseApplies(object);
        fields->setRowVisible(diseaseEditor_, applies);
        diseaseEditor_->clear();
        for (const auto &choice : diseaseChoices)
            diseaseEditor_->addItem(QString::fromLatin1(choice.label), int(choice.id));
        if (diseaseEditor_->findData(object.disease) < 0)
            diseaseEditor_->addItem(QString("Unknown (%1)").arg(object.disease), object.disease);
        diseaseEditor_->setCurrentIndex(diseaseEditor_->findData(object.disease));
        if (applies)
            visible.insert(StatGroup::Vitals);
    }
    for (auto it = statGroups_.cbegin(); it != statGroups_.cend(); ++it)
        it.value()->setVisible(visible.contains(it.key()));
    objectStatsPanel_->setVisible(!visible.isEmpty());
}
void EditorWindow::createGateEditor()
{
    gateGroup_ = new QGroupBox("Gate");
    gateGroup_->setObjectName("gateSettingsGroup");
    auto layout = new QVBoxLayout(gateGroup_);
    gateFields_ = new QFormLayout;
    auto fields = gateFields_;
    gateMode_ = new PaletteChoice;
    gateMode_->setObjectName("gateInitialState");
    gateModeLabel_ = new InspectorHelpLabel("Initial state", "Saved gate mode.", gateMode_);
    fields->addRow(gateModeLabel_, gateMode_);
    gateDelay_ = new InspectorNumber;
    gateDelay_->setObjectName("gateDelay");
    gateDelay_->setRange(0, 255);
    gateDelay_->setSuffix(" ticks");
    gateDelay_->setKeyboardTracking(false);
    gateDelayLabel_ = new InspectorHelpLabel("Delay", "Saved gate delay.", gateDelay_);
    fields->addRow(gateDelayLabel_, gateDelay_);
    layout->addLayout(fields);
    gateHint_ = new QLabel;
    gateHint_->setObjectName("gateSettingsHint");
    gateHint_->setWordWrap(true);
    layout->addWidget(gateHint_);
    connect(gateMode_, &QComboBox::activated, this, [this] { editGateState(); });
    connect(gateDelay_, &QSpinBox::editingFinished, this, [this] { editGateDelay(); });
    gateGroup_->hide();
}
void EditorWindow::updateGateEditor()
{
    gateGroup_->hide();
    if (!map_ || selectedSlot_ <= 0 || selectedSlot_ >= int(map_->objects.size()))
        return;
    const auto &object = map_->objects[selectedSlot_].disk;
    if (object.objectClass != 199 && object.objectClass != 169)
        return;
    const bool ordinary = object.objectClass == 169;
    QSignalBlocker modeBlock(gateMode_), delayBlock(gateDelay_);
    const QStringList labels =
        ordinary ? QStringList{"Always open", "Automatic — closed", "Automatic — open"}
                 : QStringList{"Closed", "Open", "Opening", "Closing"};
    while (gateMode_->count() > labels.size())
        gateMode_->removeItem(labels.size());
    bool same = gateMode_->count() == labels.size();
    for (int index = 0; same && index < labels.size(); ++index)
        same = gateMode_->itemText(index) == labels[index];
    if (!same)
    {
        gateMode_->clear();
        for (int index = 0; index < labels.size(); ++index)
            gateMode_->addItem(labels[index], index);
    }
    std::optional<int> state;
    if (ordinary)
    {
        if (const auto value = map_->ordinaryGateState(selectedSlot_))
            state = int(*value);
    }
    else if (const auto value = map_->magicGateState(selectedSlot_))
        state = int(*value);
    if (state)
        gateMode_->setCurrentIndex(gateMode_->findData(*state));
    else
    {
        gateMode_->addItem("Custom saved state", -1);
        if (auto model = qobject_cast<QStandardItemModel *>(gateMode_->model()))
            model->item(labels.size())->setEnabled(false);
        gateMode_->setCurrentIndex(labels.size());
    }
    const auto error = ordinary ? map_->ordinaryGateStateError(selectedSlot_)
                                : map_->magicGateStateError(selectedSlot_);
    gateGroup_->setTitle(ordinary ? "Ordinary gate" : "Magic gate");
    gateModeLabel_->setText(ordinary ? "Passage mode" : "Initial state");
    gateMode_->setEnabled(error.isEmpty());
    gateFields_->setRowVisible(gateDelay_,
                               ordinary && (object.activity == 95 || object.activity == 97));
    gateDelay_->setValue(object.timer);
    gateDelay_->setEnabled(error.isEmpty());
    gateDelayLabel_->setText(object.activity == 95 ? "Passage delay" : "Close delay");
    gateHint_->setText(
        !error.isEmpty() ? error
        : !ordinary
            ? "Open allows passage; Closed blocks this tile. Choosing Opening or Closing starts "
              "that animation from the beginning. Reselecting the current state keeps its progress."
        : object.activity == 95
            ? "Villagers of any owner open this gate on contact. A nonzero passage delay blocks "
              "entry until it expires. The gate closes again once unoccupied."
        : object.activity == 97
            ? "Automatically closes after this delay once the tile is clear. Passing villagers "
              "open the gate regardless of owner."
        : object.state < 2
            ? "Always-open mode opens these saved closed or partly open doors over the next "
              "one or two game updates. The map shows the saved Door pose; this editor does "
              "not advance time. Switching mode is a direct player control, not a resident order."
            : "Stays open. Automatic gates open for passing villagers and close again afterward. "
              "Switching the gate is a direct player control, not a resident order.");
    setInspectorHelp(gateFields_, gateMode_, gateHint_->text());
    setInspectorHelp(gateFields_, gateDelay_, gateHint_->text());
    gateGroup_->show();
}
void EditorWindow::editGateState()
{
    if (updatingInspector_ || !map_ || selectedSlot_ <= 0 || gateMode_->currentData().toInt() < 0)
        return;
    const int slot = selectedSlot_, state = gateMode_->currentData().toInt();
    const bool ordinary = map_->objects[slot].disk.objectClass == 169;
    if (!commitPropertyInputs() || slot != selectedSlot_)
    {
        updateGateEditor();
        return;
    }
    try
    {
        if (ordinary)
            document_.setOrdinaryGateState(slot, OrdinaryGateState(state));
        else
            document_.setMagicGateState(slot, MagicGateState(state));
    }
    catch (const std::exception &error)
    {
        updateGateEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
    }
}
bool EditorWindow::editGateDelay()
{
    if (updatingInspector_ || !map_ || selectedSlot_ <= 0 || !gateDelay_->isVisible())
        return true;
    if (!commitScriptInputs())
        return false;
    try
    {
        document_.setOrdinaryGateDelay(selectedSlot_, gateDelay_->value());
        return true;
    }
    catch (const std::exception &error)
    {
        updateGateEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
        return false;
    }
}
void EditorWindow::updateStockEditor()
{
    QScopedValueRollback<bool> guard(updatingInspector_, true);
    stockGroup_->hide();
    if (!map_ || selectedSlot_ < 0)
        return;
    const auto resource = stockResourceName(map_->objects[selectedSlot_].disk.objectClass);
    if (!resource)
        return;
    QSignalBlocker block(stockEditor_);
    stockLabel_->setText(QString::fromLatin1(resource));
    const int cls = map_->objects[selectedSlot_].disk.objectClass;
    auto stockHint = QString("Stored %1 output. Production inputs are separate. Initial stock "
                             "accepts 0–127. ")
                         .arg(QString::fromLatin1(resource).toLower());
    if (cls == 47)
        stockHint += "Wells replenish only up to 20.";
    else if (spatialRules[cls].finishedClass)
        stockHint += "Construction sites do not produce output.";
    else
        stockHint += "Normal production additions are capped at 24.";
    setInspectorHelp(static_cast<QFormLayout *>(stockGroup_->layout()), stockEditor_, stockHint);
    const auto count = map_->objectStock(selectedSlot_);
    stockEditor_->setRange(0, count ? qMax(127, int(*count)) : 127);
    stockEditor_->setValue(count.value_or(0));
    stockEditor_->setEnabled(count.has_value());
    stockEditor_->setSpecialValueText(count ? QString{} : QString("No saved stock storage"));
    stockGroup_->show();
}
bool EditorWindow::editStock()
{
    if (updatingInspector_ || !map_ || selectedSlot_ < 0 || !stockEditor_->isEnabled() ||
        !stockResourceName(map_->objects[selectedSlot_].disk.objectClass))
        return true;
    try
    {
        document_.setObjectStock(selectedSlot_, stockEditor_->value());
        return true;
    }
    catch (const std::exception &error)
    {
        updateStockEditor();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
        return false;
    }
}

bool EditorWindow::editResidentName()
{
    if (updatingInspector_ || !map_ || selectedSlot_ < 0 ||
        !residentNameApplies(map_->objects[selectedSlot_].disk))
        return true;
    if (!commitScriptInputs())
        return false;
    try
    {
        document_.setResidentName(selectedSlot_,
                                  {residentFirstName_->text(), residentSurname_->text()});
        return true;
    }
    catch (const std::exception &error)
    {
        const auto saved = residentName(map_->objects[selectedSlot_].disk);
        QSignalBlocker firstBlock(residentFirstName_), surnameBlock(residentSurname_);
        residentFirstName_->setText(saved.firstName);
        residentSurname_->setText(saved.surname);
        statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
        return false;
    }
}

bool EditorWindow::editVillageName()
{
    if (updatingInspector_ || !map_ || selectedSlot_ < 0 ||
        map_->objects[selectedSlot_].disk.objectClass != 98)
        return true;
    try
    {
        document_.renameVillage(selectedSlot_, villageNameEditor_->text());
        return true;
    }
    catch (const std::exception &error)
    {
        QSignalBlocker block(villageNameEditor_);
        villageNameEditor_->setText(map_->villageName(selectedSlot_));
        statusBar()->showMessage(QString::fromUtf8(error.what()), 8000);
        return false;
    }
}

bool EditorWindow::editSpringTimeout()
{
    if (updatingInspector_ || !map_ || selectedSlot_ < 0 ||
        map_->objects[selectedSlot_].disk.objectClass != 144 ||
        !map_->objects[selectedSlot_].disk.state)
        return true;
    if (!commitScriptInputs())
        return false;
    try
    {
        document_.setSpringReservationTimeout(selectedSlot_, springTimeout_->value());
        return true;
    }
    catch (const std::exception &error)
    {
        updatePropertyEditors();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
        return false;
    }
}
bool EditorWindow::commitPropertyInputs()
{
    if (!commitScriptInputs())
        return false;
    if (!commitWorldSettings())
        return false;
    if (selectedSlot_ < 0)
        return true;
    const auto focus = QApplication::focusWidget();
    if (focus == firebombReload_ || (focus && firebombReload_->isAncestorOf(focus)))
    {
        firebombReload_->interpretText();
        return editFirebombReload();
    }
    if (focus == objectCountdown_ || (focus && objectCountdown_->isAncestorOf(focus)))
    {
        objectCountdown_->interpretText();
        return editObjectCountdown();
    }
    if (focus == growthCountdown_ || (focus && growthCountdown_->isAncestorOf(focus)))
    {
        growthCountdown_->interpretText();
        return editGrowthCountdown();
    }
    if (focus == animalProductionCountdown_ ||
        (focus && animalProductionCountdown_->isAncestorOf(focus)))
    {
        animalProductionCountdown_->interpretText();
        return editAnimalProductionCountdown();
    }
    if (focus == springTimeout_ || (focus && springTimeout_->isAncestorOf(focus)))
    {
        springTimeout_->interpretText();
        return editSpringTimeout();
    }
    if (focus == gateDelay_ || (focus && gateDelay_->isAncestorOf(focus)))
    {
        gateDelay_->interpretText();
        return editGateDelay();
    }
    if (focus && generatorGroup_->isAncestorOf(focus))
        return editGenerator();
    if (focus == stockEditor_ || (focus && stockEditor_->isAncestorOf(focus)))
    {
        stockEditor_->interpretText();
        return editStock();
    }
    if (focus == residentFirstName_ || focus == residentSurname_)
        return editResidentName();
    if (focus == villageNameEditor_)
        return editVillageName();
    for (auto it = statEditors_.cbegin(); it != statEditors_.cend(); ++it)
        if (focus == it.value() || (focus && it.value()->isAncestorOf(focus)))
        {
            it.value()->interpretText();
            return editSelectedStat(it.key(), it.value()->value());
        }
    if (focus == elevationEditor_ || (focus && elevationEditor_->isAncestorOf(focus)))
    {
        elevationEditor_->interpretText();
        return editSelectedProperty(ObjectProperty::Elevation,
                                    qint64(std::llround(elevationEditor_->value() * 65536)));
    }
    if (focus == stateNumber_ || (focus && stateNumber_->isAncestorOf(focus)))
    {
        stateNumber_->interpretText();
        return editSelectedProperty(ObjectProperty::State, stateNumber_->value());
    }
    return true;
}
bool EditorWindow::commitScriptInputs()
{
    return !scriptPanel_ || scriptPanel_->commitInputs();
}
void EditorWindow::performHistory(bool redo)
{
    if (!commitPropertyInputs())
        return;
    if (redo)
        document_.undoStack()->redo();
    else
        document_.undoStack()->undo();
}
void EditorWindow::showMissionChecks()
{
    if (!document_.map() || !commitPropertyInputs())
        return;
    showScripts();
    if (!checksDock_)
    {
        checksDock_ = new QDockWidget("Mission checks", this);
        checksDock_->setObjectName("missionChecksDock");
        auto panel = new QWidget;
        auto layout = new QVBoxLayout(panel);
        checksSummary_ = new QLabel;
        checksSummary_->setObjectName("missionChecksSummary");
        checksSummary_->setWordWrap(true);
        layout->addWidget(checksSummary_);
        checkList_ = new QTreeWidget;
        checkList_->setObjectName("missionCheckResults");
        checkList_->setHeaderLabels({"Level", "Location", "Details"});
        checkList_->setRootIsDecorated(false);
        checkList_->setAlternatingRowColors(true);
        checkList_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
        layout->addWidget(checkList_);
        checksDock_->setWidget(panel);
        addDockWidget(Qt::BottomDockWidgetArea, checksDock_);
        if (!scriptPanel_->isFloating())
            tabifyDockWidget(scriptPanel_, checksDock_);
        restoreDockWidget(checksDock_);
        connect(checkList_, &QTreeWidget::itemActivated, this,
                [this](QTreeWidgetItem *item, int) { navigateMissionCheck(item); });
    }
    refreshMissionChecks();
    checksDock_->show();
    checksDock_->raise();
}
void EditorWindow::refreshMissionChecks()
{
    if (!checkList_ || !document_.map() || !scriptPanel_)
        return;
    checkList_->clear();
    const auto issues = bb::validate(document_.map()->scripts, scriptPanel_->editor()->catalog);
    int errors = 0;
    for (const auto &issue : issues)
    {
        errors += issue.error;
        auto location = QString("Chain %1 · Block %2").arg(issue.chain).arg(issue.block);
        if (issue.kind >= 0)
            location +=
                QString(" · %1 %2").arg(issue.kind ? "Condition" : "Command").arg(issue.record + 1);
        auto row = new QTreeWidgetItem(checkList_,
                                       {issue.error ? "Error" : "Note", location, issue.message});
        row->setData(
            0, Qt::UserRole,
            QVariantList{issue.chain, issue.block, issue.kind, issue.record, issue.message});
        row->setToolTip(2, issue.message);
        row->setForeground(0, QColor(issue.error ? "#ff8585" : "#e5c07b"));
    }
    checksSummary_->setText(
        QString("Static script checks: %1 errors · %2 notes. "
                "Double-click a result to open it. Missing objects may be created at runtime.")
            .arg(errors)
            .arg(issues.size() - errors));
    checksDock_->setWindowTitle(
        QString("Mission checks · %1 errors · %2 notes").arg(errors).arg(issues.size() - errors));
    checkList_->resizeColumnToContents(0);
    checkList_->resizeColumnToContents(1);
}
void EditorWindow::navigateMissionCheck(QTreeWidgetItem *item)
{
    if (!item)
        return;
    const auto target = item->data(0, Qt::UserRole).toList();
    if (target.size() != 5 || !commitPropertyInputs())
        return;
    const auto issues = bb::validate(document_.map()->scripts, scriptPanel_->editor()->catalog);
    for (const auto &issue : issues)
        if (issue.chain == target[0].toInt() && issue.block == target[1].toInt() &&
            issue.kind == target[2].toInt() && issue.record == target[3].toInt() &&
            issue.message == target[4].toString())
        {
            showScripts();
            scriptPanel_->focusRecord(issue.chain, issue.block, issue.kind, issue.record);
            return;
        }
    statusBar()->showMessage("This check result changed. Select it again.", 6000);
}
void EditorWindow::showTileInspector()
{
    if (!tileDock_)
    {
        tileDock_ = new QDockWidget("Terrain cell", this);
        tileDock_->setObjectName("tileInspectorDock");
        auto panel = new QWidget;
        auto layout = new QVBoxLayout(panel);
        tileHint_ = new QLabel;
        tileHint_->setObjectName("tileInspectorHint");
        tileHint_->setWordWrap(true);
        layout->addWidget(tileHint_);
        tileImage_ = new QLabel;
        tileImage_->setObjectName("tileTexturePreview");
        tileImage_->setAlignment(Qt::AlignCenter);
        tileImage_->setMinimumHeight(100);
        layout->addWidget(tileImage_);
        auto heightRow = new QHBoxLayout;
        tileHeightLabel_ = new QLabel("Elevation: —");
        tileHeightLabel_->setObjectName("tileHeightLabel");
        heightRow->addWidget(tileHeightLabel_, 1);
        lowerTerrain_ = new QPushButton("Lower");
        lowerTerrain_->setObjectName("lowerTerrain");
        raiseTerrain_ = new QPushButton("Raise");
        raiseTerrain_->setObjectName("raiseTerrain");
        heightRow->addWidget(lowerTerrain_);
        heightRow->addWidget(raiseTerrain_);
        layout->addLayout(heightRow);
        tileHeightHint_ = new QLabel;
        tileHeightHint_->setObjectName("tileHeightHint");
        tileHeightHint_->setWordWrap(true);
        layout->addWidget(tileHeightHint_);
        connect(lowerTerrain_, &QPushButton::clicked, this,
                [this] { stampInspectedTerrain(false); });
        connect(raiseTerrain_, &QPushButton::clicked, this,
                [this] { stampInspectedTerrain(true); });
        tileRoadEditor_ = new QCheckBox("Road");
        tileRoadEditor_->setObjectName("tileRoadEditor");
        tileRoadEditor_->setEnabled(false);
        layout->addWidget(tileRoadEditor_);
        tileEditHint_ = new QLabel;
        tileEditHint_->setObjectName("tileEditHint");
        tileEditHint_->setWordWrap(true);
        layout->addWidget(tileEditHint_);
        connect(tileRoadEditor_, &QCheckBox::clicked, this,
                [this](bool present)
                {
                    if (!inspectedTile_ || !commitPropertyInputs())
                    {
                        refreshTileInspector();
                        return;
                    }
                    try
                    {
                        document_.setRoad(*inspectedTile_, present);
                        statusBar()->showMessage("Road updated. Ctrl+Z: Undo.", 5000);
                    }
                    catch (const std::exception &error)
                    {
                        refreshTileInspector();
                        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
                    }
                });
        tileProperties_ = new QTreeWidget;
        tileProperties_->setObjectName("tileProperties");
        tileProperties_->setHeaderLabels({"Property", "Value"});
        tileProperties_->setRootIsDecorated(false);
        tileProperties_->setAlternatingRowColors(true);
        tileProperties_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
        layout->addWidget(tileProperties_);
        tileDock_->setWidget(panel);
        addDockWidget(Qt::RightDockWidgetArea, tileDock_);
        if (auto objects = findChild<QDockWidget *>("missionObjects"))
            tabifyDockWidget(objects, tileDock_);
        restoreDockWidget(tileDock_);
        connect(tileDock_, &QDockWidget::visibilityChanged, this,
                [this](bool visible)
                {
                    if (!visible && inspectTileAction_->isChecked())
                        selectAction_->setChecked(true);
                });
    }
    refreshTileInspector();
    // A tabified dock can briefly report hidden while it is being raised.
    // Only an actual hide after opening should leave the inspection tool.
    QSignalBlocker opening(tileDock_);
    tileDock_->show();
    tileDock_->raise();
}
void EditorWindow::inspectTile(QPoint tile)
{
    if (!map_ || tile.x() < 0 || tile.y() < 0 || tile.x() >= map_->header.width ||
        tile.y() >= map_->header.height)
        return;
    inspectedTile_ = tile;
    refreshTileInspector();
    statusBar()->showMessage(QString("Inspecting tile (%1, %2).").arg(tile.x()).arg(tile.y()),
                             5000);
}
void EditorWindow::stampInspectedTerrain(bool raise)
{
    if (!inspectedTile_ || !commitPropertyInputs())
        return;
    try
    {
        document_.stampTerrain(*inspectedTile_, raise);
        statusBar()->showMessage("Terrain height updated. Ctrl+Z: Undo.", 5000);
    }
    catch (const std::exception &error)
    {
        refreshTileInspector();
        statusBar()->showMessage(QString::fromUtf8(error.what()), 10000);
    }
}
void EditorWindow::refreshTileInspector()
{
    if (!tileDock_)
        return;
    tileProperties_->clear();
    tileImage_->clear();
    QSignalBlocker roadSignal(tileRoadEditor_);
    tileRoadEditor_->setChecked(false);
    tileRoadEditor_->setEnabled(false);
    tileEditHint_->clear();
    tileHeightLabel_->setText("Elevation: —");
    tileHeightHint_->clear();
    raiseTerrain_->setEnabled(false);
    lowerTerrain_->setEnabled(false);
    if (!map_ || !art_ || !inspectedTile_)
    {
        tileHint_->setText("Choose Inspect tile (T), then click a terrain cell. Roads and "
                           "elevation can be edited here; other properties are read-only.");
        return;
    }
    const auto point = *inspectedTile_;
    if (point.y() < 0 || point.y() >= int(map_->rows.size()) || point.x() < 0 ||
        point.x() >= int(map_->rows[point.y()].tiles.size()))
        return;
    const auto &tile = map_->rows[point.y()].tiles[point.x()];
    tileHint_->setText(QString("Tile (%1, %2)").arg(point.x()).arg(point.y()));
    tileHeightLabel_->setText(QString("Elevation: %1").arg(tile.elevation));
    const auto raiseError = document_.terrainHeightError(point, true);
    const auto lowerError = document_.terrainHeightError(point, false);
    raiseTerrain_->setEnabled(raiseError.isEmpty());
    lowerTerrain_->setEnabled(lowerError.isEmpty());
    raiseTerrain_->setToolTip(raiseError.isEmpty()
                                  ? "Raise this cell one level. Nearby one-cell gaps between equal "
                                    "heights can also be raised."
                                  : raiseError);
    lowerTerrain_->setToolTip(
        lowerError.isEmpty()
            ? "Lower this cell one level. Height zero switches its surface to water."
            : lowerError);
    if (!raiseError.isEmpty() && raiseError == lowerError)
        tileHeightHint_->setText(raiseError);
    else if (!raiseError.isEmpty())
        tileHeightHint_->setText("Raise: " + raiseError);
    else if (!lowerError.isEmpty())
        tileHeightHint_->setText("Lower: " + lowerError);
    else
        tileHeightHint_->setText("Height edits apply immediately. Ctrl+Z: Undo.");
    const bool roadPresent = tile.road > 0 && tile.road < 17;
    tileRoadEditor_->setChecked(roadPresent);
    const auto roadError = document_.roadEditError(point, !roadPresent);
    tileRoadEditor_->setEnabled(roadError.isEmpty());
    tileRoadEditor_->setToolTip(
        roadError.isEmpty() ? "Change the road on this cell and reconnect its four neighbors."
                            : roadError);
    tileEditHint_->setText(roadError.isEmpty() ? "Road edits apply immediately. Ctrl+Z: Undo."
                                               : roadError);
    if (inspectTileAction_->isChecked())
        view_->markTile(point);
    auto add = [this](const QString &name, const QString &value)
    {
        auto item = new QTreeWidgetItem(tileProperties_, {name, value});
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    };
    auto hex = [](quint32 value, int width)
    { return "0x" + QString::number(value, 16).rightJustified(width, '0').toUpper(); };
    add("X", QString::number(point.x()));
    add("Y", QString::number(point.y()));
    add("Elevation", QString::number(tile.elevation));
    add("Texture", QString::number(tile.texture));
    add("Road", assets::roadSprite(tile.road).valid() ? QString::number(tile.road)
                                                      : QString("None (%1)").arg(tile.road));
    add("Owner", tile.owner == 4 ? "Player 4 (neutral)" : QString("Player %1").arg(tile.owner));
    add("Territory mask", hex(tile.territoryMask, 2));
    add("Occupancy mask", hex(tile.occupancyMask, 2));
    add("Blockers", QString::number(tile.blockers));
    add("Redraw timer", QString::number(tile.redrawTimer));
    add("Flags", hex(qFromLittleEndian(tile.flags), 8));
    struct Layer
    {
        QImage image;
        QPoint anchor;
    };
    QList<Layer> layers;
    QRect bounds;
    for (auto ref :
         {assets::tileSprite(tile.texture, art_->season()), assets::roadSprite(tile.road)})
    {
        if (!ref.valid())
            continue;
        assets::Image image;
        const auto sheet = art_->mfb(ref.mfb);
        if (!sheet || !art_->rgba(ref.mfb, ref.frame, 0, image) || image.empty())
            continue;
        Layer layer{QImage(image.rgba.data(), image.w, image.h, QImage::Format_RGBA8888).copy(),
                    {sheet->hx(), sheet->hy()}};
        bounds = bounds.united(QRect(-layer.anchor, layer.image.size()));
        layers.push_back(layer);
    }
    if (bounds.isEmpty())
    {
        tileImage_->setText("Texture preview unavailable");
        return;
    }
    QPixmap preview(bounds.size());
    preview.fill(Qt::transparent);
    QPainter painter(&preview);
    for (const auto &layer : layers)
        painter.drawImage(-layer.anchor - bounds.topLeft(), layer.image);
    painter.end();
    tileImage_->setPixmap(preview.scaled(200, 100, Qt::KeepAspectRatio, Qt::FastTransformation));
}
void EditorWindow::showScripts()
{
    if (!document_.map())
        return;
    if (!scriptPanel_)
    {
        scriptPanel_ = new ScriptPanel(document_, gameDirectory_, this);
        connect(scriptPanel_, &ScriptPanel::historyRequested, this, &EditorWindow::performHistory);
        connect(scriptPanel_, &ScriptPanel::checksRequested, this,
                &EditorWindow::showMissionChecks);
        connect(scriptPanel_, &ScriptPanel::tilePickRequested, this, &EditorWindow::startTilePick);
        connect(scriptPanel_, &ScriptPanel::pickCancelled, this, &EditorWindow::cancelObjectPick);
        connect(scriptPanel_, &ScriptPanel::pickRequested, this, &EditorWindow::startObjectPick);
        connect(scriptPanel_, &QDockWidget::visibilityChanged, this,
                [this](bool visible)
                {
                    if (!visible)
                        cancelObjectPick();
                });
        connect(
            scriptPanel_, &ScriptPanel::tileRequested, this,
            [this](QPoint tile)
            {
                if (!commitPropertyInputs())
                    return;
                const auto map = document_.map();
                if (!map || tile.x() < 0 || tile.y() < 0 || tile.x() >= map->header.width ||
                    tile.y() >= map->header.height)
                {
                    statusBar()->showMessage(
                        QString("Tile (%1, %2) is outside this map.").arg(tile.x()).arg(tile.y()),
                        8000);
                    return;
                }
                cancelObjectPick();
                selectAction_->setChecked(true);
                if (view_->transform().m11() < .5)
                    view_->setZoom(.7);
                if (view_->showTile(tile))
                {
                    view_->setFocus();
                    statusBar()->showMessage(
                        QString("Located tile (%1, %2).").arg(tile.x()).arg(tile.y()), 4000);
                }
            });
        connect(scriptPanel_, &ScriptPanel::objectRequested, this,
                [this](int slot)
                {
                    if (!commitPropertyInputs())
                        return;
                    const auto map = document_.map();
                    if (!map || slot <= 0 || slot >= int(map->objects.size()) ||
                        !map->objects[slot].present)
                    {
                        statusBar()->showMessage(
                            QString("Object #%1 is not present on this map.").arg(slot), 8000);
                        return;
                    }
                    selectAction_->setChecked(true);
                    cancelObjectPick();
                    if (view_->transform().m11() < .5)
                        view_->setZoom(.7);
                    view_->selectObject(slot);
                    view_->setFocus();
                    statusBar()->showMessage(QString("Located object #%1.").arg(slot), 4000);
                });
        connect(scriptPanel_, &ScriptPanel::saveRequested, this, [this] { saveMission(); });
        connect(scriptPanel_, &ScriptPanel::errorReported, this,
                [this](const QString &message) { statusBar()->showMessage(message, 10000); });
        addDockWidget(Qt::BottomDockWidgetArea, scriptPanel_);
        restoreDockWidget(scriptPanel_);
        resizeDocks({scriptPanel_}, {420}, Qt::Vertical);
    }
    scriptPanel_->show();
    scriptPanel_->raise();
}
void EditorWindow::updatePropertyEditors()
{
    updateStockEditor();
    updateTrapTriggerEditor();
    updateLookoutDirectionEditor();
    updateBoltTrapEditor();
    if (!map_ || selectedSlot_ < 0)
        return;
    const auto object = map_->loadedObjectDisk(selectedSlot_);
    const int cls = object.objectClass;
    const bool withering = cls == 78 && object.activity == 3;
    auto propertyForm = static_cast<QFormLayout *>(propertyEditors_->layout());
    propertyForm->setRowVisible(wheatWitheringSlider_, withering);
    {
        QSignalBlocker block(stateNumber_);
        stateNumber_->setRange(0, withering ? qMax(wheatWitheringEnd - 1, int(object.state)) : 255);
    }
    {
        QSignalBlocker block(wheatWitheringSlider_);
        wheatWitheringSlider_->setRange(
            0, withering ? qMax(wheatWitheringEnd - 1, int(object.state)) : wheatWitheringEnd - 1);
        wheatWitheringSlider_->setValue(object.state);
        wheatWitheringSlider_->setEnabled(!(qFromLittleEndian(object.flags) & 0x1001000));
    }
    // Corpse state and activity form one appearance choice. Keep the raw state
    // row out of the way rather than offering a second, conflicting picker.
    static_cast<QFormLayout *>(propertyEditors_->layout())->setRowVisible(stateEditor_, cls != 58);
    QSignalBlocker ownerBlock(ownerEditor_), subtypeBlock(subtypeEditor_),
        elevationBlock(elevationEditor_), stateChoiceBlock(stateChoice_),
        stateNumberBlock(stateNumber_), activityBlock(activityEditor_);
    propertyEditors_->setEnabled(true);
    {
        QSignalBlocker block(invulnerable_);
        static_cast<QFormLayout *>(propertyEditors_->layout())
            ->setRowVisible(invulnerable_, qFromLittleEndian(object.maximumHealth) > 0);
        invulnerable_->setChecked((qFromLittleEndian(object.flags) & 0x800000u) != 0);
    }

    {
        QSignalBlocker firstBlock(residentFirstName_), surnameBlock(residentSurname_);
        const bool resident = residentNameApplies(object);
        auto form = static_cast<QFormLayout *>(propertyEditors_->layout());
        form->setRowVisible(residentFirstName_, resident);
        form->setRowVisible(residentSurname_, resident);
        const auto name = resident ? residentName(object) : ResidentName{};
        residentFirstName_->setText(name.firstName);
        residentSurname_->setText(name.surname);
    }
    QSignalBlocker villageBlock(villageNameEditor_);
    static_cast<QFormLayout *>(propertyEditors_->layout())
        ->setRowVisible(villageNameEditor_, cls == 98);
    villageNameEditor_->setText(cls == 98 ? map_->villageName(selectedSlot_) : QString{});
    updateStatEditors();
    updateGeneratorEditor();
    ownerEditor_->setCurrentIndex(ownerEditor_->findData(object.owner));
    auto populate = [](QComboBox *choice, const QMap<int, QString> &values, int value)
    {
        auto entries = values;
        if (!entries.contains(value))
            entries[value] = "Stored value";
        bool same = choice->count() == entries.size();
        int index = 0;
        for (auto it = entries.cbegin(); same && it != entries.cend(); ++it, ++index)
            same = choice->itemData(index).toInt() == it.key() &&
                   choice->itemText(index) == QString("%1 · %2").arg(it.key()).arg(it.value());
        if (!same)
        {
            choice->clear();
            for (auto it = entries.cbegin(); it != entries.cend(); ++it)
                choice->addItem(QString("%1 · %2").arg(it.key()).arg(it.value()), it.key());
        }
        choice->setCurrentIndex(choice->findData(value));
    };
    QMap<int, QString> subtypes;
    const bool subtypeSupported = cls == 103 || cls == 104 || cls == 171 || cls == 191;
    const bool subtypeEditable =
        subtypeSupported && ((cls != 103 && cls != 104) || object.unitType != 26);
    static_cast<QFormLayout *>(propertyEditors_->layout())
        ->setRowVisible(subtypeEditor_, subtypeEditable);
    if (subtypeSupported)
        for (int type = (cls == 171 || cls == 191) ? 0 : 1; type <= 33; ++type)
            if (cls == 171 || cls == 191 || isPlacementSubtype(cls, type))
                subtypes[type] = units_[QString::number(type)].toString();
    if (!subtypeSupported)
        subtypes[object.unitType] =
            units_[QString::number(object.unitType)].toString("Unknown unit type");
    populate(subtypeEditor_, subtypes, object.unitType);
    subtypeEditor_->setEnabled(subtypeEditable);
    subtypeEditor_->setToolTip(
        cls == 191         ? "The zombie tomb stores this value but always emits zombies."
        : subtypeSupported ? "Changes unit type without replacing the object class. Active units, "
                             "cargo and linked objects can prevent this change."
                           : "Unit-type changes are not supported for this object class.");
    elevationEditor_->setValue(qFromLittleEndian(object.positionZ) / 65536.0);
    QMap<int, QString> stateValues;
    QString stateDescription;
    for (const auto entry : states_)
    {
        const auto record = entry.toObject();
        if (record["class_id"].toInt() != cls)
            continue;
        stateValues[record["state"].toInt()] = record["label"].toString();
        if (record["state"].toInt() == object.state)
            stateDescription = record["description"].toString();
    }
    if (cls == 58)
        for (auto it = units_.begin(); it != units_.end(); ++it)
            stateValues[it.key().toInt()] = it.value().toString();
    if (cls == 83)
    {
        stateValues = mushroomVariants();
        stateDescription = "Selects the mushroom appearance and effect when eaten in the running "
                           "game: healing, intelligence, food or poison. Editing it does not "
                           "consume the mushroom.";
    }
    if (auto label = qobject_cast<QLabel *>(
            static_cast<QFormLayout *>(propertyEditors_->layout())->labelForField(stateEditor_)))
        label->setText(withering                         ? "Withering progress"
                       : cls == 210                      ? "Script flag"
                       : cls == 199                      ? "Animation step"
                       : cls == 169                      ? "Door pose"
                       : cls == 176                      ? "Unlocked spell"
                       : cls == 83                       ? "Mushroom effect"
                       : cls == 24                       ? "Animation phase"
                       : cls == 26                       ? "Animation substep"
                       : cls == 28                       ? "Animation target"
                       : cls == 72                       ? "Trigger"
                       : cls == 37                       ? "Visibility"
                       : cls == 194                      ? "Detected trap"
                       : cls == 197                      ? "Shadow appearance"
                       : cls == 110                      ? "Walk phase"
                       : cls == 111                      ? "Chicken pose"
                       : usesStateAsSpriteFrame(cls)     ? "Appearance frame"
                       : cls == 144                      ? "Visitor reservation"
                       : cls == 42 || cls == 43          ? "Cloud phase"
                       : cls == 51                       ? "Farm animation"
                       : cls == 171 || cls == 226        ? "Generated count"
                       : spatialRules[cls].finishedClass ? "Work points remaining"
                                                         : "State (raw)");
    if (usesStateAsSpriteFrame(cls))
    {
        stateValues.clear();
        stateDescription = "The original Draw function uses this saved state as the sprite frame. "
                           "Choices come from this object's original sprite file.";
        if (art_)
            if (const auto file = assets::classSprite(quint8(cls)))
                if (const auto sheet = art_->mfb(file))
                    for (int frame = 0; frame < std::min(256, sheet->frameCount()); ++frame)
                        stateValues[frame] = QString("Frame %1").arg(frame);
    }
    if (cls == 210)
    {
        for (int value = 0; value < 32; ++value)
            stateValues[value] = QString("Script flag %1").arg(value);
        stateDescription = "Flag changed by this lever's switching animations. Choosing an index "
                           "does not change its current value; script global flags are initialized "
                           "when the mission runs.";
    }
    {
        QSignalBlocker waterBlock(springWater_), timeoutBlock(springTimeout_);
        auto fields = static_cast<QFormLayout *>(propertyEditors_->layout());
        fields->setRowVisible(springWater_, cls == 144);
        fields->setRowVisible(springTimeout_, cls == 144 && object.state != 0);
        if (cls == 144)
        {
            populate(springWater_, {{0, "Empty"}, {1, "1 / 3"}, {2, "2 / 3"}, {3, "Full"}},
                     object.water);
            if (object.water > 3)
                if (auto model = qobject_cast<QStandardItemModel *>(springWater_->model()))
                    model->item(springWater_->currentIndex())->setEnabled(false);
            springTimeout_->setValue(object.timer ? object.timer : 256);
            stateValues = {{0, "Available"}, {1, "Reserved for a visitor"}};
            stateDescription = "Visitor reservation, not water quantity. A nonzero saved state "
                               "makes AI water-source searches skip this spring. Reserving an "
                               "available spring starts a normal 5-slow-update timeout. Refilling "
                               "releases the reservation. Water level is edited separately.";
        }
    }
    if (cls == 24 || cls == 26)
    {
        stateValues.clear();
        const int phases = cls == 24 ? 16 : 4;
        for (int phase = 0; phase < phases; ++phase)
            stateValues[phase] =
                cls == 24
                    ? QString("Frame %1 / 8 · tick %2 / 2").arg(phase / 2 + 1).arg(phase % 2 + 1)
                    : QString("Tick %1 / 4").arg(phase + 1);
        stateDescription =
            cls == 24
                ? "Legacy animation cycles across eight frames, with two updates per frame. "
                  "The original sprite for this class has not been identified."
                : "Substep within the current probe frame. Animation and lifetime advance only "
                  "while the probe rests on the ground; four substeps advance the saved frame. "
                  "Changing this preserves the remaining lifetime.";
    }
    if (cls == 28)
    {
        stateValues = {{0, "Start (counter 0)"}, {1, "End (counter 24)"}};
        stateDescription = "Legacy crate animation moves its frame counter toward 0 or 24; the "
                           "timer toggles this target. The original crate sprite has only one "
                           "image.";
    }
    if (cls == 72)
    {
        stateValues = {{0, "Armed"}, {1, "Disabled"}};
        stateDescription =
            "An enemy villager touching an armed marker starts activity21 on its idle Home object. "
            "Any nonzero state disables that trigger. A legacy class108 unit contact sets state1. "
            "Changing this does not fire or reload the trap.";
    }
    if (cls == 110)
    {
        stateValues.clear();
        for (int phase = 0; phase < 14; ++phase)
            stateValues[phase] =
                QString("Frame %1 / 7 · tick %2 / 2").arg(phase / 2 + 1).arg(phase % 2 + 1);
        stateDescription =
            "Saved walking animation phase (0–13). It advances only while moving; "
            "a stopped cow retains its saved pose. Direction is stored separately. "
            "During milking the game hides the cow body; the editor keeps a faint silhouette.";
    }
    if (cls == 111)
    {
        stateValues = {{0, "Head up"}, {1, "Pecking"}};
        stateDescription = "Chicken pose within the saved facing direction. Daytime AI changes "
                           "this pose randomly. Egg availability is a separate activity; changing "
                           "the pose does not create an egg.";
    }
    if (cls == 37)
    {
        stateValues = {{0, "Owner only"}, {1, "All players"}};
        stateDescription = "In the running game, zero hides the mine from other players; any "
                           "nonzero value makes it visible to them. The editor shows all mines. "
                           "This does not arm, trigger or disarm the mine.";
    }
    if (cls == 194)
    {
        stateValues = {{36, "Spike trap"}, {37, "Land mine"}, {93, "Flame trap"}};
        stateDescription = "Trap class recorded by Detect traps. Spike traps use the spike marker; "
                           "mines and flame traps share the flame marker in the original. This "
                           "changes only the marker, not the underlying trap.";
    }
    if (cls == 197)
    {
        stateValues = {{0, "Ordinary shadow"}, {1, "Rock shadow"}};
        stateDescription = "Selects shadow.mfb or rockshad.mfb in the original Draw function. "
                           "Changing it preserves the shadow's links and the object casting it.";
    }
    if (cls == 169)
    {
        stateValues = {{0, "Closed"}, {1, "Half open"}, {2, "Open"}};
        stateDescription = "Saved door animation pose. Use Behavior → Passage mode to choose "
                           "always-open or automatic operation and its passage delay.";
    }
    if (cls == 171 || cls == 226)
        stateDescription =
            "Counter incremented for each generated object, wrapping after 255. The maximum number "
            "of living generated objects is a separate Generation setting.";
    if (spatialRules[cls].finishedClass)
        stateDescription =
            "Number of remaining construction work points. This is not a percentage. Editing the "
            "number does not add or remove material objects; zero can allow the original "
            "construction AI to finish the site.";
    if (cls == 199)
    {
        stateValues.clear();
        for (int step = 0; step < 4; ++step)
            stateValues[step] = QString("Step %1 / 4").arg(step + 1);
        stateDescription =
            "Tick within the current opening/closing animation frame. "
            "Use Behavior → Initial state to change the gate pose and passage together.";
    }
    if (withering)
    {
        stateValues.clear();
        stateDescription = QString("Winter withering: 0–107. The original advances this once per "
                                   "object update and removes the field at 108. Changing progress "
                                   "also updates its appearance. %1 updates remain for a standard "
                                   "live counter.")
                               .arg(qMax(0, wheatWitheringEnd - int(object.state)));
        wheatWitheringSlider_->setToolTip(stateDescription);
    }
    if (!stateValues.isEmpty())
    {
        populate(stateChoice_, stateValues,
                 (cls == 144 || cls == 37 || cls == 72) ? int(object.state != 0) : object.state);
        if (!stateValues.contains((cls == 144 || cls == 37 || cls == 72) ? int(object.state != 0)
                                                                         : object.state))
            if (auto model = qobject_cast<QStandardItemModel *>(stateChoice_->model()))
                model->item(stateChoice_->currentIndex())->setEnabled(false);
        stateEditor_->setCurrentWidget(stateChoice_);
        stateChoice_->setIconSize({28, 32});
        for (int i = 0; i < stateChoice_->count(); ++i)
            stateChoice_->setItemIcon(
                i,
                cls == 83 && mushroomVariants().contains(stateChoice_->itemData(i).toInt())
                    ? objectThumbnail(cls, 0, stateChoice_->itemData(i).toInt(), object.playerColor)
                : usesStateAsSpriteFrame(cls) &&
                        stateValues.contains(stateChoice_->itemData(i).toInt())
                    ? objectThumbnail(cls, object.unitType, object.frame, object.playerColor,
                                      object.activity, object.heading,
                                      stateChoice_->itemData(i).toInt())
                    : QIcon());
    }
    else
    {
        stateChoice_->clear();
        stateNumber_->setValue(object.state);
        stateEditor_->setCurrentWidget(stateNumber_);
    }
    const auto stateTip = stateDescription.isEmpty()
                              ? "Raw class-specific saved byte; its full meaning has not yet been "
                                "verified for this class. Changing it does not start an activity "
                                "or rebuild construction/collision state."
                              : stateDescription;
    setInspectorHelp(propertyForm, stateEditor_, stateTip);
    stateChoice_->setToolTip(stateEditor_->toolTip());
    stateNumber_->setToolTip(stateEditor_->toolTip());
    if (withering)
        wheatWitheringSlider_->setToolTip(stateEditor_->toolTip());
    QMap<int, QString> activityValues;
    QString activityDescription;
    for (const auto entry : activities_)
    {
        const auto record = entry.toObject();
        if (record["class_id"].toInt() != cls)
            continue;
        activityValues[record["activity"].toInt()] = record["label"].toString();
        if (record["activity"].toInt() == object.activity)
            activityDescription = record["description"].toString();
    }
    const bool activitySupported = cls == 171 || cls == 226 || cls == 199 || cls == 210 ||
                                   cls == 160 ||
                                   (cls == 78 && wheatStageError(object, 0).isEmpty());
    behaviorFields_->setRowVisible(activityEditor_, cls != 199 && cls != 169);
    if (cls == 171 || cls == 226)
        activityValues = {{0, "Generation enabled"}, {1, "Generation disabled"}};
    if (cls == 210 && (object.activity == 0 || object.activity == 110))
        activityDescription =
            "Saved lever pose only. This edit does not persist script global flags. The switching "
            "animations apply their flag changes when the mission runs.";
    if (cls == 160)
    {
        activityValues = potionVariants();
        activityDescription =
            "Selects the potion color. Its healing, random or intelligence effect occurs when "
            "collected in the running game; editing the color does not consume it.";
    }
    if (cls == 78)
    {
        activityValues.clear();
        for (const auto &stage : wheatStages)
            activityValues[int(stage.stage)] = QString::fromLatin1(stage.label);
        activityDescription =
            "Sets the crop stage. Withering starts with the native winter countdown "
            "for the previous stage and retains its pose until the next update. "
            "Reselecting Withering preserves its progress. Changing stage does "
            "not change the mission season; winter can restart withering.";
        if (!activitySupported)
            activityDescription = wheatStageError(object, 0);
    }
    if (auto label = qobject_cast<QLabel *>(behaviorFields_->labelForField(activityEditor_)))
        label->setText(cls == 78 ? "Crop stage" : "Current activity");
    populate(activityEditor_, activityValues, object.activity);
    activityEditor_->setIconSize({28, 32});
    for (int i = 0; i < activityEditor_->count(); ++i)
        activityEditor_->setItemIcon(
            i, cls == 160 && potionVariants().contains(activityEditor_->itemData(i).toInt())
                   ? objectThumbnail(cls, 0, 0, object.playerColor,
                                     activityEditor_->itemData(i).toInt())
                   : QIcon());
    activityEditor_->setEnabled(activitySupported);
    setInspectorHelp(behaviorFields_, activityEditor_,
                     (activitySupported || cls == 78)
                         ? activityDescription
                         : "Activity is shown for reference. Editing this "
                           "class's activities is not supported yet.");
    propertyHint_->setText("Changes apply immediately. Ctrl+Z: Undo.");
}
QJsonObject EditorWindow::report() const
{
    return {{"loaded", hasMission()},
            {"mission", missionName_},
            {"objects", view_->objectCount()},
            {"missing_sprites", view_->missingSpriteCount()},
            {"width", map_ ? int(map_->header.width) : 0},
            {"height", map_ ? int(map_->header.height) : 0}};
}
void EditorWindow::closeEvent(QCloseEvent *event)
{
    if (!confirmDiscard())
    {
        event->ignore();
        return;
    }
    preferences_.setValue("windowGeometry", saveGeometry());
    preferences_.setValue("windowState", saveState());
    preferences_.setValue("objectInspectorTab", preferredInspectorTab_);
    document_.rememberGraphLayout();
    rememberMapCamera();
    ++cameraGeneration_;
    cameraPending_ = false;
    if (recovery_)
        recovery_->clear();
    QMainWindow::closeEvent(event);
}
} // namespace bbmission
