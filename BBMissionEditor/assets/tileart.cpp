#include "tileart.hpp"

namespace bbmission::assets
{

TileRef tileSprite(uint8_t tex, int season)
{
    const bool winter = season == 3;
    int t = tex;
    if (t >= 234 && t <= 250)
    {
        t -= 119; // 234..250 -> 115..131
    }
    if (t >= 98 && t < 114)
    {
        return {winter ? "srokrim.mfb" : "rockrim.mfb", t - 98};
    }
    if (t == 200 || t == 201)
    {
        return {t == 200 ? "forest1.mfb" : "forest2.mfb", winter ? 1 : 0};
    }
    if (t == 225 || t == 226)
    {
        return {t == 225 ? "tester.mfb" : "tester2.mfb", winter ? 1 : 0};
    }
    if (t >= 227 && t <= 231)
    { // rock02..rock06
        static const char *const rocks[] = {
            "rock02.mfb", "rock03.mfb", "rock04.mfb", "rock05.mfb", "rock06.mfb"};
        return {rocks[t - 227], 0};
    }
    if (t >= 202 && t < 218)
    {
        t = 0;
    }
    return {winter ? "winter.mfb" : "maptile.mfb", t};
}

TileRef roadSprite(uint8_t road)
{
    if (road == 0 || road == 17)
    {
        return {};
    }
    return {"roads.mfb", road - 1};
}

} // namespace bbmission::assets
