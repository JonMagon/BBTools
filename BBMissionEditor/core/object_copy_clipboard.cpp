#include "object_copy_plan.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>
#include <stdexcept>

namespace bbmission
{
namespace
{
constexpr qsizetype MaximumClipboardBytes = 64 * 1024 * 1024;
constexpr auto ClipboardFormat = "BBMissionEditor.Objects";
[[noreturn]] void invalidClipboard(const char *message)
{
    throw std::runtime_error(message);
}
} // namespace

QByteArray encodeObjectCopyPlan(const ObjectCopyPlan &plan)
{
    if (!plan.source)
        invalidClipboard("The object copy has no source snapshot");
    const auto validated = planObjectCopy(*plan.source, plan.selected);
    // Objects do not copy mission scripts. Use the last valid native script
    // tail as a parsing carrier so an unfinished condition in the script editor
    // cannot prevent copying map objects or leak into a native saved mission.
    const auto &source = *validated.source;
    const auto carrier =
        source.serializePrefix() + source.scripts.source.mid(source.scripts.scriptStart);
    NativeMap::parse(carrier);
    QJsonArray selected;
    for (int slot : validated.selected)
        selected.append(slot);
    const auto bytes =
        QJsonDocument(QJsonObject{{"format", ClipboardFormat},
                                  {"version", 1},
                                  {"selected", selected},
                                  {"source", QString::fromLatin1(carrier.toBase64())}})
            .toJson(QJsonDocument::Compact);
    if (bytes.size() > MaximumClipboardBytes)
        invalidClipboard("The object copy exceeds the clipboard size limit");
    return bytes;
}

ObjectCopyPlan decodeObjectCopyPlan(const QByteArray &bytes)
{
    if (bytes.isEmpty() || bytes.size() > MaximumClipboardBytes)
        invalidClipboard("Invalid object clipboard size");
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        invalidClipboard("The object clipboard is not valid JSON");
    const auto object = document.object();
    if (object.value("format").toString() != QLatin1String(ClipboardFormat) ||
        !object.value("version").isDouble() || object.value("version").toDouble() != 1)
        invalidClipboard("Unsupported object clipboard format");
    if (!object.value("selected").isArray() || !object.value("source").isString())
        invalidClipboard("The object clipboard is missing its selection or source");
    const auto selected = object.value("selected").toArray();
    if (selected.isEmpty() || selected.size() > 4999)
        invalidClipboard("Invalid object clipboard selection size");
    QList<int> selection;
    QSet<int> seen;
    for (const auto value : selected)
    {
        const double slot = value.toDouble(-1);
        if (!value.isDouble() || slot < 1 || slot >= 5000 || std::floor(slot) != slot ||
            seen.contains(int(slot)))
            invalidClipboard("Invalid or duplicate slot in object clipboard selection");
        seen.insert(int(slot));
        selection.append(int(slot));
    }
    const auto decoded = QByteArray::fromBase64Encoding(
        object.value("source").toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded || decoded.decoded.isEmpty())
        invalidClipboard("Invalid encoded object source snapshot");
    return planObjectCopy(NativeMap::parse(decoded.decoded), selection);
}
} // namespace bbmission
