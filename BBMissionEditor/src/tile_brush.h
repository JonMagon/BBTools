#pragma once
#include <QList>
#include <QPoint>
#include <stdexcept>

namespace bbmission
{
inline constexpr int MaximumTerrainBrushRadius = 8;

inline QList<QPoint> circularTileFootprint(QPoint center, int radius)
{
    if (radius < 0 || radius > MaximumTerrainBrushRadius)
        throw std::invalid_argument("Terrain brush radius must be between 0 and 8");
    QList<QPoint> result;
    // PaintTextureCircle visits rows first. InitGameTables stores sqrt(dx²+dy²)
    // in 16.16; for these integer radii the squared comparison selects the same cells.
    for (int y = -radius; y <= radius; ++y)
        for (int x = -radius; x <= radius; ++x)
            if (x * x + y * y <= radius * radius)
                result.push_back(center + QPoint(x, y));
    return result;
}
} // namespace bbmission
