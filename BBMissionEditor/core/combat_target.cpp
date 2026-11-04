#include "combat_target.h"
#include "spatial_rules.h"
#include "unit_classes.h"
#include <limits>
#include <stdexcept>

namespace bbmission
{
namespace
{
bb::MapObjectDisk &liveObject(NativeMap &map, int slot)
{
    if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present ||
        !qFromLittleEndian(map.objects[slot].disk.inUse))
        throw std::runtime_error("The selected object is not present");
    return map.objects[slot].disk;
}
} // namespace
void updateCombatDestination(bb::MapObjectDisk &source, const bb::MapObjectDisk &target)
{
    const auto &spatial = spatialRules[target.objectClass];
    if (spatial.building)
    {
        source.destinationX = quint8(int(target.tileX) + spatial.spawnX);
        source.destinationY = quint8(int(target.tileY) + spatial.spawnY);
    }
    else if ((target.velocityX || target.velocityY) && source.attackRange > 2 &&
             target.activity != 7)
    {
        // UpdateDestFromTarget leads a moving target by 36 ticks, using FixedMul
        // rounding and native 32-bit wrapping before extracting the tile byte.
        const auto predict = [](qint32 savedPosition, qint32 savedVelocity)
        {
            const auto lead =
                quint32((qint64(qFromLittleEndian(savedVelocity)) * 2359296 + 0x8000) >> 16);
            return quint8((quint32(qFromLittleEndian(savedPosition)) + lead) >> 16);
        };
        source.destinationX = predict(target.positionX, target.velocityX);
        source.destinationY = predict(target.positionY, target.velocityY);
    }
    else
    {
        source.destinationX = target.tileX;
        source.destinationY = target.tileY;
    }
}
void changeCombatTarget(NativeMap &map, int sourceSlot, int targetSlot)
{
    auto &source = liveObject(map, sourceSlot);
    const bool actor = (source.objectClass == 103 || source.objectClass == 104) &&
                       unitClassForSubtype(source.unitType) == source.objectClass;
    if (!actor && source.objectClass != 67 && !(source.objectClass == 81 && !targetSlot))
        throw std::runtime_error("Choose a resident, creature or fireball launcher");
    if (source.activity == 115)
        throw std::runtime_error("This activity does not accept a new target");
    if (targetSlot < 0 || targetSlot == sourceSlot)
        throw std::runtime_error("Choose another object or no combat target");
    const quint32 base = qFromLittleEndian(map.objectArray.savedBase);
    auto target = targetSlot ? &liveObject(map, targetSlot) : nullptr;
    quint32 targetPointer = 0;
    if (target)
    {
        if (!source.attackStyle)
            throw std::runtime_error("This unit type cannot use a physical combat target");
        if (source.carriedResource || source.insideBuildingPointer ||
            (qFromLittleEndian(source.flags) & 0x1001000) || qFromLittleEndian(source.health) <= 0)
            throw std::runtime_error("Choose an exterior, living unit without carried resources");
        if ((qFromLittleEndian(target->flags) & 0x1000) || qFromLittleEndian(target->health) <= 0 ||
            qFromLittleEndian(target->maximumHealth) <= 0)
            throw std::runtime_error("Choose a living target with health");
        const quint64 pointer = quint64(base) + quint64(targetSlot) * sizeof(bb::MapObjectDisk);
        if (pointer > std::numeric_limits<quint32>::max() || !pointer)
            throw std::runtime_error("Target reference is outside the native pointer range");
        targetPointer = quint32(pointer);
    }
    const quint32 oldPointer = qFromLittleEndian(source.targetPointer);
    bb::MapObjectDisk *oldTarget = nullptr;
    if (oldPointer)
    {
        if (oldPointer < base || (oldPointer - base) % sizeof(bb::MapObjectDisk) ||
            (oldPointer - base) / sizeof(bb::MapObjectDisk) >= map.objects.size())
            throw std::runtime_error("The existing combat target reference is invalid");
        oldTarget = &liveObject(map, int((oldPointer - base) / sizeof(bb::MapObjectDisk)));
    }
    // Validate all participants before changing either the unit or the counters.
    if (oldTarget != target)
    {
        if (oldTarget && !oldTarget->attackerCount)
            throw std::runtime_error("The existing target has an inconsistent attacker count");
        if (target && target->attackerCount == 255)
            throw std::runtime_error("The new target's attacker counter is full");
        if (oldTarget)
            --oldTarget->attackerCount;
        if (target)
            ++target->attackerCount;
    }
    source.targetPointer = qToLittleEndian(targetPointer);
    auto flags = qFromLittleEndian(source.flags);
    if (target)
    {
        source.flags = qToLittleEndian(flags | quint32(1));
        updateCombatDestination(source, *target);
        // SetTarget43f440 also starts the speech cooldown for these creatures.
        // Wolf sounds only consume runtime RNG; they change no saved field.
        // A vampire facing a cross takes a separate branch without a cooldown.
        constexpr int crossClass = 193;
        if (!source.soundCooldown &&
            (source.unitType == 27 ||
             (source.unitType == 31 && target->heldItemClass != crossClass)))
            source.soundCooldown = 2;
    }
    else
    {
        source.flags = qToLittleEndian(flags & ~quint32(1));
        source.destinationX = source.destinationY = 0;
    }
}
void changeTurretAim(NativeMap &map, int sourceSlot, std::optional<QPoint> tile)
{
    auto &source = liveObject(map, sourceSlot);
    if (source.objectClass != 81)
        throw std::runtime_error("Choose a tower turret");
    if (source.activity || source.insideBuildingPointer ||
        (qFromLittleEndian(source.flags) & 0x1001000))
        throw std::runtime_error(
            "Aim editing requires an exterior turret outside its firing phase");
    if (tile)
    {
        if (tile->x() < 0 || tile->y() < 0 || tile->x() >= map.header.width ||
            tile->y() >= map.header.height || tile->isNull())
            throw std::runtime_error("Choose a map tile other than (0, 0), which means no aim");
        const auto delta = *tile - QPoint(source.tileX, source.tileY);
        // InitGameTables builds both lookup tables for -32 <= dx,dy < 32.
        if (delta.x() < -32 || delta.x() > 31 || delta.y() < -32 || delta.y() > 31)
            throw std::runtime_error(
                "Aim must be within the native direction-table range (-32 to 31 tiles per axis)");
    }
    // Validation in SetTarget's editor equivalent precedes every write.
    changeCombatTarget(map, sourceSlot, 0);
    source.destinationX = tile ? quint8(tile->x()) : 0;
    source.destinationY = tile ? quint8(tile->y()) : 0;
}
} // namespace bbmission
