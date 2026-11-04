#include "editor_window.h"
#include "player_spells.h"

namespace bbmission
{
void EditorWindow::editSpellAvailability()
{
    if (!map_ || !commitPropertyInputs() || !commitScriptInputs())
        return;
    QDialog dialog(this);
    dialog.setObjectName("spellAvailabilityDialog");
    dialog.setWindowTitle("Spell availability");
    auto layout = new QVBoxLayout(&dialog);
    auto hint = new QLabel(
        "Spell ring availability is shared by each player's wizards and priests. "
        "Computer-controlled casting follows separate AI rules. These flags do not change "
        "a unit's action or casting energy (Intelligence in Stats).");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto tabs = new QTabWidget;
    tabs->setObjectName("spellAvailabilityTabs");
    layout->addWidget(tabs);
    std::array<std::array<QCheckBox *, 14>, 5> checks{};
    for (int caster = 0; caster < 2; ++caster)
    {
        auto page = new QWidget;
        auto grid = new QGridLayout(page);
        grid->setHorizontalSpacing(18);
        grid->setVerticalSpacing(12);
        tabs->addTab(page, caster == 0 ? "Wizard" : "Priest");
        for (int id = 0; id < 5; ++id)
        {
            auto heading = new QLabel(id == 4 ? "Player 4\nNeutral" : QString("Player %1").arg(id));
            heading->setAlignment(Qt::AlignCenter);
            grid->addWidget(heading, 0, id + 1);
            const auto mask = map_->playerSettings(id).availableSpells.value_or(0);
            for (int row = 0; row < 7; ++row)
            {
                const int entry = caster * 7 + row;
                const auto &spell = playerSpells[size_t(entry)];
                if (id == 0)
                    grid->addWidget(new QLabel(QString::fromLatin1(spell.name)), row + 1, 0);
                auto check = new QCheckBox;
                check->setObjectName(QString("playerSpell%1_%2").arg(id).arg(spell.index));
                check->setChecked(mask & (quint32(1) << spell.index));
                check->setToolTip(QString("Player %1 · %2").arg(id).arg(spell.name));
                checks[size_t(id)][size_t(entry)] = check;
                grid->addWidget(check, row + 1, id + 1, Qt::AlignCenter);
            }
            auto bulk = new QWidget;
            auto buttons = new QHBoxLayout(bulk);
            buttons->setContentsMargins(0, 0, 0, 0);
            for (bool enabled : {true, false})
            {
                auto button = new QPushButton(enabled ? "All" : "None");
                button->setObjectName(
                    QString("spell%1%2_%3").arg(enabled ? "All" : "None").arg(id).arg(caster));
                buttons->addWidget(button);
                connect(button, &QPushButton::clicked, &dialog,
                        [checks, id, caster, enabled]
                        {
                            for (int row = 0; row < 7; ++row)
                                checks[size_t(id)][size_t(caster * 7 + row)]->setChecked(enabled);
                        });
            }
            grid->addWidget(bulk, 8, id + 1);
        }
        grid->setRowStretch(9, 1);
    }
    auto error = new QLabel;
    error->setWordWrap(true);
    error->setStyleSheet("color:#d94747");
    layout->addWidget(error);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog,
            [&]
            {
                std::array<quint32, 5> masks{};
                for (size_t id = 0; id < masks.size(); ++id)
                    for (size_t entry = 0; entry < playerSpells.size(); ++entry)
                        if (checks[id][entry]->isChecked())
                            masks[id] |= quint32(1) << playerSpells[entry].index;
                try
                {
                    document_.setSpellAvailability(masks);
                    dialog.accept();
                }
                catch (const std::exception &exception)
                {
                    error->setText(QString::fromUtf8(exception.what()));
                }
            });
    dialog.setMinimumWidth(780);
    dialog.exec();
}
} // namespace bbmission
