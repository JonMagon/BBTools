#pragma once
#include <QLocalServer>
#include <QLockFile>
#include <memory>

namespace bbmission
{
class EditorWindow;
QString localMcpEndpoint();
class LocalMcpServer
{
  public:
    explicit LocalMcpServer(EditorWindow &window);
    ~LocalMcpServer();
    bool start(QString &error);
    void stop();
    bool active() const
    {
        return server_.isListening();
    }

  private:
    EditorWindow &window_;
    QLocalServer server_;
    std::unique_ptr<QLockFile> lock_;
};
int runLocalMcpBridge();
} // namespace bbmission
