#include "native_map.h"
#include "saved_players.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace bbmission
{
namespace
{
template <class T> void appendDisk(QByteArray &bytes, const T &value)
{
    bytes.append(reinterpret_cast<const char *>(&value), sizeof(value));
}

SavedPlayerReferencesDisk initialPlayer(int id)
{
    // GamePlayer::Init (0x427a80) on fresh zero-initialized player storage.
    SavedPlayerReferencesDisk player{};
    std::memcpy(player.name.data(), "Computer", 8);
    player.id = player.color = quint8(id);
    player.humanControlled = qToLittleEndian(qint32(id == 0));
    player.gold = qToLittleEndian(qint32(8000));
    // Init copies the low 16 bits from each ResourceInfos entry, not its
    // packed 32-bit price/metadata word.
    constexpr std::array<quint16, 21> prices{0,   50, 2000, 0, 320, 80, 500, 50,  0, 100, 60,
                                             150, 20, 0,    0, 0,   0,  0,   100, 0, 0};
    for (size_t i = 0; i < prices.size(); ++i)
        player.prices[i] = qToLittleEndian(prices[i]);
    for (auto entry : {std::pair{1, 8},
                       {2, 8},
                       {7, 9},
                       {9, 8},
                       {8, 9},
                       {6, 8},
                       {4, 8},
                       {3, 7},
                       {20, 7},
                       {5, 6},
                       {19, 10}})
        player.aiWantedUnits[size_t(entry.first)] = quint8(entry.second);
    player.areaX2 = player.areaY2 = qToLittleEndian(qint32(191));
    return player;
}
} // namespace

NativeMap NativeMap::createNew(const NewMissionOptions &options)
{
    const QByteArray title = options.title.toLatin1();
    if (title.size() > 63 || title.contains('\0') || QString::fromLatin1(title) != options.title)
        throw std::runtime_error("Mission title must fit 63 Latin-1 characters without NUL bytes");
    NativeMap map;
    std::memcpy(map.header.signature, "MAPV1.25", sizeof(map.header.signature));
    std::memcpy(map.header.title, title.constData(), size_t(title.size()));
    map.header.width = map.header.height = 192;
    // ResetGameState (0x433910): reproducible CRT grass variants, neutral land.
    quint32 seed = options.randomSeed;
    const auto random = [&seed]()
    {
        seed = seed * 214013u + 2531011u;
        return (seed >> 16) & 0x7fffu;
    };
    map.rows.resize(192);
    for (auto &row : map.rows)
    {
        row.tiles.resize(192);
        for (auto &tile : row.tiles)
        {
            const bool flowers = random() % 10 >= 9;
            tile.texture = quint8(random() % 3 + (flowers ? 3 : 0));
            tile.owner = 4;
        }
    }
    // This is a serialization address space, never a live host pointer.
    // loadmission relocates saved object references against this nonzero base.
    map.objectArray.savedBase = qToLittleEndian(quint32(0x10000000));
    map.objectArray.slotCount = qToLittleEndian(qint32(5000));
    map.objects.resize(5000);
    appendDisk(map.afterObjects, qint32(0)); // Empty pending-deletion queue.
    for (int id = 0; id < 5; ++id)
        appendDisk(map.afterObjects, initialPlayer(id));
    appendDisk(map.afterObjects, qint32(0)); // Empty mail queue.
    bb::CameraDisk camera{};
    camera.scrollX = camera.cameraX = camera.viewCenterX = qToLittleEndian(qint32(1500));
    camera.scrollY = camera.cameraY = camera.viewCenterY = qToLittleEndian(qint32(3500));
    appendDisk(map.afterObjects, camera);

    // MissionScript::Reset (0x423560): five empty 32-block chains, current 0,
    // technology 5, no disease/mission/retry/end timer. The ordinary serializer
    // builds all block records and retains the following typed fresh tail.
    map.scripts.version = 125;
    QByteArray tail;
    appendDisk(tail, bb::ScriptGlobalsDisk{5, 0, 0});
    appendDisk(tail, bb::ScriptPresentationDisk{0, 0});
    appendDisk(tail, bb::ScriptRetryDisk{});
    appendDisk(tail, qint16(0)); // Statistics sample count.
    const std::array<bb::StatsSeriesDisk, 25> statistics{};
    tail += packRecord(
        QByteArray(reinterpret_cast<const char *>(statistics.data()), sizeof(statistics)));
    tail.append(QByteArray(12, '\0')); // Season of each empty sample.
    tail.append(char(0x40));           // SaveMission's end marker.
    // Stats labels deliberately remain empty: StatsHistory::Load calls
    // LoadLabels after reading them, using the user's localized game strings.
    map.scripts.source = tail;
    return parse(map.serialize(), "Untitled.MIS");
}
} // namespace bbmission
