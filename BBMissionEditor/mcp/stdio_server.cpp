#include "stdio_server.h"
#include "json_args.h"
#include <QCoreApplication>
#include <cstdio>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace bbmission
{
void StdinReader::run()
{
    constexpr size_t maximum = 8 * 1024 * 1024;
    QByteArray line;
    bool oversized = false;
#ifdef Q_OS_WIN
    char input[8192];
    DWORD available = 0, offset = 0;
    const auto next = [&]() -> int
    {
        if (offset == available)
        {
            if (!ReadFile(GetStdHandle(STD_INPUT_HANDLE), input, sizeof(input), &available,
                          nullptr) ||
                !available)
                return EOF;
            offset = 0;
        }
        return static_cast<unsigned char>(input[offset++]);
    };
#else
    const auto next = [] { return std::fgetc(stdin); };
#endif
    for (int c; (c = next()) != EOF;)
    {
        if (c == '\n')
        {
            // A sentinel triggers a parse error without retaining an oversized
            // request. Keep reading so the stream remains aligned.
            emit message(oversized ? QByteArray("oversized MCP request") : line);
            line.clear();
            oversized = false;
        }
        else if (size_t(line.size()) < maximum && !oversized)
            line.append(char(c));
        else
        {
            line.clear();
            oversized = true;
        }
    }
    if (!line.isEmpty() || oversized)
        emit message(oversized ? QByteArray("oversized MCP request") : line);
    emit exhausted();
}
StdioServer::StdioServer(EditorWindow &window, QObject *parent) : QObject(parent), tools_(window) {}
void StdioServer::start()
{
    // Blocking standard input is handled outside the GUI thread on both OSes.
    // The reader self-deletes on EOF. If the GUI closes first, process teardown
    // owns the still-blocked reader; do not destroy a running QThread.
    auto reader = new StdinReader;
    connect(reader, &StdinReader::message, this, &StdioServer::receive, Qt::QueuedConnection);
    connect(
        reader, &StdinReader::exhausted, this, [] { QCoreApplication::exit(0); },
        Qt::QueuedConnection);
    connect(reader, &QThread::finished, reader, &QObject::deleteLater);
    reader->start();
}
void StdioServer::write(const QJsonObject &message)
{
    auto bytes = QJsonDocument(message).toJson(QJsonDocument::Compact);
    bytes.append('\n');
    if (output_)
        output_(bytes);
    else
        writeMcpOutput(bytes);
}
void writeMcpOutput(const QByteArray &bytes)
{
#ifdef Q_OS_WIN
    // GUI-subsystem executables may not initialize CRT stdin/stdout. MCP clients
    // supply native pipe handles, which work without attaching a console.
    DWORD offset = 0;
    while (offset < DWORD(bytes.size()))
    {
        DWORD written = 0;
        if (!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), bytes.constData() + offset,
                       DWORD(bytes.size()) - offset, &written, nullptr) ||
            !written)
            return;
        offset += written;
    }
#else
    std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stdout);
    std::fflush(stdout);
#endif
}
void StdioServer::receive(const QByteArray &line)
{
    QJsonParseError parse;
    const auto document = QJsonDocument::fromJson(line, &parse);
    QJsonValue id(QJsonValue::Null);
    const auto error = [&](int code, const QString &message)
    {
        write({{"jsonrpc", "2.0"},
               {"id", id},
               {"error", QJsonObject{{"code", code}, {"message", message}}}});
    };
    if (parse.error != QJsonParseError::NoError)
    {
        error(-32700, "Invalid JSON or oversized request");
        return;
    }
    if (!document.isObject())
    {
        error(-32600, "Expected a JSON-RPC request object");
        return;
    }
    const auto request = document.object();
    const bool notification = !request.contains("id");
    if (!notification)
        id = request["id"];
    if (request["jsonrpc"] != "2.0" || !request["method"].isString() ||
        (!notification && !id.isString() &&
         (!id.isDouble() || std::floor(id.toDouble()) != id.toDouble())) ||
        (request.contains("params") && !request["params"].isObject()))
    {
        if (!notification)
            error(-32600, "Invalid JSON-RPC request");
        return;
    }
    const auto method = request["method"].toString();
    const auto params = request["params"].toObject();
    if (notification)
    {
        if (method == "notifications/initialized" && negotiated_)
            ready_ = true;
        return;
    }
    QJsonObject result;
    if (method == "initialize")
    {
        if (negotiated_)
        {
            error(-32600, "Already initialized");
            return;
        }
        if (!params["protocolVersion"].isString() || !params["capabilities"].isObject() ||
            !params["clientInfo"].isObject())
        {
            error(-32602, "initialize requires protocolVersion, capabilities and clientInfo");
            return;
        }
        const auto version = params["protocolVersion"].toString();
        const QStringList supported{"2024-11-05", "2025-03-26", "2025-06-18", "2025-11-25"};
        result = {{"protocolVersion", supported.contains(version) ? version : "2025-11-25"},
                  {"serverInfo", QJsonObject{{"name", "BBMissionEditor"}, {"version", "0.1"}}},
                  {"capabilities", QJsonObject{{"tools", QJsonObject{}}}},
                  {"instructions", EditorTools::instructions()}};
        negotiated_ = true;
    }
    else if (method == "ping")
    {
    }
    else if (!ready_)
    {
        error(-32000, "Complete initialize and notifications/initialized first");
        return;
    }
    else if (method == "tools/list")
        result = {{"tools", tools_.list()}};
    else if (method == "tools/call")
    {
        if (!params["name"].isString() ||
            (params.contains("arguments") && !params["arguments"].isObject()))
        {
            error(-32602, "tools/call requires name and object arguments");
            return;
        }
        const auto name = params["name"].toString();
        bool known = false;
        for (const auto &tool : tools_.list())
            known |= tool.toObject()["name"] == name;
        if (!known)
        {
            error(-32602, "Unknown tool: " + name);
            return;
        }
        try
        {
            result = tools_.call(name, params["arguments"].toObject());
        }
        catch (const std::exception &e)
        {
            result = {{"isError", true},
                      {"content", QJsonArray{QJsonObject{{"type", "text"},
                                                         {"text", QString::fromUtf8(e.what())}}}}};
        }
    }
    else
    {
        error(-32601, "Method not found: " + method);
        return;
    }
    write({{"jsonrpc", "2.0"}, {"id", id}, {"result", result}});
}
} // namespace bbmission
