#include "mission_document.h"
#include <cmath>
#include <stdexcept>

namespace bbmission
{
namespace
{
constexpr qsizetype maximumRecoverySize = 128 * 1024 * 1024;
struct Recovery
{
    std::shared_ptr<NativeMap> map;
    QByteArray baseline;
    QString sourcePath;
    QMap<int, QPointF> positions;
    bool incomplete = false;
};
[[noreturn]] void invalidRecovery()
{
    throw std::runtime_error(
        "The recovery file is incomplete, damaged or from an unsupported version");
}
QByteArray decodeBytes(const QJsonValue &value)
{
    if (!value.isString())
        invalidRecovery();
    const auto encoded = value.toString().toLatin1();
    const auto decoded =
        QByteArray::fromBase64Encoding(encoded, QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded)
        invalidRecovery();
    return decoded.decoded;
}
int integer(const QJsonValue &value, int maximum)
{
    const double number = value.toDouble(-1);
    if (!value.isDouble() || number < 0 || number > maximum || number != std::floor(number))
        invalidRecovery();
    return int(number);
}
Recovery decodeRecovery(const QByteArray &data)
{
    if (data.isEmpty() || data.size() > maximumRecoverySize)
        invalidRecovery();
    const auto envelope = QJsonDocument::fromJson(data).object();
    if (envelope.value("format").toString() != "BBMissionEditor recovery" ||
        envelope.value("version").toInt(-1) != 1)
        invalidRecovery();
    const auto payload = decodeBytes(envelope.value("payload"));
    const auto digest =
        QString::fromLatin1(QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex());
    if (envelope.value("sha256").toString() != digest)
        invalidRecovery();
    const auto json = QJsonDocument::fromJson(payload).object();
    if (!json.value("name").isString() || !json.value("sourcePath").isString() ||
        !json.value("positions").isArray() || !json.value("unconnected").isArray())
        invalidRecovery();
    Recovery result;
    const auto carrier = decodeBytes(json.value("mission"));
    result.map =
        std::make_shared<NativeMap>(NativeMap::parse(carrier, json.value("name").toString()));
    if (result.map->serialize() != carrier)
        invalidRecovery();
    result.baseline = decodeBytes(json.value("baseline"));
    if (!result.baseline.isEmpty() &&
        NativeMap::parse(result.baseline).serialize() != result.baseline)
        invalidRecovery();
    result.sourcePath = json.value("sourcePath").toString();
    if (!result.sourcePath.isEmpty() &&
        (!QFileInfo(result.sourcePath).isAbsolute() || result.baseline.isEmpty()))
        invalidRecovery();
    QSet<QPair<int, QPair<int, int>>> seen;
    for (const auto &entry : json.value("unconnected").toArray())
    {
        if (!entry.isArray() || entry.toArray().size() != 3)
            invalidRecovery();
        const auto row = entry.toArray();
        const int chain = integer(row[0], bb::ChainCount - 1),
                  block = integer(row[1], bb::BlockCount - 1);
        auto &events = result.map->scripts.chains[chain].blocks[block].events;
        const int index = integer(row[2], int(events.size()) - 1);
        const auto key = qMakePair(chain, qMakePair(block, index));
        if (seen.contains(key) || events[index].destination != 0)
            invalidRecovery();
        seen.insert(key);
        events[index].destination.reset();
        result.incomplete = true;
    }
    const auto positions = json.value("positions").toArray();
    if (positions.size() > bb::ChainCount * bb::BlockCount)
        invalidRecovery();
    for (const auto &entry : positions)
    {
        if (!entry.isArray() || entry.toArray().size() != 3)
            invalidRecovery();
        const auto row = entry.toArray();
        const int key = integer(row[0], bb::ChainCount * bb::BlockCount - 1);
        const double x = row[1].toDouble(qQNaN()), y = row[2].toDouble(qQNaN());
        if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 1e7 || std::abs(y) > 1e7 ||
            result.positions.contains(key))
            invalidRecovery();
        result.positions[key] = {x, y};
    }
    return result;
}
} // namespace
QByteArray MissionDocument::recoveryData() const
{
    if (!map_)
        throw std::runtime_error("Open a mission first");
    auto carrier = *map_;
    QJsonArray unconnected, positions;
    for (int chain = 0; chain < bb::ChainCount; ++chain)
        for (int block = 0; block < bb::BlockCount; ++block)
        {
            auto &events = carrier.scripts.chains[chain].blocks[block].events;
            for (int index = 0; index < int(events.size()); ++index)
                if (!events[index].destination)
                {
                    unconnected.append(QJsonArray{chain, block, index});
                    events[index].destination = 0;
                }
        }
    for (auto it = graphPositions_.cbegin(); it != graphPositions_.cend(); ++it)
        positions.append(QJsonArray{it.key(), it.value().x(), it.value().y()});
    // Temporary destination zero exists only inside this editor-specific archive.
    // It is never exposed as a playable MIS or used as a replacement for a draft.
    const QJsonObject json{
        {"mission", QString::fromLatin1(carrier.serialize().toBase64())},
        {"baseline", QString::fromLatin1(savedBytes_.toBase64())},
        {"name", sourcePath_.isEmpty() ? map_->scripts.name : QFileInfo(sourcePath_).fileName()},
        {"sourcePath", sourcePath_},
        {"positions", positions},
        {"unconnected", unconnected}};
    const auto payload = QJsonDocument(json).toJson(QJsonDocument::Compact);
    const QJsonObject envelope{
        {"format", "BBMissionEditor recovery"},
        {"version", 1},
        {"payload", QString::fromLatin1(payload.toBase64())},
        {"sha256", QString::fromLatin1(
                       QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex())}};
    const auto data = QJsonDocument(envelope).toJson(QJsonDocument::Compact);
    if (data.size() > maximumRecoverySize)
        throw std::runtime_error("The mission exceeds the recovery file size limit");
    return data;
}
QString MissionDocument::recoveryName(const QByteArray &data)
{
    return decodeRecovery(data).map->scripts.name;
}
void MissionDocument::restoreRecovery(const QByteArray &data)
{
    auto recovered = decodeRecovery(data);
    const auto semantic = recovered.map->scripts.semantic();
    const auto bytes = recovered.incomplete ? QByteArray{} : recovered.map->serialize();
    const auto identity =
        recovered.incomplete
            ? QByteArray("script-draft:") +
                  QCryptographicHash::hash(
                      recovered.map->serializePrefix() + semantic +
                          recovered.map->scripts.source.mid(recovered.map->scripts.scriptChainsEnd),
                      QCryptographicHash::Sha256)
            : bytes;
    rememberGraphLayout();
    map_ = std::move(recovered.map);
    sourcePath_ = recovered.sourcePath;
    savedBytes_ = recovered.baseline;
    currentBytes_ = bytes;
    currentSemantic_ = semantic;
    currentIdentity_ = identity;
    graphPositions_ = std::move(recovered.positions);
    undo_.clear();
    emit replaced();
    emit changed(-1);
    emit dirtyChanged(dirty());
}
} // namespace bbmission
