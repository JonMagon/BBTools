#include "native_map.h"
#include "spatial_rules.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <stdexcept>
#include <utility>

namespace bbmission
{
void NativeMap::refreshBridgeConnections(int oldX, int oldY, int newX, int newY)
{
    // UpdateFenceFrame(74), table at 0x484550. Bridges use W,N,S,E bit order.
    constexpr std::array<quint8, 16> frames = {0, 2, 1, 6, 1, 5, 1, 9, 2, 2, 3, 10, 4, 8, 7, 11};
    for (auto &entry : objects)
    {
        auto &bridge = entry.disk;
        if (!entry.present || !qFromLittleEndian(bridge.inUse) || bridge.objectClass != 74)
        {
            continue;
        }
        const int x = bridge.tileX, y = bridge.tileY;
        if ((std::abs(x - oldX) > 1 || std::abs(y - oldY) > 1) &&
            (std::abs(x - newX) > 1 || std::abs(y - newY) > 1))
        {
            continue;
        }
        const auto connected = [&](int tx, int ty)
        {
            return std::any_of(objects.begin(),
                               objects.end(),
                               [&](const MapObject &other)
                               {
                                   return other.present && qFromLittleEndian(other.disk.inUse) &&
                                          other.disk.objectClass == 74 && other.disk.tileX == tx &&
                                          other.disk.tileY == ty;
                               });
        };
        const unsigned index = (connected(x - 1, y) ? 8 : 0) | (connected(x, y - 1) ? 4 : 0) |
                               (connected(x, y + 1) ? 2 : 0) | (connected(x + 1, y) ? 1 : 0);
        bridge.frame = frames[index];
    }
}

void NativeMap::moveBridge(int slot, qint32 x, qint32 y)
{
    const auto &bridge = objects.at(size_t(slot)).disk;
    const auto reject = [slot](const QString &message)
    {
        throw std::runtime_error(
            QString("Cannot move bridge #%1: %2").arg(slot).arg(message).toStdString());
    };
    if (bridge.activity || bridge.going || qFromLittleEndian(bridge.insideBuildingPointer) ||
        qFromLittleEndian(bridge.linkedObjectPointer) || (qFromLittleEndian(bridge.flags) & 0x1000))
    {
        reject("the bridge must be idle, independent and not dying");
    }
    if ((quint32(x) & 0xffff) != (quint32(qFromLittleEndian(bridge.positionX)) & 0xffff) ||
        (quint32(y) & 0xffff) != (quint32(qFromLittleEndian(bridge.positionY)) & 0xffff))
    {
        reject("move by whole tiles, preserving the original fractional offset");
    }
    const int oldX = bridge.tileX, oldY = bridge.tileY;
    const int tx = x >> 16, ty = y >> 16;
    if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height || oldX >= header.width ||
        oldY >= header.height)
    {
        reject("position is outside the map");
    }
    const auto &origin = rows[size_t(oldY)].tiles[size_t(oldX)];
    const auto &destination = rows[size_t(ty)].tiles[size_t(tx)];
    if (origin.road == 17)
    {
        reject("the road beneath the bridge is in an unfinished state");
    }
    if ((qFromLittleEndian(origin.flags) & 1) || origin.occupancyMask)
    {
        reject("the bridge is occupied or reserved by a moving unit");
    }
    quint32 destinationFlags = qFromLittleEndian(destination.flags);
    if (tx == oldX && ty == oldY)
    {
        destinationFlags &= ~quint32(4);
    }
    if ((destinationFlags & 0x300407) || destination.occupancyMask || destination.blockers ||
        destination.elevation != origin.elevation || !(terrainFlags[destination.texture] & 0x0c))
    {
        reject("the destination must be clear land or water at the same ground height");
    }
    const quint32 pointer = qFromLittleEndian(objectArray.savedBase) +
                            quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
    for (int index = 0; index < int(objects.size()); ++index)
    {
        const auto &entry = objects[size_t(index)];
        const auto &unit = entry.disk;
        if (index == slot || !entry.present || !qFromLittleEndian(unit.inUse))
        {
            continue;
        }
        if (unit.tileX == oldX && unit.tileY == oldY &&
            !(qFromLittleEndian(unit.flags) & 0x1000000) &&
            (unit.objectClass == 74 ||
             qFromLittleEndian(unit.positionZ) <= qFromLittleEndian(bridge.positionZ)))
        {
            reject(QString("object #%1 is on the bridge").arg(index));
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
    NativeMap moved = *this;
    moved.moveSimpleObject(slot, x, y);
    if (origin.road && (tx != oldX || ty != oldY))
    {
        // ComputePath uses the road, while movement/sinking uses the bridge
        // flag. Transfer a water crossing together; retain independent land roads.
        if (terrainFlags[origin.texture] & 8)
        {
            moved.rows[size_t(oldY)].tiles[size_t(oldX)].road = 0;
            moved.refreshRoadShapes(oldX, oldY);
        }
        moved.addRoad(tx, ty);
    }
    moved.refreshBridgeConnections(oldX, oldY, tx, ty);
    *this = std::move(moved);
}
} // namespace bbmission
