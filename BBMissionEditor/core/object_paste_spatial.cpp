#include "object_paste_spatial.h"
#include "gate_state.h"
#include "spatial_rules.h"
#include <stdexcept>

namespace bbmission
{
QList<ObjectPasteConflict> objectPasteConflicts(const ObjectPasteRecords &prepared)
{
    if (!prepared.destination || !prepared.copy.source)
        throw std::runtime_error("The paste has no source or destination snapshot");
    const auto &map = *prepared.destination;
    QList<ObjectPasteConflict> conflicts;
    const auto inside = [&](QPoint cell)
    {
        return cell.x() >= 0 && cell.y() >= 0 && cell.x() < map.header.width &&
               cell.y() < map.header.height;
    };
    const auto report = [&](int slot, QPoint cell, const QString &reason)
    { conflicts.append({slot, cell, reason}); };
    QSet<QPoint> existingAnchors;
    for (const auto &entry : map.objects)
        if (entry.present && entry.disk.inUse && !(qFromLittleEndian(entry.disk.flags) & 0x1000000))
            existingAnchors.insert({entry.disk.tileX, entry.disk.tileY});
    for (auto mapping = prepared.slotMapping.begin(); mapping != prepared.slotMapping.end();
         ++mapping)
    {
        const int slot = mapping.key();
        const auto record = prepared.records.constFind(mapping.value());
        if (record == prepared.records.cend())
            throw std::runtime_error("The paste is missing a prepared object record");
        const auto &object = record->disk;
        // Carried objects belong to their host and make no independent claim.
        if (qFromLittleEndian(object.flags) & 0x1000000)
            continue;
        const auto &rule = spatialRules[object.objectClass];
        const QPoint anchor(object.tileX, object.tileY);
        QSet<QPoint> cells{anchor};
        for (int i = 0; i < 49; ++i)
            if ((rule.collisionEnabled && (rule.collisionCells & (quint64(1) << i))) ||
                (rule.finishedClass &&
                 (spatialRules[rule.finishedClass].collisionCells & (quint64(1) << i))))
                cells.insert(anchor + QPoint(i % 7 - 3, i / 7 - 3));
        if (rule.building || rule.finishedClass)
        {
            for (int i = 0; i < 121; ++i)
                if (rule.footprintCells[size_t(i / 64)] & (quint64(1) << (i % 64)))
                    cells.insert(anchor + QPoint(i % 11 - 5, i / 11 - 5));
            if (hasBuildingEntrance(object.objectClass))
            {
                cells.insert(anchor + QPoint(rule.spawnX, rule.spawnY));
                cells.insert(anchor + QPoint(rule.stepX, rule.stepY));
            }
        }
        // A contained actor can still have a saved outgoing route. Skip its
        // exterior footprint, but validate that route and reservation below.
        if (object.insideBuildingPointer)
            cells.clear();
        for (auto cell : cells)
        {
            if (!inside(cell))
            {
                report(slot, cell, "Footprint leaves the destination map");
                continue;
            }
            const auto &tile = map.rows[cell.y()].tiles[cell.x()];
            if (tile.blockers || tile.occupancyMask || (qFromLittleEndian(tile.flags) & 0x300407) ||
                existingAnchors.contains(cell))
                report(slot, cell, "Footprint overlaps an existing object or reservation");
            if ((rule.building || rule.finishedClass) && inside(anchor) &&
                (tile.elevation != map.rows[anchor.y()].tiles[anchor.x()].elevation ||
                 !(terrainFlags[tile.texture] & 4)))
                report(slot, cell, "Building footprint requires flat land");
        }
        if (!rule.blocksTile || !object.going)
            continue;
        const QPoint goal(object.goalX, object.goalY);
        if (!inside(goal))
            report(slot, goal, "Movement reservation leaves the destination map");
        else if (map.rows[goal.y()].tiles[goal.x()].occupancyMask & (1 << object.owner))
            report(slot, goal, "Movement goal is already reserved by this player");
        const auto route = prepared.copy.source->savedUnitMovementRoute(slot);
        if (route.isEmpty())
            report(slot, anchor, "Saved movement route cannot be decoded");
        for (auto point : route)
        {
            const auto cell = point + prepared.tileDelta;
            if (!inside(cell))
            {
                report(slot, cell, "Saved movement route leaves the destination map");
                continue;
            }
            const auto &tile = map.rows[cell.y()].tiles[cell.x()];
            if (tile.blockers || (qFromLittleEndian(tile.flags) & 3) ||
                !((object.terrainMask | 4) & terrainFlags[tile.texture]))
                report(slot, cell, "Saved movement route is blocked in the destination map");
        }
    }
    return conflicts;
}
QList<ObjectPasteUnitClaim> prepareObjectPasteUnitClaims(const ObjectPasteRecords &prepared)
{
    if (!prepared.copy.source)
        throw std::runtime_error("The paste has no source snapshot");
    const auto &source = *prepared.copy.source;
    QMap<int, ObjectPasteUnitClaim> cells;
    const auto claim = [&](QPoint tile) -> ObjectPasteUnitClaim &
    {
        auto &value = cells[tile.y() * 256 + tile.x()];
        value.tile = tile;
        return value;
    };
    for (auto mapping = prepared.slotMapping.begin(); mapping != prepared.slotMapping.end();
         ++mapping)
    {
        const auto &original = source.objects.at(size_t(mapping.key())).disk;
        if (original.objectClass != 103 && original.objectClass != 104 &&
            original.objectClass != 110)
            continue;
        if (qFromLittleEndian(original.flags) & 0x1000000)
            continue;
        if (original.going > 3 || (qFromLittleEndian(original.flags) & 0x1000))
            throw std::runtime_error(
                "This saved mobile-unit phase requires separate paste cleanup");
        const auto record = prepared.records.constFind(mapping.value());
        if (record == prepared.records.cend())
            throw std::runtime_error("The paste is missing a mobile-unit record");
        const auto &copied = record->disk;
        const auto &origin = source.rows[original.tileY].tiles[original.tileX];
        // A walking unit can share a tile with an idle unit. Its source tile's
        // Standing bit then belongs to the other unit, not to the copied walker.
        // MoveTo also marks a villager's entrance tile while inside a building.
        // Containment alone does not remove an idle resident's Standing claim.
        if ((original.going == 0 || original.going == 3) && (qFromLittleEndian(origin.flags) & 1))
            claim({copied.tileX, copied.tileY}).standing = true;
        if (original.goalX >= source.header.width || original.goalY >= source.header.height)
            throw std::runtime_error("The copied unit's source reservation is outside the map");
        const quint8 ownerBit = quint8(1 << original.owner);
        if ((original.going ||
             (original.goalX == original.tileX && original.goalY == original.tileY)) &&
            (source.rows[original.goalY].tiles[original.goalX].occupancyMask & ownerBit))
            claim({copied.goalX, copied.goalY}).reservations |= ownerBit;
    }
    return cells.values();
}
void applyObjectPasteUnitClaims(NativeMap &map, const QList<ObjectPasteUnitClaim> &claims)
{
    // Validate the complete set first. Even the last rejected reservation must
    // leave every earlier destination tile unchanged.
    for (const auto &claim : claims)
    {
        if (claim.tile.x() < 0 || claim.tile.y() < 0 || claim.tile.x() >= map.header.width ||
            claim.tile.y() >= map.header.height || (claim.reservations & ~quint8(0x1f)))
            throw std::runtime_error("Invalid pasted mobile-unit claim");
        const auto &tile = map.rows[claim.tile.y()].tiles[claim.tile.x()];
        if ((claim.standing && ((qFromLittleEndian(tile.flags) & 1) || tile.blockers)) ||
            (claim.reservations & tile.occupancyMask))
            throw std::runtime_error("A pasted unit's standing cell or goal is already claimed");
    }
    for (const auto &claim : claims)
    {
        auto &tile = map.rows[claim.tile.y()].tiles[claim.tile.x()];
        if (claim.standing)
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
        tile.occupancyMask |= claim.reservations;
    }
}
QList<ObjectPasteColliderClaim> prepareObjectPasteColliderClaims(const ObjectPasteRecords &prepared)
{
    if (!prepared.copy.source || !prepared.destination)
        throw std::runtime_error("The paste has no source or destination snapshot");
    const auto &source = *prepared.copy.source;
    QMap<int, ObjectPasteColliderClaim> claims;
    QMap<int, int> sourceCounts;
    const auto add = [&](QPoint oldCell, QPoint newCell)
    {
        if (oldCell.x() < 0 || oldCell.y() < 0 || oldCell.x() >= source.header.width ||
            oldCell.y() >= source.header.height)
            throw std::runtime_error("Source collision footprint leaves the map");
        if (newCell.x() < 0 || newCell.y() < 0 ||
            newCell.x() >= prepared.destination->header.width ||
            newCell.y() >= prepared.destination->header.height)
            throw std::runtime_error("Pasted collision footprint leaves the destination map");
        auto &count = sourceCounts[oldCell.y() * 256 + oldCell.x()];
        if (++count > source.rows[oldCell.y()].tiles[oldCell.x()].blockers)
            throw std::runtime_error(
                "Copied collision claims disagree with the saved source terrain");
        auto &claim = claims[newCell.y() * 256 + newCell.x()];
        claim.tile = newCell;
        ++claim.count;
    };
    for (auto mapping = prepared.slotMapping.begin(); mapping != prepared.slotMapping.end();
         ++mapping)
    {
        const auto &original = source.objects.at(size_t(mapping.key())).disk;
        const auto record = prepared.records.constFind(mapping.value());
        if (record == prepared.records.cend())
            throw std::runtime_error("The paste is missing a collision record");
        if (qFromLittleEndian(original.flags) & 0x1000)
            throw std::runtime_error("An object awaiting removal cannot transfer collision claims");
        if (qFromLittleEndian(original.flags) & 0x1000000)
            continue;
        const QPoint oldAnchor(original.tileX, original.tileY);
        const QPoint newAnchor(record->disk.tileX, record->disk.tileY);
        if (original.objectClass == 169 || original.objectClass == 199)
        {
            const auto error =
                detail::gatePlacementError(source, mapping.key(), original.objectClass);
            if (!error.isEmpty())
                throw std::runtime_error(error.toStdString());
            // Animation alone does not identify the saved passage state. Use
            // the verified, unshared source collider, including open phases.
            if (source.rows[oldAnchor.y()].tiles[oldAnchor.x()].blockers)
                add(oldAnchor, newAnchor);
            continue;
        }
        const auto &rule = spatialRules[original.objectClass];
        // MarkFootprint448490 skips collision for inactive construction sites.
        if ((rule.finishedClass && !original.activity) ||
            !(rule.collisionEnabled || (rule.finishedClass && original.activity)))
            continue;
        for (int i = 0; i < 49; ++i)
            if (rule.collisionCells & (quint64(1) << i))
            {
                const QPoint offset(i % 7 - 3, i / 7 - 3);
                add(oldAnchor + offset, newAnchor + offset);
            }
    }
    return claims.values();
}
void applyObjectPasteColliderClaims(NativeMap &map, const QList<ObjectPasteColliderClaim> &claims)
{
    QMap<int, ObjectPasteColliderClaim> totals;
    for (const auto &claim : claims)
    {
        if (claim.tile.x() < 0 || claim.tile.y() < 0 || claim.tile.x() >= map.header.width ||
            claim.tile.y() >= map.header.height || claim.count < 1 || claim.count > 255)
            throw std::runtime_error("Invalid pasted collision claim");
        auto &total = totals[claim.tile.y() * 256 + claim.tile.x()];
        total.tile = claim.tile;
        total.count += claim.count;
        if (total.count > 255 - map.rows[claim.tile.y()].tiles[claim.tile.x()].blockers)
            throw std::runtime_error("Pasted collision counter exceeds the native byte range");
    }
    for (const auto &claim : totals)
        map.rows[claim.tile.y()].tiles[claim.tile.x()].blockers += quint8(claim.count);
}
} // namespace bbmission
