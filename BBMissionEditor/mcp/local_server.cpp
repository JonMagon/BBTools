#include "local_server.h"
#include "stdio_server.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QLocalSocket>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>
#include <cstdio>
#include <memory>

namespace bbmission
{
QString localMcpEndpoint()
{
    const auto identity = QSettings().fileName();
    return "bbmissioneditor-" +
           QString::fromLatin1(
               QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Sha256)
                   .toHex()
                   .left(20));
}
LocalMcpServer::LocalMcpServer(EditorWindow &window) : window_(window)
{
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    QObject::connect(&server_, &QLocalServer::newConnection, &server_,
                     [this]
                     {
                         while (auto socket = server_.nextPendingConnection())
                         {
                             socket->setReadBufferSize(8 * 1024 * 1024 + 2);
                             auto session = new StdioServer(window_, socket);
                             QPointer<QLocalSocket> output(socket);
                             session->setOutput(
                                 [output](const QByteArray &bytes)
                                 {
                                     if (output)
                                         output->write(bytes);
                                 });
                             auto buffer = std::make_shared<QByteArray>();
                             QObject::connect(socket, &QLocalSocket::readyRead, session,
                                              [socket, session, buffer]
                                              {
                                                  buffer->append(socket->readAll());
                                                  for (qsizetype end;
                                                       (end = buffer->indexOf('\n')) >= 0;)
                                                  {
                                                      if (end > 8 * 1024 * 1024)
                                                      {
                                                          socket->abort();
                                                          return;
                                                      }
                                                      const auto line = buffer->left(end);
                                                      buffer->remove(0, end + 1);
                                                      session->receiveLine(line);
                                                  }
                                                  if (buffer->size() > 8 * 1024 * 1024)
                                                      socket->abort();
                                              });
                             QObject::connect(socket, &QLocalSocket::disconnected, socket,
                                              &QObject::deleteLater);
                         }
                     });
}
LocalMcpServer::~LocalMcpServer()
{
    stop();
}
bool LocalMcpServer::start(QString &error)
{
    if (active())
        return true;
    const auto endpoint = localMcpEndpoint();
    lock_ = std::make_unique<QLockFile>(QDir(QDir::tempPath()).filePath(endpoint + ".lock"));
    lock_->setStaleLockTime(0);
    if (!lock_->tryLock(0))
    {
        error = "Another editor already has MCP enabled for this settings profile.";
        lock_.reset();
        return false;
    }
    if (server_.listen(endpoint))
        return true;
    if (server_.serverError() == QAbstractSocket::AddressInUseError)
    {
        QLocalSocket probe;
        probe.connectToServer(endpoint);
        if (!probe.waitForConnected(100) && probe.error() == QLocalSocket::ConnectionRefusedError)
        {
            QLocalServer::removeServer(endpoint);
            if (server_.listen(endpoint))
                return true;
        }
    }
    error = "Could not enable MCP: " + server_.errorString();
    lock_.reset();
    return false;
}
void LocalMcpServer::stop()
{
    server_.close();
    const auto sockets = server_.findChildren<QLocalSocket *>();
    for (auto socket : sockets)
        socket->abort();
    lock_.reset();
}
int runLocalMcpBridge()
{
    QLocalSocket socket;
    QElapsedTimer timeout;
    timeout.start();
    do
    {
        socket.abort();
        socket.connectToServer(localMcpEndpoint());
        if (socket.waitForConnected(100))
            break;
        QThread::msleep(50);
    } while (timeout.elapsed() < 3000);
    if (socket.state() != QLocalSocket::ConnectedState)
    {
        std::fputs("Open BBMissionEditor and enable Tools > Enable MCP server, then reconnect the "
                   "MCP client.\n",
                   stderr);
        return 1;
    }
    QObject::connect(&socket, &QLocalSocket::readyRead, &socket,
                     [&socket] { writeMcpOutput(socket.readAll()); });
    QObject::connect(&socket, &QLocalSocket::disconnected, &socket,
                     [] { QCoreApplication::exit(0); });
    auto reader = new StdinReader;
    QObject::connect(
        reader, &StdinReader::message, &socket,
        [&socket](const QByteArray &line) { socket.write(line + '\n'); }, Qt::QueuedConnection);
    QObject::connect(
        reader, &StdinReader::exhausted, &socket, [] { QCoreApplication::exit(0); },
        Qt::QueuedConnection);
    QObject::connect(reader, &QThread::finished, reader, &QObject::deleteLater);
    reader->start();
    return QCoreApplication::exec();
}
} // namespace bbmission
