#include "native_map.h"
#include "spatial_rules.h"
#include <algorithm>

namespace bbmission
{
void NativeMap::revealObjectSight(int slot)
{
    // UpdateTilePos (0x449a70) / RevealFog (0x447a80), local player 0.
    const auto &object = objects.at(size_t(slot)).disk;
    const auto &rule = spatialRules[object.objectClass];
    if (object.owner != 0 || !(object.objectClass == 103 || object.objectClass == 104 ||
                               rule.building || object.objectClass == 223))
        return;
    const int radius = object.visionRadius;
    if (!radius)
        return;
    QList<QPoint> centers;
    if (rule.building)
    {
        // RevealFog uses every set footprint7 cell, even when the type disables collision.
        for (int i = 0; i < 49; ++i)
            if (rule.collisionCells & (quint64(1) << i))
                centers.append({object.tileX + i % 7 - 3, object.tileY + i / 7 - 3});
    }
    else
        centers.append({object.tileX, object.tileY});
    constexpr quint32 Seen = 0x800, FogEdge = 0x4000;
    for (auto center : centers)
        for (int y = std::max(4, center.y() - radius);
             y < std::min({188, int(header.height) - 4, center.y() + radius + 1}); ++y)
            for (int x = std::max(4, center.x() - radius);
                 x < std::min({188, int(header.width) - 4, center.x() + radius + 1}); ++x)
            {
                auto &tile = rows[size_t(y)].tiles[size_t(x)];
                const auto flags = qFromLittleEndian(tile.flags);
                const int dx = x - center.x(), dy = y - center.y();
                if ((flags & Seen) || dx * dx + dy * dy > radius * radius)
                    continue;
                tile.flags = qToLittleEndian((flags | Seen) & ~FogEdge);
                for (auto neighbor :
                     {QPoint(x - 1, y), QPoint(x + 1, y), QPoint(x, y - 1), QPoint(x, y + 1)})
                {
                    auto &adjacent = rows[size_t(neighbor.y())].tiles[size_t(neighbor.x())];
                    adjacent.flags = qToLittleEndian(qFromLittleEndian(adjacent.flags) & ~FogEdge);
                }
            }
    // RefreshTileRedraw's transient renderer bookkeeping is not part of authoring.
}
} // namespace bbmission
