#include "native_map.h"
#include "spatial_rules.h"
#include <QtEndian>
#include <algorithm>
#include <stdexcept>

namespace bbmission
{
void NativeMap::setRoad(int x, int y, bool present)
{
    if (x < 0 || y < 0 || x >= header.width || y >= header.height)
        throw std::runtime_error("Road position is outside the map");
    auto &tile = rows[size_t(y)].tiles[size_t(x)];
    // RecomputeRoadShape treats 17 as absent when reading neighbors but can
    // replace it when visiting the marked cell. Keep transitional data intact.
    for (const auto point :
         {QPoint(x, y), QPoint(x - 1, y), QPoint(x + 1, y), QPoint(x, y - 1), QPoint(x, y + 1)})
    {
        if (point.x() < 0 || point.y() < 0 || point.x() >= header.width ||
            point.y() >= header.height)
            continue;
        const auto road = rows[size_t(point.y())].tiles[size_t(point.x())].road;
        if (road > 16)
            throw std::runtime_error(
                "This cell or a neighboring road has an unsupported saved state");
    }
    if (bool(tile.road) == present)
        return;
    // A bridge supplies the water crossing; its road is still separate native
    // pathfinding data. Never accept a stale bridge flag without a live section.
    const bool bridge = (qFromLittleEndian(tile.flags) & 4) &&
                        std::any_of(objects.begin(), objects.end(),
                                    [x, y](const MapObject &object)
                                    {
                                        return object.present &&
                                               qFromLittleEndian(object.disk.inUse) &&
                                               object.disk.objectClass == 74 &&
                                               object.disk.tileX == x && object.disk.tileY == y;
                                    });
    constexpr quint32 Land = 4, Water = 8;
    if (!bridge && (!(terrainFlags[tile.texture] & Land) || (terrainFlags[tile.texture] & Water)))
        throw std::runtime_error("Road editing requires land or a bridge section");
    constexpr quint32 Standing = 1, Building = 2, Bridge = 4, DoorStep = 0x400, Entrance = 0x100000,
                      Occupied = 0x200000;
    constexpr quint32 ProtectedGround =
        Standing | Building | Bridge | DoorStep | Entrance | Occupied;
    if ((qFromLittleEndian(tile.flags) & (bridge ? ProtectedGround & ~Bridge : ProtectedGround)) ||
        tile.occupancyMask || tile.blockers)
        throw std::runtime_error("This cell is occupied, reserved or part of a structure");
    tile.road = present ? 1 : 0;
    refreshRoadShapes(x, y);
}

} // namespace bbmission
