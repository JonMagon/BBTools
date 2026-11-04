#pragma once
#include "corpse_appearance.h"

namespace bbmission
{
inline bool usesStateAsSpriteFrame(int objectClass)
{
    // Direct state_id frame selection in native MapObject::Draw (0x4384b0).
    return objectClass == 215 || objectClass == 216 || objectClass == 218 || objectClass == 220 ||
           objectClass == 229;
}
// Native Draw selects gate pose independently of its saved frame. Lever stable
// poses are displayed as they appear after the next native Update, without
// altering animation progress in the saved record.
inline const char *scenarioPreviewSprite(int objectClass, int activity, const char *fallback,
                                         int state = 0)
{
    if (objectClass == 33 && activity == 0)
        return "egg.mfb";
    if (objectClass == 194)
        return state == 36 ? "d_spike.mfb" : "d_flame.mfb";
    if (objectClass == 197 && state == 1)
        return "rockshad.mfb";
    if (objectClass == 58)
        if (const auto sprite = corpseSprite(activity, state))
            return sprite;
    return objectClass == 70 && (activity == 21 || activity == 22) ? "fired.mfb" : fallback;
}
inline int scenarioPreviewFrame(int objectClass, int frame, int activity, int heading = 0,
                                int state = 0, int season = 0, int animationCounter = 0)
{
    // Native Draw treats these saved bytes as animation substeps, not image IDs.
    switch (objectClass)
    {
    case 7:
    case 34:
    case 38:
    case 57:
    case 143:
    case 195:
    case 202:
    case 204:
    case 230:
    case 231:
        return frame >> 2;
    case 36:
        return activity == 18 ? frame >> 1 : 0;
    case 50:
    case 67:
    case 68:
    case 203:
        return frame >> 1;
    case 80:
    case 227:
        return animationCounter >> 2;
    }
    if (objectClass == 196 || objectClass == 223)
    {
        const int direction = ((heading + 16) & 255) / 32;
        return objectClass == 196 ? 4 * direction + ((animationCounter & 12) >> 2) : direction;
    }
    if (objectClass == 33)
    {
        if (activity == 0)
            return frame >> 2;
        if (activity == 25)
            return (frame >> 2) + (frame > 5 ? 24 * (heading >> 6) : 0);
        if (activity == 26)
            return 27;
    }
    if (objectClass == 24)
        return state >> 1;
    if (objectClass == 28)
        return frame >> 1;
    if (objectClass == 37)
        return frame >= 60 ? 1 : 0;
    if (objectClass == 194)
        return animationCounter >> 2;
    if (objectClass == 197)
        return 0;
    if (objectClass == 58)
        return activity == 30 ? -1
               : activity == 27 || activity == 31 || (activity >= 33 && activity <= 36) ||
                       activity == 98 || activity == 99 || activity == 104 || activity == 114 ||
                       activity == 118 || activity == 119
                   ? frame >> 2
                   : 0;
    if (objectClass == 214)
        return season == 3 ? 2 : 0;
    if (usesStateAsSpriteFrame(objectClass))
        return state;
    if (objectClass == 82)
        return 3 * frame;
    if (objectClass == 169)
        return state + 3 * frame;
    if (objectClass == 170)
        return 3; // Editor-only silhouette of a new unconnected finished gate.
    if (objectClass == 70 || objectClass == 71)
        return heading >> 6;
    if (objectClass == 199)
        return activity == 106 ? 5 : activity == 108 || activity == 109 ? frame : 0;
    if (objectClass == 210)
        return activity == 110 ? 2 : activity == 0 ? 0 : frame;
    return frame;
}
} // namespace bbmission
