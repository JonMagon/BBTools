#pragma once
#include <QtWidgets>

namespace bbmission
{
inline QIcon editorToolIcon(const QString &name)
{
    QPixmap pixels(24, 24);
    pixels.fill(Qt::transparent);
    QPainter p(&pixels);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#427cac"), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(QColor("#8fc3df"));
    if (name == "select")
        p.drawPolygon(QPolygonF{{5, 3}, {5, 20}, {10, 15}, {14, 22}, {17, 20}, {13, 13}, {20, 12}});
    else if (name == "place")
    {
        p.drawRoundedRect(QRectF(3, 3, 18, 18), 3, 3);
        p.drawLine(12, 7, 12, 17);
        p.drawLine(7, 12, 17, 12);
    }
    else if (name == "terrain" || name == "height")
    {
        p.setBrush(QColor("#8fbd79"));
        p.drawPolygon(QPolygonF{{2, 20}, {9, 5}, {15, 15}, {19, 9}, {23, 20}});
        if (name == "height")
        {
            p.drawLine(18, 3, 18, 12);
            p.drawLine(15, 6, 18, 3);
            p.drawLine(21, 6, 18, 3);
        }
    }
    else if (name == "road")
    {
        p.setBrush(QColor("#d6bb8a"));
        p.drawPolygon(QPolygonF{{3, 22}, {9, 2}, {15, 2}, {21, 22}});
        p.setPen(QPen(QColor("#fff8dd"), 2, Qt::DashLine));
        p.drawLine(12, 4, 12, 21);
    }
    else if (name == "grid")
    {
        p.setBrush(Qt::NoBrush);
        p.drawRect(3, 3, 18, 18);
        for (int i : {9, 15})
        {
            p.drawLine(i, 3, i, 21);
            p.drawLine(3, i, 21, i);
        }
    }
    else if (name == "scripts")
    {
        p.drawLine(7, 7, 18, 7);
        p.drawLine(7, 7, 16, 18);
        p.drawRoundedRect(2, 3, 8, 8, 2, 2);
        p.drawRoundedRect(15, 3, 7, 7, 2, 2);
        p.drawRoundedRect(13, 15, 9, 7, 2, 2);
    }
    else // Fit map: four corners and a central diamond.
    {
        p.drawPolyline(QPolygonF{{3, 9}, {3, 3}, {9, 3}});
        p.drawPolyline(QPolygonF{{15, 3}, {21, 3}, {21, 9}});
        p.drawPolyline(QPolygonF{{3, 15}, {3, 21}, {9, 21}});
        p.drawPolyline(QPolygonF{{15, 21}, {21, 21}, {21, 15}});
        p.drawPolygon(QPolygonF{{12, 7}, {17, 12}, {12, 17}, {7, 12}});
    }
    p.end();
    return QIcon(pixels);
}
} // namespace bbmission
