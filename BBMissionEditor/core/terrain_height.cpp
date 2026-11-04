#include "native_map.h"
#include "spatial_rules.h"
#include "terrain_materials.h"
#include <QtEndian>
#include <algorithm>
#include <stdexcept>

namespace bbmission
{
TerrainHeightResult NativeMap::stampTerrain(QPoint point, bool raise, quint32 seed)
{
    const int x = point.x(), y = point.y();
    if (x < 1 || y < 1 || x >= header.width - 1 || y >= header.height - 1)
        throw std::runtime_error("Height editing requires an interior map cell");
    const auto elevation = rows[y].tiles[x].elevation;
    if (raise && elevation == 255)
        throw std::runtime_error("Ground is already at maximum elevation 255");
    if (!raise && elevation == 0)
        throw std::runtime_error("Ground is already at minimum elevation 0");

    std::vector<std::vector<quint8>> candidate;
    for (const auto &row : rows)
    {
        std::vector<quint8> heights;
        heights.reserve(row.tiles.size());
        for (const auto &tile : row.tiles)
            heights.push_back(tile.elevation);
        candidate.push_back(std::move(heights));
    }
    if (raise)
    {
        ++candidate[y][x];
        // StampTerrain_RelaxPass (0x41ccf0): rows first, fill southward
        // and westward one-cell gaps. Lowering does not run this pass.
        const int left = std::max(2, x - 5), top = std::max(2, y - 5);
        const int right = std::min(int(header.width) - 2, left + 10);
        const int bottom = std::min(int(header.height) - 2, top + 10);
        bool changed;
        do
        {
            changed = false;
            for (int ty = top; ty < bottom; ++ty)
                for (int tx = left; tx < right; ++tx)
                {
                    const auto value = candidate[ty][tx];
                    if (candidate[ty + 2][tx] == value && candidate[ty + 1][tx] < value)
                    {
                        ++candidate[ty + 1][tx];
                        changed = true;
                    }
                    if (candidate[ty][tx - 2] == value && candidate[ty][tx - 1] < value)
                    {
                        ++candidate[ty][tx - 1];
                        changed = true;
                    }
                }
        } while (changed);
    }
    else
        --candidate[y][x];

    QSet<QPoint> objectCells;
    for (const auto &object : objects)
        if (object.present && qFromLittleEndian(object.disk.inUse) &&
            !(qFromLittleEndian(object.disk.flags) & 0x1000000))
            objectCells.insert({object.disk.tileX, object.disk.tileY});
    constexpr quint32 Standing = 1, Building = 2, Bridge = 4, DoorStep = 0x400, Entrance = 0x100000,
                      Occupied = 0x200000;
    constexpr quint32 ProtectedGround =
        Standing | Building | Bridge | DoorStep | Entrance | Occupied;
    for (int ty = 0; ty < int(rows.size()); ++ty)
        for (int tx = 0; tx < int(rows[ty].tiles.size()); ++tx)
        {
            const auto &before = rows[ty].tiles[tx];
            if (candidate[ty][tx] == before.elevation)
                continue;
            const auto reject = [tx, ty](const char *reason)
            {
                throw std::runtime_error(
                    QString("Tile (%1, %2): %3").arg(tx).arg(ty).arg(reason).toStdString());
            };
            const auto terrain = terrainFlags[before.texture];
            if ((qFromLittleEndian(before.flags) & ProtectedGround) || before.occupancyMask ||
                before.blockers || (terrain & 0x100) || objectCells.contains({tx, ty}))
                reject("height would affect an occupied cell or an object");
            if (!isKnownTerrainSurface(before.texture, terrain))
                reject("existing terrain is not supported for height editing");
            if (before.road > 16 || (before.road && candidate[ty][tx] == 0))
                reject("height would affect an unsupported road state or crossing");
        }
    auto random = [&seed]
    {
        seed = seed * 214013u + 2531011u;
        return (seed >> 16) & 0x7fff;
    };
    // StampTerrain (0x41cab0) directly switches texture at height zero;
    // it does not call the terrain brush's edge blending functions.
    int changedCells = 0;
    for (int ty = 1; ty < int(header.height) - 1; ++ty)
        for (int tx = 1; tx < int(header.width) - 1; ++tx)
        {
            auto &tile = rows[ty].tiles[tx];
            const auto height = candidate[ty][tx];
            if (height == tile.elevation)
                continue;
            if (height == 0)
                tile.texture = quint8(random() % 2 + 6);
            else if (tile.elevation == 0)
                tile.texture = quint8(random() % 6);
            tile.elevation = height;
            ++changedCells;
        }
    return {seed, changedCells};
}
} // namespace bbmission
