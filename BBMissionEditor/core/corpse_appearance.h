#pragma once
#include "format.h"
#include <QtGlobal>
#include <array>

namespace bbmission
{
struct CorpseAppearance
{
    const char *label;
    quint8 activity;
    quint8 state;
    const char *sprite;
};
// MapObject::Draw4384b0: state selects the deceased type for activity27,
// and distinguishes wolf/wasp families for98/99. These are not unitType edits.
inline constexpr auto corpseAppearances = std::to_array<CorpseAppearance>({
    {"Skeleton", 37, 0, "skeleton.mfb"},
    {"Male peasant", 27, 1, "d_male.mfb"},
    {"Female peasant", 27, 2, "d_fema.mfb"},
    {"Priest", 27, 3, "d_prie.mfb"},
    {"Builder", 27, 4, "d_buil.mfb"},
    {"Taxman", 27, 5, "d_taxm.mfb"},
    {"Guard", 27, 6, "d_pike.mfb"},
    {"Footman", 27, 7, "d_foot.mfb"},
    {"Knight", 27, 8, "d_knig.mfb"},
    {"Wizard", 27, 9, "d_wiza.mfb"},
    {"Old man", 27, 11, "d_oldm.mfb"},
    {"Old woman", 27, 12, "d_oldw.mfb"},
    {"Boy", 27, 13, "d_kidm.mfb"},
    {"Girl", 27, 14, "d_kidf.mfb"},
    {"Cavalier", 27, 16, "d_cava.mfb"},
    {"Archer", 27, 19, "d_arch.mfb"},
    {"Minstrel", 27, 20, "d_jest.mfb"},
    {"Groom", 27, 32, "d_groom.mfb"},
    {"Bride", 27, 33, "d_bride.mfb"},
    {"Murder remains", 28, 0, "murd_wst.mfb"},
    {"Zombie", 29, 0, "zombdead.mfb"},
    {"Butchered cow remains", 30, 0, "cowchopm.mfb"},
    {"Exploding cow", 31, 0, "cowplode.mfb"},
    {"Pikeman death", 33, 0, "pikedie.mfb"},
    {"Footman death", 34, 0, "footdie.mfb"},
    {"Flag bearer death", 35, 0, "flagdie.mfb"},
    {"Wizard death", 36, 0, "wizadie.mfb"},
    {"Wolf", 98, 23, "wolfdead.mfb"},
    {"Dark wolf", 98, 29, "darkdead.mfb"},
    {"Wasp", 99, 24, "waspdead.mfb"},
    {"Blood wasp", 99, 28, "bloodead.mfb"},
    {"Bat / demon", 104, 0, "deadbat.mfb"},
    {"Giant", 105, 0, "giandead.mfb"},
    {"Ogre", 113, 0, "ogredead.mfb"},
    {"Vampire death", 114, 0, "vampdead.mfb"},
    {"Cow slaughter", 118, 0, "cowkill.mfb"},
    {"Cow natural death", 119, 0, "cowdie.mfb"},
});
inline const CorpseAppearance *corpseAppearance(int activity, int state)
{
    for (const auto &appearance : corpseAppearances)
        if (appearance.activity == activity && appearance.state == state)
            return &appearance;
    return nullptr;
}
inline int corpseAppearanceIndex(int activity, int state)
{
    const auto appearance = corpseAppearance(activity, state);
    return appearance ? int(appearance - corpseAppearances.data()) : -1;
}
QString corpseAppearanceEditError(const bb::MapObjectDisk &object);
void changeCorpseAppearance(bb::MapObjectDisk &object, int appearance);
inline const char *corpseSprite(int activity, int state)
{
    if (activity == 27 && !corpseAppearance(activity, state))
        return "d_male.mfb";
    if (activity == 98)
        return state == 23 ? "wolfdead.mfb" : "darkdead.mfb";
    if (activity == 99)
        return state == 24 ? "waspdead.mfb" : "bloodead.mfb";
    for (const auto &appearance : corpseAppearances)
        if (appearance.activity == activity && (activity != 27 || appearance.state == state))
            return appearance.sprite;
    return nullptr;
}
} // namespace bbmission
