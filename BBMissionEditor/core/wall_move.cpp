#include "native_map.h"
#include "spatial_rules.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <stdexcept>
#include <utility>

namespace bbmission
{
void NativeMap::refreshWallConnections(quint8 objectClass, int oldX, int oldY, int newX, int newY)
{
    // UpdateFenceFrame, native tables at 0x484530, 0x484540 and 0x484560.
    // The index is N*8 + W*4 + E*2 + S; ownership is deliberately ignored.
    // IDA names point one byte into each table; the original arithmetic uses
    // mask-1 with those names. These arrays include the actual mask-zero entry.
    constexpr std::array<quint8, 16> walls = {0, 6, 4, 8, 5, 9, 2, 12, 3, 1, 7, 11, 10, 13, 14, 15};
    constexpr std::array<quint8, 16> arches = {1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    for (auto &entry : objects)
    {
        if (!entry.present || !qFromLittleEndian(entry.disk.inUse))
        {
            continue;
        }
        auto &object = entry.disk;
        const auto cls = object.objectClass;
        const bool stone = cls == 29 || cls == 82;
        const bool graveyard = objectClass == 219;
        if (graveyard ? cls != 219
                      : ((!stone && cls != 129 && cls != 169) ||
                         stone != (objectClass == 29 || objectClass == 82)))
        {
            continue;
        }
        const int x = object.tileX, y = object.tileY;
        if ((std::abs(x - oldX) > 1 || std::abs(y - oldY) > 1) &&
            (std::abs(x - newX) > 1 || std::abs(y - newY) > 1))
        {
            continue;
        }
        const auto connected = [&](int tx, int ty)
        {
            return std::any_of(objects.begin(), objects.end(),
                               [&](const MapObject &other)
                               {
                                   const auto type = other.disk.objectClass;
                                   return other.present && qFromLittleEndian(other.disk.inUse) &&
                                          other.disk.tileX == tx && other.disk.tileY == ty &&
                                          (graveyard ? type == 219 || type == 220
                                           : stone   ? type == 29 || type == 82
                                                     : type == 129 || type == 169);
                               });
        };
        const bool north = connected(x, y - 1), south = connected(x, y + 1);
        const unsigned index = (north ? 8 : 0) | (connected(x - 1, y) ? 4 : 0) |
                               (connected(x + 1, y) ? 2 : 0) | (south ? 1 : 0);
        switch (cls)
        {
        case 29:
        case 129:
        case 219:
            object.frame = walls[index];
            break;
        case 82:
            object.frame = arches[index];
            break;
        case 169:
            object.frame = quint8(!north || !south);
            break;
        }
    }
}

void NativeMap::moveWall(int slot, qint32 x, qint32 y)
{
    const auto &object = objects.at(size_t(slot)).disk;
    const auto reject = [slot](const QString &message)
    {
        throw std::runtime_error(
            QString("Cannot move wall/gate #%1: %2").arg(slot).arg(message).toStdString());
    };
    const bool ordinaryGate = object.objectClass == 169;
    if ((object.activity && !ordinaryGate) || object.going ||
        qFromLittleEndian(object.insideBuildingPointer) ||
        qFromLittleEndian(object.linkedObjectPointer) || (qFromLittleEndian(object.flags) & 0x1000))
    {
        reject("the object must be idle, independent and not opening or closing");
    }
    if (ordinaryGate)
    {
        if (const auto error = ordinaryGateStateError(slot); !error.isEmpty())
            reject(error);
        if (!ordinaryGateState(slot))
            reject("choose a coherent gate passage mode before moving it");
    }
    if ((quint32(x) & 0xffff) != (quint32(qFromLittleEndian(object.positionX)) & 0xffff) ||
        (quint32(y) & 0xffff) != (quint32(qFromLittleEndian(object.positionY)) & 0xffff))
    {
        reject("move by whole tiles, preserving the original fractional offset");
    }
    const int tx = x >> 16, ty = y >> 16;
    if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height ||
        object.tileX >= header.width || object.tileY >= header.height)
    {
        reject("position is outside the map");
    }
    const auto &origin = rows[size_t(object.tileY)].tiles[size_t(object.tileX)];
    const auto &destination = rows[size_t(ty)].tiles[size_t(tx)];
    const auto &rule = spatialRules[object.objectClass];
    const int ownBlocker = ordinaryGate ? origin.blockers
                           : rule.collisionEnabled && (rule.collisionCells & (quint64(1) << 24))
                               ? 1
                               : 0;
    const int subtract = tx == object.tileX && ty == object.tileY ? ownBlocker : 0;
    if ((qFromLittleEndian(destination.flags) & 0x300407) || destination.occupancyMask ||
        int(destination.blockers) > subtract || destination.elevation != origin.elevation ||
        !(terrainFlags[destination.texture] & 4))
    {
        reject("the destination must be clear and on the same ground height");
    }
    const quint32 pointer = qFromLittleEndian(objectArray.savedBase) +
                            quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
    for (const auto &entry : objects)
    {
        const auto &unit = entry.disk;
        if (!entry.present || !qFromLittleEndian(unit.inUse))
        {
            continue;
        }
        const bool busy = unit.going || unit.activity == 9 || unit.activity == 10 ||
                          unit.activity == 11 || unit.activity == 116 || unit.activity == 117;
        if (busy && (qFromLittleEndian(unit.goingToPointer) == pointer ||
                     qFromLittleEndian(unit.targetPointer) == pointer ||
                     qFromLittleEndian(unit.workObjectPointer) == pointer ||
                     qFromLittleEndian(unit.actionTargetPointer) == pointer))
        {
            reject("a unit is approaching or actively working on it");
        }
    }
    const int oldX = object.tileX, oldY = object.tileY;
    NativeMap moved = *this;
    moved.moveSimpleObject(slot, x, y);
    // Ordinary gates have no static ObjectTypes collider. Their passage-delay
    // blocker belongs to the saved timer and must follow the gate explicitly.
    if (ordinaryGate && ownBlocker && (oldX != tx || oldY != ty))
    {
        --moved.rows[size_t(oldY)].tiles[size_t(oldX)].blockers;
        ++moved.rows[size_t(ty)].tiles[size_t(tx)].blockers;
    }
    moved.refreshWallConnections(object.objectClass, oldX, oldY, tx, ty);
    *this = std::move(moved);
}
} // namespace bbmission
