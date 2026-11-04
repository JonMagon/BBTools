#pragma once
#include "format.h"

namespace bbmission
{
struct WorldSettings
{
    QString title;
    quint32 tick = 0;
    int technology = 0;
    std::optional<int> diseaseChance;
    std::optional<int> briefingBackground; // No stored field before MIS 1.20.
};
// Native LoadScreenBackground leaves the image null for every byte above8.
// Use255 for newly authored "no image" while preserving other saved aliases.
inline constexpr int NoBriefingBackground = 255;
inline constexpr std::array<const char *, 9> briefingBackgroundFiles{
    "mission.mfb", "m1back.mfb", "m2back.mfb", "m3back.mfb", "m4back.mfb",
    "m5back.mfb",  "m7back.mfb", "m9back.mfb", "m11back.mfb"};

constexpr int seasonForTick(quint32 tick)
{
    return int(((tick >> 1) / 1440) & 3);
}
constexpr bool nightForTick(quint32 tick)
{
    return (tick >> 1) % 1440 >= 1120;
}
constexpr quint32 yearForTick(quint32 tick)
{
    return (tick >> 1) / 5760 + 1100;
}
} // namespace bbmission
