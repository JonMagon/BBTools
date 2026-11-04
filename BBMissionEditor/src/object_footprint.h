#pragma once
#include "spatial_rules.h"
#include <QList>
#include <QPointF>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace bbmission
{
inline bool showsBuildingFootprint(int objectClass)
{
    const auto &rule = spatialRules.at(size_t(objectClass));
    return rule.building || rule.finishedClass || objectClass == 73 || objectClass == 135;
}
inline QList<QPoint> objectFootprintCells(int objectClass, QPointF position)
{
    const auto &rule = spatialRules.at(size_t(objectClass));
    const QPoint origin(int(std::floor(position.x())), int(std::floor(position.y())));
    QSet<QPoint> cells;
    for (int i = 0; i < 121; ++i)
        if (rule.footprintCells[size_t(i / 64)] & (quint64(1) << (i % 64)))
            cells.insert(origin + QPoint(i % 11 - 5, i / 11 - 5));
    const auto &collision = rule.finishedClass ? spatialRules[rule.finishedClass] : rule;
    for (int i = 0; i < 49; ++i)
        if (collision.collisionEnabled && (collision.collisionCells & (quint64(1) << i)))
            cells.insert(origin + QPoint(i % 7 - 3, i / 7 - 3));
    if (showsBuildingFootprint(objectClass) && hasBuildingEntrance(quint8(objectClass)))
    {
        cells.insert(origin + QPoint(rule.spawnX, rule.spawnY));
        cells.insert(origin + QPoint(rule.stepX, rule.stepY));
    }
    if (cells.isEmpty())
        cells.insert(origin);
    auto result = cells.values();
    std::sort(result.begin(), result.end(),
              [](QPoint a, QPoint b) { return a.y() == b.y() ? a.x() < b.x() : a.y() < b.y(); });
    return result;
}
} // namespace bbmission
