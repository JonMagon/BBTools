#pragma once
#include <QtGui>
#include <cmath>
#include <functional>
namespace bbmission
{
inline QPainterPath smoothOcclusionOutline(const QPainterPath &mask)
{
    const std::function<QPolygonF(const QPolygonF &)> reduce =
        [&](const QPolygonF &points) -> QPolygonF
    {
        if (points.size() < 3)
            return points;
        const QPointF delta = points.back() - points.front();
        const double length = std::hypot(delta.x(), delta.y());
        double largest = 0;
        int split = 0;
        for (int i = 1; i < points.size() - 1; ++i)
        {
            const auto p = points[i] - points.front();
            const double d = length ? std::abs(p.x() * delta.y() - p.y() * delta.x()) / length
                                    : std::hypot(p.x(), p.y());
            if (d > largest)
            {
                largest = d;
                split = i;
            }
        }
        if (largest <= .75)
            return {points.front(), points.back()};
        auto left = reduce(points.mid(0, split + 1));
        const auto right = reduce(points.mid(split));
        left.removeLast();
        left += right;
        return left;
    };
    QPainterPath result;
    for (auto polygon : mask.simplified().toSubpathPolygons())
    {
        if (polygon.size() > 1 && polygon.front() == polygon.back())
            polygon.removeLast();
        if (polygon.size() < 3)
            continue;
        int split = 1;
        double longest = 0, area = 0;
        for (int i = 0; i < polygon.size(); ++i)
        {
            const auto d = polygon[i] - polygon.front();
            if (QPointF::dotProduct(d, d) > longest)
            {
                longest = QPointF::dotProduct(d, d);
                split = i;
            }
            const auto next = polygon[(i + 1) % polygon.size()];
            area += polygon[i].x() * next.y() - next.x() * polygon[i].y();
        }
        if (std::abs(area) < 2.5)
            continue;
        auto first = reduce(polygon.mid(0, split + 1));
        auto tail = polygon.mid(split);
        tail.append(polygon.front());
        auto second = reduce(tail);
        first.removeLast();
        first += second;
        first.removeLast();
        if (first.size() < 3)
            continue;
        result.moveTo((first.back() + first.front()) / 2);
        for (int i = 0; i < first.size(); ++i)
            result.quadTo(first[i], (first[i] + first[(i + 1) % first.size()]) / 2);
        result.closeSubpath();
    }
    return result;
}
// Alpha intersection only: visible parts of the entity gain no overlay.
inline QImage occludedEntityImage(const QImage &entity, const QImage &cover, QColor color)
{
    QImage result(entity.size(), QImage::Format_ARGB32);
    result.fill(Qt::transparent);
    for (int y = 0; y < entity.height(); ++y)
        for (int x = 0; x < entity.width(); ++x)
        {
            const int alpha =
                qAlpha(entity.pixel(x, y)) * qAlpha(cover.pixel(x, y)) * color.alpha() / 65025;
            if (alpha)
                result.setPixel(x, y, qRgba(color.red(), color.green(), color.blue(), alpha));
        }
    return result;
}
} // namespace bbmission
