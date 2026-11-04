#pragma once
#include "sprites.hpp"
#include <QtGui>

namespace bbmission
{
struct SpriteLayer
{
    const char *file;
    int frame = 0;
    QPoint offset;
};
struct SpritePreview
{
    QPixmap image;
    QPoint anchor;
};
inline SpritePreview composeSpriteLayers(assets::Sprites &art, int color,
                                         const QList<SpriteLayer> &layers)
{
    struct Decoded
    {
        QImage image;
        QPoint origin;
    };
    QList<Decoded> decoded;
    QRect bounds;
    for (const auto &layer : layers)
    {
        const auto sheet = layer.file ? art.mfb(layer.file) : nullptr;
        assets::Image pixels;
        if (!sheet || !art.rgba(layer.file, layer.frame, color, pixels) || pixels.empty())
            continue;
        const QPoint origin = layer.offset - QPoint(sheet->hx(), sheet->hy());
        decoded.append(
            {QImage(pixels.rgba.data(), pixels.w, pixels.h, QImage::Format_RGBA8888).copy(),
             origin});
        bounds = bounds.united(QRect(origin, QSize(pixels.w, pixels.h)));
    }
    if (bounds.isEmpty())
        return {};
    QPixmap image(bounds.size());
    image.fill(Qt::transparent);
    QPainter painter(&image);
    for (const auto &layer : decoded)
        painter.drawImage(layer.origin - bounds.topLeft(), layer.image);
    painter.end();
    return {image, -bounds.topLeft()};
}
} // namespace bbmission
