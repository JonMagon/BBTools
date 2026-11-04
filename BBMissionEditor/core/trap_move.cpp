#include "native_map.h"
#include "spatial_rules.h"
#include <stdexcept>
#include <utility>

namespace bbmission
{
void NativeMap::moveBoltTrap(int slot, qint32 x, qint32 y)
{
    const auto &trap = objects.at(size_t(slot)).disk;
    const auto reject = [slot](const QString &message)
    {
        throw std::runtime_error(
            QString("Cannot move bolt trap #%1: %2").arg(slot).arg(message).toStdString());
    };
    if (trap.activity != 0 && trap.activity != 22)
    {
        reject("the trap is firing or has an unsupported activity");
    }
    if (qFromLittleEndian(trap.insideBuildingPointer) || (qFromLittleEndian(trap.flags) & 0x1000))
    {
        reject("contained or dying traps cannot be relocated");
    }
    const qint64 dx = qint64(x) - qFromLittleEndian(trap.positionX);
    const qint64 dy = qint64(y) - qFromLittleEndian(trap.positionY);
    if (dx % 65536 || dy % 65536)
    {
        reject("move by whole tiles, preserving the original fractional offset");
    }
    const int tx = x >> 16, ty = y >> 16;
    if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height ||
        trap.tileX >= header.width || trap.tileY >= header.height)
    {
        reject("position is outside the map");
    }
    const auto &destination = rows[size_t(ty)].tiles[size_t(tx)];
    const auto &origin = rows[size_t(trap.tileY)].tiles[size_t(trap.tileX)];
    const bool sameCell = tx == trap.tileX && ty == trap.tileY;
    if ((qFromLittleEndian(destination.flags) & 0x300407) || destination.occupancyMask ||
        int(destination.blockers) > (sameCell ? 1 : 0) ||
        destination.elevation != origin.elevation || !(terrainFlags[destination.texture] & 4))
    {
        reject("the destination must be clear and on the same ground height");
    }
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    const quint32 trapPointer = base + quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
    const quint32 linked = qFromLittleEndian(trap.linkedObjectPointer);
    int boltSlot = -1;
    if (linked)
    {
        const quint64 offset = quint64(linked) - base;
        const auto index = offset / sizeof(bb::MapObjectDisk);
        if (linked < base || offset % sizeof(bb::MapObjectDisk) || index >= objects.size() ||
            !objects[size_t(index)].present)
        {
            reject("invalid linked bolt reference");
        }
        boltSlot = int(index);
        const auto &bolt = objects[size_t(index)].disk;
        if (!qFromLittleEndian(bolt.inUse) || bolt.objectClass != 71 || bolt.activity ||
            bolt.going || bolt.velocityX || bolt.velocityY || bolt.velocityZ ||
            bolt.targetVelocityX || bolt.targetVelocityY ||
            qFromLittleEndian(bolt.linkedObjectPointer) ||
            qFromLittleEndian(bolt.insideBuildingPointer) ||
            (qFromLittleEndian(bolt.flags) & 0x1000) || trap.activity == 22 ||
            bolt.tileX != trap.tileX || bolt.tileY != trap.tileY ||
            qFromLittleEndian(bolt.positionX) != qint32(trap.tileX * 65536 + 32768) ||
            qFromLittleEndian(bolt.positionY) != qint32(trap.tileY * 65536 + 32768) ||
            qint64(qFromLittleEndian(bolt.positionZ)) !=
                qint64(qFromLittleEndian(trap.positionZ)) + 98304)
        {
            reject("the linked bolt is moving, spent or has an unsupported state");
        }
    }
    else if (trap.activity != 22)
    {
        reject("the armed trap has no linked bolt");
    }
    for (int index = 0; index < int(objects.size()); ++index)
    {
        const auto &entry = objects[size_t(index)];
        if (!entry.present || !qFromLittleEndian(entry.disk.inUse) || index == slot ||
            index == boltSlot)
        {
            continue;
        }
        const auto &unit = entry.disk;
        if (linked && qFromLittleEndian(unit.linkedObjectPointer) == linked)
        {
            reject("the linked bolt is shared by another object");
        }
        const auto targetsPair = [trapPointer, linked](quint32 saved)
        {
            const auto pointer = qFromLittleEndian(saved);
            return pointer == trapPointer || (linked && pointer == linked);
        };
        if ((unit.going || unit.activity == 9 || unit.activity == 10 || unit.activity == 11 ||
             unit.activity == 116 || unit.activity == 117) &&
            (targetsPair(unit.goingToPointer) || targetsPair(unit.targetPointer) ||
             targetsPair(unit.workObjectPointer) || targetsPair(unit.actionTargetPointer)))
        {
            reject("a unit is approaching or actively working on the trap");
        }
    }
    // Use the same native MoveTo rules for both objects. Work on a copy so a
    // rejected companion move cannot leave half the pair or draw list updated.
    NativeMap moved = *this;
    moved.objects[size_t(slot)].disk.linkedObjectPointer = 0;
    moved.moveSimpleObject(slot, x, y);
    if (boltSlot >= 0)
    {
        const auto &bolt = objects[size_t(boltSlot)].disk;
        moved.moveSimpleObject(boltSlot,
                               qint32(qFromLittleEndian(bolt.positionX) + dx),
                               qint32(qFromLittleEndian(bolt.positionY) + dy));
    }
    moved.objects[size_t(slot)].disk.linkedObjectPointer = trap.linkedObjectPointer;
    *this = std::move(moved);
}
} // namespace bbmission
