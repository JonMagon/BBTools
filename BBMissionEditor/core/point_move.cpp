#include "native_map.h"
#include "spatial_rules.h"
#include <stdexcept>
#include <utility>

namespace bbmission
{
void NativeMap::moveOccupiedPoint(int slot, qint32 x, qint32 y)
{
    const auto &object = objects.at(size_t(slot)).disk;
    const QString kind = object.objectClass == 144   ? "water spring"
                         : object.objectClass == 98  ? "flagpost"
                         : object.objectClass == 111 ? "chicken"
                         : object.objectClass == 95  ? "chick"
                         : object.objectClass == 97
                             ? "wheat cover"
                             : QString("object (class %1)").arg(object.objectClass);
    const auto reject = [slot, kind](const QString &message)
    {
        throw std::runtime_error(
            QString("Cannot move %1 #%2: %3").arg(kind).arg(slot).arg(message).toStdString());
    };
    if (object.activity || object.going || qFromLittleEndian(object.insideBuildingPointer) ||
        qFromLittleEndian(object.linkedObjectPointer) || (qFromLittleEndian(object.flags) & 0x1000))
    {
        reject("the object must be idle, independent and not dying");
    }
    if (object.objectClass != 111 &&
        ((quint32(x) & 0xffff) != (quint32(qFromLittleEndian(object.positionX)) & 0xffff) ||
         (quint32(y) & 0xffff) != (quint32(qFromLittleEndian(object.positionY)) & 0xffff)))
    {
        reject("move by whole tiles, preserving the original fractional offset");
    }
    const int oldX = object.tileX, oldY = object.tileY;
    const int tx = x >> 16, ty = y >> 16;
    if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height || oldX >= header.width ||
        oldY >= header.height)
    {
        reject("position is outside the map");
    }
    if (tx == oldX && ty == oldY)
    {
        if (object.objectClass == 111)
        {
            NativeMap moved = *this;
            moved.moveSimpleObject(slot, x, y);
            *this = std::move(moved);
        }
        return;
    }
    if (object.objectClass == 98)
        validateOccupiedPointFootprint(slot);
    if (object.objectClass == 144 &&
        (oldX < 4 || oldY < 4 || oldX >= header.width - 4 || oldY >= header.height - 4 || tx < 4 ||
         ty < 4 || tx >= header.width - 4 || ty >= header.height - 4))
        reject("spring terrain needs a four-cell map margin");
    const auto &origin = rows[size_t(oldY)].tiles[size_t(oldX)];
    const auto &destination = rows[size_t(ty)].tiles[size_t(tx)];
    if (qFromLittleEndian(origin.flags) & 0x100402)
    {
        reject("the source cell overlaps a building footprint or entrance");
    }
    if ((qFromLittleEndian(destination.flags) & 0x300407) || destination.occupancyMask ||
        destination.blockers || destination.elevation != origin.elevation ||
        !(terrainFlags[destination.texture] & 4))
    {
        reject("the destination must be clear land at the same ground height");
    }
    // Occupied is a shared tile bit, not a reference count. Do not clear a
    // second object's claim when removing this object from its source cell.
    const quint32 pointer = qFromLittleEndian(objectArray.savedBase) +
                            quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
    for (size_t index = 0; index < objects.size(); ++index)
    {
        const auto &entry = objects[index];
        const auto &other = entry.disk;
        if (index == size_t(slot) || !entry.present || !qFromLittleEndian(other.inUse))
        {
            continue;
        }
        // An idle traveller can follow the point through the outer move
        // transaction's route refresh. Active use and work links still require
        // their own coordinated transitions.
        const bool approaching = (other.objectClass == 103 || other.objectClass == 104) &&
                                 other.going && !other.activity &&
                                 qFromLittleEndian(other.goingToPointer) == pointer &&
                                 qFromLittleEndian(other.targetPointer) != pointer &&
                                 qFromLittleEndian(other.workObjectPointer) != pointer;
        if (!approaching && (other.going || other.activity) &&
            (qFromLittleEndian(other.goingToPointer) == pointer ||
             qFromLittleEndian(other.targetPointer) == pointer ||
             qFromLittleEndian(other.workObjectPointer) == pointer ||
             qFromLittleEndian(other.actionTargetPointer) == pointer ||
             qFromLittleEndian(other.reachedObjectPointer) == pointer))
        {
            reject(QString("unit #%1 is using this object or has a dependent action; "
                           "finish or replace that action before moving it")
                       .arg(index));
        }
        if (other.tileX == oldX && other.tileY == oldY &&
            !(qFromLittleEndian(other.flags) & 0x1000000) &&
            qFromLittleEndian(other.positionZ) <= qFromLittleEndian(object.positionZ))
        {
            reject(QString("ground object #%1 shares the source cell").arg(index));
        }
    }
    NativeMap moved = *this;
    moved.moveSimpleObject(slot, x, y);
    auto &oldTile = moved.rows[size_t(oldY)].tiles[size_t(oldX)];
    // Most of these classes set Occupied only in Init. Chicken also transfers
    // it through footprint marking. Preserve construction terrain's independent
    // claim even when moveSimpleObject already removed the chicken's claim.
    if (origin.texture != 39 && origin.texture != 40 && origin.texture != 41 &&
        origin.texture != 43 && origin.texture != 44)
    {
        oldTile.flags = qToLittleEndian(qFromLittleEndian(oldTile.flags) & ~quint32(0x200000));
    }
    else
    {
        oldTile.flags = qToLittleEndian(qFromLittleEndian(oldTile.flags) | quint32(0x200000));
    }
    auto &newTile = moved.rows[size_t(ty)].tiles[size_t(tx)];
    newTile.flags = qToLittleEndian(qFromLittleEndian(newTile.flags) | quint32(0x200000));
    if (object.objectClass == 144)
    {
        if (origin.texture >= 45 && origin.texture <= 48)
            moved.paintBuildingTerrain({QPoint(oldX, oldY)}, 0, 1);
        moved.paintBuildingTerrain({QPoint(tx, ty)},
                                   quint8(45 + (object.water <= 3 ? object.water : 0)), 1);
    }
    *this = std::move(moved);
}
} // namespace bbmission
