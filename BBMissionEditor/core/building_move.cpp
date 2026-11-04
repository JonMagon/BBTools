#include "native_map.h"
#include "spatial_rules.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace bbmission
{
namespace
{
constexpr quint32 Standing = 1;
constexpr quint32 Building = 2;
constexpr quint32 DoorStep = 0x400;
constexpr quint32 Entrance = 0x100000;
constexpr quint32 Occupied = 0x200000;
constexpr quint32 BuildingBits = Building | DoorStep | Entrance | Occupied;
constexpr quint32 Carried = 0x1000000;

bool footprintCell(const SpatialRule &rule, int index)
{
    return (rule.footprintCells[size_t(index / 64)] & (quint64(1) << (index % 64))) != 0;
}

bool spatialWork(quint8 activity)
{
    // Update: construction, repair and demolition all use a fixed work location.
    return activity == 9 || activity == 10 || activity == 11 || activity == 116 || activity == 117;
}

bool occupiedTerrain(quint8 texture)
{
    return texture == 39 || texture == 40 || texture == 41 || texture == 43 || texture == 44;
}
} // namespace

void NativeMap::addRoad(int x, int y)
{
    auto &center = rows[size_t(y)].tiles[size_t(x)];
    if (center.road)
    {
        return;
    }
    center.road = 1;
    refreshRoadShapes(x, y);
}

void NativeMap::refreshRoadShapes(int x, int y)
{
    // AddRoad / RecomputeRoadShape: W,N,S,E encode the native lookup index.
    constexpr std::array<quint8, 16> shapes = {15, 12, 13, 5, 11, 4, 1, 8,
                                               14, 0,  2,  9, 3,  7, 6, 10};
    const auto road = [this](int tx, int ty)
    {
        if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height)
        {
            return false;
        }
        const auto value = rows[size_t(ty)].tiles[size_t(tx)].road;
        return value != 0 && value != 17;
    };
    for (const auto &point :
         {QPoint(x, y), QPoint(x - 1, y), QPoint(x + 1, y), QPoint(x, y - 1), QPoint(x, y + 1)})
    {
        const int tx = point.x(), ty = point.y();
        if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height)
        {
            continue;
        }
        auto &tile = rows[size_t(ty)].tiles[size_t(tx)];
        if (tile.road)
        {
            const auto index = (road(tx - 1, ty) ? 8 : 0) | (road(tx, ty - 1) ? 4 : 0) |
                               (road(tx, ty + 1) ? 2 : 0) | (road(tx + 1, ty) ? 1 : 0);
            tile.road = quint8(shapes[size_t(index)] + 1);
        }
    }
}

void NativeMap::moveBuilding(int slot, qint32 x, qint32 y)
{
    auto &root = objects.at(size_t(slot)).disk;
    const auto &rule = spatialRules[root.objectClass];
    const bool hasEntrance = hasBuildingEntrance(root.objectClass);
    // Legacy chapel/castle Init creates an entrance despite their empty
    // ObjectTypes footprint. They own only the entrance/door-step flags.
    const bool marksOccupied = rule.building || rule.finishedClass;
    const quint32 ownedBits =
        hasEntrance ? (marksOccupied ? BuildingBits : DoorStep | Entrance) : Building | Occupied;
    const auto reject = [slot](const QString &message)
    {
        throw std::runtime_error(
            QString("Cannot move building #%1: %2").arg(slot).arg(message).toStdString());
    };
    if (qFromLittleEndian(root.insideBuildingPointer) ||
        (qFromLittleEndian(root.linkedObjectPointer) && root.objectClass != 150))
    {
        reject("nested or linked building objects are not supported");
    }
    if ((quint32(x) & 0xffff) != (quint32(qFromLittleEndian(root.positionX)) & 0xffff) ||
        (quint32(y) & 0xffff) != (quint32(qFromLittleEndian(root.positionY)) & 0xffff))
    {
        reject("move by whole tiles, preserving the original fractional offset");
    }
    const int oldX = root.tileX, oldY = root.tileY;
    const int newX = x >> 16, newY = y >> 16;
    const int dx = newX - oldX, dy = newY - oldY;
    const auto valid = [this](int tx, int ty)
    { return tx >= 0 && ty >= 0 && tx < header.width && ty < header.height; };
    const auto key = [this](int tx, int ty) { return ty * header.width + tx; };
    if (!valid(oldX, oldY) || !valid(newX, newY))
    {
        reject("position is outside the map");
    }
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    const auto pointer = [base](int index)
    { return base + quint32(index) * quint32(sizeof(bb::MapObjectDisk)); };
    const quint32 rootPointer = pointer(slot);
    if (root.objectClass == 162)
    {
        // OnArrival stores a fixed destination in the teleport controller.
        // It has no destination-temple reference that could follow a move.
        for (const auto &entry : objects)
        {
            if (entry.present && qFromLittleEndian(entry.disk.inUse) &&
                entry.disk.objectClass == 195 && qFromLittleEndian(entry.disk.workObjectPointer))
            {
                reject("a teleport is in progress; wait until the transfer has finished");
            }
        }
    }
    QSet<int> family{slot};
    // Init(minstrels_guild) creates class 50 with a precise XY offset and
    // elevated Z. It is a separate draw-list object, not a contained resident.
    const quint32 linked = qFromLittleEndian(root.linkedObjectPointer);
    if (linked)
    {
        const quint64 offset = quint64(linked) - base;
        const auto flagSlot = offset / sizeof(bb::MapObjectDisk);
        if (linked < base || offset % sizeof(bb::MapObjectDisk) || flagSlot >= objects.size() ||
            !objects[size_t(flagSlot)].present)
        {
            reject("invalid minstrels guild flag reference");
        }
        const auto &flag = objects[size_t(flagSlot)].disk;
        if (!qFromLittleEndian(flag.inUse) || flag.objectClass != 50 || flag.going ||
            (qFromLittleEndian(flag.insideBuildingPointer) &&
             qFromLittleEndian(flag.insideBuildingPointer) != rootPointer) ||
            qFromLittleEndian(flag.linkedObjectPointer))
        {
            reject("unexpected minstrels guild flag state");
        }
        for (int index = 0; index < int(objects.size()); ++index)
        {
            const auto &other = objects[size_t(index)];
            if (index != slot && other.present && qFromLittleEndian(other.disk.inUse) &&
                qFromLittleEndian(other.disk.linkedObjectPointer) == linked)
            {
                reject("the minstrels guild flag is shared by another object");
            }
        }
        family.insert(int(flagSlot));
    }
    for (int index = 0; index < int(objects.size()); ++index)
    {
        const auto &entry = objects[size_t(index)];
        if (!entry.present || !qFromLittleEndian(entry.disk.inUse) || index == slot)
        {
            continue;
        }
        const auto &child = entry.disk;
        const bool pile =
            (child.objectClass == 114 || child.objectClass == 115 || child.objectClass == 116) &&
            qFromLittleEndian(child.homePointer) == rootPointer;
        if (qFromLittleEndian(child.insideBuildingPointer) == rootPointer || pile)
        {
            if ((child.objectClass == 103 || child.objectClass == 104) &&
                (child.carriedResource == 13 || child.carriedResource == 14))
            {
                reject("a contained resident is transporting a corpse/prisoner");
            }
            const bool travellingResident =
                (child.objectClass == 103 || child.objectClass == 104) && !child.activity;
            if ((child.going && !travellingResident) || spatialWork(child.activity) ||
                (pile && (child.activity == 60 || child.activity == 62 || child.activity == 65)))
            {
                reject(QString("related object #%1 is moving or being worked on").arg(index));
            }
            family.insert(index);
        }
    }
    // This is a class-specific union: huts use occupantPointer for a resident,
    // while villagers use it for a carried item. Follow only the latter.
    for (int index : family.values())
    {
        const auto &owner = objects[size_t(index)].disk;
        const quint32 held = qFromLittleEndian(owner.occupantPointer);
        if ((owner.objectClass != 103 && owner.objectClass != 104) || !owner.heldItemClass || !held)
        {
            continue;
        }
        const quint64 offset = quint64(held) - base;
        const auto heldSlot = offset / sizeof(bb::MapObjectDisk);
        if (held < base || offset % sizeof(bb::MapObjectDisk) || heldSlot >= objects.size() ||
            !objects[size_t(heldSlot)].present ||
            !(qFromLittleEndian(objects[size_t(heldSlot)].disk.flags) & Carried))
        {
            reject("a resident has an invalid carried-item reference");
        }
        family.insert(int(heldSlot));
    }
    QSet<quint32> familyPointers;
    for (int index : family)
    {
        familyPointers.insert(pointer(index));
    }
    for (int index = 0; index < int(objects.size()); ++index)
    {
        const auto &entry = objects[size_t(index)];
        if (!entry.present || !qFromLittleEndian(entry.disk.inUse) || family.contains(index))
        {
            continue;
        }
        const auto &unit = entry.disk;
        const bool targetsFamily =
            familyPointers.contains(qFromLittleEndian(unit.goingToPointer)) ||
            familyPointers.contains(qFromLittleEndian(unit.targetPointer)) ||
            familyPointers.contains(qFromLittleEndian(unit.workObjectPointer)) ||
            familyPointers.contains(qFromLittleEndian(unit.actionTargetPointer));
        // Ordinary approach and guard routes follow the moved entrance. Work
        // activities still need their own coordinated relocation.
        const bool exteriorTraveller =
            (unit.objectClass == 103 || unit.objectClass == 104) && !unit.activity &&
            !unit.insideBuildingPointer &&
            !familyPointers.contains(qFromLittleEndian(unit.targetPointer)) &&
            familyPointers.contains(qFromLittleEndian(unit.goingToPointer)) &&
            !familyPointers.contains(qFromLittleEndian(unit.workObjectPointer));
        if (targetsFamily && !exteriorTraveller && (unit.going || spatialWork(unit.activity)))
        {
            reject(QString("object #%1 is approaching or actively working on it").arg(index));
        }
    }
    QSet<int> oldFootprint, newFootprint, oldCollision, newCollision;
    for (int cell = 0; cell < 121; ++cell)
    {
        if (!footprintCell(rule, cell))
        {
            continue;
        }
        const int fx = cell % 11 - 5, fy = cell / 11 - 5;
        if (!valid(oldX + fx, oldY + fy) || !valid(newX + fx, newY + fy))
        {
            reject("the full footprint must remain inside the map");
        }
        oldFootprint.insert(key(oldX + fx, oldY + fy));
        newFootprint.insert(key(newX + fx, newY + fy));
    }
    const bool collisionActive = rule.building || root.activity != 0;
    if (collisionActive && (rule.collisionEnabled || rule.finishedClass))
    {
        for (int cell = 0; cell < 49; ++cell)
        {
            if (!(rule.collisionCells & (quint64(1) << cell)))
            {
                continue;
            }
            const int fx = cell % 7 - 3, fy = cell / 7 - 3;
            if (!valid(oldX + fx, oldY + fy) || !valid(newX + fx, newY + fy))
            {
                reject("the collision footprint extends outside the map");
            }
            oldCollision.insert(key(oldX + fx, oldY + fy));
            newCollision.insert(key(newX + fx, newY + fy));
        }
    }
    if (hasEntrance)
    {
        for (const auto &offset :
             {QPoint(rule.spawnX, rule.spawnY), QPoint(rule.stepX, rule.stepY)})
        {
            if (!valid(oldX + offset.x(), oldY + offset.y()) ||
                !valid(newX + offset.x(), newY + offset.y()))
            {
                reject("the entrance or door step extends outside the map");
            }
            oldFootprint.insert(key(oldX + offset.x(), oldY + offset.y()));
            newFootprint.insert(key(newX + offset.x(), newY + offset.y()));
        }
    }
    QSet<int> residentCells;
    QMap<int, quint8> residentReservations;
    for (int index : family)
    {
        if (index == slot)
        {
            continue;
        }
        const auto &child = objects[size_t(index)].disk;
        const auto position = loadedObjectPosition(index);
        if (!valid(int(position.x()) + dx, int(position.y()) + dy) ||
            !valid(child.tileX, child.tileY) || !valid(child.tileX + dx, child.tileY + dy))
        {
            reject(QString("related object #%1 would leave the map").arg(index));
        }
        if (spatialRules[child.objectClass].blocksTile)
        {
            if (!child.going)
                residentCells.insert(key(child.tileX, child.tileY));
            if (valid(child.goalX, child.goalY) &&
                oldFootprint.contains(key(child.goalX, child.goalY)))
            {
                residentReservations[key(child.goalX, child.goalY)] |= quint8(1 << child.owner);
            }
        }
    }
    const auto height = rows[size_t(oldY)].tiles[size_t(oldX)].elevation;
    for (int cell : newFootprint | newCollision)
    {
        const auto &tile = rows[size_t(cell / header.width)].tiles[size_t(cell % header.width)];
        quint32 flags = qFromLittleEndian(tile.flags);
        if (oldFootprint.contains(cell))
        {
            flags &= ~ownedBits;
        }
        if (residentCells.contains(cell))
        {
            flags &= ~Standing;
        }
        const int remainingBlockers = int(tile.blockers) - (oldCollision.contains(cell) ? 1 : 0);
        const auto remainingReservations = tile.occupancyMask & ~residentReservations.value(cell);
        if ((flags & (Standing | BuildingBits | 4)) || remainingBlockers > 0 ||
            remainingReservations || tile.elevation != height || !(terrainFlags[tile.texture] & 4))
        {
            reject("the destination footprint must be clear and on the same flat ground height");
        }
    }
    for (int index = 0; index < int(objects.size()); ++index)
    {
        const auto &entry = objects[size_t(index)];
        if (!entry.present || !qFromLittleEndian(entry.disk.inUse) || family.contains(index))
        {
            continue;
        }
        const auto &other = entry.disk;
        const auto &otherRule = spatialRules[other.objectClass];
        if (otherRule.building || otherRule.finishedClass)
        {
            for (int cell = 0; cell < 121; ++cell)
            {
                const int tx = other.tileX + cell % 11 - 5, ty = other.tileY + cell / 11 - 5;
                if (footprintCell(otherRule, cell) && valid(tx, ty) &&
                    oldFootprint.contains(key(tx, ty)))
                {
                    reject(QString("the original footprint overlaps building #%1").arg(index));
                }
            }
        }
        if (newFootprint.contains(key(other.tileX, other.tileY)) &&
            !(qFromLittleEndian(other.flags) & Carried) &&
            (otherRule.building || otherRule.finishedClass || otherRule.collisionEnabled ||
             otherRule.blocksTile))
        {
            reject(QString("the destination contains object #%1").arg(index));
        }
    }
    QMap<int, quint8> originalTextures;
    for (int cell : oldFootprint | newFootprint)
        originalTextures.insert(
            cell, rows[size_t(cell / header.width)].tiles[size_t(cell % header.width)].texture);
    const auto tile = [this](int cell) -> MapTileDisk &
    { return rows[size_t(cell / header.width)].tiles[size_t(cell % header.width)]; };
    for (int cell : oldCollision)
    {
        auto &value = tile(cell).blockers;
        value = quint8(qMax(0, int(value) - 1));
    }
    for (int cell : oldFootprint)
    {
        auto &value = tile(cell);
        auto flags = qFromLittleEndian(value.flags) & ~ownedBits;
        if (occupiedTerrain(value.texture))
        {
            flags |= Occupied;
        }
        value.flags = qToLittleEndian(flags);
    }
    for (int cell : residentCells)
    {
        tile(cell).flags = qToLittleEndian(qFromLittleEndian(tile(cell).flags) & ~Standing);
    }
    for (int cell : newCollision)
    {
        ++tile(cell).blockers;
    }
    for (int cell : newFootprint)
    {
        auto &value = tile(cell);
        value.flags =
            qToLittleEndian(qFromLittleEndian(value.flags) | (marksOccupied ? Occupied : 0) |
                            (rule.building ? Building : 0));
    }
    if (hasEntrance)
    {
        // Doorway paving is attached to the building, not a trail left by every
        // drag. Remove only terminal old doorway cells, never a through road,
        // junction, another structure's entrance or a still-used reservation.
        const std::array<QPoint, 2> oldDoorway{
            {{oldX + rule.spawnX, oldY + rule.spawnY}, {oldX + rule.stepX, oldY + rule.stepY}}};
        for (int pass = 0; pass < 2; ++pass)
            for (const auto point : oldDoorway)
            {
                if (newFootprint.contains(key(point.x(), point.y())))
                    continue;
                auto &ground = rows[size_t(point.y())].tiles[size_t(point.x())];
                if (!ground.road || ground.road > 16 || ground.blockers || ground.occupancyMask ||
                    (qFromLittleEndian(ground.flags) & (BuildingBits | Standing | 4)))
                    continue;
                int neighbors = 0;
                for (const auto delta : {QPoint(-1, 0), QPoint(1, 0), QPoint(0, -1), QPoint(0, 1)})
                {
                    const auto next = point + delta;
                    if (valid(next.x(), next.y()))
                    {
                        const auto road = rows[size_t(next.y())].tiles[size_t(next.x())].road;
                        neighbors += road && road != 17;
                    }
                }
                if (neighbors <= 1)
                {
                    ground.road = 0;
                    refreshRoadShapes(point.x(), point.y());
                }
            }
        auto &entry = rows[size_t(newY + rule.spawnY)].tiles[size_t(newX + rule.spawnX)];
        entry.flags = qToLittleEndian(qFromLittleEndian(entry.flags) | Entrance);
        auto &step = rows[size_t(newY + rule.stepY)].tiles[size_t(newX + rule.stepX)];
        step.flags = qToLittleEndian(qFromLittleEndian(step.flags) | DoorStep);
        addRoad(newX + rule.stepX, newY + rule.stepY);
        addRoad(newX + rule.spawnX, newY + rule.spawnY);
    }

    const auto local = [&](int tx, int ty)
    { return valid(tx, ty) && oldFootprint.contains(key(tx, ty)); };
    // Stable slot order also makes equal-depth ordering deterministic.
    auto orderedFamily = family.values();
    std::sort(orderedFamily.begin(), orderedFamily.end());
    for (int index : orderedFamily)
    {
        auto &child = objects[size_t(index)].disk;
        const auto position = loadedObjectPosition(index);
        child.positionX = qToLittleEndian(qint32(position.x() * 65536) + dx * 65536);
        child.positionY = qToLittleEndian(qint32(position.y() * 65536) + dy * 65536);
        child.tileX = quint8(child.tileX + dx);
        child.tileY = quint8(child.tileY + dy);
        if (index != slot)
        {
            if (spatialRules[child.objectClass].blocksTile)
            {
                if (local(child.goalX, child.goalY))
                {
                    auto &oldGoal = rows[size_t(child.goalY)].tiles[size_t(child.goalX)];
                    oldGoal.occupancyMask &= quint8(~(1 << child.owner));
                    child.goalX = quint8(child.goalX + dx);
                    child.goalY = quint8(child.goalY + dy);
                    rows[size_t(child.goalY)].tiles[size_t(child.goalX)].occupancyMask |=
                        quint8(1 << child.owner);
                }
                if (!child.going)
                {
                    child.velocityX = child.velocityY = 0;
                    child.targetVelocityX = child.targetVelocityY = 0;
                    auto &standing = rows[size_t(child.tileY)].tiles[size_t(child.tileX)];
                    standing.flags = qToLittleEndian(qFromLittleEndian(standing.flags) | Standing);
                }
            }
            for (auto coordinates : {std::pair{&child.pathX, &child.pathY},
                                     std::pair{&child.previousTileX, &child.previousTileY},
                                     std::pair{&child.originalGoalX, &child.originalGoalY},
                                     std::pair{&child.destinationX, &child.destinationY}})
            {
                if (local(*coordinates.first, *coordinates.second))
                {
                    *coordinates.first = quint8(*coordinates.first + dx);
                    *coordinates.second = quint8(*coordinates.second + dy);
                }
            }
        }
        resortObject(index);
    }
    if (dx || dy)
    {
        // Translate a snapshot of the whole yard, including its edge variants.
        // For overlapping moves, rotate each translation chain: exposed source
        // cells receive the destination's displaced terrain, never another yard
        // cell. Flags, heights, roads and fog retain their own editing rules.
        const int delta = dy * header.width + dx;
        for (int cell : oldFootprint)
            if (!newFootprint.contains(cell))
            {
                int replacement = cell + delta;
                while (oldFootprint.contains(replacement))
                    replacement += delta;
                auto &ground = tile(cell);
                ground.texture = originalTextures.value(replacement);
                auto flags = qFromLittleEndian(ground.flags) & ~Occupied;
                if (occupiedTerrain(ground.texture))
                    flags |= Occupied;
                ground.flags = qToLittleEndian(flags);
            }
        for (int cell : newFootprint)
            tile(cell).texture = originalTextures.value(cell - delta);
    }
    if ((root.objectClass == 122 || root.objectClass == 128) && (oldX != newX || oldY != newY))
    {
        auto &old = rows[size_t(oldY)].tiles[size_t(oldX)];
        if (old.texture == 43)
        {
            old.texture = 0;
            old.flags = qToLittleEndian(qFromLittleEndian(old.flags) & ~Occupied);
        }
        rows[size_t(newY)].tiles[size_t(newX)].texture = 43;
    }
    if (hasEntrance)
        connectBuildingRoad(slot);
}
} // namespace bbmission
