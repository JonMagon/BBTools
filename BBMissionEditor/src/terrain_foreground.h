#pragma once
#include "sprites.hpp"
#include <QBitmap>
#include <QGraphicsPixmapItem>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QSet>
#include <cmath>

namespace bbmission
{
inline QPixmap terrainForeground(const char *file, int frame, const assets::Mfb &sheet,
                                 const QPixmap &image)
{
    const auto name = QString::fromLatin1(file);
    const bool raised = name.startsWith("forest") || name.startsWith("tester") ||
                        name.startsWith("rock0") || name == "rockrim.mfb" || name == "srokrim.mfb";
    if (!raised || image.isNull())
        return {};
    auto foreground = image.toImage().convertToFormat(QImage::Format_ARGB32);
    const auto &indices = sheet.frame(frame);
    for (int y = 0; y < foreground.height(); ++y)
        for (int x = 0; x < foreground.width(); ++x)
        {
            const auto index = indices[size_t(y * sheet.w() + x)];
            // These composite terrain sprites use dedicated grass/snow and
            // bare-earth palette ramps. Keep their trees/rocks above the grid,
            // including trunk pixels inside the ground diamond. Use original
            // indices so seasonal palette colors cannot change the separation.
            if ((index >= 210 && index <= 221) || (index >= 202 && index <= 207))
                foreground.setPixel(x, y, 0);
        }
    return QPixmap::fromImage(foreground);
}
struct TerrainRaisedLayer
{
    QGraphicsPixmapItem *item;
    QPixmap source;
    qreal surfaceDepth;
};
// Prepare masks only when terrain changes. Paint/pan/zoom use ordinary cached
// pixmaps, with no scene searches or polygon subtraction during a frame.
inline void refreshTerrainForeground(const QVector<QGraphicsPixmapItem *> &surfaces,
                                     const QVector<TerrainRaisedLayer> &layers)
{
    if (layers.isEmpty())
        return;
    const auto key = [](int x, int y) { return (quint64(quint32(x)) << 32) | quint32(y); };
    const auto visit = [&](QRectF bounds, const auto &callback)
    {
        for (int y = int(std::floor(bounds.top() / 128));
             y <= int(std::floor(bounds.bottom() / 128)); ++y)
            for (int x = int(std::floor(bounds.left() / 128));
                 x <= int(std::floor(bounds.right() / 128)); ++x)
                callback(key(x, y));
    };
    QHash<quint64, QVector<QGraphicsPixmapItem *>> bins;
    for (auto surface : surfaces)
        visit(surface->sceneBoundingRect(), [&](quint64 cell) { bins[cell].append(surface); });
    for (const auto &layer : layers)
    {
        QRegion visible(layer.source.mask());
        visible.translate(layer.item->offset().toPoint());
        QSet<QGraphicsPixmapItem *> candidates;
        visit(layer.item->sceneBoundingRect(),
              [&](quint64 cell)
              {
                  for (auto surface : bins.value(cell))
                      candidates.insert(surface);
              });
        for (auto surface : candidates)
            if (surface->zValue() > layer.surfaceDepth &&
                surface->sceneBoundingRect().intersects(layer.item->sceneBoundingRect()))
            {
                QRegion cover(surface->pixmap().mask());
                cover.translate(
                    (surface->scenePos() + surface->offset() - layer.item->scenePos()).toPoint());
                visible -= cover;
            }
        visible.translate(-layer.item->offset().toPoint());
        QPixmap clipped(layer.source.size());
        clipped.fill(Qt::transparent);
        QPainter painter(&clipped);
        painter.setClipRegion(visible);
        painter.drawPixmap(0, 0, layer.source);
        painter.end();
        layer.item->setPixmap(clipped);
    }
}
} // namespace bbmission
