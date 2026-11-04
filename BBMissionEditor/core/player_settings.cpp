#include "native_map.h"
#include "player_spells.h"
#include "saved_players.h"
#include <cstring>
#include <stdexcept>

namespace bbmission
{
void NativeMap::setPlayerSpellAvailability(int id, quint32 mask)
{
    if (mask & ~playerSpellMask)
        throw std::runtime_error("Unknown spell availability index");
    auto player = savedPlayer(afterObjects, id);
    for (const auto &spell : playerSpells)
    {
        auto &value = player.spellEnabled[size_t(spell.index)];
        const bool enabled = (mask & (quint32(1) << spell.index)) != 0;
        if ((value != 0) != enabled)
            value = quint8(enabled);
    }
    replaceSavedPlayer(afterObjects, id, player);
}

PlayerSettings NativeMap::playerSettings(int id) const
{
    const auto player = savedPlayer(afterObjects, id);
    const QByteArray name(player.name.data(), player.name.size());
    const auto end = name.indexOf('\0');
    quint32 spells = 0;
    for (const auto &spell : playerSpells)
        if (player.spellEnabled[size_t(spell.index)])
            spells |= quint32(1) << spell.index;
    return {QString::fromLatin1(end < 0 ? name : name.first(end)),
            qFromLittleEndian(player.gold),
            player.color,
            qFromLittleEndian(player.humanControlled) != 0,
            int(qFromLittleEndian(player.banFlags) & 7),
            spells,
            int(qFromLittleEndian(player.specialFlags) & 15)};
}

void NativeMap::setPlayerSettings(int id, const PlayerSettings &settings)
{
    if (id < 0 || id > 3)
        throw std::runtime_error("Edit players 0–3; player 4 is neutral");
    if (settings.restrictions && (*settings.restrictions < 0 || *settings.restrictions > 7))
        throw std::runtime_error("Player restrictions must contain only the three known flags");
    if (settings.availableSpells && (*settings.availableSpells & ~playerSpellMask))
        throw std::runtime_error("Unknown spell availability index");
    if (settings.specialRules && (*settings.specialRules < 0 || *settings.specialRules > 15))
        throw std::runtime_error("Special rules must contain only the four known flags");
    auto player = savedPlayer(afterObjects, id);
    const auto previous = playerSettings(id);
    const auto name = settings.name.toLatin1();
    if (settings.name != previous.name &&
        (name.size() > 63 || name.contains('\0') || QString::fromLatin1(name) != settings.name))
        throw std::runtime_error("Player name must fit 63 Latin-1 characters without NUL bytes");
    if (settings.color < 0 || settings.color > 4)
        throw std::runtime_error("Player color must be 0–4");
    // PostLoadPlayersInit always forces player 0 to human control.
    if (id == 0 && !settings.humanControlled && previous.humanControlled)
        throw std::runtime_error("The original game always makes player 0 human-controlled");
    if (settings.name != previous.name)
    {
        std::memcpy(player.name.data(), name.constData(), size_t(name.size()));
        player.name[size_t(name.size())] = '\0';
    }
    player.gold = qToLittleEndian(settings.gold);
    player.color = quint8(settings.color);
    if (settings.humanControlled != previous.humanControlled)
        player.humanControlled = qToLittleEndian(qint32(settings.humanControlled));
    if (settings.restrictions)
        player.banFlags = qToLittleEndian((qFromLittleEndian(player.banFlags) & ~quint32(7)) |
                                          quint32(*settings.restrictions));
    if (settings.availableSpells)
        for (const auto &spell : playerSpells)
        {
            auto &value = player.spellEnabled[size_t(spell.index)];
            const bool enabled = (*settings.availableSpells & (quint32(1) << spell.index)) != 0;
            // Preserve noncanonical true bytes in existing missions until toggled.
            if ((value != 0) != enabled)
                value = quint8(enabled);
        }
    if (settings.specialRules)
        player.specialFlags =
            qToLittleEndian((qFromLittleEndian(player.specialFlags) & ~quint32(15)) |
                            quint32(*settings.specialRules));
    replaceSavedPlayer(afterObjects, id, player);
    if (settings.color != previous.color)
        for (auto &entry : objects)
            if (entry.present && qFromLittleEndian(entry.disk.inUse) && entry.disk.owner == id)
                entry.disk.playerColor = quint8(settings.color);
}
} // namespace bbmission
