#pragma once
#include <QFormLayout>
#include <QLabel>
#include <QPainter>
#include <QVariant>

namespace bbmission
{
inline QString inspectorHint(const QString &text)
{
    // Qt wraps rich-text tooltips, keeping longer explanations on screen.
    return "<qt>" + text.toHtmlEscaped() + "</qt>";
}
// Keep this a QLabel so form-row visibility, accessible buddies and dynamic
// captions work just like ordinary inspector labels. Paint the small indicator
// instead of relying on a font's support for a circled information character.
class InspectorHelpLabel : public QLabel
{
  public:
    InspectorHelpLabel(const QString &caption, const QString &hint, QWidget *buddy)
        : QLabel(caption)
    {
        setContentsMargins(0, 0, 19, 0);
        setTextFormat(Qt::PlainText);
        setToolTip(inspectorHint(hint));
        setBuddy(buddy);
        setObjectName(buddy->objectName() + "Label");
        setProperty("inspectorHelp", true);
        setAccessibleDescription(hint);
    }

  protected:
    void paintEvent(QPaintEvent *event) override
    {
        QLabel::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(palette().color(QPalette::Link), 1));
        const QRectF circle(contentsRect().left() + fontMetrics().horizontalAdvance(text()) + 5,
                            contentsRect().center().y() - 6, 12, 12);
        painter.drawEllipse(circle);
        auto symbolFont = font();
        symbolFont.setPixelSize(10);
        symbolFont.setBold(true);
        painter.setFont(symbolFont);
        painter.drawText(circle, Qt::AlignCenter, "i");
    }
};
inline void setInspectorHelp(QFormLayout *form, QWidget *field, const QString &hint)
{
    const auto tooltip = inspectorHint(hint);
    field->setToolTip(tooltip);
    field->setAccessibleDescription(hint);
    if (auto label = form->labelForField(field))
    {
        label->setToolTip(tooltip);
        label->setAccessibleDescription(hint);
    }
}
inline void addInspectorHelpRow(QFormLayout *form, const QString &caption, QWidget *field,
                                const QString &hint)
{
    form->addRow(new InspectorHelpLabel(caption, hint, field), field);
    setInspectorHelp(form, field, hint);
}
} // namespace bbmission
