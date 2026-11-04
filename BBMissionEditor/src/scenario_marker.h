#pragma once
#include <QPainter>
#include <QPixmap>

namespace bbmission
{
// Editor visualization for the invisible class-171 scenario generator.
inline QPixmap generatorMarker()
{
    QPixmap image(36, 36);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor("#ffd15e"), 2));
    painter.setBrush(QColor(27, 35, 43, 225));
    painter.drawEllipse(QRectF(6, 3, 24, 24));
    auto font = painter.font();
    font.setBold(true);
    font.setPixelSize(17);
    painter.setFont(font);
    painter.drawText(QRect(6, 3, 24, 24), Qt::AlignCenter, "G");
    painter.drawLine(18, 27, 18, 33);
    painter.drawLine(13, 33, 23, 33);
    return image;
}
} // namespace bbmission
