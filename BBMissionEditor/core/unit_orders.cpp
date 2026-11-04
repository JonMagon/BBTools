#include "actor_heading.h"
#include "combat_target.h"
#include "held_item.h"
#include "native_map.h"
#include "spatial_rules.h"
#include "unit_jobs.h"
#include "unit_training.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bbmission
{
namespace
{
constexpr std::array<QPoint, 8> steps{
    {{0, -1}, {1, 0}, {0, 1}, {-1, 0}, {-1, -1}, {1, -1}, {1, 1}, {-1, 1}}};
constexpr std::array<quint8, 8> headings{{128, 192, 0, 64, 96, 160, 224, 32}};
void clearWorkActivity(NativeMap &map, int slot, QSet<int> &active)
{
    if (active.contains(slot))
        throw std::runtime_error("The work links contain a cycle");
    auto &object = map.objects[size_t(slot)].disk;
    if (object.objectClass == 210)
        throw std::runtime_error(
            "This work link changes lever flags and requires its own transition");
    if (object.activity == 7)
    {
        if (object.goalX >= map.header.width || object.goalY >= map.header.height)
            throw std::runtime_error("The attack's saved movement goal is outside the map");
        // CleanupActivity454de0 snaps attack activity7 to its saved goal,
        // without resetting frame, timer, target velocity or depth caches.
        object.velocityX = object.velocityY = 0;
        object.tileX = object.goalX;
        object.tileY = object.goalY;
        object.positionX = qToLittleEndian(
            qint32(int(object.goalX) * 65536 + qFromLittleEndian(object.destinationFractionX)));
        object.positionY = qToLittleEndian(
            qint32(int(object.goalY) * 65536 + qFromLittleEndian(object.destinationFractionY)));
    }
    active.insert(slot);
    // SetActivity454ed0 -> CleanupActivity454de0. Only these activities
    // release workObjectPointer; other activities retain dormant links.
    if (object.activity == 6 || object.activity == 9 || object.activity == 10 ||
        object.activity == 11)
    {
        const auto pointer = qFromLittleEndian(object.workObjectPointer);
        if (pointer)
        {
            const auto base = qFromLittleEndian(map.objectArray.savedBase);
            if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
                throw std::runtime_error("The work-object reference is invalid");
            const auto target = (pointer - base) / sizeof(bb::MapObjectDisk);
            if (!target || target >= map.objects.size() || !map.objects[target].present ||
                !qFromLittleEndian(map.objects[target].disk.inUse))
                throw std::runtime_error("The work-object reference is invalid");
            clearWorkActivity(map, int(target), active);
        }
        object.workObjectPointer = 0;
    }
    object.activity = 0;
    active.remove(slot);
}
int targetSlot(const NativeMap &map, const bb::MapObjectDisk &unit)
{
    const auto pointer = qFromLittleEndian(unit.targetPointer);
    if (!pointer)
        return 0;
    const auto base = qFromLittleEndian(map.objectArray.savedBase);
    if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
        return -1;
    const auto slot = (pointer - base) / sizeof(bb::MapObjectDisk);
    if (!slot || slot >= map.objects.size() || !map.objects[slot].present ||
        !qFromLittleEndian(map.objects[slot].disk.inUse) || !map.objects[slot].disk.attackerCount)
        return -1;
    return int(slot);
}
QPoint movementGoal(const NativeMap &map, const bb::MapObjectDisk &unit, QPoint requested)
{
    const auto &tile = map.rows[requested.y()].tiles[requested.x()];
    const auto flags = qFromLittleEndian(tile.flags);
    bool reserve =
        (requested == QPoint(unit.tileX, unit.tileY) && (!unit.going || unit.going == 3)) ||
        (!(tile.occupancyMask & (1 << unit.owner)) && !(flags & 1) && !tile.blockers &&
         ((unit.terrainMask | 4) & terrainFlags[tile.texture])) ||
        (flags & 0x100000) || requested == QPoint(0, 0);
    if (unit.objectClass == 104 && (flags & 2))
        reserve = false;
    if (reserve)
        return requested;
    // FindNearestReachableTile441ad0 after CommandGoToTile clears the target.
    QPoint best(-1, -1);
    int distance = std::numeric_limits<int>::max();
    for (int y = requested.y() - 6; y <= requested.y() + 6; ++y)
        for (int x = requested.x() - 6; x <= requested.x() + 6; ++x)
        {
            if (x <= 0 || y <= 0 || x >= map.header.width || y >= map.header.height)
                continue;
            const auto &candidate = map.rows[y].tiles[x];
            if (candidate.blockers || (qFromLittleEndian(candidate.flags) & 3) ||
                (candidate.occupancyMask & (1 << unit.owner)) ||
                !((unit.terrainMask | 4) & terrainFlags[candidate.texture]))
                continue;
            const int d = (x - requested.x()) * (x - requested.x()) +
                          (y - requested.y()) * (y - requested.y());
            if (d < distance)
            {
                best = {x, y};
                distance = d;
            }
        }
    if (best.x() < 0)
        throw std::runtime_error("No available destination near that tile");
    return best;
}
QList<QPoint> computeRoute(const NativeMap &map, const bb::MapObjectDisk &unit, QPoint goal,
                           int mask)
{
    const int width = map.header.width, height = map.header.height;
    const QPoint start(unit.tileX, unit.tileY);
    const int dx = std::abs(goal.x() - start.x()), dy = std::abs(goal.y() - start.y());
    const int distance = dx >= 28 || dy >= 28 ? 32 : int(std::sqrt(dx * dx + dy * dy));
    const bool flies = unit.unitType == 26; // SexTypes.flies: only demon.
    const int limit = flies ? 60000 : std::clamp(9 * distance * distance, 1024, 32768);
    std::vector<quint8> blockers(size_t(width * height));
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            blockers[size_t(y * width + x)] = map.rows[y].tiles[x].blockers;
    if (unit.objectClass == 104)
        for (const auto &entry : map.objects)
            if (entry.present && qFromLittleEndian(entry.disk.inUse) &&
                entry.disk.objectClass == 169 && entry.disk.activity && entry.disk.tileX < width &&
                entry.disk.tileY < height)
                ++blockers[size_t(entry.disk.tileY * width + entry.disk.tileX)];
    QList<QPoint> nodes{start};
    std::vector<int> parent{-1};
    std::vector<bool> visited(size_t(width * height), false);
    visited[size_t(start.y() * width + start.x())] = true;
    for (int i = 0; i < nodes.size(); ++i)
    {
        const auto point = nodes[i];
        if (point == goal)
        {
            QList<QPoint> result;
            for (int index = i; index >= 0; index = parent[size_t(index)])
                result.prepend(nodes[index]);
            if (result.size() > 256)
                throw std::runtime_error("Route exceeds the native 255-step path limit");
            return result;
        }
        // ComputePath451c00 never expands the native outer boundary.
        if (point.x() <= 0 || point.y() <= 0 || point.x() >= width - 1 || point.y() >= height - 1)
            continue;
        for (int direction = 0; direction < 8; ++direction)
        {
            if (!flies && direction >= 4 && !(mask & 4))
                continue;
            const auto next = point + steps[size_t(direction)];
            const auto index = size_t(next.y() * width + next.x());
            const auto &tile = map.rows[next.y()].tiles[next.x()];
            if (visited[index] || (flies ? blockers[index] >= 64 : blockers[index] != 0) ||
                (!flies && !(mask & terrainFlags[tile.texture]) && !tile.road) ||
                nodes.size() >= limit)
                continue;
            visited[index] = true;
            nodes.append(next);
            parent.push_back(i);
        }
    }
    return {};
}
} // namespace
QString NativeMap::unitMovementOrderError(int slot) const
{
    const auto error = mobileMovementOrderError(slot);
    if (!error.isEmpty())
        return error;
    if (objects[slot].disk.objectClass == 110)
        return "Choose a villager or creature";
    return {};
}
QString NativeMap::mobileMovementOrderError(int slot) const
{
    if (slot <= 0 || slot >= int(objects.size()) || !objects[slot].present ||
        !qFromLittleEndian(objects[slot].disk.inUse))
        return "Select an existing unit";
    const auto &unit = objects[slot].disk;
    if (hasTransportCarrier(slot))
        return "Move the carrier or release the prisoner before assigning independent movement";
    if (unit.objectClass != 103 && unit.objectClass != 104 && unit.objectClass != 110)
        return "Choose a villager, creature or cow";
    if (unit.activity == 115 || unit.going > 3 || unit.unitType > 33 ||
        qFromLittleEndian(unit.health) <= 0 || (qFromLittleEndian(unit.flags) & 0x1001000))
        return "Choose a living unit outside punishment";
    if (unit.owner > 4 || unit.tileX >= header.width || unit.tileY >= header.height ||
        unit.goalX >= header.width || unit.goalY >= header.height)
        return "The unit has invalid owner or tile coordinates";
    if (targetSlot(*this, unit) < 0)
        return "The existing combat target or attacker count is invalid";
    const auto containment = unitContainmentError(unit);
    if (!containment.isEmpty())
        return containment;
    if (unit.activity)
        try
        {
            NativeMap checked = *this;
            QSet<int> active;
            clearWorkActivity(checked, slot, active);
        }
        catch (const std::exception &error)
        {
            return QString::fromUtf8(error.what());
        }
    return {};
}
QList<QPoint> NativeMap::unitMovementRoute(int slot, QPoint destination) const
{
    const auto error = mobileMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (destination.x() < 0 || destination.y() < 0 || destination.x() >= header.width ||
        destination.y() >= header.height)
        throw std::runtime_error("Choose a destination inside the map");
    const auto &unit = objects[slot].disk;
    if (unit.activity)
    {
        NativeMap prepared = *this;
        QSet<int> active;
        clearWorkActivity(prepared, slot, active);
        prepared.refreshUnitContainment(slot);
        return prepared.unitMovementRoute(slot, destination);
    }
    const auto goal = movementGoal(*this, unit, destination);
    auto route = computeRoute(*this, unit, goal, unit.terrainMask);
    if (route.isEmpty() && !(unit.terrainMask & 4))
        route = computeRoute(*this, unit, goal, unit.terrainMask | 4);
    if (route.isEmpty())
        throw std::runtime_error("No route to that destination within the native search limit");
    return route;
}
void NativeMap::orderUnitToTile(int slot, QPoint destination, bool holdPosition)
{
    const auto route = unitMovementRoute(slot, destination);
    NativeMap edited = *this;
    auto &entry = edited.objects[slot];
    auto &unit = entry.disk;
    const int oldTarget = targetSlot(edited, unit);
    if (oldTarget)
        --edited.objects[oldTarget].disk.attackerCount;
    unit.targetPointer = 0;
    unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(1));
    unit.destinationX = unit.destinationY = unit.action = 0;
    unit.goingToPointer = 0;
    QSet<int> active;
    clearWorkActivity(edited, slot, active);
    if (holdPosition)
        changeUnitJob(unit, unitJobAllowed(unit.unitType, 22) ? 22 : 0);
    if (route.back() != destination)
    {
        unit.originalGoalX = quint8(destination.x());
        unit.originalGoalY = quint8(destination.y());
    }
    if (route.size() == 1)
        edited.stopUnitMovement(slot);
    else
    {
        const int previousLength = unit.pathPointer ? unit.pathLength : 0;
        if (entry.auxiliary.size() < previousLength)
            throw std::runtime_error("The saved path data is incomplete");
        QByteArray path;
        for (int i = 1; i < route.size(); ++i)
        {
            const auto delta = route[i] - route[i - 1];
            const auto direction = std::find(steps.begin(), steps.end(), delta);
            path.append(char(headings[size_t(direction - steps.begin())]));
        }
        entry.auxiliary = path + entry.auxiliary.mid(previousLength);
        unit.pathPointer =
            qToLittleEndian(quint32(1)); // Loader allocates fresh storage for nonzero pointers.
        unit.pathLength = quint8(path.size());
        unit.pathIndex = 0;
        unit.pathX = quint8(route[1].x());
        unit.pathY = quint8(route[1].y());
        edited.rows[unit.goalY].tiles[unit.goalX].occupancyMask &= quint8(~(1 << unit.owner));
        unit.goalX = quint8(route.back().x());
        unit.goalY = quint8(route.back().y());
        edited.rows[unit.goalY].tiles[unit.goalX].occupancyMask |= quint8(1 << unit.owner);
        unit.reachedObjectPointer = 0;
        unit.destinationFractionX = unit.destinationFractionY = qToLittleEndian(quint16(0x8000));
        if (!unit.going)
        {
            auto &tile = edited.rows[unit.tileY].tiles[unit.tileX];
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) & ~quint32(1));
        }
        unit.going = 1;
        unit.pathRetries = 0;
        edited.refreshUnitContainment(slot);
    }
    *this = std::move(edited);
}
namespace
{
void replanSavedOrder(NativeMap &map, int slot, const bb::MapObjectDisk &saved, QPoint goal)
{
    const int target = targetSlot(map, saved);
    map.orderUnitToTile(slot, goal);
    auto &replanned = map.objects[slot].disk;
    if (replanned.going)
    {
        replanned.action = saved.action;
        replanned.actionTargetPointer = saved.actionTargetPointer;
        replanned.goingToPointer = saved.goingToPointer;
    }
    if (target > 0)
    {
        ++map.objects[target].disk.attackerCount;
        replanned.targetPointer = saved.targetPointer;
        replanned.flags = qToLittleEndian((qFromLittleEndian(replanned.flags) & ~quint32(1)) |
                                          (qFromLittleEndian(saved.flags) & quint32(1)));
        replanned.destinationX = saved.destinationX;
        replanned.destinationY = saved.destinationY;
    }
}
} // namespace
void NativeMap::moveUnitWithRoute(int slot, qint32 x, qint32 y)
{
    const auto error = mobileMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    const auto original = objects[slot].disk;
    if (original.activity && !original.insideBuildingPointer)
        throw std::runtime_error(
            "Finish or replace this work activity before relocating the actor");
    NativeMap moved = *this;
    auto &entry = moved.objects[slot];
    auto &unit = entry.disk;
    if (original.activity)
    {
        const int combat = targetSlot(moved, unit);
        if (combat)
            --moved.objects[combat].disk.attackerCount;
        unit.targetPointer = 0;
        unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(1));
        QSet<int> active;
        clearWorkActivity(moved, slot, active);
        unit.action = 0;
        unit.goingToPointer = 0;
    }
    const int oldLength = unit.pathPointer ? unit.pathLength : 0;
    if (entry.auxiliary.size() < oldLength)
        throw std::runtime_error("The saved path data is incomplete");
    entry.auxiliary.remove(0, oldLength);
    unit.pathPointer = 0;
    unit.pathLength = unit.pathIndex = 0;
    if (original.going)
    {
        moved.rows[unit.goalY].tiles[unit.goalX].occupancyMask &= quint8(~(1 << unit.owner));
        unit.going = 0;
        unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
        unit.insideBuildingPointer = 0;
        unit.reachedObjectPointer = unit.goingToPointer = 0;
    }
    unit.insideBuildingPointer = 0;
    moved.moveObjectPosition(slot, x, y, original.objectClass == 103, original.going != 0);
    moved.refreshUnitContainment(slot);
    if (original.insideBuildingPointer != moved.objects[slot].disk.insideBuildingPointer &&
        moved.objects[slot].disk.reachedObjectPointer == original.insideBuildingPointer)
        moved.objects[slot].disk.reachedObjectPointer = 0;
    if (original.going)
    {
        auto &relocated = moved.objects[slot].disk;
        relocated.pathX = relocated.goalX = relocated.tileX;
        relocated.pathY = relocated.goalY = relocated.tileY;
        replanSavedOrder(moved, slot, original, {original.goalX, original.goalY});
    }
    // A traveller can cross the tile of a standing unit without owning its
    // Standing bit. Relocation must retain that other unit's claim.
    if (original.going)
        for (int other = 1; other < int(moved.objects.size()); ++other)
        {
            const auto &candidate = moved.objects[other];
            if (other != slot && candidate.present && candidate.disk.inUse &&
                !candidate.disk.going && spatialRules[candidate.disk.objectClass].blocksTile &&
                !(qFromLittleEndian(candidate.disk.flags) & 0x1000000) &&
                candidate.disk.tileX == original.tileX && candidate.disk.tileY == original.tileY)
            {
                auto &tile = moved.rows[original.tileY].tiles[original.tileX];
                tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
            }
        }
    *this = std::move(moved);
}
void NativeMap::refreshRoutesAfterMove(const QSet<int> &moved, const QSet<int> &relocatedResidents)
{
    if (moved.isEmpty())
        return;
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    const auto movedReference = [&](quint32 savedPointer)
    {
        const quint32 pointer = qFromLittleEndian(savedPointer);
        if (!pointer || pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
            return -1;
        const int slot = int((pointer - base) / sizeof(bb::MapObjectDisk));
        return moved.contains(slot) ? slot : -1;
    };
    for (int i = 1; i < int(objects.size()); ++i)
    {
        if (!objects[i].present)
            continue;
        const auto saved = objects[i].disk;
        if (saved.objectClass != 103 && saved.objectClass != 104 && saved.objectClass != 67)
            continue;
        const int destination = movedReference(saved.goingToPointer);
        if (saved.objectClass != 67 && saved.going && !saved.activity &&
            (relocatedResidents.contains(i) || (!moved.contains(i) && destination > 0)))
        {
            // Compound building moves can relocate a resident while its saved
            // route remains in the old yard. Rebuild it from the new position,
            // preserving the order and following any moved destination too.
            QPoint goal(saved.goalX, saved.goalY);
            if (destination > 0)
            {
                const auto &target = objects[destination].disk;
                const auto &rule = spatialRules[target.objectClass];
                const bool guard = saved.action == 16;
                goal = QPoint(
                    int(target.tileX) + (rule.building ? (guard ? rule.doorX : rule.spawnX) : 0),
                    int(target.tileY) + (rule.building ? (guard ? rule.doorY : rule.spawnY) : 0));
            }
            const bool finishingTranslatedStep =
                relocatedResidents.contains(i) && goal == QPoint(saved.tileX, saved.tileY) &&
                goal == QPoint(saved.goalX, saved.goalY) &&
                (!saved.pathPointer || (int(saved.pathIndex) + 1 >= saved.pathLength &&
                                        goal == QPoint(saved.pathX, saved.pathY)));
            // Keep sub-tile progress on an already translated final step. A
            // fresh one-cell order would snap the resident to the tile center
            // and prematurely finish its arrival at the building.
            if (!finishingTranslatedStep)
            {
                if (relocatedResidents.contains(i))
                {
                    auto &unit = objects[i].disk;
                    unit.velocityX = unit.velocityY = 0;
                    unit.targetVelocityX = unit.targetVelocityY = 0;
                }
                replanSavedOrder(*this, i, saved, goal);
            }
        }
        const int combat = movedReference(objects[i].disk.targetPointer);
        if (combat > 0)
            updateCombatDestination(objects[i].disk, objects[combat].disk);
    }
}
QString NativeMap::gatheringOrderError(int slot) const
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        return error;
    const auto &unit = objects[slot].disk;
    if (unit.objectClass != 103 || (unit.unitType != 1 && unit.unitType != 2) || unit.age >= 88)
        return "Choose a male or female peasant younger than 88";
    if (unit.carriedResource)
        return "Deliver or clear carried resources before harvesting";
    return {};
}
void NativeMap::orderWheatHarvest(int slot, int targetSlot)
{
    orderGathering(slot, targetSlot, false);
}
void NativeMap::orderAppleHarvest(int slot, int targetSlot)
{
    orderGathering(slot, targetSlot, true);
}
void NativeMap::orderGathering(int slot, int cropSlot, bool apples)
{
    const auto error = gatheringOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (cropSlot <= 0 || cropSlot >= int(objects.size()) || !objects[cropSlot].present ||
        !qFromLittleEndian(objects[cropSlot].disk.inUse))
        throw std::runtime_error("Choose an existing crop target");
    const auto &crop = objects[cropSlot].disk;
    if (crop.objectClass != (apples ? 79 : 78) || (!apples && crop.activity != 2) ||
        (qFromLittleEndian(crop.flags) & 0x1001000))
        throw std::runtime_error(apples ? "Choose an uncollected apple tree"
                                        : "Choose ripe wheat that is not already being harvested");
    if (crop.tileX >= header.width || crop.tileY >= header.height)
        throw std::runtime_error("The crop target is outside the map");
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    const quint32 cropPointer = base + quint32(cropSlot) * quint32(sizeof(bb::MapObjectDisk));
    const quint32 unitPointer = base + quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
    NativeMap edited = *this;
    auto &unit = edited.objects[slot].disk;
    const int oldTarget = targetSlot(edited, unit);
    if (oldTarget)
        --edited.objects[oldTarget].disk.attackerCount;
    unit.targetPointer = 0;
    unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(1));
    unit.destinationX = unit.destinationY = 0;
    QSet<int> active;
    clearWorkActivity(edited, slot, active);
    unit.action = 5; // SetAction: Visit/use target; each crop has its own arrival.
    unit.actionTargetPointer = qToLittleEndian(cropPointer);
    unit.goingToPointer = 0;
    if (qFromLittleEndian(unit.reachedObjectPointer) == cropPointer && unit.tileX == crop.tileX &&
        unit.tileY == crop.tileY)
    {
        // GoToObject's already-reached shortcut -> SnapToTile -> OnArrival.
        // TeleportToTile stays in this cell but recenters and resorts the actor.
        unit.going = 0;
        unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
        unit.positionX = qToLittleEndian(qint32(unit.tileX * 65536 + 32768));
        unit.positionY = qToLittleEndian(qint32(unit.tileY * 65536 + 32768));
        auto &tile = edited.rows[unit.tileY].tiles[unit.tileX];
        tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
        edited.refreshUnitContainment(slot);
        edited.resortObject(slot);
        unit.carriedResource = apples ? 10 : 6;
        unit.activity = apples ? 5 : 6;
        if (!apples)
            unit.animationTimer = 4;
        unit.frame = unit.action = 0;
        if (apples)
        {
            // OnArrival queues the tree. Author the end-of-tick state because
            // loadmission discards the serialized deletion queue's count.
            // RemoveNow clears references and unlinks it, as ProcessDeleteQueue.
            clearWorkActivity(edited, cropSlot, active);
            edited.deleteObjectRecord(cropSlot, true);
        }
        else
        {
            auto &field = edited.objects[cropSlot].disk;
            field.reachedObjectPointer = qToLittleEndian(unitPointer);
            clearWorkActivity(edited, cropSlot, active);
            field.activity = 4;
        }
    }
    else
    {
        // The ordinary command shares path allocation/reservation semantics with
        // CommandGoToTile. Apply it to the original state, then retain SetAction's
        // object references. No Stand still job is assigned by SetAction.
        edited = *this;
        edited.orderUnitToTile(slot, {crop.tileX, crop.tileY});
        auto &moving = edited.objects[slot].disk;
        moving.actionTargetPointer = qToLittleEndian(cropPointer);
        if (moving.pathLength)
        {
            moving.action = 5;
            moving.goingToPointer = qToLittleEndian(cropPointer);
        }
    }
    *this = std::move(edited);
}
void NativeMap::orderArtifactPickup(int slot, int itemSlot)
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    // Validate the item transition for the future arrival. An actor inside a
    // building can leave it; do not erase its containment in the authored state.
    NativeMap checked = *this;
    checked.objects[slot].disk.insideBuildingPointer = 0;
    checked.setHeldItem(slot, itemSlot);
    if (itemSlot <= 0 || itemSlot == slot || itemSlot >= int(objects.size()) ||
        !objects[itemSlot].present || !isHeldArtifactClass(objects[itemSlot].disk.objectClass))
        throw std::runtime_error("Choose a portable artifact");
    if (qFromLittleEndian(objects[itemSlot].disk.flags) & 0x1000000)
        throw std::runtime_error("This artifact already has a carrier");
    const auto &item = objects[itemSlot].disk;
    NativeMap edited = *this;
    auto &unit = edited.objects[slot].disk;
    const quint32 pointer =
        qFromLittleEndian(objectArray.savedBase) + quint32(itemSlot * sizeof(bb::MapObjectDisk));
    const int oldTarget = targetSlot(edited, unit);
    if (oldTarget)
        --edited.objects[oldTarget].disk.attackerCount;
    unit.targetPointer = 0;
    unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(1));
    unit.destinationX = unit.destinationY = 0;
    QSet<int> active;
    clearWorkActivity(edited, slot, active);
    unit.action = 9;
    unit.actionTargetPointer = qToLittleEndian(pointer);
    unit.goingToPointer = 0;
    if (qFromLittleEndian(unit.reachedObjectPointer) == pointer && unit.tileX == item.tileX &&
        unit.tileY == item.tileY)
    {
        if (unit.going)
        {
            auto &tile = edited.rows[unit.tileY].tiles[unit.tileX];
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
        }
        unit.going = 0;
        unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
        unit.positionX = qToLittleEndian(
            qint32(unit.tileX * 65536 + qFromLittleEndian(unit.destinationFractionX)));
        unit.positionY = qToLittleEndian(
            qint32(unit.tileY * 65536 + qFromLittleEndian(unit.destinationFractionY)));
        // SetHeldItem441600 does not move either artifact. Their saved positions
        // stay exactly as they are; later Update follows the new carrier.
        if (unit.heldItemClass)
        {
            const int previous = edited.heldItemSlot(slot);
            auto &old = edited.objects[previous].disk;
            old.flags = qToLittleEndian(qFromLittleEndian(old.flags) & ~quint32(0x1000000));
            if (unit.heldItemClass == 211)
                unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(0x2000000));
        }
        unit.occupantPointer = qToLittleEndian(pointer);
        unit.heldItemClass = item.objectClass;
        auto &artifact = edited.objects[itemSlot].disk;
        artifact.flags = qToLittleEndian(qFromLittleEndian(artifact.flags) | quint32(0x1000000));
        if (item.objectClass == 211)
            unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) | quint32(0x2000000));
        unit.action = 0;
    }
    else
    {
        edited = *this;
        edited.orderUnitToTile(slot, {item.tileX, item.tileY});
        auto &moving = edited.objects[slot].disk;
        moving.actionTargetPointer = qToLittleEndian(pointer);
        if (moving.pathLength)
        {
            moving.action = 9;
            moving.goingToPointer = qToLittleEndian(pointer);
        }
    }
    *this = std::move(edited);
}
void NativeMap::orderFountainUse(int slot, int fountainSlot)
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (fountainSlot <= 0 || fountainSlot == slot || fountainSlot >= int(objects.size()) ||
        !objects[fountainSlot].present || !qFromLittleEndian(objects[fountainSlot].disk.inUse))
        throw std::runtime_error("Choose an existing fountain of youth");
    const auto &fountain = objects[fountainSlot].disk;
    if (fountain.objectClass != 214 || (qFromLittleEndian(fountain.flags) & 0x1001000) ||
        qFromLittleEndian(fountain.health) <= 0 || fountain.tileX >= header.width ||
        fountain.tileY >= header.height)
        throw std::runtime_error("Choose a fountain of youth on the map");
    const quint32 pointer = qFromLittleEndian(objectArray.savedBase) +
                            quint32(fountainSlot * sizeof(bb::MapObjectDisk));
    NativeMap edited = *this;
    auto &unit = edited.objects[slot].disk;
    const int oldTarget = targetSlot(edited, unit);
    if (oldTarget)
        --edited.objects[oldTarget].disk.attackerCount;
    unit.targetPointer = 0;
    unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(1));
    unit.destinationX = unit.destinationY = 0;
    QSet<int> active;
    clearWorkActivity(edited, slot, active);
    unit.action = 9;
    unit.actionTargetPointer = qToLittleEndian(pointer);
    unit.goingToPointer = 0;
    // Native GoToObject calls OnArrival immediately only for the already-reached
    // object. Merely sharing its tile is not sufficient.
    if (qFromLittleEndian(unit.reachedObjectPointer) == pointer && unit.tileX == fountain.tileX &&
        unit.tileY == fountain.tileY)
    {
        if (unit.going)
        {
            auto &tile = edited.rows[unit.tileY].tiles[unit.tileX];
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
        }
        unit.going = 0;
        unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
        unit.positionX = qToLittleEndian(
            qint32(unit.tileX * 65536 + qFromLittleEndian(unit.destinationFractionX)));
        unit.positionY = qToLittleEndian(
            qint32(unit.tileY * 65536 + qFromLittleEndian(unit.destinationFractionY)));
        // OnArrival43fe30: add 255, rather than unconditionally filling health.
        const int maximum = std::max(0, int(qFromLittleEndian(unit.maximumHealth)));
        unit.maximumHealth = qToLittleEndian(qint16(maximum));
        unit.health = qToLittleEndian(
            qint16(std::clamp(int(qFromLittleEndian(unit.health)) + 255, 0, maximum)));
        unit.intelligence = unit.maximumIntelligence;
        unit.age = 12;
        if (unit.unitType == 11 || unit.unitType == 12)
            edited.applyUnitSubtypeFields(slot, unit.unitType == 11 ? 1 : 2);
        unit.action = 0;
    }
    else
    {
        edited = *this;
        edited.orderUnitToTile(slot, {fountain.tileX, fountain.tileY});
        auto &moving = edited.objects[slot].disk;
        moving.actionTargetPointer = qToLittleEndian(pointer);
        if (moving.pathLength)
        {
            moving.action = 9;
            moving.goingToPointer = qToLittleEndian(pointer);
        }
    }
    *this = std::move(edited);
}
void NativeMap::orderConsumption(int slot, int itemSlot)
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (itemSlot <= 0 || itemSlot == slot || itemSlot >= int(objects.size()) ||
        !objects[itemSlot].present || !qFromLittleEndian(objects[itemSlot].disk.inUse))
        throw std::runtime_error("Choose an existing mushroom or potion");
    const auto &item = objects[itemSlot].disk;
    if ((item.objectClass != 83 && item.objectClass != 160) ||
        (qFromLittleEndian(item.flags) & 0x1001000) || item.tileX >= header.width ||
        item.tileY >= header.height)
        throw std::runtime_error("Choose a mushroom or potion on the map");
    const quint32 pointer =
        qFromLittleEndian(objectArray.savedBase) + quint32(itemSlot * sizeof(bb::MapObjectDisk));
    const auto &actor = objects[slot].disk;
    // Native GoToObject immediately calls OnArrival for an already-reached
    // object. Do not silently replace its effects/RNG with a new movement order.
    if (qFromLittleEndian(actor.reachedObjectPointer) == pointer && actor.tileX == item.tileX &&
        actor.tileY == item.tileY)
        throw std::runtime_error(
            "This item is already reached; immediate consumption effects are not implemented yet");
    NativeMap edited = *this;
    edited.orderUnitToTile(slot, {item.tileX, item.tileY});
    auto &moving = edited.objects[slot].disk;
    moving.actionTargetPointer = qToLittleEndian(pointer);
    if (moving.pathLength)
    {
        // SetAction8 -> GoToObject(target, true). Consumption, including
        // poisonous mushrooms and random potions, happens on native arrival.
        moving.action = 8;
        moving.goingToPointer = qToLittleEndian(pointer);
    }
    *this = std::move(edited);
}
void NativeMap::orderTraining(int slot, int target)
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (target <= 0 || target >= int(objects.size()) || !objects[target].present ||
        !qFromLittleEndian(objects[target].disk.inUse))
        throw std::runtime_error("Choose an existing training building");
    const auto &building = objects[target].disk;
    const auto &source = objects[slot].disk;
    if (trainingOrderLabel(source, building).isEmpty())
        throw std::runtime_error("This building cannot train or release that unit type");
    if (building.owner != source.owner || qFromLittleEndian(building.health) <= 0 ||
        (qFromLittleEndian(building.flags) & 0x1000))
        throw std::runtime_error("Choose an owned, finished training building");
    const quint32 pointer =
        qFromLittleEndian(objectArray.savedBase) + quint32(target * sizeof(bb::MapObjectDisk));
    if (qFromLittleEndian(source.reachedObjectPointer) == pointer)
    {
        NativeMap edited = *this;
        auto &unit = edited.objects[slot].disk;
        const int oldTarget = targetSlot(edited, unit);
        if (oldTarget)
            --edited.objects[oldTarget].disk.attackerCount;
        unit.targetPointer = 0;
        unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(1));
        unit.destinationX = unit.destinationY = 0;
        QSet<int> active;
        clearWorkActivity(edited, slot, active);
        unit.action = 2;
        unit.actionTargetPointer = qToLittleEndian(pointer);
        unit.goingToPointer = 0;
        if (unit.going)
        {
            auto &tile = edited.rows[unit.tileY].tiles[unit.tileX];
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
        }
        unit.going = 0;
        unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
        unit.positionX = qToLittleEndian(
            qint32(unit.tileX * 65536 + qFromLittleEndian(unit.destinationFractionX)));
        unit.positionY = qToLittleEndian(
            qint32(unit.tileY * 65536 + qFromLittleEndian(unit.destinationFractionY)));
        edited.finishImmediateTraining(slot, target);
        *this = std::move(edited);
        return;
    }
    const auto &rule = spatialRules[building.objectClass];
    NativeMap edited = *this;
    edited.orderUnitToTile(slot,
                           {int(building.tileX) + rule.spawnX, int(building.tileY) + rule.spawnY});
    auto &unit = edited.objects[slot].disk;
    unit.actionTargetPointer = qToLittleEndian(pointer);
    if (unit.pathLength && unit.going)
    {
        unit.action = 2;
        unit.goingToPointer = qToLittleEndian(pointer);
    }
    *this = std::move(edited);
}
void NativeMap::orderGuardObject(int slot, int target)
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    const auto &source = objects[slot].disk;
    if (source.objectClass != 103 || source.job != int(UnitJob::Military) ||
        !unitJobAllowed(source.unitType, int(UnitJob::Military)))
        throw std::runtime_error("Choose a resident assigned to military duty");
    if (target <= 0 || target == slot || target >= int(objects.size()) ||
        !objects[target].present || !qFromLittleEndian(objects[target].disk.inUse))
        throw std::runtime_error("Choose another existing object to guard");
    const auto &object = objects[target].disk;
    if (object.owner != source.owner || (qFromLittleEndian(object.flags) & 0x1001000))
        throw std::runtime_error("Choose an uncarried object owned by this unit's player");
    const auto &rule = spatialRules[object.objectClass];
    const quint32 pointer =
        qFromLittleEndian(objectArray.savedBase) + quint32(target * sizeof(bb::MapObjectDisk));
    NativeMap edited = *this;
    const bool reached =
        qFromLittleEndian(source.reachedObjectPointer) == pointer &&
        (rule.building || (source.tileX == object.tileX && source.tileY == object.tileY));
    if (reached)
    {
        auto &unit = edited.objects[slot].disk;
        const int oldTarget = targetSlot(edited, unit);
        if (oldTarget)
            --edited.objects[oldTarget].disk.attackerCount;
        unit.targetPointer = 0;
        unit.flags = qToLittleEndian((qFromLittleEndian(unit.flags) & ~quint32(1)) | 0x4000000u);
        unit.destinationX = unit.destinationY = 0;
        QSet<int> active;
        clearWorkActivity(edited, slot, active);
        unit.action = 16;
        unit.actionTargetPointer = qToLittleEndian(pointer);
        unit.goingToPointer = 0;
        if (unit.going)
        {
            auto &tile = edited.rows[unit.tileY].tiles[unit.tileX];
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
        }
        unit.going = 0;
        unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
        unit.positionX = qToLittleEndian(
            qint32(unit.tileX * 65536 + qFromLittleEndian(unit.destinationFractionX)));
        unit.positionY = qToLittleEndian(
            qint32(unit.tileY * 65536 + qFromLittleEndian(unit.destinationFractionY)));
    }
    else
    {
        // SetAction16 -> GoToObject(false): buildings use the exterior door approach point.
        edited.orderUnitToTile(slot, {int(object.tileX) + (rule.building ? rule.doorX : 0),
                                      int(object.tileY) + (rule.building ? rule.doorY : 0)});
        auto &unit = edited.objects[slot].disk;
        unit.actionTargetPointer = qToLittleEndian(pointer);
        if (unit.pathLength && unit.going)
        {
            unit.action = 16;
            unit.goingToPointer = qToLittleEndian(pointer);
        }
    }
    *this = std::move(edited);
}
void NativeMap::orderObjectVisit(int slot, int buildingSlot)
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (objects[slot].disk.objectClass != 103)
        throw std::runtime_error("Choose a resident to enter a building");
    if (buildingSlot <= 0 || buildingSlot >= int(objects.size()) ||
        !objects[buildingSlot].present || !qFromLittleEndian(objects[buildingSlot].disk.inUse))
        throw std::runtime_error("Choose an existing building");
    const auto &building = objects[buildingSlot].disk;
    const auto &rule = spatialRules[building.objectClass];
    const bool campfire = building.objectClass == 143;
    const bool spring = building.objectClass == 144;
    if ((!rule.building && !campfire && !spring) || rule.finishedClass ||
        qFromLittleEndian(building.health) <= 0 || (qFromLittleEndian(building.flags) & 0x1000))
        throw std::runtime_error("Choose a finished building, campfire or water spring");
    if (building.owner != objects[slot].disk.owner)
        throw std::runtime_error("Choose a building owned by this resident's player");
    const quint32 pointer = qFromLittleEndian(objectArray.savedBase) +
                            quint32(buildingSlot * sizeof(bb::MapObjectDisk));
    if (qFromLittleEndian(objects[slot].disk.reachedObjectPointer) == pointer &&
        (rule.building || (objects[slot].disk.tileX == building.tileX &&
                           objects[slot].disk.tileY == building.tileY)))
    {
        if (!campfire && !spring)
            throw std::runtime_error("This building is already reached; immediate arrival effects "
                                     "are not implemented yet");
        NativeMap edited = *this;
        auto &unit = edited.objects[slot].disk;
        const int oldTarget = targetSlot(edited, unit);
        if (oldTarget)
            --edited.objects[oldTarget].disk.attackerCount;
        unit.targetPointer = 0;
        unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(1));
        unit.destinationX = unit.destinationY = 0;
        QSet<int> active;
        clearWorkActivity(edited, slot, active);
        unit.action = 0;
        unit.actionTargetPointer = qToLittleEndian(pointer);
        unit.goingToPointer = 0;
        if (unit.going)
        {
            auto &tile = edited.rows[unit.tileY].tiles[unit.tileX];
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
        }
        unit.going = 0;
        unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
        unit.positionX = qToLittleEndian(
            qint32(unit.tileX * 65536 + qFromLittleEndian(unit.destinationFractionX)));
        unit.positionY = qToLittleEndian(
            qint32(unit.tileY * 65536 + qFromLittleEndian(unit.destinationFractionY)));
        // OnArrival uses TileDistance <= 1.5: for integer tiles this is the
        // surrounding 3x3 square, including diagonals. Keep the arrival check
        // explicit alongside the same-tile GoToObject shortcut above.
        if (spring && building.water == 3 && std::abs(int(unit.tileX) - building.tileX) <= 1 &&
            std::abs(int(unit.tileY) - building.tileY) <= 1)
        {
            edited.objects[buildingSlot].disk.water = 0;
            edited.paintBuildingTerrain({QPoint(building.tileX, building.tileY)}, 45, 1);
            unit.water = quint8(std::min(255, int(unit.water) + 48));
        }
        *this = std::move(edited);
        return;
    }
    // GoToObject(target, true) uses the building's interior spawn point. A
    // geometric tile click alone does not retain the building arrival reference.
    const QPoint entrance(int(building.tileX) + (rule.building ? rule.spawnX : 0),
                          int(building.tileY) + (rule.building ? rule.spawnY : 0));
    NativeMap edited = *this;
    edited.orderUnitToTile(slot, entrance);
    auto &unit = edited.objects[slot].disk;
    unit.actionTargetPointer = qToLittleEndian(pointer);
    if (unit.pathLength && unit.going)
        unit.goingToPointer = qToLittleEndian(pointer);
    *this = std::move(edited);
}
void NativeMap::orderBuildingWork(int slot, int buildingSlot, BuildingWork work)
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (objects[slot].disk.objectClass != 103 || objects[slot].disk.unitType != 4)
        throw std::runtime_error("Choose a builder to repair or demolish a building");
    if (buildingSlot <= 0 || buildingSlot >= int(objects.size()) ||
        !objects[buildingSlot].present || !qFromLittleEndian(objects[buildingSlot].disk.inUse))
        throw std::runtime_error("Choose an existing building");
    const auto &building = objects[buildingSlot].disk;
    const auto &rule = spatialRules[building.objectClass];
    if (!rule.building || rule.finishedClass || qFromLittleEndian(building.health) <= 0 ||
        (qFromLittleEndian(building.flags) & 0x1000))
        throw std::runtime_error("Choose a finished, intact building");
    if (building.owner != objects[slot].disk.owner)
        throw std::runtime_error("Choose a building owned by this builder's player");
    const bool repair = work == BuildingWork::Repair;
    const quint8 action = repair ? 14 : 15;
    const quint32 pointer = qFromLittleEndian(objectArray.savedBase) +
                            quint32(buildingSlot * sizeof(bb::MapObjectDisk));
    NativeMap edited = *this;
    if (qFromLittleEndian(objects[slot].disk.reachedObjectPointer) == pointer)
    {
        auto &unit = edited.objects[slot].disk;
        const int oldTarget = targetSlot(edited, unit);
        if (oldTarget)
            --edited.objects[oldTarget].disk.attackerCount;
        unit.targetPointer = 0;
        unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(1));
        unit.destinationX = unit.destinationY = 0;
        QSet<int> active;
        clearWorkActivity(edited, slot, active);
        unit.actionTargetPointer = qToLittleEndian(pointer);
        unit.goingToPointer = 0;
        if (unit.going)
        {
            auto &tile = edited.rows[unit.tileY].tiles[unit.tileX];
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
        }
        unit.going = 0;
        unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
        unit.positionX = qToLittleEndian(
            qint32(unit.tileX * 65536 + qFromLittleEndian(unit.destinationFractionX)));
        unit.positionY = qToLittleEndian(
            qint32(unit.tileY * 65536 + qFromLittleEndian(unit.destinationFractionY)));
        // GoToObject's building shortcut invokes OnArrival without requiring
        // the current tile to equal the building's origin.
        if (qFromLittleEndian(unit.insideBuildingPointer) == pointer)
        {
            unit.activity = repair ? 116 : 117;
            unit.workObjectPointer = qToLittleEndian(pointer);
        }
        unit.action = 0;
    }
    else
    {
        edited.orderUnitToTile(
            slot, {int(building.tileX) + rule.spawnX, int(building.tileY) + rule.spawnY});
        auto &unit = edited.objects[slot].disk;
        unit.actionTargetPointer = qToLittleEndian(pointer);
        if (unit.pathLength && unit.going)
        {
            unit.action = action;
            unit.goingToPointer = qToLittleEndian(pointer);
        }
    }
    if (repair)
        changeUnitJob(edited.objects[slot].disk, int(UnitJob::Maintenance));
    *this = std::move(edited);
}
int NativeMap::constructionWorkPoint(int slot, int requested) const
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    const auto &unit = objects[slot].disk;
    if (unit.objectClass != 103 || (unit.unitType != 1 && unit.unitType != 4))
        throw std::runtime_error("Choose a male peasant or builder for construction");
    if (requested <= 0 || requested >= int(objects.size()) || !objects[requested].present ||
        !qFromLittleEndian(objects[requested].disk.inUse))
        throw std::runtime_error("Choose a construction site or work point");
    const auto &target = objects[requested].disk;
    if (target.owner != unit.owner)
        throw std::runtime_error("Choose a construction target owned by this resident's player");
    const auto freePoint = [&](const bb::MapObjectDisk &point)
    {
        return (point.objectClass == 114 || point.objectClass == 115 || point.objectClass == 116) &&
               !point.activity && !(qFromLittleEndian(point.flags) & 0x1001000);
    };
    if (target.objectClass == 114 || target.objectClass == 115 || target.objectClass == 116)
    {
        if (!freePoint(target))
            throw std::runtime_error("This construction point is already being worked on");
        return requested;
    }
    if (!spatialRules[target.objectClass].finishedClass)
        throw std::runtime_error("Choose a construction site or work point");
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    const quint32 sitePointer = base + quint32(requested * sizeof(bb::MapObjectDisk));
    int best = -1, bestDistance = std::numeric_limits<int>::max();
    QSet<int> visited;
    auto pointer = qFromLittleEndian(objectArray.listHead);
    while (pointer)
    {
        if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
            throw std::runtime_error("The object depth list is invalid");
        const int candidate = int((pointer - base) / sizeof(bb::MapObjectDisk));
        if (candidate <= 0 || candidate >= int(objects.size()) || !objects[candidate].present ||
            visited.contains(candidate))
            throw std::runtime_error("The object depth list is invalid");
        visited.insert(candidate);
        const auto &point = objects[candidate].disk;
        if (qFromLittleEndian(point.inUse) && point.owner == unit.owner && freePoint(point) &&
            qFromLittleEndian(point.homePointer) == sitePointer)
        {
            const int dx = int(point.tileX) - unit.tileX, dy = int(point.tileY) - unit.tileY;
            const int distance = int(std::sqrt(dx * dx + dy * dy));
            if (distance < bestDistance)
            {
                best = candidate;
                bestDistance = distance;
            }
        }
        pointer = qFromLittleEndian(point.nextPointer);
    }
    if (best < 0)
        throw std::runtime_error("This site has no available construction work point");
    return best;
}
void NativeMap::orderConstruction(int slot, int requested)
{
    const int target = constructionWorkPoint(slot, requested);
    const auto point = objects[target].disk;
    if (point.tileX >= header.width || point.tileY >= header.height)
        throw std::runtime_error("The construction point is outside the map");
    const quint32 pointer =
        qFromLittleEndian(objectArray.savedBase) + quint32(target * sizeof(bb::MapObjectDisk));
    NativeMap edited = *this;
    auto &unit = edited.objects[slot].disk;
    if (qFromLittleEndian(unit.reachedObjectPointer) == pointer && unit.tileX == point.tileX &&
        unit.tileY == point.tileY)
    {
        const int oldTarget = targetSlot(edited, unit);
        if (oldTarget)
            --edited.objects[oldTarget].disk.attackerCount;
        unit.targetPointer = 0;
        unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(1));
        unit.destinationX = unit.destinationY = 0;
        QSet<int> active;
        clearWorkActivity(edited, slot, active);
        unit.actionTargetPointer = qToLittleEndian(pointer);
        unit.goingToPointer = 0;
        unit.going = 0;
        unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
        unit.positionX = qToLittleEndian(qint32(unit.tileX * 65536 + 32768));
        unit.positionY = qToLittleEndian(qint32(unit.tileY * 65536 + 32768));
        auto &tile = edited.rows[unit.tileY].tiles[unit.tileX];
        tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
        edited.refreshUnitContainment(slot);
        edited.resortObject(slot);
        unit.activity = point.objectClass == 114 ? 9 : point.objectClass == 115 ? 10 : 11;
        unit.animationTimer = 8;
        unit.frame = unit.action = 0;
        unit.workObjectPointer = qToLittleEndian(pointer);
        unit.wealth = qToLittleEndian(qint32(quint32(qFromLittleEndian(unit.wealth)) + 100));
        if (point.objectClass == 116)
            unit.heading = point.heading;
        auto &workPoint = edited.objects[target].disk;
        clearWorkActivity(edited, target, active);
        workPoint.activity = point.objectClass == 114 ? 60 : point.objectClass == 115 ? 62 : 65;
        workPoint.timer = 0;
    }
    else
    {
        edited.orderUnitToTile(slot, {point.tileX, point.tileY});
        auto &moving = edited.objects[slot].disk;
        moving.actionTargetPointer = qToLittleEndian(pointer);
        if (moving.pathLength && moving.going)
        {
            moving.action = 7;
            moving.goingToPointer = qToLittleEndian(pointer);
        }
    }
    changeUnitJob(edited.objects[slot].disk, int(UnitJob::ConstructBuildings));
    *this = std::move(edited);
}
void NativeMap::orderTrapReload(int slot, int launcherSlot)
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    const auto &source = objects[slot].disk;
    if (source.objectClass != 103 ||
        !unitJobAllowed(source.unitType, int(UnitJob::ConstructBuildings)))
        throw std::runtime_error("Choose a male peasant or builder to reload the launcher");
    if (qFromLittleEndian(source.flags) & 0x400000)
        throw std::runtime_error("This resident's saved flags prevent choosing work");
    if (launcherSlot <= 0 || launcherSlot >= int(objects.size()) ||
        !objects[launcherSlot].present || !qFromLittleEndian(objects[launcherSlot].disk.inUse))
        throw std::runtime_error("Choose an existing bolt-trap launcher");
    const auto launcher = objects[launcherSlot].disk;
    if (launcher.objectClass != 70 || launcher.activity != 22 || launcher.owner != source.owner ||
        qFromLittleEndian(launcher.health) <= 0 ||
        (qFromLittleEndian(launcher.flags) & 0x1001000) || launcher.tileX >= header.width ||
        launcher.tileY >= header.height)
        throw std::runtime_error("Choose an owned, spent bolt-trap launcher");
    NativeMap edited = *this;
    const auto base = qFromLittleEndian(objectArray.savedBase);
    const auto launcherPointer =
        qToLittleEndian(base + quint32(launcherSlot * sizeof(bb::MapObjectDisk)));
    const auto workerPointer = qToLittleEndian(base + quint32(slot * sizeof(bb::MapObjectDisk)));
    {
        // SetAction0 precedes PickWork: cleanup can snap an interrupted attack
        // to its saved origin, changing which worker is closest to the target.
        auto &prepared = edited.objects[slot].disk;
        const int oldTarget = targetSlot(edited, prepared);
        if (oldTarget)
            --edited.objects[oldTarget].disk.attackerCount;
        prepared.targetPointer = 0;
        prepared.flags = qToLittleEndian(qFromLittleEndian(prepared.flags) & ~quint32(1));
        prepared.destinationX = prepared.destinationY = 0;
        QSet<int> active;
        clearWorkActivity(edited, slot, active);
        prepared.action = 0;
        prepared.actionTargetPointer = prepared.goingToPointer = 0;
        changeUnitJob(prepared, int(UnitJob::ConstructBuildings));
    }
    if (edited.objects[launcherSlot].disk.activity != 22)
        throw std::runtime_error("Interrupting the current work changes this launcher's state");
    const auto reserved = qFromLittleEndian(edited.objects[launcherSlot].disk.workObjectPointer);
    if (reserved && edited.objects[launcherSlot].disk.workObjectPointer != workerPointer)
    {
        if (reserved < base || (reserved - base) % sizeof(bb::MapObjectDisk) ||
            (reserved - base) / sizeof(bb::MapObjectDisk) >= objects.size())
            throw std::runtime_error("The launcher has an unresolved saved worker");
        const int other = int((reserved - base) / sizeof(bb::MapObjectDisk));
        const auto &worker = edited.objects[other];
        if (!other || !worker.present || !qFromLittleEndian(worker.disk.inUse))
            throw std::runtime_error("The launcher has an unresolved saved worker");
        if (worker.disk.goingToPointer == launcherPointer)
        {
            const auto distance = [&](const bb::MapObjectDisk &unit)
            {
                const int dx = int(unit.tileX) - launcher.tileX;
                const int dy = int(unit.tileY) - launcher.tileY;
                return int(std::sqrt(dx * dx + dy * dy));
            };
            if (worker.disk.activity ||
                distance(worker.disk) <= distance(edited.objects[slot].disk))
                throw std::runtime_error("The launcher already has a busy or closer worker");
            edited.stopUnitMovement(other);
        }
    }
    auto &unit = edited.objects[slot].disk;
    unit.action = 7;
    // PickWork keeps action_target empty; it is a work assignment, not a
    // repeated direct action. The reservation belongs to the launcher.
    edited.objects[launcherSlot].disk.workObjectPointer = workerPointer;
    if (unit.reachedObjectPointer == launcherPointer && unit.tileX == launcher.tileX &&
        unit.tileY == launcher.tileY)
    {
        if (unit.going)
        {
            auto &tile = edited.rows[unit.tileY].tiles[unit.tileX];
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
        }
        unit.going = 0;
        unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
        unit.positionX = qToLittleEndian(
            qint32(unit.tileX * 65536 + qFromLittleEndian(unit.destinationFractionX)));
        unit.positionY = qToLittleEndian(
            qint32(unit.tileY * 65536 + qFromLittleEndian(unit.destinationFractionY)));
        const auto owner = unit.owner;
        edited.objects[launcherSlot].disk.activity = 0;
        const int bolt = edited.createObjectRecord(
            71, launcher.tileX * 65536 + 32768, launcher.tileY * 65536 + 32768,
            qint32(quint32(qFromLittleEndian(launcher.positionZ)) + 98304u), owner, 0, {},
            launcherSlot);
        // Creation can resize objects. Reacquire by index; the former flying
        // bolt is not removed when OnArrival replaces the launcher's link.
        edited.objects[launcherSlot].disk.linkedObjectPointer =
            qToLittleEndian(base + quint32(bolt * sizeof(bb::MapObjectDisk)));
    }
    else
    {
        edited.orderUnitToTile(slot, {launcher.tileX, launcher.tileY});
        auto &moving = edited.objects[slot].disk;
        moving.actionTargetPointer = 0;
        if (moving.pathLength)
        {
            moving.action = 7;
            moving.goingToPointer = launcherPointer;
        }
    }
    changeUnitJob(edited.objects[slot].disk, int(UnitJob::ConstructBuildings));
    *this = std::move(edited);
}
QString NativeMap::contextualAction(int slot, int target, bool forceAttack) const
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (target <= 0 || target >= int(objects.size()) || target == slot ||
        !objects[target].present || !qFromLittleEndian(objects[target].disk.inUse))
        throw std::runtime_error("Choose another existing object");
    const auto &object = objects[target].disk;
    const auto &source = objects[slot].disk;
    const int cls = object.objectClass;
    // MouseCursor::Draw4193f0 gives a builder's own-building actions priority
    // over attack, and military units guard friendly targets without Ctrl.
    if (source.unitType == 4 && object.owner == source.owner && spatialRules[cls].building)
    {
        if (forceAttack)
            return "Demolish";
        if (qFromLittleEndian(object.health) < qFromLittleEndian(object.maximumHealth))
            return "Repair";
    }
    if (!forceAttack && object.owner == source.owner && source.job == 26)
        return "Guard";
    // Native hover-command priority: hostile, vulnerable objects are combat
    // targets, except neutral trees, cows and mushrooms without Ctrl.
    const bool hostile =
        object.owner != source.owner && cls != 0 && cls != 5 && cls != 6 && cls != 110 && cls != 83;
    if ((forceAttack || hostile) &&
        (!(qFromLittleEndian(object.flags) & 0x800000) || source.unitType == 26))
        return "Attack";
    if (cls == 98 && object.owner != source.owner)
        return "Attack";
    if (cls == 169)
        return "Gate controls";
    if (cls == 214)
        return "Rejuvenate";
    if (cls == 70 && object.activity == 22)
        return "Reload";
    if (isHeldArtifactClass(object.objectClass))
        return "Pick up";
    if (object.objectClass == 78)
        return "Harvest wheat";
    if (object.objectClass == 79)
        return "Harvest apples";
    if (object.objectClass == 110)
        return object.activity == 90 && object.owner == objects[slot].disk.owner ? "Release cow"
                                                                                 : "Lead cow";
    if (object.objectClass == 83 || object.objectClass == 160)
        return "Consume";
    if (object.objectClass == 143)
        return "Rest by campfire";
    if (object.objectClass == 144)
        return object.water == 3 && !object.state ? "Drink" : "Visit spring";
    if (spatialRules[object.objectClass].finishedClass || object.objectClass == 114 ||
        object.objectClass == 115 || object.objectClass == 116)
        return "Build";
    const auto training = trainingOrderLabel(source, object);
    if (!training.isEmpty())
        return training;
    if (spatialRules[object.objectClass].building)
        return "Visit";
    return "Interact";
}
void NativeMap::orderContextualObject(int slot, int target, bool forceAttack)
{
    const auto label = contextualAction(slot, target, forceAttack);
    if (label == "Attack")
        changeCombatTarget(*this, slot, target);
    else if (label == "Guard")
        orderGuardObject(slot, target);
    else if (label == trainingOrderLabel(objects[slot].disk, objects[target].disk))
        orderTraining(slot, target);
    else if (label == "Pick up")
        orderArtifactPickup(slot, target);
    else if (label == "Rejuvenate")
        orderFountainUse(slot, target);
    else if (label == "Reload")
        orderTrapReload(slot, target);
    else if (label == "Consume")
        orderConsumption(slot, target);
    else if (label == "Visit" || label == "Rest by campfire" || label == "Drink" ||
             label == "Visit spring")
        orderObjectVisit(slot, target);
    else if (label == "Repair" || label == "Demolish")
        orderBuildingWork(slot, target,
                          label == "Repair" ? BuildingWork::Repair : BuildingWork::Demolish);
    else if (label == "Build")
        orderConstruction(slot, target);
    else if (label == "Harvest wheat")
        orderWheatHarvest(slot, target);
    else if (label == "Harvest apples")
        orderAppleHarvest(slot, target);
    else if (label == "Lead cow" || label == "Release cow")
        orderCowFollow(slot, target, label == "Lead cow");
    else
        throw std::runtime_error(
            label == "Gate controls"
                ? "Gate switching is a direct player control, not a resident order. "
                  "Select the gate and use Behavior → Passage mode. To walk through it, "
                  "target ground beyond the gate."
                : (label + " orders for this target are not implemented yet").toStdString());
}
void NativeMap::setActorHeading(int slot, quint8 heading)
{
    if (slot <= 0 || slot >= int(objects.size()) || !objects[slot].present)
        throw std::runtime_error("Choose an existing actor");
    const auto error = actorHeadingError(objects[slot].disk);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (hasTransportCarrier(slot))
        throw std::runtime_error("Release the carried resident before rotating it");
    applyActorHeading(objects[slot].disk, heading);
}
QString NativeMap::cowOrderError(int slot) const
{
    const auto error = unitMovementOrderError(slot);
    if (!error.isEmpty())
        return error;
    if (objects[slot].disk.objectClass != 103)
        return "Choose a resident to lead or release a cow";
    return {};
}
void NativeMap::orderCowFollow(int slot, int cowSlot, bool follow)
{
    const auto error = cowOrderError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (cowSlot <= 0 || cowSlot >= int(objects.size()) || !objects[cowSlot].present ||
        !qFromLittleEndian(objects[cowSlot].disk.inUse))
        throw std::runtime_error("Choose an existing cow");
    const auto &cow = objects[cowSlot].disk;
    if (cow.objectClass != 110 || qFromLittleEndian(cow.health) <= 0 ||
        (qFromLittleEndian(cow.flags) & 0x1001000) || cow.tileX >= header.width ||
        cow.tileY >= header.height)
        throw std::runtime_error("Choose a living cow on the map");
    if (follow && (cow.activity == 90 || cow.activity == 94))
        throw std::runtime_error(
            "This cow is already following someone or being milked; release it first");
    if (!follow && cow.activity != 90)
        throw std::runtime_error("Choose a cow that is following a resident");
    NativeMap edited = *this;
    auto &unit = edited.objects[slot].disk;
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    const quint32 cowPointer = base + quint32(cowSlot * sizeof(bb::MapObjectDisk));
    const quint32 unitPointer = base + quint32(slot * sizeof(bb::MapObjectDisk));
    const quint8 action = follow ? 6 : 10;
    const int oldTarget = targetSlot(edited, unit);
    if (oldTarget)
        --edited.objects[oldTarget].disk.attackerCount;
    unit.targetPointer = 0;
    unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(1));
    unit.destinationX = unit.destinationY = 0;
    QSet<int> active;
    clearWorkActivity(edited, slot, active);
    unit.action = action;
    unit.actionTargetPointer = qToLittleEndian(cowPointer);
    unit.goingToPointer = 0;
    if (qFromLittleEndian(unit.reachedObjectPointer) == cowPointer && unit.tileX == cow.tileX &&
        unit.tileY == cow.tileY)
    {
        // GoToObject -> SnapToTile -> OnArrival. Unlike harvesting, cow
        // claim/release does not TeleportToTile, recenter, or resort the actor.
        if (unit.going)
        {
            auto &tile = edited.rows[unit.tileY].tiles[unit.tileX];
            tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
        }
        unit.going = 0;
        unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
        unit.positionX = qToLittleEndian(
            qint32(unit.tileX * 65536 + qFromLittleEndian(unit.destinationFractionX)));
        unit.positionY = qToLittleEndian(
            qint32(unit.tileY * 65536 + qFromLittleEndian(unit.destinationFractionY)));
        auto &animal = edited.objects[cowSlot].disk;
        if (follow)
        {
            animal.workObjectPointer = qToLittleEndian(unitPointer);
            clearWorkActivity(edited, cowSlot, active);
            animal.activity = 90;
            edited.changeObjectOwner(cowSlot, unit.owner);
        }
        else
        {
            clearWorkActivity(edited, cowSlot, active);
            animal.workObjectPointer = 0;
        }
        unit.action = 0;
    }
    else
    {
        edited = *this;
        edited.orderUnitToTile(slot, {cow.tileX, cow.tileY});
        auto &moving = edited.objects[slot].disk;
        moving.actionTargetPointer = qToLittleEndian(cowPointer);
        if (moving.pathLength)
        {
            moving.action = action;
            moving.goingToPointer = qToLittleEndian(cowPointer);
        }
    }
    *this = std::move(edited);
}
QList<QPoint> NativeMap::savedUnitMovementRoute(int slot) const
{
    if (slot <= 0 || slot >= int(objects.size()) || !objects[slot].present)
        return {};
    const auto &entry = objects[slot];
    const auto &unit = entry.disk;
    if (!unit.going ||
        (unit.objectClass != 103 && unit.objectClass != 104 && unit.objectClass != 110))
        return {};
    QList<QPoint> route{{unit.tileX, unit.tileY}};
    if (!unit.pathPointer || unit.pathIndex >= unit.pathLength ||
        entry.auxiliary.size() < unit.pathLength)
    {
        route.append({unit.goalX, unit.goalY});
        return route;
    }
    QPoint point(unit.pathX, unit.pathY);
    // Keep the next waypoint even when the actor has crossed into its tile:
    // it may still need to reach that center before turning.
    route.append(point);
    for (int i = unit.pathIndex + 1; i < unit.pathLength; ++i)
    {
        const auto found = std::find(headings.begin(), headings.end(), quint8(entry.auxiliary[i]));
        if (found == headings.end())
            return {};
        point += steps[size_t(found - headings.begin())];
        route.append(point);
    }
    return route;
}
} // namespace bbmission
