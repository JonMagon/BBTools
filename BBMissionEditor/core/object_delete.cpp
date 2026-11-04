#include "held_item.h"
#include "native_map.h"
#include "object_references.h"
#include "saved_players.h"
#include "spatial_rules.h"
#include <algorithm>
#include <stdexcept>

namespace bbmission
{
void NativeMap::deleteSimpleObject(int slot)
{
    const auto &disk = objects.at(size_t(slot)).disk;
    if (disk.objectClass == 72)
    {
        NativeMap removed = *this;
        removed.setTrapLauncher(slot, 0);
        removed.deleteObjectRecord(slot);
        *this = std::move(removed);
        return;
    }
    if ((disk.objectClass == 103 || disk.objectClass == 104) &&
        (disk.heldItemClass || disk.occupantPointer))
    {
        NativeMap removed = *this;
        removed.setHeldItem(slot, 0);
        removed.objects[size_t(slot)].disk.occupantPointer = 0;
        removed.deleteObjectRecord(slot);
        *this = std::move(removed);
        return;
    }
    if (isHeldArtifactClass(disk.objectClass))
    {
        if (qFromLittleEndian(disk.flags) & 0x1000000)
            throw std::runtime_error("Drop this artifact from its carrier before deleting it");
        NativeMap removed = *this;
        const auto pointer = qFromLittleEndian(objectArray.savedBase) +
                             quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
        for (auto &entry : removed.objects)
            if (entry.present && qFromLittleEndian(entry.disk.inUse) &&
                (entry.disk.objectClass == 103 || entry.disk.objectClass == 104) &&
                !entry.disk.heldItemClass &&
                qFromLittleEndian(entry.disk.occupantPointer) == pointer)
                entry.disk.occupantPointer = 0;
        removed.deleteObjectRecord(slot);
        *this = std::move(removed);
        return;
    }
    if (disk.objectClass == 74)
    {
        NativeMap removed = *this;
        // Reuse relocation's occupied/reserved crossing checks before removal.
        removed.moveBridge(slot, qFromLittleEndian(disk.positionX),
                           qFromLittleEndian(disk.positionY));
        removed.deleteObjectRecord(slot);
        *this = std::move(removed);
        return;
    }
    if (disk.objectClass == 144)
    {
        NativeMap removed = *this;
        validateOccupiedPointFootprint(slot);
        const int x = disk.tileX, y = disk.tileY;
        if (x < 4 || y < 4 || x >= header.width - 4 || y >= header.height - 4)
            throw std::runtime_error("Spring removal needs a four-cell map margin");
        removed.deleteObjectRecord(slot);
        auto &tile = removed.rows[size_t(y)].tiles[size_t(x)];
        if (tile.texture != 39 && tile.texture != 40 && tile.texture != 41 && tile.texture != 43 &&
            tile.texture != 44)
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) & ~quint32(0x200000));
        if (tile.texture >= 45 && tile.texture <= 48)
            removed.paintBuildingTerrain({QPoint(x, y)}, 0, 1);
        *this = std::move(removed);
        return;
    }
    if (disk.objectClass == 98)
    {
        NativeMap removed = *this;
        validateOccupiedPointFootprint(slot);
        if (disk.goalX >= header.width || disk.goalY >= header.height)
            throw std::runtime_error("Invalid flagpost goal reservation");
        for (int i = 0; i < int(objects.size()); ++i)
        {
            const auto &other = objects[size_t(i)];
            if (i != slot && other.present && other.disk.owner == disk.owner && other.disk.going &&
                other.disk.goalX == disk.goalX && other.disk.goalY == disk.goalY)
                throw std::runtime_error(
                    "An approaching unit shares the flagpost's goal reservation");
        }
        const int x = disk.tileX, y = disk.tileY, gx = disk.goalX, gy = disk.goalY;
        const auto owner = disk.owner;
        removed.deleteObjectRecord(slot);
        auto &tile = removed.rows[size_t(y)].tiles[size_t(x)];
        // Construction terrain retains its own Occupied claim after removal,
        // just as when moving a flagpost away from the same cell.
        if (tile.texture != 39 && tile.texture != 40 && tile.texture != 41 && tile.texture != 43 &&
            tile.texture != 44)
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) & ~quint32(0x200000));
        removed.rows[size_t(gy)].tiles[size_t(gx)].occupancyMask &= quint8(~(1u << owner));
        clearSavedFlagpostCache(removed.afterObjects, slot);
        *this = std::move(removed);
        return;
    }
    if (spatialRules[disk.objectClass].building || spatialRules[disk.objectClass].finishedClass)
    {
        NativeMap removed = *this;
        removed.validateBuildingRemoval(slot);
        const quint32 pointer = qFromLittleEndian(objectArray.savedBase) +
                                quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
        if (disk.objectClass == 150 && disk.linkedObjectPointer)
        {
            const quint32 base = qFromLittleEndian(objectArray.savedBase);
            const quint32 link = qFromLittleEndian(disk.linkedObjectPointer);
            if (link < base || (link - base) % sizeof(bb::MapObjectDisk) ||
                (link - base) / sizeof(bb::MapObjectDisk) >= objects.size())
                throw std::runtime_error("Cannot delete minstrels guild: invalid roof-detail link");
            const int child = int((link - base) / sizeof(bb::MapObjectDisk));
            if (!objects[size_t(child)].present ||
                !qFromLittleEndian(objects[size_t(child)].disk.inUse) ||
                objects[size_t(child)].disk.objectClass != 50)
                throw std::runtime_error(
                    "Cannot delete minstrels guild: unexpected roof-detail object");
            removed.objects[size_t(slot)].disk.linkedObjectPointer = 0;
            if (qFromLittleEndian(removed.objects[size_t(child)].disk.insideBuildingPointer) ==
                pointer)
                removed.objects[size_t(child)].disk.insideBuildingPointer = 0;
            removed.deleteObjectRecord(child);
        }
        QList<int> materials;
        for (int i = 0; i < int(objects.size()); ++i)
        {
            const auto &child = objects[size_t(i)];
            if (child.present && qFromLittleEndian(child.disk.inUse) &&
                (child.disk.objectClass == 114 || child.disk.objectClass == 115 ||
                 child.disk.objectClass == 116) &&
                qFromLittleEndian(child.disk.homePointer) == pointer)
                materials.append(i);
        }
        // Removing a site is one edit. Work on a copy: a reference to any one
        // pile must reject the complete edit, without removing earlier piles.
        for (int child : materials)
            removed.objects[size_t(child)].disk.homePointer = 0;
        for (int child : materials)
            removed.deleteObjectRecord(child);
        const auto cells = removed.buildingFootprint(slot);
        removed.deleteObjectRecord(slot);
        if (disk.objectClass == 122 || disk.objectClass == 128 || disk.objectClass == 130 ||
            disk.objectClass == 170)
        {
            auto &ground = removed.rows[size_t(disk.tileY)].tiles[size_t(disk.tileX)];
            if ((disk.objectClass == 122 || disk.objectClass == 128) && ground.texture == 43)
                ground.texture = 0;
        }
        else
            removed.paintBuildingTerrain(cells, 0, 1);
        *this = std::move(removed);
        return;
    }
    const quint32 link = qFromLittleEndian(disk.linkedObjectPointer);
    const bool boltTrap = disk.objectClass == 70;
    if (boltTrap || ((disk.objectClass == 55 || disk.objectClass == 67) && link))
    {
        if (boltTrap && disk.activity != 0 && disk.activity != 21 && disk.activity != 22)
            throw std::runtime_error("Cannot delete a bolt trap with an unsupported activity");
        const quint32 base = qFromLittleEndian(objectArray.savedBase);
        int companion = 0;
        if (link)
        {
            if (link < base || (link - base) % sizeof(bb::MapObjectDisk) ||
                (link - base) / sizeof(bb::MapObjectDisk) >= objects.size())
                throw std::runtime_error("Cannot delete linked pair: invalid companion reference");
            companion = int((link - base) / sizeof(bb::MapObjectDisk));
            const auto &child = objects[size_t(companion)];
            if (!child.present || !qFromLittleEndian(child.disk.inUse) ||
                child.disk.objectClass != (disk.objectClass == 55 ? 197
                                           : boltTrap             ? 71
                                                                  : 56) ||
                (disk.objectClass == 55 && child.disk.state != 1))
                throw std::runtime_error("Cannot delete linked pair: unexpected companion object");
            if (boltTrap && ((child.disk.activity != 0 && child.disk.activity != 23) ||
                             (qFromLittleEndian(child.disk.flags) & 0x1000)))
                throw std::runtime_error(
                    "Cannot delete a bolt trap with an unsupported projectile");
        }
        // QueueDelete4342c0 recursively removes the actual linked companion,
        // including a flying bolt. It does not remove unrelated nearby bolts.
        NativeMap removed = *this;
        removed.objects[size_t(slot)].disk.linkedObjectPointer = 0;
        if (boltTrap)
        {
            // CleanupActivity454de0 has no side effects for21/22/23. Clear these
            // activities only on the deletion copy, to pass the generic guard.
            removed.objects[size_t(slot)].disk.activity = 0;
            if (companion)
                removed.objects[size_t(companion)].disk.activity = 0;
            const auto pointer = qToLittleEndian(base + quint32(slot * sizeof(bb::MapObjectDisk)));
            for (auto &candidate : removed.objects)
                if (candidate.present && qFromLittleEndian(candidate.disk.inUse) &&
                    candidate.disk.objectClass == 72 && candidate.disk.homePointer == pointer)
                    candidate.disk.homePointer = 0;
        }
        if (companion)
            removed.deleteObjectRecord(companion);
        removed.deleteObjectRecord(slot);
        *this = std::move(removed);
        return;
    }
    deleteObjectRecord(slot);
}

void NativeMap::deleteObjectRecord(int slot, bool consumedApple)
{
    const auto reject = [slot](const QString &reason)
    {
        throw std::runtime_error(
            QString("Cannot delete object #%1: %2").arg(slot).arg(reason).toStdString());
    };
    auto &entry = objects.at(size_t(slot));
    const auto &disk = entry.disk;
    if (!entry.present || !qFromLittleEndian(disk.inUse) ||
        std::find(creatableObjectClasses.begin(), creatableObjectClasses.end(), disk.objectClass) ==
            creatableObjectClasses.end())
    {
        reject("this object is not supported by native deletion yet");
    }
    if (consumedApple)
    {
        if (disk.objectClass != 79)
            reject("only collected apple trees use this removal transition");
        const auto base = qFromLittleEndian(objectArray.savedBase);
        const quint32 pointer = base + quint32(slot * sizeof(bb::MapObjectDisk));
        // ClearReferences434680. Physical target clearing has its own counter
        // and destination effects; the other ten references are plain nulls.
        constexpr auto links = std::array{
            &bb::MapObjectDisk::linkedObjectPointer,   &bb::MapObjectDisk::workObjectPointer,
            &bb::MapObjectDisk::goingToPointer,        &bb::MapObjectDisk::homePointer,
            &bb::MapObjectDisk::occupantPointer,       &bb::MapObjectDisk::attackTargetPointer,
            &bb::MapObjectDisk::insideBuildingPointer, &bb::MapObjectDisk::reachedObjectPointer,
            &bb::MapObjectDisk::spousePointer,         &bb::MapObjectDisk::actionTargetPointer};
        for (auto &candidate : objects)
            if (candidate.present && qFromLittleEndian(candidate.disk.inUse))
            {
                auto &object = candidate.disk;
                if (qFromLittleEndian(object.targetPointer) == pointer)
                {
                    if (object.activity == 115 || !objects[slot].disk.attackerCount)
                        reject("a combat target cannot be cleared consistently");
                    --objects[slot].disk.attackerCount;
                    object.targetPointer = 0;
                    object.destinationX = object.destinationY = 0;
                    object.flags = qToLittleEndian(qFromLittleEndian(object.flags) & ~quint32(1));
                }
                for (auto member : links)
                    if (qFromLittleEndian(object.*member) == pointer)
                        object.*member = 0;
            }
        for (int id = 0; id < 5; ++id)
        {
            auto player = savedPlayer(afterObjects, id);
            const auto remove = [slot, &reject](auto &ids, quint8 &count)
            {
                if (count > ids.size())
                    reject("invalid player selection/group size");
                for (int i = 0; i < count; ++i)
                    if (qFromLittleEndian(ids[size_t(i)]) == slot)
                    {
                        for (int j = i; j + 1 < count; ++j)
                            ids[size_t(j)] = ids[size_t(j + 1)];
                        --count;
                        break;
                    }
            };
            if (disk.selectedByMask & (1 << id))
                remove(player.selectedObjects, player.selectedCount);
            for (size_t i = 0; i < player.groups.size(); ++i)
                remove(player.groups[i], player.groupSizes[i]);
            for (auto &group : player.aiGroups)
                if (qFromLittleEndian(group.targetSlot) == slot)
                    group.state = 0;
            replaceSavedPlayer(afterObjects, id, player);
        }
    }
    const bool building =
        spatialRules[disk.objectClass].building || spatialRules[disk.objectClass].finishedClass;
    const auto outgoing = objectReferences(disk);
    const bool potionVariant =
        disk.objectClass == 160 && disk.activity >= 84 && disk.activity <= 86;
    if ((disk.activity && !potionVariant) || disk.going || disk.pathPointer ||
        (disk.stockPointer && !building) || (qFromLittleEndian(disk.flags) & 0x1000000) ||
        std::any_of(outgoing.begin(), outgoing.end(), [](quint32 value) { return value != 0; }))
    {
        reject("the object is active, carried or linked to another object");
    }
    const auto base = qFromLittleEndian(objectArray.savedBase);
    const auto pointer = base + quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
    for (int other = 0; other < int(objects.size()); ++other)
    {
        const auto &candidate = objects[size_t(other)];
        if (other == slot || !candidate.present || !qFromLittleEndian(candidate.disk.inUse))
        {
            continue;
        }
        const auto references = objectReferences(candidate.disk);
        if (std::any_of(references.begin(), references.end(),
                        [pointer](quint32 value) { return qFromLittleEndian(value) == pointer; }))
        {
            reject(QString("referenced by object #%1").arg(other));
        }
    }
    const auto playerReferences = savedObjectReferences(afterObjects, base, scripts.version);
    if (!consumedApple && playerReferences.contains(slot))
    {
        reject("referenced by " + playerReferences.value(slot));
    }
    const auto references = scriptObjectReferences(scripts);
    if (!consumedApple && !references.unverified.isEmpty())
    {
        reject("cannot verify object references in " + references.unverified);
    }
    if (!consumedApple && references.bySlot.contains(slot))
    {
        reject("referenced by " + references.bySlot.value(slot));
    }
    const auto resolve = [&](quint32 saved) -> bb::MapObjectDisk *
    {
        const quint32 address = qFromLittleEndian(saved);
        if (!address)
        {
            return nullptr;
        }
        if (address < base || (address - base) % sizeof(bb::MapObjectDisk) ||
            (address - base) / sizeof(bb::MapObjectDisk) >= objects.size() ||
            !objects[(address - base) / sizeof(bb::MapObjectDisk)].present)
        {
            reject("invalid native draw-order reference");
        }
        return &objects[(address - base) / sizeof(bb::MapObjectDisk)].disk;
    };
    auto previous = resolve(disk.previousPointer);
    auto next = resolve(disk.nextPointer);
    if ((previous && qFromLittleEndian(previous->nextPointer) != pointer) ||
        (!previous && qFromLittleEndian(objectArray.listHead) != pointer) ||
        (next && qFromLittleEndian(next->previousPointer) != pointer))
    {
        reject("inconsistent native draw-order links");
    }
    // Original RemoveNow (0x434500) / UnmarkFootprint (0x448890).
    const auto &rule = spatialRules[disk.objectClass];
    if (building)
        unmarkBuilding(slot);
    if (rule.blocksTile)
    {
        if (disk.owner > 4 || disk.tileX >= header.width || disk.tileY >= header.height ||
            disk.goalX >= header.width || disk.goalY >= header.height)
        {
            reject("invalid standing cell or goal reservation");
        }
        auto &flags = rows[size_t(disk.tileY)].tiles[size_t(disk.tileX)].flags;
        flags = qToLittleEndian(qFromLittleEndian(flags) & ~quint32(1));
        auto &reservation = rows[size_t(disk.goalY)].tiles[size_t(disk.goalX)].occupancyMask;
        reservation &= quint8(~(1u << disk.owner));
    }
    if (rule.bridge)
    {
        auto &flags = rows.at(disk.tileY).tiles.at(disk.tileX).flags;
        flags = qToLittleEndian(qFromLittleEndian(flags) & ~quint32(4));
    }
    if (hasOccupiedFootprint(disk.objectClass))
    {
        // Original UnmarkFootprint leaves the cross's extra Building bit set.
        auto &flags = rows.at(disk.tileY).tiles.at(disk.tileX).flags;
        flags = qToLittleEndian(qFromLittleEndian(flags) & ~quint32(0x200000));
    }
    for (int cell = 0; cell < 49; ++cell)
    {
        const int x = disk.tileX + cell % 7 - 3, y = disk.tileY + cell / 7 - 3;
        if ((!rule.finishedClass || disk.activity) && rule.collisionEnabled &&
            (rule.collisionCells & (quint64(1) << cell)) && x >= 0 && y >= 0 && x < header.width &&
            y < header.height)
        {
            auto &count = rows[size_t(y)].tiles[size_t(x)].blockers;
            if (count)
            {
                --count;
            }
        }
    }
    if (previous)
    {
        previous->nextPointer = disk.nextPointer;
    }
    else
    {
        objectArray.listHead = disk.nextPointer;
    }
    if (next)
    {
        next->previousPointer = disk.previousPointer;
    }
    const auto cls = disk.objectClass;
    const int oldX = disk.tileX, oldY = disk.tileY;
    entry = {};
    if (cls == 29 || cls == 82 || cls == 129 || cls == 169 || cls == 219)
        refreshWallConnections(cls, oldX, oldY, oldX, oldY);
    if (cls == 74)
        refreshBridgeConnections(oldX, oldY, oldX, oldY);
}
} // namespace bbmission
