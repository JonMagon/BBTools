#include "editor_window.h"
#include "recovery_store.h"
#include "script_panel.h"
#include <stdexcept>

namespace bbmission
{
void EditorWindow::enableRecovery(const QString &directory)
{
    if (directory.isEmpty())
        throw std::runtime_error("A recovery folder is required");
    if (recovery_)
        return;
    recovery_ = std::make_unique<RecoveryStore>(document_, directory);
    connect(recovery_.get(), &RecoveryStore::errorReported, this, [this](const QString &message)
            { statusBar()->showMessage("Recovery unavailable: " + message, 15000); });
    findChild<QAction *>("recoverMissions")->setEnabled(true);
    QTimer::singleShot(0, this, [this] { recoverUnsavedMissions(true); });
}
bool EditorWindow::restoreRecoveryFile(RecoveryFile &file)
{
    const auto data = file.read();
    const auto name = MissionDocument::recoveryName(data); // Validate before changing the window.
    if (gameDirectory_.isEmpty())
        chooseGameDirectory();
    if (gameDirectory_.isEmpty())
        return false;
    auto artwork = std::make_unique<assets::Sprites>(gameDirectory_.toStdString());
    if (!confirmDiscard())
        return false;
    rememberMapCamera();
    resetObjectFilters_->click();
    inspectedTile_.reset();
    selectAction_->setChecked(true);
    art_ = std::move(artwork);
    thumbnailCache_.clear();
    missionName_ = name.isEmpty() ? "Recovered.MIS" : name;
    renderedPrefix_.clear();
    if (scriptPanel_)
        scriptPanel_->prepareMissionLoad(gameDirectory_);
    map_ = nullptr;
    cameraPending_ = false;
    ++cameraGeneration_;
    document_.restoreRecovery(data);
    showWorldSettings();
    // Transfer the snapshot to this live session before removing the old file.
    // If writing fails, retain the old recovery instead of risking the only copy.
    if (!recovery_->flush())
        return true;
    file.discard();
    statusBar()->showMessage(
        "Recovered unsaved changes. Undo history starts here; save the mission to keep them.",
        12000);
    return true;
}
void EditorWindow::recoverUnsavedMissions(bool automatic)
{
    if (!recovery_)
        return;
    auto files = RecoveryStore::available(recovery_->directory());
    if (files.empty())
    {
        if (!automatic)
            statusBar()->showMessage("No unsaved missions to recover.", 6000);
        return;
    }
    QDialog dialog(this);
    dialog.setObjectName("recoveryDialog");
    dialog.setWindowTitle("Recover unsaved missions");
    dialog.resize(600, 330);
    auto layout = new QVBoxLayout(&dialog);
    auto hint =
        new QLabel("These snapshots belong to editor sessions that are no longer running. "
                   "Restore opens the unsaved changes; it does not replace the mission file.");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto list = new QListWidget;
    list->setObjectName("recoveryList");
    for (int index = 0; index < int(files.size()); ++index)
    {
        const QFileInfo info(files[index]->path());
        QString name;
        try
        {
            name = MissionDocument::recoveryName(files[index]->read());
            if (name.isEmpty())
                name = "Untitled mission";
        }
        catch (const std::exception &)
        {
            name = "Unreadable recovery";
        }
        auto item = new QListWidgetItem(
            name + " · " + info.lastModified().toLocalTime().toString("yyyy-MM-dd HH:mm:ss"), list);
        item->setData(Qt::UserRole, index);
        item->setToolTip(info.absoluteFilePath());
    }
    layout->addWidget(list);
    auto buttons = new QDialogButtonBox;
    auto restore = buttons->addButton("Restore", QDialogButtonBox::ActionRole);
    auto remove = buttons->addButton("Delete snapshot", QDialogButtonBox::DestructiveRole);
    auto later = buttons->addButton("Later", QDialogButtonBox::RejectRole);
    restore->setObjectName("restoreRecovery");
    remove->setObjectName("deleteRecovery");
    later->setObjectName("leaveRecovery");
    later->setDefault(true);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(list, &QListWidget::currentRowChanged, &dialog,
            [=](int row)
            {
                restore->setEnabled(row >= 0);
                remove->setEnabled(row >= 0);
            });
    list->setCurrentRow(0);
    connect(restore, &QPushButton::clicked, &dialog,
            [&]
            {
                if (!list->currentItem())
                    return;
                try
                {
                    const auto index = list->currentItem()->data(Qt::UserRole).toInt();
                    if (restoreRecoveryFile(*files[index]))
                        dialog.accept();
                }
                catch (const std::exception &error)
                {
                    QMessageBox::warning(&dialog, "Recover mission",
                                         QString::fromUtf8(error.what()));
                }
            });
    connect(remove, &QPushButton::clicked, &dialog,
            [&]
            {
                auto item = list->currentItem();
                if (!item || QMessageBox::question(&dialog, "Delete recovery",
                                                   "Delete this recovery snapshot permanently?",
                                                   QMessageBox::Yes | QMessageBox::No,
                                                   QMessageBox::No) != QMessageBox::Yes)
                    return;
                try
                {
                    files[item->data(Qt::UserRole).toInt()]->discard();
                    delete item;
                    if (!list->count())
                        dialog.accept();
                }
                catch (const std::exception &error)
                {
                    QMessageBox::warning(&dialog, "Delete recovery",
                                         QString::fromUtf8(error.what()));
                }
            });
    dialog.exec();
}
} // namespace bbmission
