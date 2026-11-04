#include "object_paste_spatial.h"
#include "spatial_rules.h"
#include <stdexcept>

namespace bbmission
{
namespace
{
constexpr quint32 Building = 2, Bridge = 4, DoorStep = 0x400;
constexpr quint32 Entrance = 0x100000, Occupied = 0x200000;
constexpr quint32 GroundFlags = Building | Bridge | DoorStep | Entrance | Occupied;
} // namespace
QList<ObjectPasteGroundClaim> prepareObjectPasteGroundClaims(const ObjectPasteRecords &prepared)
{
    if (!prepared.copy.source || !prepared.destination)
        throw std::runtime_error("The paste has no source or destination snapshot");
    const auto &source = *prepared.copy.source;
    QMap<int, ObjectPasteGroundClaim> claims;
    const auto add = [&](QPoint oldCell, QPoint newCell, quint32 mask, bool includeRoad = false,
                         bool includeTexture = false)
    {
        if (oldCell.x() < 0 || oldCell.y() < 0 || oldCell.x() >= source.header.width ||
            oldCell.y() >= source.header.height || newCell.x() < 0 || newCell.y() < 0 ||
            newCell.x() >= prepared.destination->header.width ||
            newCell.y() >= prepared.destination->header.height)
            throw std::runtime_error("Copied ground footprint leaves the map");
        const auto &tile = source.rows[oldCell.y()].tiles[oldCell.x()];
        if (includeRoad && tile.road > 16)
            throw std::runtime_error("A copied entrance road has an unsupported saved state");
        const auto bits = qFromLittleEndian(tile.flags) & mask;
        const bool road = includeRoad && tile.road;
        if (!bits && !road && !includeTexture)
            return;
        auto &claim = claims[newCell.y() * 256 + newCell.x()];
        claim.tile = newCell;
        claim.flags |= bits;
        claim.road |= road;
        if (includeTexture)
            claim.texture = tile.texture;
    };
    for (auto mapping = prepared.slotMapping.begin(); mapping != prepared.slotMapping.end();
         ++mapping)
    {
        const auto &original = source.objects.at(size_t(mapping.key())).disk;
        const auto record = prepared.records.constFind(mapping.value());
        if (record == prepared.records.cend())
            throw std::runtime_error("The paste is missing a ground footprint record");
        if (qFromLittleEndian(original.flags) & 0x1000)
            throw std::runtime_error("An object awaiting removal cannot transfer ground claims");
        if (qFromLittleEndian(original.flags) & 0x1000000)
            continue;
        const QPoint oldAnchor(original.tileX, original.tileY),
            newAnchor(record->disk.tileX, record->disk.tileY);
        const auto &rule = spatialRules[original.objectClass];
        if (rule.building || rule.finishedClass)
        {
            for (int i = 0; i < 121; ++i)
                if (rule.footprintCells[size_t(i / 64)] & (quint64(1) << (i % 64)))
                {
                    const QPoint offset(i % 11 - 5, i / 11 - 5);
                    add(oldAnchor + offset, newAnchor + offset,
                        Occupied | (rule.building ? Building : 0), false, true);
                }
            if (hasBuildingEntrance(original.objectClass))
            {
                add(oldAnchor + QPoint(rule.spawnX, rule.spawnY),
                    newAnchor + QPoint(rule.spawnX, rule.spawnY), Entrance, true);
                add(oldAnchor + QPoint(rule.stepX, rule.stepY),
                    newAnchor + QPoint(rule.stepX, rule.stepY), DoorStep, true);
            }
        }
        quint32 point = rule.bridge ? Bridge : 0;
        if (hasOccupiedFootprint(original.objectClass) || original.objectClass == 95 ||
            original.objectClass == 98 || original.objectClass == 134 ||
            original.objectClass == 144)
            point |= Occupied;
        if (original.objectClass == 57)
            point |= Building;
        if (point)
            add(oldAnchor, newAnchor, point);
        // These two sites paint a single foundation cell outside the general
        // building-yard mask. Preserve the saved texture, not constructor defaults.
        if (original.objectClass == 122 || original.objectClass == 128)
            add(oldAnchor, newAnchor, Occupied, false, true);
    }
    return claims.values();
}
void NativeMap::applyPasteGroundClaims(const QList<ObjectPasteGroundClaim> &claims)
{
    NativeMap edited = *this;
    for (const auto &claim : claims)
    {
        if (claim.tile.x() < 0 || claim.tile.y() < 0 || claim.tile.x() >= header.width ||
            claim.tile.y() >= header.height || (claim.flags & ~GroundFlags) || claim.texture < -1 ||
            claim.texture > 255)
            throw std::runtime_error("Invalid pasted ground footprint");
        if (claim.road)
            for (const auto delta :
                 {QPoint{}, QPoint(-1, 0), QPoint(1, 0), QPoint(0, -1), QPoint(0, 1)})
            {
                const auto cell = claim.tile + delta;
                if (cell.x() >= 0 && cell.y() >= 0 && cell.x() < header.width &&
                    cell.y() < header.height && edited.rows[cell.y()].tiles[cell.x()].road > 16)
                    throw std::runtime_error(
                        "A pasted entrance touches an unsupported saved road state");
            }
        auto &tile = edited.rows[claim.tile.y()].tiles[claim.tile.x()];
        tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | claim.flags);
        if (claim.texture >= 0)
            tile.texture = quint8(claim.texture);
        if (claim.road)
            edited.addRoad(claim.tile.x(), claim.tile.y());
    }
    *this = std::move(edited);
}
} // namespace bbmission
