#include "native_map.h"
#include "spatial_rules.h"
#include <stdexcept>

namespace bbmission
{
void NativeMap::validateStandingUnitMove(int slot, qint32 x, qint32 y, bool heldArtifact,
                                         bool interior, bool movingOrigin) const
{
    const auto &unit = objects.at(size_t(slot)).disk;
    const auto reject = [slot, &unit](const QString &message)
    {
        throw std::runtime_error(QString("Cannot move unit #%1 (class %2): %3")
                                     .arg(slot)
                                     .arg(unit.objectClass)
                                     .arg(message)
                                     .toStdString());
    };
    if (unit.activity || unit.going || qFromLittleEndian(unit.pathPointer) ||
        (qFromLittleEndian(unit.insideBuildingPointer) && !interior) ||
        (qFromLittleEndian(unit.flags) & 0x1000))
    {
        reject("the unit must be idle, outside a building and not dying");
    }
    if (unit.objectClass != 103 &&
        (unit.velocityX || unit.velocityY || unit.targetVelocityX || unit.targetVelocityY ||
         (unit.heldItemClass && !heldArtifact) || unit.carriedResource))
    {
        reject("moving or carrying animals require their associated transitions");
    }
    const int tx = x >> 16, ty = y >> 16;
    if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height ||
        unit.tileX >= header.width || unit.tileY >= header.height)
    {
        reject("position is outside the map");
    }
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    const quint32 cargo = (unit.carriedResource == 13 || unit.carriedResource == 14)
                              ? qFromLittleEndian(unit.workObjectPointer)
                              : 0;
    for (size_t index = 0;
         !movingOrigin && index < objects.size() &&
         !(interior && (qFromLittleEndian(rows[unit.tileY].tiles[unit.tileX].flags) & 0x100000));
         ++index)
    {
        const auto &entry = objects[index];
        const auto &other = entry.disk;
        const quint32 pointer = base + quint32(index) * quint32(sizeof(bb::MapObjectDisk));
        if (index != size_t(slot) && entry.present && qFromLittleEndian(other.inUse) &&
            spatialRules[other.objectClass].blocksTile && !other.going && pointer != cargo &&
            !(qFromLittleEndian(other.flags) & 0x1000000) && other.tileX == unit.tileX &&
            other.tileY == unit.tileY)
        {
            reject("another standing unit shares the source cell");
        }
    }
    if (tx == unit.tileX && ty == unit.tileY)
    {
        return;
    }
    const auto &destination = rows[size_t(ty)].tiles[size_t(tx)];
    auto reservations = destination.occupancyMask;
    // Preserve native MoveTo semantics: it leaves goto_x/goto_y and the goal
    // reservation unchanged. An existing reservation of this unit is allowed.
    if (tx == unit.goalX && ty == unit.goalY)
    {
        reservations &= quint8(~(1 << unit.owner));
    }
    const bool room = interior && (qFromLittleEndian(destination.flags) & 0x100000);
    if ((qFromLittleEndian(destination.flags) & (room ? 0 : 0x100003)) || destination.blockers ||
        (!room && reservations))
    {
        reject("the destination contains an obstacle, standing unit or another reservation");
    }
}
} // namespace bbmission
