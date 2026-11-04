#include "editor.h"
#include "editor_support.h"
#include "object_references.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
QWidget *fieldLabel(QFormLayout *layout, QWidget *field)
{
    if (auto label = layout->labelForField(field))
        return label;
    return layout->labelForField(field->parentWidget());
}
} // namespace

namespace bb
{
using namespace detail;

void RecordButton::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    // Proxy widgets can retain keyboard focus on a previously clicked row while
    // a reference opens another record. The open form and navigation pulse are
    // the record indicators; a focus frame would point at an unrelated record.
    QStyleOptionButton option;
    initStyleOption(&option);
    option.state &= ~QStyle::State_HasFocus;
    QStylePainter buttonPainter(this);
    buttonPainter.drawControl(QStyle::CE_PushButton, option);
    buttonPainter.end();
    if (navigationPulse_ <= 0)
        return;
    QPainter painter(this);
    // Brighten the complete native rendering. Screen preserves the lettering
    // and its exact style-sheet padding instead of repainting a shifted label.
    painter.setCompositionMode(QPainter::CompositionMode_Screen);
    painter.fillRect(rect().adjusted(2, 2, -2, -2),
                     QColor(255, 0, 170, qRound(170 * navigationPulse_)));
    painter.setPen(QPen(QColor(255, 145, 225, qRound(245 * navigationPulse_)), 2));
    painter.drawRect(rect().adjusted(1, 1, -1, -1));
}
void RecordButton::stopNavigationPulse()
{
    if (navigationAnimation_)
        navigationAnimation_->stop();
    navigationPulse_ = 0;
    update();
}
void RecordButton::pulseNavigation()
{
    stopNavigationPulse();
    if (!navigationAnimation_)
    {
        navigationAnimation_ = new QVariantAnimation(this);
        QObject::connect(navigationAnimation_, &QVariantAnimation::valueChanged, this,
                         [this](const QVariant &value)
                         {
                             navigationPulse_ = value.toReal();
                             update();
                         });
    }
    navigationAnimation_->setDuration(2600);
    navigationAnimation_->setKeyValueAt(0, 0.0);
    navigationAnimation_->setKeyValueAt(.15, 1.0);
    navigationAnimation_->setKeyValueAt(.5, 1.0);
    navigationAnimation_->setKeyValueAt(1, 0.0);
    navigationAnimation_->setEasingCurve(QEasingCurve::InOutSine);
    navigationAnimation_->start();
}

Node::Node(Editor *editor, int chain, int id)
    : QGraphicsRectItem(0, 0, 390, 180), owner(editor), chainId(chain), block(id)
{
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
    setBrush(QColor(block == 31 ? "#3b3045" : "#24333e"));
    setPen(QPen(QColor(owner->mission().chains[chainId].current == block ? "#70dfb4" : "#607482"),
                owner->mission().chains[chainId].current == block ? 3 : 1));
    setCursor(Qt::ArrowCursor);
    title = new QGraphicsSimpleTextItem(
        QString("BLOCK %1").arg(block) + (block == 31 ? "  BACKGROUND" : "") +
            (owner->mission().chains[chainId].current == block ? "  • FILE CURRENT" : ""),
        this);
    title->setBrush(QColor("#b9f4df"));
    title->setPos(16, 12);
    title->setAcceptedMouseButtons(Qt::NoButton);
    input = new QGraphicsEllipseItem(-5, 17, 10, 10, this);
    input->setZValue(4);
    input->setBrush(QColor("#24333e"));
    input->setPen(QPen(QColor("#9db1c2"), 1.5));
    input->setAcceptedMouseButtons(Qt::NoButton);
    panel = new QWidget;
    panel->setFixedWidth(370);
    panel->setStyleSheet(nodeStyleSheet());
    layout = new QVBoxLayout(panel);
    layout->setContentsMargins(8, 5, 8, 8);
    layout->setSpacing(6);
    proxy = new QGraphicsProxyWidget(this);
    proxy->setWidget(panel);
    proxy->setPos(10, 40);
    QObject::connect(proxy, &QGraphicsProxyWidget::geometryChanged, proxy,
                     [this]
                     {
                         if (ready && !resizing)
                         {
                             resizeCard();
                         }
                     });
    populate();
    ready = true;
}

Block &Node::data() const
{
    return owner->mission().chains[chainId].blocks[block];
}

void Node::populate()
{
    for (int k = 0; k < 2; ++k)
    {
        auto header = new QHBoxLayout;
        auto label = new QLabel(QString(k ? "CONDITIONS / TRANSITIONS  (%1)" : "COMMANDS  (%1)")
                                    .arg(k ? data().events.size() : data().commands.size()));
        sectionLabels[k] = label;
        label->setStyleSheet(k ? "color:#edbd83;font-weight:bold;"
                               : "color:#85c9e8;font-weight:bold;");
        header->addWidget(label);
        header->addStretch();
        auto add = new QPushButton("+");
        add->setObjectName(k ? "addCondition" : "addCommand");
        add->setFixedWidth(28);
        header->addWidget(add);
        layout->addLayout(header);
        QObject::connect(add, &QPushButton::clicked, owner,
                         [this, k]
                         {
                             int id = block;
                             owner->edit(
                                 k ? "Add condition" : "Add command",
                                 [&]
                                 {
                                     auto &b = owner->mission().chains[chainId].blocks[id];
                                     if (k)
                                     {
                                         Event e;
                                         e.destination.reset();
                                         b.events.push_back(e);
                                     }
                                     else
                                     {
                                         b.commands.push_back(newCommand(13, quint8(chainId)));
                                     }
                                 },
                                 false);
                         });
        auto rowsWidget = new QWidget;
        auto rowsLayout = new QVBoxLayout(rowsWidget);
        rowsLayout->setContentsMargins(0, 0, 0, 8);
        rowsLayout->setSpacing(5);
        layout->addWidget(rowsWidget);
        rowLayouts[k] = rowsLayout;
        auto empty = new QLabel(k ? "No conditional transitions" : "No commands");
        empty->setStyleSheet("color:#8fa3b1;padding:6px;");
        emptyLabels[k] = empty;
        rowsLayout->addWidget(empty);
    }
    syncRows();
}

bool Node::syncRows()
{
    bool changed = false;
    if (index >= 0 &&
        (kind == 0 ? index >= int(data().commands.size()) : index >= int(data().events.size())))
    {
        index = -1;
        kind = -1;
        buildForm();
    }
    for (int k = 0; k < 2; ++k)
    {
        auto &rows = k ? eventRows : commandRows;
        const int count = int(k ? data().events.size() : data().commands.size());
        changed |= int(rows.size()) != count;
        while (int(rows.size()) > count)
        {
            delete rows.back();
            rows.pop_back();
        }
        while (int(rows.size()) < count)
        {
            const int i = int(rows.size());
            auto row = new RecordButton;
            row->setCursor(Qt::ArrowCursor);
            row->setContextMenuPolicy(Qt::CustomContextMenu);
            row->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            rowLayouts[k]->addWidget(row);
            rows.push_back(row);
            QObject::connect(row, &QPushButton::clicked, owner, [this, k, i] { openRecord(k, i); });
            QObject::connect(row, &QWidget::customContextMenuRequested, owner,
                             [this, row, k, i](QPoint point)
                             { owner->recordMenu(chainId, block, k, i, row->mapToGlobal(point)); });
        }
        emptyLabels[k]->setVisible(count == 0);
        sectionLabels[k]->setText(
            QString(k ? "CONDITIONS / TRANSITIONS  (%1)" : "COMMANDS  (%1)").arg(count));
    }
    refreshLabels();
    resizeCard();
    return changed;
}

QVector<int> Node::referencedMapSlots() const
{
    if (index < 0)
        return {};
    auto targets = kind == 0 && index < int(data().commands.size())
                       ? bbmission::commandObjectSlots(data().commands[index])
                   : kind == 1 && index < int(data().events.size())
                       ? bbmission::eventObjectSlots(data().events[index])
                       : QVector<int>{};
    targets.removeIf([](int slot) { return slot <= 0; });
    return targets;
}

std::optional<QPoint> Node::referencedTile() const
{
    if (index < 0)
        return {};
    if (kind == 1 && index < int(data().events.size()))
    {
        const auto &event = data().events[index];
        if (event.type == 7)
            return QPoint(event.args[1], event.args[2]);
    }
    if (kind == 0 && index < int(data().commands.size()))
        return std::visit(
            [](const auto &payload) -> std::optional<QPoint>
            {
                if constexpr (requires {
                                  payload.x;
                                  payload.y;
                              })
                    return QPoint(payload.x, payload.y);
                return {};
            },
            data().commands[index].payload);
    return {};
}

void Node::refreshLabels()
{
    for (int k = 0; k < 2; ++k)
    {
        auto &rows = k ? eventRows : commandRows;
        for (int i = 0; i < int(rows.size()); ++i)
        {
            QString label, prefix;
            if (k)
            {
                auto &e = data().events[i];
                prefix = QString("Event %1  →  %2").arg(i + 1).arg(eventDestinationLabel(e)) +
                         (e.enabled ? "" : " · DISABLED");
                label = owner->catalog.eventLabel(owner->mission(), e);
            }
            else
            {
                auto &c = data().commands[i];
                prefix = QString("Command %1  ·  +%2 ticks").arg(i + 1).arg(c.delay);
                label = owner->catalog.commandLabel(owner->mission(), c);
            }
            auto lines = wrapRecordText(label);
            bool active = (kind == k && index == i);
            rows[i]->setStyleSheet(
                QString("QPushButton {text-align:left;padding:8px;background:%1;"
                        "border:2px solid transparent;} "
                        "QPushButton:hover {background:#466479;border-color:transparent;} "
                        "QPushButton:pressed {background:#182b39;border-color:transparent;} "
                        "QPushButton:focus {border-color:transparent;}")
                    .arg(active ? "#3b5668"
                         : k    ? "#322c38"
                                : "#1b2b36"));
            rows[i]->setProperty("activeScriptRecord", active);
            rows[i]->setText(prefix + "\n" + lines.join('\n'));
            rows[i]->setToolTip(
                label + "\n\nRight-click to move this record earlier or later." +
                (k ? QString{} : " Commands execute by delay; row order breaks ties."));
            rows[i]->ensurePolished();
        }
    }
    if (summary && index >= 0)
    {
        if (kind == 0)
        {
            auto &c = data().commands[index];
            summary->setText(owner->catalog.commandLabel(owner->mission(), c));
            summary->setToolTip(owner->catalog.explanation(owner->mission(), c));
            if (std::holds_alternative<Property>(c.payload))
            {
                if (auto value = form->findChild<QWidget *>("Value"))
                {
                    auto tooltip = owner->catalog.explanation(owner->mission(), c);
                    if (tooltip.isEmpty())
                    {
                        tooltip = owner->catalog.root["commandFieldExplanations"]
                                      .toObject()["19"]
                                      .toObject()["Value"]
                                      .toString();
                    }
                    value->setToolTip(tooltip);
                    for (auto fields : form->findChildren<QFormLayout *>())
                    {
                        if (auto label = fieldLabel(fields, value))
                        {
                            label->setToolTip(tooltip);
                        }
                    }
                }
            }
        }
        else
        {
            auto &e = data().events[index];
            summary->setText(owner->catalog.eventLabel(owner->mission(), e));
            summary->setToolTip(owner->catalog.eventExplanation(e));
        }
    }
    if (form)
        if (auto reveal = form->findChild<QPushButton *>("showOnMap"))
        {
            const bool hasObject = !referencedMapSlots().isEmpty();
            reveal->setVisible(hasObject);
            reveal->setEnabled(hasObject);
            reveal->setToolTip("Locate a referenced object on the map.");
        }
    resizeCard();
}

void Node::openRecord(int k, int i)
{
    kind = k;
    index = i;
    refreshLabels();
    owner->scene->clearSelection();
    setSelected(true);
    owner->queueForm(this);
}

void Node::closeForm()
{
    if (owner->cancelObjectPickOverride)
        owner->cancelObjectPickOverride();
    if (form)
    {
        auto old = form;
        form = nullptr;
        summary = nullptr;
        old->blockSignals(true);
        for (auto child : old->findChildren<QWidget *>())
        {
            child->blockSignals(true);
        }
        layout->removeWidget(old);
        old->hide();
        old->deleteLater();
    }
    kind = -1;
    index = -1;
    refreshLabels();
}

void Node::buildForm()
{
    if (owner->cancelObjectPickOverride)
        owner->cancelObjectPickOverride();
    int k = kind, i = index;
    if (form)
    {
        auto old = form;
        form = nullptr;
        summary = nullptr;
        for (auto child : old->findChildren<QWidget *>())
        {
            child->blockSignals(true);
        }
        layout->removeWidget(old);
        old->hide();
        old->deleteLater();
    }
    kind = k;
    index = i;
    if (index < 0 ||
        (kind == 0 ? index >= int(data().commands.size()) : index >= int(data().events.size())))
    {
        return;
    }
    form = new QWidget;
    const int recordType = k == 0 ? data().commands[i].type : data().events[i].type;
    const auto payloadType = k == 0 ? data().commands[i].payload.index() : size_t(0);
    std::optional<QPair<qint32, quint8>> propertyContext;
    std::optional<qint32> soundMode;
    if (k == 0)
    {
        const auto &payload = data().commands[i].payload;
        if (const auto property = std::get_if<Property>(&payload))
            propertyContext = qMakePair(property->object, property->property);
        if (const auto sound = std::get_if<Sound>(&payload))
            soundMode = sound->speech;
    }
    const auto currentForm = [this, live = QPointer<QWidget>(form), k, i, recordType, payloadType,
                              propertyContext, soundMode]
    {
        if (!live || form != live || kind != k || index != i)
            return false;
        if (k == 0)
        {
            if (i >= int(data().commands.size()))
                return false;
            const auto &command = data().commands[i];
            if (command.type != recordType || command.payload.index() != payloadType)
                return false;
            if (propertyContext)
            {
                const auto property = std::get_if<Property>(&command.payload);
                if (!property ||
                    qMakePair(property->object, property->property) != *propertyContext)
                    return false;
            }
            if (soundMode)
            {
                const auto sound = std::get_if<Sound>(&command.payload);
                if (!sound || sound->speech != *soundMode)
                    return false;
            }
            return true;
        }
        return i < int(data().events.size()) && data().events[i].type == recordType;
    };
    auto outer = new QVBoxLayout(form);
    outer->setContentsMargins(0, 8, 0, 0);
    auto bar = new QHBoxLayout;
    bar->addWidget(
        new QLabel(QString(kind ? "EVENT %1 PROPERTIES" : "COMMAND %1 PROPERTIES").arg(index + 1)),
        1);
    auto remove = new QPushButton("Remove"), done = new QPushButton("Done");
    if (owner->revealObjectOverride)
    {
        auto reveal = new QPushButton("Show on map");
        reveal->setObjectName("showOnMap");
        bar->addWidget(reveal);
        QObject::connect(
            reveal, &QPushButton::clicked, owner,
            [this, reveal, currentForm]
            {
                if (!currentForm() || !owner->commitInputs() || !currentForm())
                    return;
                const auto targets = referencedMapSlots();
                if (targets.isEmpty())
                    return;
                if (targets.size() == 1)
                {
                    owner->revealObjectOverride(targets.front());
                    return;
                }
                QMenu menu(owner);
                for (int slot : targets)
                {
                    auto action = menu.addAction(owner->catalog.objectName(owner->mission(), slot));
                    action->setData(slot);
                }
                auto action = menu.exec(reveal->mapToGlobal(QPoint(0, reveal->height())));
                if (action && currentForm() && owner->revealObjectOverride)
                    owner->revealObjectOverride(action->data().toInt());
            });
    }
    const bool hasTile = referencedTile().has_value();
    if (hasTile && owner->revealTileOverride)
    {
        auto show = new QPushButton("Show tile");
        show->setObjectName("showScriptTile");
        bar->addWidget(show);
        QObject::connect(show, &QPushButton::clicked, owner,
                         [this, currentForm]
                         {
                             if (!currentForm() || !owner->commitInputs() || !currentForm())
                                 return;
                             if (auto tile = referencedTile())
                                 owner->revealTileOverride(*tile);
                         });
    }
    if (hasTile && owner->pickTileOverride)
    {
        auto pick = new QPushButton("Pick tile");
        pick->setObjectName("pickScriptTile");
        bar->addWidget(pick);
        QObject::connect(pick, &QPushButton::clicked, owner,
                         [this, currentForm]
                         {
                             if (!currentForm())
                                 return;
                             const int chain = chainId, b = block, k = kind, i = index;
                             auto editor = owner;
                             editor->pickTileOverride(
                                 form,
                                 [editor, chain, b, k, i, currentForm](QPoint tile)
                                 {
                                     if (!currentForm())
                                         return;
                                     editor->edit("Pick script tile",
                                                  [&]
                                                  {
                                                      auto &data =
                                                          editor->mission().chains[chain].blocks[b];
                                                      if (k == 1)
                                                      {
                                                          data.events[i].args[1] = tile.x();
                                                          data.events[i].args[2] = tile.y();
                                                      }
                                                      else
                                                          std::visit(
                                                              [&](auto &payload)
                                                              {
                                                                  if constexpr (requires {
                                                                                    payload.x;
                                                                                    payload.y;
                                                                                })
                                                                  {
                                                                      payload.x = quint8(tile.x());
                                                                      payload.y = quint8(tile.y());
                                                                  }
                                                              },
                                                              data.commands[i].payload);
                                                  });
                                     if (auto node = editor->nodes[chain * BlockCount + b])
                                         editor->queueForm(node);
                                 });
                         });
    }
    bar->addWidget(remove);
    bar->addWidget(done);
    outer->addLayout(bar);
    auto fields = new QFormLayout;
    fields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    outer->addLayout(fields);
    summary = new QLabel;
    summary->setWordWrap(true);
    summary->setMinimumWidth(340);
    outer->addWidget(summary);
    layout->addWidget(form);
    QObject::connect(done, &QPushButton::clicked, owner,
                     [this, currentForm]
                     {
                         if (currentForm())
                             closeForm();
                     });
    QObject::connect(remove, &QPushButton::clicked, owner,
                     [this, currentForm]
                     {
                         if (!currentForm())
                             return;
                         int b = block, k = kind, i = index;
                         owner->edit(
                             "Remove record",
                             [&]
                             {
                                 auto &data = owner->mission().chains[chainId].blocks[b];
                                 if (k)
                                 {
                                     data.events.erase(data.events.begin() + i);
                                 }
                                 else
                                 {
                                     data.commands.erase(data.commands.begin() + i);
                                 }
                             },
                             true);
                     });
    auto types = owner->catalog.choices(kind ? "events" : "commands");
    int type = kind ? data().events[index].type : data().commands[index].type;
    auto typeChoice = new Choice(types, type, 0, kind ? 255 : 65535, true);
    typeChoice->setObjectName("Type");
    fields->addRow("Type", typeChoice);
    QObject::connect(typeChoice, &Choice::chosen, owner,
                     [this, currentForm](qint64 value)
                     {
                         if (!currentForm())
                             return;
                         owner->edit("Change record type",
                                     [&]
                                     {
                                         if (kind)
                                         {
                                             auto &e = data().events[index];
                                             e.type = quint8(value);
                                             e.args = {};
                                         }
                                         else
                                         {
                                             auto &c = data().commands[index];
                                             auto fresh = newCommand(quint16(value), c.player);
                                             fresh.delay = c.delay;
                                             fresh.active = c.active;
                                             c = fresh;
                                         }
                                     });
                         owner->queueForm(this);
                     });
    auto numeric = [&](QString name, qint64 value, qint64 low, qint64 high, Choices choices,
                       bool fixed, std::function<void(qint64)> callback, bool objectSlot = false)
    {
        const auto guarded = [currentForm, callback](qint64 v)
        {
            if (currentForm())
                callback(v);
        };
        QWidget *widget = nullptr;
        if (!choices.isEmpty() || objectSlot)
        {
            auto choice = new Choice(choices, value, low, high, fixed);
            if (name == "Texture")
            {
                choice->setIconSize(QSize(48, 24));
                for (int i = 0; i < choice->count(); ++i)
                {
                    choice->setItemIcon(
                        i, owner->catalog.textureIcons.value(choice->itemData(i).toInt()));
                }
            }
            QObject::connect(choice, &Choice::chosen, owner, guarded);
            widget = choice;
        }
        else
        {
            widget = new IntegerEdit(value, low, high, guarded);
        }
        widget->setObjectName(name);
        if (kind == 0 && name == "Delay ticks")
        {
            widget->setToolTip("Scheduled time in game ticks since this block was entered, not a "
                               "delay after the preceding command.");
        }
        else if (kind == 0 && name == "Packet player")
        {
            widget->setToolTip(
                "Player stored in this command. This can differ from the player of the script "
                "chain. Some commands use a separate recipient or act globally.");
        }
        QWidget *row = widget;
        if (objectSlot && owner->pickObjectOverride)
        {
            auto choice = qobject_cast<Choice *>(widget);
            if (choice)
            {
                row = new QWidget;
                auto line = new QHBoxLayout(row);
                line->setContentsMargins(0, 0, 0, 0);
                line->addWidget(widget, 1);
                auto pick = new QPushButton("Pick from map");
                pick->setObjectName("pickMapObject:" + name);
                line->addWidget(pick);
                QObject::connect(pick, &QPushButton::clicked, owner,
                                 [this, choice, currentForm]
                                 {
                                     if (currentForm())
                                         owner->pickObjectOverride(choice);
                                 });
            }
        }
        fields->addRow(name, row);
        if (auto label = fieldLabel(fields, widget))
        {
            label->setToolTip(widget->toolTip());
        }
        return widget;
    };
    if (kind == 0)
    {
        auto &c = data().commands[index];
        numeric(
            "Delay ticks", c.delay, 0, UINT32_MAX, {}, false, [this](qint64 v)
            { owner->edit("Command delay", [&] { data().commands[index].delay = quint32(v); }); });
        numeric(
            "Packet player", c.player, 0, 4, playerChoices(), true, [this](qint64 v)
            { owner->edit("Packet player", [&] { data().commands[index].player = quint8(v); }); });
        for (auto f : owner->catalog.fields(owner->mission(), c))
        {
            auto widget = numeric(
                f.name, f.value, f.low, f.high, f.choices, f.fixed,
                [this, f](qint64 v)
                {
                    owner->edit(f.name, [&] { f.set(data().commands[index], v); });
                    if (f.rebuild)
                    {
                        owner->queueForm(this);
                    }
                },
                f.objectSlot);
            auto tooltip = owner->catalog.root["commandFieldExplanations"]
                               .toObject()[QString::number(c.type)]
                               .toObject()[f.name]
                               .toString();
            if (std::holds_alternative<Property>(c.payload) && f.name == "Value")
            {
                const auto detail = owner->catalog.explanation(owner->mission(), c);
                if (!detail.isEmpty())
                {
                    tooltip = detail;
                }
            }
            widget->setToolTip(tooltip);
            if (auto label = fieldLabel(fields, widget))
            {
                label->setToolTip(tooltip);
            }
        }
        auto textField = [&](QString label, QByteArray bytes,
                             std::function<void(Command &, QByteArray)> setter,
                             int maxLength = 65000)
        {
            const auto original = decodeNullTerminatedText(bytes);
            auto field = new QLineEdit;
            // Opening a legacy, non-terminated field must not truncate it or
            // turn a focus change into an unintended text edit.
            field->setMaxLength(qMax(maxLength, int(original.size())));
            field->setText(original);
            field->setObjectName("Text");
            const auto tooltip = owner->catalog.root["commandFieldExplanations"]
                                     .toObject()[QString::number(c.type)]
                                     .toObject()[label]
                                     .toString();
            field->setToolTip(tooltip);
            fields->addRow(label, field);
            if (auto caption = fields->labelForField(field))
            {
                caption->setToolTip(tooltip);
            }
            QObject::connect(
                field, &QLineEdit::editingFinished, owner,
                [this, field, setter, currentForm, maxLength]
                {
                    if (!currentForm())
                        return;
                    const auto current = std::visit(
                        [](const auto &payload) -> QString
                        {
                            using T = std::decay_t<decltype(payload)>;
                            if constexpr (std::is_same_v<T, Sound>)
                                return decodeNullTerminatedText(payload.sample);
                            else if constexpr (std::is_same_v<T, Rename> ||
                                               std::is_same_v<T, Letter>)
                                return decodeNullTerminatedText(payload.text);
                            else
                                return {};
                        },
                        data().commands[index].payload);
                    if (field->text() == current)
                    {
                        field->setProperty("invalid", false);
                        field->setStyleSheet("");
                        return;
                    }
                    if (field->text().size() > maxLength || field->text().contains(QChar(0)) ||
                        field->text() != QString::fromLatin1(field->text().toLatin1()))
                    {
                        field->setProperty("invalid", true);
                        field->setStyleSheet("border:1px solid #ef7777;");
                        return;
                    }
                    field->setProperty("invalid", false);
                    field->setStyleSheet("");
                    owner->edit("Text",
                                [&] { setter(data().commands[index], field->text().toLatin1()); });
                });
        };
        if (auto p = std::get_if<Letter>(&c.payload))
        {
            textField("Text / reference", p->text,
                      [](Command &c, QByteArray b)
                      {
                          auto &p = std::get<Letter>(c.payload);
                          if (decodeNullTerminatedText(p.text) != decodeNullTerminatedText(b))
                          {
                              p.text = b + '\0';
                          }
                      });
        }
        if (auto p = std::get_if<Rename>(&c.payload))
        {
            textField(
                "Village name", p->text,
                [](Command &c, QByteArray b)
                {
                    auto &p = std::get<Rename>(c.payload);
                    if (decodeNullTerminatedText(p.text) != decodeNullTerminatedText(b))
                    {
                        p.text = b + '\0';
                    }
                },
                31);
        }
        if (auto p = std::get_if<Sound>(&c.payload); p && p->speech)
        {
            textField(
                "Sample name", p->sample,
                [](Command &c, QByteArray b)
                {
                    auto &p = std::get<Sound>(c.payload);
                    if (decodeNullTerminatedText(p.sample) != decodeNullTerminatedText(b))
                    {
                        p.sample = (b + '\0').leftJustified(16, '\0', true);
                    }
                },
                15);
        }
        if (auto p = std::get_if<Selection>(&c.payload))
        {
            QStringList ids;
            for (auto id : p->objects)
            {
                ids << QString::number(id);
            }
            auto field = new QLineEdit(ids.join(", "));
            field->setObjectName("Selection");
            field->setToolTip(owner->catalog.root["commandFieldExplanations"]
                                  .toObject()["7"]
                                  .toObject()["Selection"]
                                  .toString());
            fields->addRow("Selected object targets", field);
            fields->labelForField(field)->setToolTip(field->toolTip());
            QObject::connect(
                field, &QLineEdit::editingFinished, owner,
                [this, field, currentForm]
                {
                    if (!currentForm())
                        return;
                    std::vector<qint32> ids;
                    bool valid = true;
                    for (auto part : field->text().split(','))
                    {
                        if (part.trimmed().isEmpty())
                        {
                            continue;
                        }
                        bool ok = false;
                        auto id = part.trimmed().toInt(&ok, 0);
                        if (!ok || id < 0 || id >= ScriptObjectSlotCount)
                        {
                            valid = false;
                        }
                        ids.push_back(id);
                    }
                    const auto &stored =
                        std::get<Selection>(data().commands[index].payload).objects;
                    const bool unchanged = ids == stored;
                    valid = valid && (ids.size() <= MaxScriptSelection || unchanged);
                    field->setProperty("invalid", !valid);
                    field->setStyleSheet(valid ? "" : "border:1px solid #ef7777;");
                    if (valid && !unchanged)
                    {
                        owner->edit(
                            "Selection",
                            [&]
                            {
                                std::get<Selection>(data().commands[index].payload).objects = ids;
                                data().commands[index].trailing.clear();
                            });
                    }
                });
        }
    }
    else
    {
        auto &e = data().events[index];
        auto enabled = new QCheckBox;
        enabled->setChecked(e.enabled);
        fields->addRow("Enabled", enabled);
        QObject::connect(enabled, &QCheckBox::toggled, owner,
                         [this, currentForm](bool v)
                         {
                             if (currentForm())
                                 owner->edit("Event enabled",
                                             [&] { data().events[index].enabled = v; });
                         });
        auto names =
            owner->catalog.root["eventFields"].toObject()[QString::number(e.type)].toArray();
        if (names.isEmpty())
        {
            names = {"Argument 0", "Argument 1", "Argument 2"};
        }
        for (int a = 0; a < names.size(); ++a)
        {
            auto name = names[a].toString();
            Choices choices;
            bool fixed = false;
            if (name.contains("slot", Qt::CaseInsensitive))
            {
                choices = owner->catalog.objectChoices(owner->mission());
            }
            else if (name.contains("class", Qt::CaseInsensitive) || name.contains("held item"))
            {
                choices = owner->catalog.classes();
            }
            else if (name.contains("Player", Qt::CaseInsensitive))
            {
                choices = playerChoices();
                fixed = true;
            }
            else if (name == "Unit type")
            {
                choices = owner->catalog.unitChoices();
            }
            if (e.type == 11 && a == 0)
            {
                choices = owner->catalog.flagChoices();
                fixed = true;
            }
            if (e.type == 11 && a == 1)
            {
                choices = {{0, "Zero"}, {1, "Nonzero"}};
                if (e.args[a] != 0 && e.args[a] != 1)
                {
                    choices[e.args[a]] = QString("Nonzero (stored value %1)").arg(e.args[a]);
                }
                fixed = true;
            }
            const bool objectSlot = bbmission::eventObjectArgument(e.type, a);
            auto widget = numeric(
                name, e.args[a], objectSlot ? 0 : INT32_MIN,
                objectSlot ? ScriptObjectSlotCount - 1 : INT32_MAX, choices, fixed,
                [this, a](qint64 v)
                {
                    owner->edit("Condition argument",
                                [&] { data().events[index].args[a] = qint32(v); });
                },
                objectSlot);
            const auto explanations = owner->catalog.root["eventFieldExplanations"]
                                          .toObject()[QString::number(e.type)]
                                          .toArray();
            const auto tooltip =
                a < explanations.size() ? explanations.at(a).toString() : QString{};
            widget->setToolTip(tooltip);
            if (auto label = fieldLabel(fields, widget))
            {
                label->setToolTip(tooltip);
            }
        }
    }
    refreshLabels();
    resizeCard();
}

void Node::resizeCard()
{
    if (resizing)
    {
        return;
    }
    resizing = true;
    auto height = rect().height();
    panel->ensurePolished();
    for (auto child : panel->findChildren<QWidget *>())
    {
        child->ensurePolished();
    }
    panel->layout()->invalidate();
    panel->layout()->activate();
    panel->adjustSize();
    panel->resize(370, panel->sizeHint().height());
    proxy->resize(panel->size());
    setRect(0, 0, 390, panel->height() + 52);
    resizing = false;
    if (ready && rect().height() > height + .5)
    {
        owner->makeRoom(this);
    }
    owner->updateEdges();
}

QPointF Node::eventPort(int i) const
{
    if (i < 0 || i >= int(eventRows.size()))
    {
        return mapToScene(QPointF(390, 80));
    }
    auto row = eventRows[i];
    auto point = row->mapTo(panel, QPoint(row->width(), row->height() / 2));
    return mapToScene(QPointF(390, 40 + point.y()));
}

QVariant Node::itemChange(GraphicsItemChange c, const QVariant &value)
{
    auto result = QGraphicsRectItem::itemChange(c, value);
    if (c == ItemSelectedHasChanged)
    {
        setZValue(value.toBool() ? 2 : 0);
    }
    if (c == ItemPositionHasChanged && ready)
    {
        owner->remember(this);
        owner->updateEdges();
    }
    return result;
}

void Node::paint(QPainter *p, const QStyleOptionGraphicsItem *o, QWidget *w)
{
    auto option = *o;
    option.state &= ~QStyle::State_Selected;
    QGraphicsRectItem::paint(p, &option, w);
    if (isSelected())
    {
        QPen pen(QColor("#b9d3e3"), 1, Qt::DashLine);
        p->setPen(pen);
        p->setBrush(Qt::NoBrush);
        p->drawRect(rect().adjusted(-2, -2, 2, 2));
    }
}

} // namespace bb
