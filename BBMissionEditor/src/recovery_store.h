#pragma once
#include "mission_document.h"
#include <QLockFile>
#include <QTimer>

namespace bbmission
{
// A lease prevents another running editor from offering or deleting this file.
class RecoveryFile
{
  public:
    const QString &path() const
    {
        return path_;
    }
    QByteArray read() const;
    void discard();

  private:
    friend class RecoveryStore;
    explicit RecoveryFile(QString path);
    QString path_;
    QLockFile lock_;
};

class RecoveryStore : public QObject
{
    Q_OBJECT
  public:
    RecoveryStore(MissionDocument &document, QString directory, QObject *parent = nullptr);
    static std::vector<std::unique_ptr<RecoveryFile>> available(const QString &directory);
    const QString &directory() const
    {
        return directory_;
    }
    QString path() const
    {
        return path_;
    }
    bool flush();
    void clear();

  signals:
    void errorReported(const QString &message);

  private:
    void schedule();
    MissionDocument &document_;
    QString directory_, path_;
    std::unique_ptr<QLockFile> lock_;
    QTimer timer_;
};
} // namespace bbmission
