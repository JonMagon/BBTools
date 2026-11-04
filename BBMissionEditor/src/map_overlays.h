#pragma once
#include <QtWidgets>

namespace bbmission
{
inline QPen routeUnderlayPen(const QPen &pen)
{
    auto under = pen;
    const qreal width = qMax(.5, pen.widthF());
    under.setColor(QColor(12, 24, 34, 230));
    under.setWidthF(width + 2.5);
    if (pen.style() != Qt::SolidLine && pen.style() != Qt::NoPen)
    {
        auto pattern = pen.dashPattern();
        for (auto &length : pattern)
            length *= width / under.widthF();
        under.setDashPattern(pattern);
        under.setDashOffset(pen.dashOffset() * width / under.widthF());
    }
    return under;
}
class ContrastPathItem : public QGraphicsPathItem
{
  public:
    explicit ContrastPathItem(const QPainterPath &path = {}) : QGraphicsPathItem(path) {}
    QRectF boundingRect() const override
    {
        return QGraphicsPathItem::boundingRect().adjusted(-64, -64, 64, 64);
    }
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(routeUnderlayPen(pen()));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path());
        painter->restore();
        QGraphicsPathItem::paint(painter, option, widget);
    }
};
class ContrastLineItem : public QGraphicsLineItem
{
  public:
    explicit ContrastLineItem(const QLineF &line) : QGraphicsLineItem(line) {}
    QRectF boundingRect() const override
    {
        return QGraphicsLineItem::boundingRect().adjusted(-64, -64, 64, 64);
    }
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(routeUnderlayPen(pen()));
        painter->drawLine(line());
        painter->restore();
        QGraphicsLineItem::paint(painter, option, widget);
    }
};
} // namespace bbmission
