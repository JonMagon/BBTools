#include "native_map.h"
#include "spatial_rules.h"
#include "terrain_materials.h"
#include <QtEndian>
#include <bit>
#include <stdexcept>

namespace bbmission
{
namespace
{
// SetTileTexture / UpdateTileNeighbors / BlendTileEdgesFor in beasts.exe.
// The egg uses the existing crop path; editor brushes additionally enable
// SetTileTexture_FixNeighbors. Out-of-map neighbor reads are rejected.
class TerrainPainter
{
  public:
    TerrainPainter(NativeMap &map, quint32 seed, bool allowFix = false)
        : map(map), seed(seed), allowFix(allowFix)
    {
    }

    void paint(int x, int y, quint8 texture, bool neighbors = true)
    {
        if (++operations > 100000 || depth > 256)
        {
            throw std::runtime_error("Terrain blending exceeded its safe work limit");
        }
        auto &cell = tile(x, y);
        if (cell.texture == texture)
        {
            return;
        }
        const auto flags = terrainFlags[texture];
        if (neighbors && (flags & 0x400) && !allowFix)
        {
            throw std::runtime_error("This terrain requires unsupported neighbor repair");
        }
        quint8 result = texture;
        if (texture == 0 || texture == 53)
        {
            result += random() % 6;
        }
        if (result == 225 || result == 200)
        {
            result += random() % 2;
        }
        if (result == 227)
        {
            result += random() % 5;
        }
        cell.texture = result;
        if (flags & 0x100)
        {
            cell.flags = qToLittleEndian(qFromLittleEndian(cell.flags) | quint32(0x200000));
        }
        if (!neighbors)
        {
            return;
        }
        ++depth;
        if (flags & 0x400)
            fixNeighbors(x, y);
        for (int dy = -1; dy <= 1; ++dy)
        {
            for (int dx = -1; dx <= 1; ++dx)
            {
                if (dx || dy)
                {
                    blend(x + dx, y + dy);
                }
            }
        }
        blend(x, y);
        --depth;
    }

  private:
    NativeMap &map;
    quint32 seed;
    bool allowFix;
    int operations = 0;
    int depth = 0;

    int random()
    {
        seed = seed * 214013u + 2531011u;
        return int((seed >> 16) & 0x7fff);
    }

    bool inside(int x, int y) const
    {
        return x >= 0 && y >= 0 && x < map.header.width && y < map.header.height;
    }

    MapTileDisk &tile(int x, int y)
    {
        if (!inside(x, y))
        {
            throw std::runtime_error("Terrain blending requires a neighbor outside the map");
        }
        return map.rows.at(size_t(y)).tiles.at(size_t(x));
    }

    bool group(int x, int y, quint32 mask)
    {
        return (terrainFlags[tile(x, y).texture] & mask) != 0;
    }

    bool blendGroup(int x, int y, quint32 mask, quint8 first, quint8 full)
    {
        if (!inside(x, y) || group(x, y, mask))
        {
            return true;
        }
        // Clockwise bit order starts at the south-east diagonal.
        constexpr int dx[] = {1, 0, -1, -1, -1, 0, 1, 1};
        constexpr int dy[] = {1, 1, 1, 0, -1, -1, -1, 0};
        unsigned neighbors = 0;
        for (int i = 0; i < 8; ++i)
        {
            if (group(x + dx[i], y + dy[i], mask))
            {
                neighbors |= 1u << i;
            }
        }
        int variant = 0;
        if (std::has_single_bit(neighbors))
        {
            variant = std::countr_zero(neighbors) + 1;
            if (variant & 1)
            {
                variant = 13 + (variant - 1) / 2;
            }
        }
        if (!variant)
        {
            const unsigned cardinal = neighbors & 0xaa;
            const int count = std::popcount(cardinal);
            if (!cardinal)
            {
                return false;
            }
            if (count == 1)
            {
                variant = std::countr_zero(cardinal) + 1;
            }
            else if (count == 2)
            {
                switch (cardinal)
                {
                case 0x0a:
                    variant = 10;
                    break;
                case 0x82:
                    variant = 9;
                    break;
                case 0x28:
                    variant = 11;
                    break;
                case 0xa0:
                    variant = 12;
                    break;
                default:
                    variant = 17;
                    break;
                }
            }
            else
            {
                variant = 17;
            }
        }
        if (variant >= 13 && variant <= 16 && (5 * (x % 19) + 3 * (y % 7)) % 2 == 0)
        {
            variant = 1 + 2 * (variant - 13);
        }
        paint(x, y, variant == 17 ? full : quint8(first + variant - 1), false);
        return true;
    }

    void fixNeighbors(int x, int y)
    {
        const auto flags = terrainFlags[tile(x, y).texture];
        for (int ty = y - 2; ty <= y + 2; ++ty)
            for (int tx = x - 2; tx <= x + 2; ++tx)
            {
                if (!inside(tx, ty))
                    continue;
                const auto other = terrainFlags[tile(tx, ty).texture];
                if ((other & 0x400) && other != flags && (!(flags & 8) || !(other & 0x40000)) &&
                    (!(flags & 0x40000) || !(other & 8)))
                    paint(tx, ty, 0, false);
            }
        for (int ty = y - 3; ty <= y + 3; ++ty)
            for (int tx = x - 3; tx <= x + 3; ++tx)
                blend(tx, ty);
    }

    void blend(int x, int y)
    {
        bool matched = false;
        // All groups run, even after a match; later groups see earlier writes.
        matched |= blendGroup(x, y, 0x1000, 81, 53);
        matched |= blendGroup(x, y, 0x4000, 98, 227);
        matched |= blendGroup(x, y, 0x10000, 115, 131);
        matched |= blendGroup(x, y, 0x80000, 63, 79);
        matched |= blendGroup(x, y, 0x200, 11, 6);
        matched |= blendGroup(x, y, 0x200000, 234, 225);
        matched |= blendGroup(x, y, 0x800000, 202, 200);
        if (!matched && (terrainFlags[tile(x, y).texture] & 0x54a808))
        {
            paint(x, y, 0);
        }
    }
};
} // namespace

void NativeMap::paintBuildingTerrain(const QList<QPoint> &cells, quint8 texture, quint32 seed)
{
    TerrainPainter painter(*this, seed, true);
    for (auto point : cells)
        painter.paint(point.x(), point.y(), texture);
}

void NativeMap::paintTerrain(const QList<QPoint> &tiles, int texture, quint32 seed)
{
    const auto material = terrainMaterial(texture);
    if (!material)
        throw std::runtime_error("This terrain material is not supported by the brush");
    for (const auto point : tiles)
        if (point.x() < 4 || point.y() < 4 || point.x() >= header.width - 4 ||
            point.y() >= header.height - 4)
            throw std::runtime_error(
                "Terrain painting needs a four-cell margin from the map boundary");
    auto painted = *this;
    TerrainPainter painter(painted, seed, true);
    QSet<QPoint> visited;
    for (const auto point : tiles)
    {
        if (visited.contains(point))
            continue;
        visited.insert(point);
        const auto current = painted.rows[point.y()].tiles[point.x()].texture;
        // Repainting the same material is an editor no-op, including its
        // native visual variants.
        if (current >= material->texture && current < material->texture + material->variants)
            continue;
        painter.paint(point.x(), point.y(), quint8(texture));
    }
    QSet<QPoint> objectCells;
    for (const auto &object : objects)
        if (object.present && qFromLittleEndian(object.disk.inUse) &&
            !(qFromLittleEndian(object.disk.flags) & 0x1000000))
            objectCells.insert({object.disk.tileX, object.disk.tileY});
    constexpr quint32 Standing = 1, Building = 2, Bridge = 4, DoorStep = 0x400, Entrance = 0x100000,
                      Occupied = 0x200000;
    constexpr quint32 ProtectedGround =
        Standing | Building | Bridge | DoorStep | Entrance | Occupied;
    for (int y = 0; y < int(rows.size()); ++y)
        for (int x = 0; x < int(rows[y].tiles.size()); ++x)
        {
            const auto &before = rows[y].tiles[x];
            const auto &after = painted.rows[y].tiles[x];
            if (before.texture == after.texture && before.flags == after.flags)
                continue;
            const auto source = terrainFlags[before.texture],
                       destination = terrainFlags[after.texture];
            const auto reject = [x, y](const char *reason)
            {
                throw std::runtime_error(
                    QString("Tile (%1, %2): %3").arg(x).arg(y).arg(reason).toStdString());
            };
            if ((qFromLittleEndian(before.flags) & ProtectedGround) || before.occupancyMask ||
                before.blockers || (source & 0x100) || objectCells.contains({x, y}))
                reject("terrain would affect an occupied cell or an object");
            // Rock rims and forest transitions have no land/water bit, but
            // their texture families are known by the native rendering table.
            if (!isKnownTerrainSurface(before.texture, source))
                reject("existing terrain is not supported for repainting");
            if (before.road > 16 || (before.road && (!(destination & 4) || (destination & 8))))
                reject("terrain would affect an unsupported road state or crossing");
        }
    *this = std::move(painted);
}

void NativeMap::paintEggTerrain(int x, int y, quint32 seed)
{
    TerrainPainter(*this, seed).paint(x, y, 39);
}
} // namespace bbmission
