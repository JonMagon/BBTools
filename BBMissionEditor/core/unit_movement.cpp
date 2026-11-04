#include "native_map.h"
#include "spatial_rules.h"
#include <stdexcept>

namespace bbmission
{
QString NativeMap::stopUnitMovementError(int slot) const
{
    if (slot <= 0 || slot >= int(objects.size()) || !objects[slot].present ||
        !qFromLittleEndian(objects[slot].disk.inUse))
        return "Select an existing unit";
    const auto &unit = objects[slot].disk;
    if (unit.objectClass != 103 && unit.objectClass != 104 && unit.objectClass != 110)
        return "Movement stopping supports villagers, creatures and cows";
    if (unit.activity || unit.going > 3 || qFromLittleEndian(unit.health) <= 0 ||
        (qFromLittleEndian(unit.flags) & (0x1000u | 0x1000000u)))
        return "Stop movement on a living unit without an active work animation";
    if (unit.owner > 4 || unit.tileX >= header.width || unit.tileY >= header.height ||
        unit.goalX >= header.width || unit.goalY >= header.height)
        return "The unit has invalid owner or tile coordinates";
    const auto containment = unitContainmentError(unit);
    if (!containment.isEmpty())
        return containment;
    const auto &tile = rows[unit.tileY].tiles[unit.tileX];
    const auto flags = qFromLittleEndian(tile.flags);
    // ReserveGotoTile441740: current-tile stops need no path search when this
    // reservation succeeds. Do not substitute a neighbour for a failed stop.
    const bool reserve =
        !unit.going || unit.going == 3 ||
        (!(tile.occupancyMask & (1 << unit.owner)) && !(flags & 1) && !tile.blockers &&
         ((unit.terrainMask | 4) & terrainFlags[tile.texture])) ||
        (flags & 0x100000) || (!unit.tileX && !unit.tileY);
    if (!reserve || (unit.objectClass == 104 && (flags & 2)))
        return "The current tile cannot be reserved for a stop; native movement would search for "
               "another tile";
    return {};
}

void NativeMap::stopUnitMovement(int slot)
{
    const auto error = stopUnitMovementError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    auto &unit = objects[slot].disk;
    // StopMoving441710 -> GoToTile43fb50 -> StartPathTo4418a0, same-tile
    // reservation -> SnapToTile4505e0. Stored path allocation and progress are
    // retained, as in the original; going0 prevents continuing that path.
    rows[unit.goalY].tiles[unit.goalX].occupancyMask &= quint8(~(1 << unit.owner));
    unit.goalX = unit.pathX = unit.tileX;
    unit.goalY = unit.pathY = unit.tileY;
    auto &tile = rows[unit.tileY].tiles[unit.tileX];
    tile.occupancyMask |= quint8(1 << unit.owner);
    tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | quint32(1));
    unit.reachedObjectPointer = 0;
    unit.destinationFractionX = unit.destinationFractionY = qToLittleEndian(quint16(0x8000));
    unit.positionX = qToLittleEndian(qint32(unit.tileX * 65536 + 32768));
    unit.positionY = qToLittleEndian(qint32(unit.tileY * 65536 + 32768));
    unit.velocityX = unit.velocityY = unit.targetVelocityX = unit.targetVelocityY = 0;
    unit.going = unit.pathRetries = unit.action = 0;
    unit.goingToPointer = 0;
}
} // namespace bbmission
