#include "recovery_store.h"
#include <stdexcept>

namespace bbmission
{
namespace
{
[[noreturn]] void fileError(const QString &message)
{
    throw std::runtime_error(message.toStdString());
}
} // namespace
RecoveryFile::RecoveryFile(QString path) : path_(std::move(path)), lock_(path_ + ".lock")
{
    lock_.setStaleLockTime(0);
}
QByteArray RecoveryFile::read() const
{
    QFile file(path_);
    if (!file.open(QIODevice::ReadOnly) || file.size() <= 0 || file.size() > 128 * 1024 * 1024)
        fileError("Cannot read recovery file: " + path_);
    const auto data = file.readAll();
    if (file.error() != QFileDevice::NoError)
        fileError("Cannot read recovery file: " + path_);
    return data;
}
void RecoveryFile::discard()
{
    if (QFile::exists(path_) && !QFile::remove(path_))
        fileError("Cannot remove recovery file: " + path_);
}
RecoveryStore::RecoveryStore(MissionDocument &document, QString directory, QObject *parent)
    : QObject(parent), document_(document), directory_(std::move(directory))
{
    timer_.setSingleShot(true);
    timer_.setInterval(1500);
    connect(&timer_, &QTimer::timeout, this, [this] { flush(); });
    connect(&document_, &MissionDocument::replaced, this, &RecoveryStore::clear);
    connect(&document_, &MissionDocument::changed, this, [this](int) { schedule(); });
    connect(&document_, &MissionDocument::dirtyChanged, this,
            [this](bool dirty) { dirty ? schedule() : clear(); });
    schedule();
}
void RecoveryStore::schedule()
{
    // Do not restart on every keystroke: continuous editing must still checkpoint.
    if (document_.dirty() && !timer_.isActive())
        timer_.start();
}
bool RecoveryStore::flush()
{
    timer_.stop();
    if (!document_.dirty())
    {
        clear();
        return true;
    }
    try
    {
        const auto data = document_.recoveryData();
        if (!lock_)
        {
            if (directory_.isEmpty() || !QDir().mkpath(directory_))
                fileError("Cannot create recovery folder: " + directory_);
            path_ =
                QDir(directory_)
                    .filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + ".bbrecovery");
            auto lock = std::make_unique<QLockFile>(path_ + ".lock");
            lock->setStaleLockTime(0);
            if (!lock->tryLock())
                fileError("Cannot lock recovery file: " + path_);
            lock_ = std::move(lock);
        }
        QSaveFile file(path_);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
            fileError("Cannot update recovery file: " + path_);
        return true;
    }
    catch (const std::exception &error)
    {
        emit errorReported(QString::fromUtf8(error.what()));
        return false;
    }
}
void RecoveryStore::clear()
{
    timer_.stop();
    if (!path_.isEmpty() && QFile::exists(path_) && !QFile::remove(path_))
    {
        emit errorReported("Cannot remove recovery file: " + path_);
        return;
    }
    lock_.reset();
    path_.clear();
}
std::vector<std::unique_ptr<RecoveryFile>> RecoveryStore::available(const QString &directory)
{
    std::vector<std::unique_ptr<RecoveryFile>> files;
    const QDir folder(directory);
    // Never scan the working directory when no recovery directory was provided.
    if (directory.isEmpty() || !folder.exists())
        return files;
    for (const auto &entry :
         folder.entryInfoList({"*.bbrecovery"}, QDir::Files | QDir::NoSymLinks, QDir::Time))
    {
        auto file = std::unique_ptr<RecoveryFile>(new RecoveryFile(entry.absoluteFilePath()));
        if (file->lock_.tryLock())
            files.push_back(std::move(file));
    }
    return files;
}
} // namespace bbmission
