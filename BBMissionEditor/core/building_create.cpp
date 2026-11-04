#include "native_map.h"
#include "spatial_rules.h"
#include <algorithm>
#include <cstdlib>
#include <span>
#include <stdexcept>

namespace bbmission
{
namespace
{
constexpr quint32 Standing = 1, Building = 2, Bridge = 4, DoorStep = 0x400;
constexpr quint32 Entrance = 0x100000, Occupied = 0x200000;
constexpr quint32 BuildingBits = Building | DoorStep | Entrance | Occupied;
constexpr quint32 RoadBypass = 0x20, FloodVisited = 0x10;

struct BuildingChild
{
    quint8 objectClass;
    qint32 dx, dy, dz;
    bool relativeToTile = false;
};

std::span<const BuildingChild> childrenFor(quint8 cls)
{
    // Init creates town-hall trees relative to the integer anchor; the roof
    // detail and temple rock are relative to the full 16.16 position.
    static constexpr std::array<BuildingChild, 7> townHall{{{5, -163840, -32768, 0, true},
                                                            {5, 98304, -32768, 0, true},
                                                            {5, -163840, 229376, 0, true},
                                                            {5, 98304, 229376, 0, true},
                                                            {5, -32768, -32768, 0, true},
                                                            {5, -163840, 98304, 0, true},
                                                            {5, 98304, 98304, 0, true}}};
    static constexpr std::array<BuildingChild, 1> minstrels{{{50, -86304, 70536, 458752}}};
    static constexpr std::array<BuildingChild, 1> temple{{{163, 65536, 131072, 0}}};
    static constexpr std::array<BuildingChild, 1> trapBolt{{{71, 32768, 32768, 98304, true}}};
    switch (cls)
    {
    case 66:
        return townHall;
    case 70:
        return trapBolt;
    case 150:
        return minstrels;
    case 162:
        return temple;
    default:
        return {};
    }
}

std::array<qint32, 3> childPosition(const BuildingChild &child, qint32 x, qint32 y, qint32 z)
{
    if (child.relativeToTile)
    {
        x = (x >> 16) * 65536;
        y = (y >> 16) * 65536;
    }
    return {x + child.dx, y + child.dy, z + child.dz};
}

bool footprintCell(const SpatialRule &rule, int index)
{
    return index >= 0 && index < 121 &&
           (rule.footprintCells[size_t(index / 64)] & (quint64(1) << (index % 64)));
}
QList<QPoint> footprint(const SpatialRule &rule, int x, int y, bool interior = false)
{
    QList<QPoint> cells;
    for (int i = 0; i < 121; ++i)
        if (footprintCell(rule, i) &&
            (!interior || (i % 11 > 0 && i % 11 < 10 && footprintCell(rule, i - 1) &&
                           footprintCell(rule, i + 1) && footprintCell(rule, i - 11) &&
                           footprintCell(rule, i + 11))))
            cells.append({x + i % 11 - 5, y + i / 11 - 5});
    return cells;
}
} // namespace

void NativeMap::validateBuildingPlacement(quint8 cls, qint32 x, qint32 y, qint32 z) const
{
    const int tx = x >> 16, ty = y >> 16;
    if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height)
        throw std::runtime_error("Building position is outside the map");
    const auto &rule = spatialRules[cls];
    const auto elevation = rows[ty].tiles[tx].elevation;
    if (z != qint32(elevation) * 65536)
        throw std::runtime_error("Buildings must stand on the ground");
    const auto ground = footprint(rule, tx, ty);
    QSet<QPoint> cells(ground.begin(), ground.end());
    const auto &finished = spatialRules[rule.finishedClass];
    for (int i = 0; i < 49; ++i)
        if ((rule.collisionEnabled && (rule.collisionCells & (quint64(1) << i))) ||
            (rule.finishedClass && (finished.collisionCells & (quint64(1) << i))))
            cells.insert({tx + i % 7 - 3, ty + i / 7 - 3});
    if (hasBuildingEntrance(cls))
    {
        cells.insert({tx + rule.spawnX, ty + rule.spawnY});
        cells.insert({tx + rule.stepX, ty + rule.stepY});
    }
    for (const auto &child : childrenFor(cls))
    {
        const auto position = childPosition(child, x, y, z);
        const int cx = position[0] >> 16, cy = position[1] >> 16;
        cells.insert({cx, cy});
        const auto &childRule = spatialRules[child.objectClass];
        for (int i = 0; i < 49; ++i)
            if (childRule.collisionEnabled && (childRule.collisionCells & (quint64(1) << i)))
                cells.insert({cx + i % 7 - 3, cy + i / 7 - 3});
    }
    for (auto point : cells)
    {
        if (point.x() < 1 || point.y() < 1 || point.x() >= header.width - 1 ||
            point.y() >= header.height - 1)
            throw std::runtime_error("Building footprint or entrance is outside the editable map");
        const auto &tile = rows[point.y()].tiles[point.x()];
        if (tile.elevation != elevation || !(terrainFlags[tile.texture] & 4) ||
            (qFromLittleEndian(tile.flags) & (Standing | BuildingBits | Bridge)) || tile.blockers ||
            tile.occupancyMask || tile.road > 16)
            throw std::runtime_error(
                "Building footprint must be clear, flat land without reservations");
    }
    for (const auto &entry : objects)
        if (entry.present && qFromLittleEndian(entry.disk.inUse) &&
            !(qFromLittleEndian(entry.disk.flags) & 0x1000000) &&
            cells.contains({entry.disk.tileX, entry.disk.tileY}))
            throw std::runtime_error("Building footprint contains another object");
    for (const auto point : footprint(rule, tx, ty, true))
        if (point.x() < 4 || point.y() < 4 || point.x() >= header.width - 4 ||
            point.y() >= header.height - 4)
            throw std::runtime_error("Building yard blending needs a four-cell map margin");
}

void NativeMap::paintBuildingYard(quint8 cls, int x, int y, quint32 seed)
{
    paintBuildingTerrain(footprint(spatialRules[cls], x, y, true), 79, seed);
}

void NativeMap::markBuildingPlacement(int slot)
{
    const auto &disk = objects[size_t(slot)].disk;
    const auto &rule = spatialRules[disk.objectClass];
    for (const auto point : footprint(rule, disk.tileX, disk.tileY))
    {
        auto &tile = rows[point.y()].tiles[point.x()];
        tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) | Occupied |
                                     (rule.building ? Building : 0));
    }
    if (hasBuildingEntrance(disk.objectClass))
    {
        // MarkBuildingFootprint: road at the step first, then at the spawn tile.
        auto &entrance = rows[disk.tileY + rule.spawnY].tiles[disk.tileX + rule.spawnX];
        entrance.flags = qToLittleEndian(qFromLittleEndian(entrance.flags) | Entrance);
        addRoad(disk.tileX + rule.stepX, disk.tileY + rule.stepY);
        addRoad(disk.tileX + rule.spawnX, disk.tileY + rule.spawnY);
        auto &step = rows[disk.tileY + rule.stepY].tiles[disk.tileX + rule.stepX];
        step.flags = qToLittleEndian(qFromLittleEndian(step.flags) | DoorStep);
    }
}
void NativeMap::initializeBuilding(int slot)
{
    markBuildingPlacement(slot);
    auto &entry = objects[size_t(slot)];
    auto &disk = entry.disk;
    if (disk.objectClass == 1)
        disk.law = 0;
    if (disk.objectClass == 2)
        disk.clickTop = qToLittleEndian(qint16(-1));
    if (disk.objectClass == 53 || disk.objectClass == 66)
        disk.food = 0;
    if (disk.objectClass == 53)
    {
        disk.clickTop = qToLittleEndian(qint16(-5));
    }
    if (disk.objectClass == 47 || disk.objectClass == 51 || disk.objectClass == 53 ||
        disk.objectClass == 54 || disk.objectClass == 117 || disk.objectClass == 118 ||
        disk.objectClass == 119 || disk.objectClass == 124)
    {
        // loadmission allocates fresh storage for any nonzero saved stock marker.
        disk.stockPointer = qToLittleEndian(quint32(1));
        const bb::StockWordDisk stock{qToLittleEndian(quint16(disk.objectClass == 47 ? 4 : 0))};
        entry.auxiliary = QByteArray(reinterpret_cast<const char *>(&stock), sizeof(stock));
    }
    if (hasBuildingEntrance(disk.objectClass))
        connectBuildingRoad(slot);
}

void NativeMap::validateBuildingChildPlacement(int parent, quint8 cls, qint32 x, qint32 y, qint32 z,
                                               quint8 owner) const
{
    if (parent <= 0 || size_t(parent) >= objects.size() || !objects[size_t(parent)].present ||
        !qFromLittleEndian(objects[size_t(parent)].disk.inUse))
        throw std::runtime_error("Invalid building child owner");
    const auto &root = objects[size_t(parent)].disk;
    if (root.owner != owner)
        throw std::runtime_error("Building children must have the same owner as their parent");
    for (const auto &child : childrenFor(root.objectClass))
        if (child.objectClass == cls &&
            childPosition(child, qFromLittleEndian(root.positionX),
                          qFromLittleEndian(root.positionY),
                          qFromLittleEndian(root.positionZ)) == std::array<qint32, 3>{x, y, z})
            return;
    if (root.objectClass == 122 || root.objectClass == 128 || root.objectClass == 130 ||
        root.objectClass == 170)
    {
        const int fraction = root.objectClass == 128 ? 32768 : 0;
        if (cls == (root.objectClass == 122 ? 114 : 115) && x == root.tileX * 65536 + fraction &&
            y == root.tileY * 65536 + fraction && z == qFromLittleEndian(root.positionZ))
            return;
        throw std::runtime_error("Construction material does not match the native site");
    }
    const auto finishedClass = spatialRules[root.objectClass].finishedClass;
    const int column = (x >> 16) - root.tileX + 3, row = (y >> 16) - root.tileY + 3;
    if (!finishedClass || (cls != 114 && cls != 115) || row < 0 || row >= 7 || column < 0 ||
        column >= 7 ||
        !(spatialRules[finishedClass].collisionCells & (quint64(1) << (row * 7 + column))) ||
        (quint32(x) & 0xffff) || (quint32(y) & 0xffff) || z != qFromLittleEndian(root.positionZ))
        throw std::runtime_error("Building child does not match its native constructor");
}

void NativeMap::spawnBuildingChildren(int slot)
{
    const auto root = objects[size_t(slot)].disk;
    for (const auto &child : childrenFor(root.objectClass))
    {
        const auto position =
            childPosition(child, qFromLittleEndian(root.positionX),
                          qFromLittleEndian(root.positionY), qFromLittleEndian(root.positionZ));
        const int added = createObjectRecord(child.objectClass, position[0], position[1],
                                             position[2], root.owner, 0, {}, slot);
        if (root.objectClass == 150 || root.objectClass == 70)
            objects[size_t(slot)].disk.linkedObjectPointer = qToLittleEndian(
                qFromLittleEndian(objectArray.savedBase) + quint32(added) * quint32(sizeof(root)));
    }
}

void NativeMap::spawnBuildPiles(int slot)
{
    // SpawnBuildPiles: use the finished class's 7x7 mask, even if that class
    // disables collision. Capture values before allocation can resize objects.
    const auto root = objects[size_t(slot)].disk;
    if (root.objectClass == 122 || root.objectClass == 128 || root.objectClass == 130 ||
        root.objectClass == 170)
    {
        const int fraction = root.objectClass == 128 ? 32768 : 0;
        createObjectRecord(root.objectClass == 122 ? 114 : 115, root.tileX * 65536 + fraction,
                           root.tileY * 65536 + fraction, qFromLittleEndian(root.positionZ),
                           root.owner, 0, {}, slot);
        if (root.objectClass == 122 || root.objectClass == 128)
            rows[size_t(root.tileY)].tiles[size_t(root.tileX)].texture = 43;
        objects[size_t(slot)].disk.state = 1;
        if (root.objectClass != 128)
            objects[size_t(slot)].disk.carriedValue =
                qToLittleEndian(quint16(root.objectClass == 122 ? 40 : 10));
        return;
    }
    const auto finishedClass = spatialRules[root.objectClass].finishedClass;
    objects[size_t(slot)].disk.state = 0;
    for (int i = 0; i < 49; ++i)
        if (spatialRules[finishedClass].collisionCells & (quint64(1) << i))
        {
            const int row = i / 7, column = i % 7;
            createObjectRecord((row + column) % 2 ? 115 : 114, (root.tileX + column - 3) * 65536,
                               (root.tileY + row - 3) * 65536, qFromLittleEndian(root.positionZ),
                               root.owner, 0, {}, slot);
            ++objects[size_t(slot)].disk.state;
        }
}

void NativeMap::connectBuildingRoad(int slot)
{
    const auto &object = objects[size_t(slot)].disk;
    const auto &rule = spatialRules[object.objectClass];
    const QPoint entrance(object.tileX + rule.spawnX, object.tileY + rule.spawnY);
    const QPoint step(object.tileX + rule.stepX, object.tileY + rule.stepY);
    QPoint goal;
    int best = 32;
    for (int y = std::max(1, int(object.tileY) - 10);
         y <= std::min(int(header.height) - 1, int(object.tileY) + 10); ++y)
        for (int x = std::max(1, int(object.tileX) - 10);
             x <= std::min(int(header.width) - 1, int(object.tileX) + 10); ++x)
        {
            const auto &tile = rows[y].tiles[x];
            const auto flags = qFromLittleEndian(tile.flags);
            const int fx = x - object.tileX + 5, fy = y - object.tileY + 5;
            const bool ownedFootprint =
                fx >= 0 && fy >= 0 && fx < 11 && fy < 11 && footprintCell(rule, fy * 11 + fx);
            const int distance = std::abs(x - entrance.x()) + std::abs(y - entrance.y());
            if (tile.road && !((flags & Occupied) && !(flags & DoorStep)) && !ownedFootprint &&
                distance < best)
            {
                best = distance;
                goal = {x, y};
            }
        }
    if (best == 32)
        return;
    struct Node
    {
        QPoint point;
        int parent;
    };
    QList<Node> queue{{entrance, 0}};
    QSet<QPoint> visited{entrance};
    int found = -1;
    constexpr std::array<QPoint, 4> neighbors{{{0, -1}, {-1, 0}, {0, 1}, {1, 0}}};
    for (int i = 0; i < queue.size(); ++i)
    {
        const auto point = queue[i].point;
        if (point == goal)
        {
            found = i;
            break;
        }
        // Native flood expands from interior cells 2..189 on a 192-cell map.
        if (point.x() <= 1 || point.y() <= 1 || point.x() >= header.width - 2 ||
            point.y() >= header.height - 2)
            continue;
        for (auto delta : neighbors)
        {
            const auto next = point + delta;
            const auto &tile = rows[next.y()].tiles[next.x()];
            const auto flags = qFromLittleEndian(tile.flags);
            const bool bypass = next == entrance || next == step || (flags & RoadBypass);
            if (!visited.contains(next) && !(flags & FloodVisited) &&
                (!tile.blockers || next == goal || tile.road) &&
                ((terrainFlags[tile.texture] & 4) || tile.road) &&
                (!(flags & Occupied) || (flags & (Entrance | DoorStep))) &&
                (!(tile.territoryMask & (1 << object.owner)) || bypass) && queue.size() < 60000)
            {
                visited.insert(next);
                queue.append({next, i});
            }
        }
    }
    if (found < 0)
        return;
    // Set every path cell before recomputing shapes, as in BuildRoadPath.
    QList<QPoint> path;
    for (int i = found; i; i = queue[i].parent)
    {
        const auto point = queue[i].point;
        path.append(point);
        auto &tile = rows[point.y()].tiles[point.x()];
        if (!tile.road)
            tile.road = 1;
    }
    rows[entrance.y()].tiles[entrance.x()].road = 1;
    for (auto point : path)
        refreshRoadShapes(point.x(), point.y());
    refreshRoadShapes(step.x(), step.y());
}

QList<QPoint> NativeMap::buildingFootprint(int slot) const
{
    const auto &object = objects.at(size_t(slot)).disk;
    return footprint(spatialRules[object.objectClass], object.tileX, object.tileY);
}

void NativeMap::validateBuildingRemoval(int slot) const
{
    const auto own = buildingFootprint(slot);
    const QSet<QPoint> cells(own.begin(), own.end());
    for (int i = 0; i < int(objects.size()); ++i)
    {
        if (i == slot || !objects[i].present || !qFromLittleEndian(objects[i].disk.inUse))
            continue;
        const auto &other = objects[i].disk;
        const auto &rule = spatialRules[other.objectClass];
        if (rule.building || rule.finishedClass)
            for (auto point : footprint(rule, other.tileX, other.tileY))
                if (cells.contains(point))
                    throw std::runtime_error("Cannot delete overlapping building footprints");
        if ((hasOccupiedFootprint(other.objectClass) || other.objectClass == 95 ||
             other.objectClass == 134) &&
            cells.contains({other.tileX, other.tileY}))
            throw std::runtime_error("Another object's occupied cell overlaps the building");
    }
    for (auto point : own)
        if (point.x() < 1 || point.y() < 1 || point.x() >= header.width - 1 ||
            point.y() >= header.height - 1)
            throw std::runtime_error("Building removal requires an interior footprint");
}

void NativeMap::unmarkBuilding(int slot)
{
    for (auto point : buildingFootprint(slot))
    {
        auto &tile = rows[point.y()].tiles[point.x()];
        tile.flags = qToLittleEndian(qFromLittleEndian(tile.flags) & ~BuildingBits);
    }
}
} // namespace bbmission
