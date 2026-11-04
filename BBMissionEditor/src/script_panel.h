#pragma once
#include "editor.h"
#include "mission_document.h"
#include "object_references.h"

namespace bbmission
{
class ScriptPanel : public QDockWidget
{
    Q_OBJECT
  public:
    ScriptPanel(MissionDocument &document, const QString &gameDirectory, QWidget *parent = nullptr);
    ~ScriptPanel() override;
    bool commitInputs();
    void focusReference(const ScriptObjectReference &reference);
    void focusRecord(int chain, int block, int kind, int index);
    void prepareMissionLoad(const QString &gameDirectory);
    void markSaved(const QString &name, const QString &path);
    bb::Editor *editor() const
    {
        return editor_;
    }
  signals:
    void historyRequested(bool redo);
    void objectRequested(int slot);
    void tileRequested(QPoint tile);
    void pickRequested(bb::Choice *field);
    void pickCancelled();
    void tilePickRequested(QWidget *form, std::function<void(QPoint)> apply);
    void checksRequested();
    void saveRequested();
    void errorReported(QString message);

  protected:
    void closeEvent(QCloseEvent *event) override;

  private:
    void synchronize();
    QPointer<bb::RecordButton> navigationRow_;
    quint64 navigationGeneration_ = 0;
    MissionDocument &document_;
    bb::Editor *editor_ = nullptr;
    bool recording_ = false;
    bool newMission_ = true;
    QString gameDirectory_;
};
} // namespace bbmission
