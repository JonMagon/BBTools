#pragma once
#include "editor_tools.h"
#include <QObject>
#include <QThread>
#include <functional>
namespace bbmission
{
void writeMcpOutput(const QByteArray &bytes);
class StdinReader : public QThread
{
    Q_OBJECT
  protected:
    void run() override;
  signals:
    void message(const QByteArray &line);
    void exhausted();
};
class StdioServer : public QObject
{
    Q_OBJECT
  public:
    explicit StdioServer(EditorWindow &window, QObject *parent = nullptr);
    void start();
    void setOutput(std::function<void(const QByteArray &)> output)
    {
        output_ = std::move(output);
    }
    void receiveLine(const QByteArray &line)
    {
        receive(line);
    }

  private:
    void receive(const QByteArray &line);
    void write(const QJsonObject &message);
    EditorTools tools_;
    bool negotiated_ = false;
    bool ready_ = false;
    std::function<void(const QByteArray &)> output_;
};
} // namespace bbmission
