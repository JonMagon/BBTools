#pragma once
#include "format.h"
#include "resource_cargo.h"
#include "sprites.hpp"
#include <QtGui>
#include <array>
#include <optional>
namespace bbmission
{
inline const char *actorFile(int unit)
{
    switch (unit)
    {
    case 1:
        return "m_still.mfb";
    case 2:
        return "f_still.mfb";
    case 3:
        return "pr_still.mfb";
    case 4:
        return "rp_still.mfb";
    case 5:
        return "tx_still.mfb";
    case 6:
        return "pk_still.mfb";
    case 7:
        return "ft_still.mfb";
    case 8:
        return "kn_still.mfb";
    case 9:
        return "wz_still.mfb";
    case 10:
        return "fg_still.mfb";
    case 11:
        return "elderm.mfb";
    case 12:
        return "elderf.mfb";
    case 13:
        return "boystill.mfb";
    case 14:
        return "girlstil.mfb";
    case 15:
        return "catapult.mfb";
    case 16:
        return "cavalier.mfb";
    case 17:
        return "bombman.mfb";
    case 18:
        return "zombie.mfb";
    case 19:
        return "arc_stil.mfb";
    case 20:
        return "minjuggl.mfb";
    case 21:
        return "mk_stil.mfb";
    case 22:
        return "crossbow.mfb";
    case 23:
        return "wolf.mfb";
    case 24:
        return "wasp.mfb";
    case 25:
        return "bat.mfb";
    case 26:
        return "fiend.mfb";
    case 27:
        return "giant.mfb";
    case 28:
        return "bloodwsp.mfb";
    case 29:
        return "dw_walk.mfb";
    case 30:
        return "ogrewalk.mfb";
    case 31:
        return "vampstil.mfb";
    case 32:
        return "m_weddin.mfb";
    case 33:
        return "f_weddin.mfb";
    default:
        return nullptr;
    }
}
struct ActorPose
{
    const char *file;
    int frame;
    int offsetY = 0;
    const char *overlay = nullptr;
};
// Native Draw(0x4384b0), villager and creature activity branches.
inline std::optional<ActorPose> activeActorPose(const bb::MapObjectDisk &unit)
{
    const int type = unit.unitType, frame = unit.frame;
    const int direction = (int(unit.heading) + 16) / 32;
    if (unit.objectClass == 103)
    {
        switch (unit.activity)
        {
        case 3:
            return ActorPose{type == 1 ? "cowchopm.mfb" : "cowchopf.mfb", frame >> 2};
        case 4:
            return ActorPose{type == 1 ? "m_chkill.mfb" : "f_chkill.mfb", frame >> 2};
        case 5:
            return ActorPose{type == 1 ? "m_shaker.mfb" : "f_shaker.mfb", frame >> 2};
        case 6:
            return ActorPose{type == 1 ? "mharvest.mfb" : "fharvest.mfb", frame >> 2};
        case 9:
            return ActorPose{type == 1 ? "vpick.mfb" : "pick.mfb", (frame >> 2) + (type != 1), -20};
        case 10:
            return ActorPose{type == 1 ? "vsaw.mfb" : "saw.mfb", (frame >> 2) + (type != 1), -20};
        case 11:
            return ActorPose{type == 4 ? "hammer.mfb" : "manham.mfb",
                             (frame >> 2) + ((unit.heading >> 4) & 0xfc)};
        case 12:
            return ActorPose{type == 1 ? "m_chop.mfb" : "f_chop.mfb", frame >> 2};
        case 13:
            return ActorPose{"pri_heal.mfb", frame >> 2, 0, "healovr.mfb"};
        case 14:
            if (type == 3)
                return ActorPose{"pri_heal.mfb", frame >> 2, 0, "healovr.mfb"};
            if (type == 9)
                return ActorPose{"wizcast.mfb", frame >> 2};
            break;
        case 16:
            return ActorPose{"sleepers.mfb", (unit.heading >> 7) + (type == 4   ? 0
                                                                    : type == 5 ? 2
                                                                    : type == 2 ? 8
                                                                                : 6)};
        case 93:
            return ActorPose{"milking.mfb", frame >> 2};
        case 7:
            switch (type)
            {
            case 1:
                return ActorPose{"mthrow.mfb", frame + 5 * direction};
            case 2:
                return ActorPose{"fthrow.mfb", frame + 5 * direction};
            case 6:
                return ActorPose{"pikeatta.mfb", (unit.state >> 2) + 6 * (unit.heading >> 6)};
            case 7:
                return ActorPose{"footatta.mfb", frame + 6 * direction};
            case 8:
                return frame < 7 ? ActorPose{"knigatta.mfb", frame + 7 * direction}
                                 : ActorPose{"knigwalk.mfb", 6 * direction};
            case 9:
                return ActorPose{"wizaim.mfb", direction};
            case 16:
                return frame < 5 ? ActorPose{"cavatta.mfb", frame + 5 * direction}
                                 : ActorPose{"cavalier.mfb", 4 * direction};
            case 19:
                return ActorPose{"archshoo.mfb", frame + 4 * (direction % 8)};
            }
            break;
        }
    }
    else if (unit.objectClass == 104 && unit.activity == 7)
    {
        switch (type)
        {
        case 15:
            return ActorPose{"catfire.mfb", frame + 2 * direction};
        case 18:
            return ActorPose{"zombatta.mfb", frame + 4 * direction};
        case 22:
            return ActorPose{"crossbow.mfb", frame + 2 * direction};
        case 23:
            return frame ? ActorPose{"wolfatta.mfb", direction}
                         : ActorPose{"wolf.mfb", 4 * direction};
        case 24:
            return unit.state < 12 ? ActorPose{"waspat.mfb", frame + 6 * direction}
                                   : ActorPose{"wasp.mfb", unit.state % 6 + 6 * direction};
        case 25:
            return ActorPose{"bat.mfb", frame == 1 ? direction : unit.state % 6 + 6 * direction};
        case 26:
            return ActorPose{"fiend.mfb", (unit.animationCounter >> 1) % 6 + 6 * direction};
        case 27:
            return frame < 4 ? ActorPose{"gianatt.mfb", frame + 4 * direction}
                             : ActorPose{"giant.mfb", unit.state % 6 + 6 * direction};
        case 28:
            return unit.state < 12 ? ActorPose{"bldsting.mfb", frame + 6 * direction}
                                   : ActorPose{"bloodwsp.mfb", unit.state % 6 + 6 * direction};
        case 29:
            return frame ? ActorPose{"dw_attak.mfb", direction}
                         : ActorPose{"dw_walk.mfb", 4 * direction};
        case 30:
            return frame < 7 ? ActorPose{"ogreatta.mfb", frame + 7 * direction}
                             : ActorPose{"ogrewalk.mfb", 6 * direction};
        case 31:
            return frame && frame <= 7 ? ActorPose{"vampbat.mfb", frame - 1}
                                       : ActorPose{"vampstil.mfb", 0};
        }
    }
    return {};
}
// Saved-pose preview of native Draw4384b0. Walking uses state_id as the
// animation phase, independently of heading. It never advances the game world.
inline ActorPose actorPose(const bb::MapObjectDisk &unit)
{
    const int type = unit.unitType;
    const int direction = (int(unit.heading) + 16) / 32;
    // Native idle sheets select saved poses independently of heading.
    // A heading edit must not make a stationary actor appear to walk.
    const bool walkingPreview = unit.going != 0;
    const int phase = unit.state;
    ActorPose pose{actorFile(type), phase};
    if (unit.activity)
    {
        if (const auto active = activeActorPose(unit))
            return *active;
        return {actorFile(type), 0}; // Unresolved sprite-cache-dependent native activities.
    }
    // Draw's cargo branch precedes subtype, fleeing and is_going tests.
    if (unit.objectClass == 103)
    {
        const int cargoFrame = (phase >> 1) + 6 * direction;
        switch (ResourceCargo(unit.carriedResource))
        {
        case ResourceCargo::Cow:
        case ResourceCargo::Chicken:
        case ResourceCargo::Grain:
        case ResourceCargo::Apples:
            return {type == 1 ? "sackmale.mfb" : "sackfema.mfb", cargoFrame};
        case ResourceCargo::Barrel:
            return {type == 1 ? "m_barrel.mfb" : "barlfema.mfb", cargoFrame};
        case ResourceCargo::RawMilk:
            return {"f_milk.mfb", cargoFrame};
        default:
            break;
        }
    }
    static constexpr std::array<const char *, 34> walking{
        {nullptr,        "villager.mfb", "woman.mfb",    "priest.mfb",   "reparman.mfb",
         "taxman.mfb",   "pikewalk.mfb", "footwalk.mfb", "knigwalk.mfb", "wizwalk.mfb",
         "flagwalk.mfb", "elderm.mfb",   "elderf.mfb",   "kidm.mfb",     "kidf.mfb",
         "catapult.mfb", "cavalier.mfb", "bombman.mfb",  "zombie.mfb",   "archer.mfb",
         "minstrel.mfb", "monkwalk.mfb", "crossbow.mfb", "wolf.mfb",     "wasp.mfb",
         "bat.mfb",      "fiend.mfb",    "giant.mfb",    "bloodwsp.mfb", "dw_walk.mfb",
         "ogrewalk.mfb", "vampstil.mfb", "m_weddin.mfb", "f_weddin.mfb"}};
    const bool alwaysWalkSheet = type == 11 || type == 12 || type == 15 || type == 16 ||
                                 type == 17 || type == 18 || type == 22 || type == 24 ||
                                 type == 25 || type == 28;
    if (type > 0 && type < int(walking.size()) && (walkingPreview || alwaysWalkSheet))
        pose = {walking[size_t(type)], (phase >> 1) + 6 * direction};
    switch (type)
    {
    case 15:
    case 22:
        pose.frame = ((phase & 12) >> 2) + 4 * direction;
        break;
    case 16:
        pose.frame = ((phase / 3) & 3) + 4 * direction;
        break;
    case 18:
        pose.frame = ((phase >> 2) % 6) + 6 * direction;
        break;
    case 23:
    case 29:
        pose = walkingPreview
                   ? ActorPose{walking[size_t(type)], ((phase & 12) >> 2) + 4 * direction}
                   : ActorPose{type == 23 ? "wolfstil.mfb" : "dw_still.mfb", direction};
        break;
    case 24:
    case 25:
    case 28:
        pose.frame = phase % 6 + 6 * direction;
        break;
    case 26:
        pose = {"fiend.mfb", (unit.animationCounter >> 1) % 6 +
                                 (unit.velocityX || unit.velocityY            ? 6 * direction
                                  : (qFromLittleEndian(unit.flags) & 0x10000) ? 54
                                                                              : 48)};
        if (!unit.velocityX && !unit.velocityY && (qFromLittleEndian(unit.flags) & 0x10000))
            pose.frame = 54;
        break;
    case 27:
        pose = walkingPreview ? ActorPose{"giant.mfb", ((phase >> 1) % 6) + 6 * direction}
                              : ActorPose{"gianstil.mfb", 0};
        break;
    case 30:
        pose = walkingPreview ? ActorPose{"ogrewalk.mfb", phase % 6 + 6 * direction}
                              : ActorPose{"ogrestil.mfb", 0};
        break;
    case 31:
        pose = {"vampstil.mfb", phase};
        break;
    case 20:
    case 21:
        if (!walkingPreview)
            pose.frame = unit.animationCounter >> 2;
        break;
    case 32:
    case 33:
        if (!walkingPreview)
            pose.frame = 42;
        break;
    default:
        break;
    }
    if (unit.fleeing && (type == 1 || type == 2 || type == 3))
        pose = {type == 1   ? "fleemale.mfb"
                : type == 2 ? "fleefema.mfb"
                            : "fleeprie.mfb",
                (phase >> 1) + 6 * direction};
    return pose;
}
struct ActorPreview
{
    QPixmap image;
    QPoint anchor;
};
inline bool residentLamp(const bb::MapObjectDisk &unit, bool night)
{
    return night && unit.objectClass == 103 && !unit.activity && unit.owner == 0;
}
inline bool residentFlag(const bb::MapObjectDisk &unit)
{
    return unit.objectClass == 103 && !unit.activity && unit.carriedResource == 15;
}
inline ActorPreview actorPreview(assets::Sprites &art, const bb::MapObjectDisk &unit)
{
    const auto pose = actorPose(unit);
    struct Layer
    {
        QImage image;
        QPoint origin;
    };
    QList<Layer> layers;
    QRect bounds;
    const auto add = [&](const char *file, int frame, int offsetY)
    {
        const auto sheet = file ? art.mfb(file) : nullptr;
        assets::Image pixels;
        if (!sheet || !art.rgba(file, frame, unit.playerColor, pixels))
            return;
        const QPoint origin(-sheet->hx(), -sheet->hy() + offsetY);
        layers.append(
            {QImage(pixels.rgba.data(), pixels.w, pixels.h, QImage::Format_RGBA8888).copy(),
             origin});
        bounds = bounds.united(QRect(origin, QSize(pixels.w, pixels.h)));
    };
    if (residentLamp(unit, art.night()))
        add("lantern.mfb", 0, 0);
    if (residentFlag(unit))
        add("flag.mfb", unit.animationCounter >> 1, 0);
    add(pose.file, pose.frame, pose.offsetY);
    if (pose.overlay)
        add(pose.overlay, pose.frame, 0);
    if (bounds.isEmpty())
        return {};
    QPixmap image(bounds.size());
    image.fill(Qt::transparent);
    QPainter painter(&image);
    for (const auto &layer : layers)
        painter.drawImage(layer.origin - bounds.topLeft(), layer.image);
    painter.end();
    return {image, -bounds.topLeft()};
}
} // namespace bbmission
