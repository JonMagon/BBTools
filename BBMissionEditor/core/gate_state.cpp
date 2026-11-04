#include "gate_state.h"
#include "spatial_rules.h"

namespace bbmission::detail
{
QString gatePlacementError(const NativeMap &map, int slot, int objectClass)
{
    if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present ||
        !qFromLittleEndian(map.objects[slot].disk.inUse) ||
        map.objects[slot].disk.objectClass != objectClass)
        return "Select a live gate of the requested type";
    const auto &gate = map.objects[slot].disk;
    if (gate.tileX >= map.header.width || gate.tileY >= map.header.height)
        return "Gate position is outside the map";
    if ((qFromLittleEndian(gate.positionX) >> 16) != gate.tileX ||
        (qFromLittleEndian(gate.positionY) >> 16) != gate.tileY)
        return "Gate position and saved tile disagree";
    if (qFromLittleEndian(gate.flags) & 0x1001000)
        return "Carried or removed gates cannot change terrain passage";
    if (gate.going || gate.pathPointer || gate.velocityX || gate.velocityY || gate.velocityZ ||
        gate.targetVelocityX || gate.targetVelocityY || (qFromLittleEndian(gate.flags) & 0x4000))
        return "Moving gates need separate footprint updates before changing passage";
    if (map.rows[gate.tileY].tiles[gate.tileX].blockers > 1)
        return "Cannot change a gate with overlapping colliders";
    for (int otherSlot = 1; otherSlot < int(map.objects.size()); ++otherSlot)
    {
        const auto &other = map.objects[otherSlot];
        if (otherSlot == slot || !other.present || !qFromLittleEndian(other.disk.inUse) ||
            (qFromLittleEndian(other.disk.flags) & 0x1000000))
            continue;
        if (other.disk.objectClass == 169 && other.disk.tileX == gate.tileX &&
            other.disk.tileY == gate.tileY)
            return "Cannot separate gates sharing the same tile";
        const auto &rule = spatialRules[other.disk.objectClass];
        const int x = int(gate.tileX) - other.disk.tileX + 3;
        const int y = int(gate.tileY) - other.disk.tileY + 3;
        if (x >= 0 && x < 7 && y >= 0 && y < 7 && rule.collisionEnabled &&
            (!rule.finishedClass || other.disk.activity) &&
            (rule.collisionCells & (quint64(1) << (y * 7 + x))))
            return "Cannot separate this gate's collider from another object";
    }
    return {};
}
} // namespace bbmission::detail
