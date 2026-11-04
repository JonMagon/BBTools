#pragma once
#include <QtCore>
#include <cmath>
#include <optional>
#include <stdexcept>
namespace bbmission::mcp
{
[[noreturn]] inline void fail(const QString &message)
{
    throw std::runtime_error(message.toStdString());
}
inline void keys(const QJsonObject &o, const QStringList &allowed)
{
    for (auto it = o.begin(); it != o.end(); ++it)
        if (!allowed.contains(it.key()))
            fail("Unknown argument: " + it.key());
}
inline double number(const QJsonObject &o, const QString &key, double low, double high,
                     std::optional<double> fallback = {})
{
    if (!o.contains(key) && fallback)
        return *fallback;
    const auto v = o.value(key);
    if (!v.isDouble() || !std::isfinite(v.toDouble()) || v.toDouble() < low || v.toDouble() > high)
        fail(QString("%1 must be a number in [%2, %3]").arg(key).arg(low).arg(high));
    return v.toDouble();
}
inline qint64 integer(const QJsonObject &o, const QString &key, qint64 low, qint64 high,
                      std::optional<qint64> fallback = {})
{
    const double n = number(o, key, double(low), double(high),
                            fallback ? std::optional<double>(double(*fallback)) : std::nullopt);
    if (std::floor(n) != n)
        fail(key + " must be an integer");
    return qint64(n);
}
inline QString string(const QJsonObject &o, const QString &key, const QString &fallback = {})
{
    if (!o.contains(key))
        return fallback;
    if (!o[key].isString())
        fail(key + " must be a string");
    return o[key].toString();
}
inline bool boolean(const QJsonObject &o, const QString &key, bool fallback = false)
{
    if (!o.contains(key))
        return fallback;
    if (!o[key].isBool())
        fail(key + " must be boolean");
    return o[key].toBool();
}
inline QJsonArray array(const QJsonObject &o, const QString &key, int maximum = 4096)
{
    if (!o[key].isArray() || o[key].toArray().size() > maximum)
        fail(key + " must be an array with at most " + QString::number(maximum) + " items");
    return o[key].toArray();
}
inline QJsonObject object(const QJsonValue &v, const QString &name)
{
    if (!v.isObject())
        fail(name + " must be an object");
    return v.toObject();
}
inline QJsonObject schema(const QJsonObject &properties, const QJsonArray &required = {})
{
    return {{"type", "object"},
            {"properties", properties},
            {"required", required},
            {"additionalProperties", false}};
}
inline QJsonObject type(const char *t, const QString &description = {})
{
    QJsonObject o{{"type", t}};
    if (!description.isEmpty())
        o["description"] = description;
    return o;
}
inline QJsonObject result(const QJsonObject &data)
{
    return {{"content",
             QJsonArray{QJsonObject{
                 {"type", "text"},
                 {"text", QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact))}}}},
            {"structuredContent", data},
            {"isError", false}};
}
} // namespace bbmission::mcp
