#pragma once
#include "sprites.hpp"
#include <QtGui>

namespace bbmission
{
struct BakeryPreview
{
    QPixmap image;
    QPoint anchor;
};

// Draw(53): base, night/occupied overlay, then the separate sail animation.
inline BakeryPreview bakeryPreview(assets::Sprites &art, int color = 0, int animation = 0,
                                   quint32 flags = 0)
{
    struct Layer
    {
        QImage image;
        QPoint origin;
    };
    QList<Layer> layers;
    QRect bounds;
    const auto add = [&](const char *file, int frame)
    {
        assets::Image pixels;
        const auto sheet = art.mfb(file);
        if (!sheet || !art.rgba(file, frame, color, pixels) || pixels.empty())
            return;
        const QPoint origin(-sheet->hx(), -sheet->hy());
        layers.append(
            {QImage(pixels.rgba.data(), pixels.w, pixels.h, QImage::Format_RGBA8888).copy(),
             origin});
        bounds = bounds.united(QRect(origin, QSize(pixels.w, pixels.h)));
    };
    add("bakery.mfb", 0);
    if (art.night())
        add("l_bake01.mfb", 0);
    else if (flags & 0x20000)
        add("bakeover.mfb", 0);
    add("bakeanim.mfb", (animation & 12) >> 2);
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
