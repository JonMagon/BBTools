#pragma once
#include "format.h"
#include "sprites.hpp"
#include <QtGui>

namespace bbmission
{
struct AnimalLayer
{
    const char *file;
    int frame = 0;
    QPoint offset;
};
inline bool hasAnimalLayers(int cls)
{
    return cls == 110 || cls == 111;
}
// MapObject::Draw4384b0: cow phase/direction, chicken field/body/egg and distress.
inline QList<AnimalLayer> animalLayers(const bb::MapObjectDisk &object)
{
    const auto flags = qFromLittleEndian(object.flags);
    QList<AnimalLayer> layers;
    if (object.objectClass == 110)
    {
        if (object.activity != 94)
            layers.append(
                {"cowwalk.mfb", (object.state >> 1) + 7 * ((object.heading + 16) / 32), {}});
        if (flags & 0x80000)
            layers.append({"aargh.mfb", object.animationCounter % 21 / 3, {}});
    }
    if (object.objectClass == 111)
    {
        layers.append({"chikfeld.mfb", 0, {}});
        layers.append({"chicken.mfb", object.state + ((object.heading >> 5) & 0xfe), {0, 20}});
        if (object.activity == 92)
            layers.append({"chickegg.mfb", 0, {12, 20}});
        if (flags & 0x80000)
            layers.append({"aargh.mfb", object.animationCounter % 21 / 3, {0, 20}});
    }
    return layers;
}
struct AnimalPreview
{
    QPixmap image;
    QPoint anchor;
};
inline AnimalPreview animalPreview(assets::Sprites &art, const bb::MapObjectDisk &object,
                                   bool showHiddenCow = false)
{
    struct Decoded
    {
        QImage image;
        QPoint origin;
        qreal opacity;
    };
    QList<Decoded> decoded;
    QRect bounds;
    const auto add = [&](const AnimalLayer &layer, qreal opacity)
    {
        const auto sheet = art.mfb(layer.file);
        assets::Image pixels;
        if (!sheet || !art.rgba(layer.file, layer.frame, object.playerColor, pixels) ||
            pixels.empty())
            return;
        const QPoint origin = layer.offset - QPoint(sheet->hx(), sheet->hy());
        decoded.append(
            {QImage(pixels.rgba.data(), pixels.w, pixels.h, QImage::Format_RGBA8888).copy(), origin,
             opacity});
        bounds = bounds.united(QRect(origin, QSize(pixels.w, pixels.h)));
    };
    // The original hides the cow body during milking. Keep a faint editor-only
    // silhouette so the saved cow remains selectable independently of its milker.
    if (showHiddenCow && object.objectClass == 110 && object.activity == 94)
        add({"cowwalk.mfb", (object.state >> 1) + 7 * ((object.heading + 16) / 32), {}}, .3);
    for (const auto &layer : animalLayers(object))
        add(layer, 1.0);
    if (bounds.isEmpty())
        return {};
    QPixmap image(bounds.size());
    image.fill(Qt::transparent);
    QPainter painter(&image);
    for (const auto &layer : decoded)
    {
        painter.setOpacity(layer.opacity);
        painter.drawImage(layer.origin - bounds.topLeft(), layer.image);
    }
    painter.end();
    return {image, -bounds.topLeft()};
}
} // namespace bbmission
