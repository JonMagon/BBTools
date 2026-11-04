#pragma once
#include <QtGlobal>
#include <array>

namespace bbmission
{
struct PlayerSpell
{
    int index;
    const char *name;
};
// SpellRing::OnClick (0x41b710). These are availability-table indices,
// distinct from the spell IDs stored in script commands and unit actions.
inline constexpr std::array<PlayerSpell, 14> playerSpells{{{0, "Fireball"},
                                                           {1, "Lightning"},
                                                           {2, "See"},
                                                           {3, "Teleport"},
                                                           {4, "Summon zombie"},
                                                           {5, "Fear"},
                                                           {6, "Detect traps"},
                                                           {16, "Mass heal"},
                                                           {17, "Quench fire"},
                                                           {18, "Protect"},
                                                           {19, "Fast food"},
                                                           {20, "Cause plague"},
                                                           {21, "Cure plague"},
                                                           {22, "Bless"}}};
inline constexpr quint32 playerSpellMask = 0x007f007f;
} // namespace bbmission
