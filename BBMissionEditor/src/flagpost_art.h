#pragma once
#include "sprites.hpp"
#include <QtGui>

namespace bbmission
{
struct FlagpostPreview
{
    QPixmap image;
    QPoint anchor;
};
inline FlagpostPreview flagpostPreview(assets::Sprites &art, int color, int animation = 0)
{
    struct Layer
    {
        QImage image;
        QPoint origin;
    };
    QList<Layer> layers;
    QRect bounds;
    for (const auto &entry : {qMakePair("owner.mfb", 0), qMakePair("flag.mfb", animation >> 1)})
    {
        const auto sheet = art.mfb(entry.first);
        assets::Image pixels;
        if (!sheet || !art.rgba(entry.first, entry.second, color, pixels) || pixels.empty())
            continue;
        const QPoint origin(-sheet->hx(), -sheet->hy());
        layers.append(
            {QImage(pixels.rgba.data(), pixels.w, pixels.h, QImage::Format_RGBA8888).copy(),
             origin});
        bounds = bounds.united(QRect(origin, QSize(pixels.w, pixels.h)));
    }
    if (bounds.isEmpty())
        return {};
    QPixmap image(bounds.size());
    image.fill(Qt::transparent);
    QPainter painter(&image);
    for (const auto &layer : layers)
        painter.drawImage(layer.origin - bounds.topLeft(), layer.image);
    painter.end();
    return {image, -bounds.topLeft()};
}
} // namespace bbmission
