#pragma once
#include "native_map.h"
#include "spatial_rules.h"
#include "sprite_layers.h"
#include "sprites.hpp"
#include "tables.hpp"
#include <QtGui>

namespace bbmission
{
using BuildingLayer = SpriteLayer;
inline int previewBuildingClass(int cls)
{
    return spatialRules[quint8(cls)].finishedClass ? spatialRules[quint8(cls)].finishedClass : cls;
}
inline bool hasBuildingLayers(int cls)
{
    switch (previewBuildingClass(cls))
    {
    case 1:
    case 2:
    case 47:
    case 51:
    case 53:
    case 54:
    case 66:
    case 69:
    case 81:
    case 86:
    case 145:
    case 150:
    case 152:
    case 154:
    case 157:
    case 207:
    case 221:
        return true;
    default:
        return false;
    }
}
inline bb::MapObjectDisk buildingPreviewObject(bb::MapObjectDisk object)
{
    const int cls = previewBuildingClass(object.objectClass);
    if (cls != object.objectClass)
    {
        object.objectClass = quint8(cls);
        object.frame = objectCreationFrame(quint8(cls));
        object.state = object.activity = object.timer = 0;
        object.flags = 0;
    }
    return object;
}
// Original Draw4384b0: body frame, ordered overlays and their own anchors.
inline QList<BuildingLayer> buildingLayers(bb::MapObjectDisk object, int season, bool night)
{
    object = buildingPreviewObject(object);
    if (!hasBuildingLayers(object.objectClass))
        return {};
    const int cls = object.objectClass;
    const auto flags = qFromLittleEndian(object.flags);
    QList<BuildingLayer> layers{
        {assets::classSprite(quint8(cls)), cls == 221 && season == 3 ? 1 : 0, {}}};
    const auto add = [&](const char *file, int frame = 0, QPoint offset = {})
    { layers.append({file, frame, offset}); };
    const auto doorway = [&](const char *light, const char *door)
    {
        if (night)
            add(light);
        else if (flags & 0x20000)
            add(door);
    };
    bool fire = false;
    QList<QPoint> flames{{-50, 0}, {-75, -10}, {-40, -40}};
    switch (cls)
    {
    case 1:
        if (night)
        {
            add("l_holy01.mfb");
            add("l_holy02.mfb");
        }
        if (flags & 0x20000)
            add("churover.mfb");
        fire = true;
        break;
    case 2:
        doorway("l_peas01.mfb", "peasover.mfb");
        if (object.frame)
            add("baby.mfb", object.frame - 1, {-145, 0});
        if (season == 3)
            add("hutsmoke.mfb", object.animationCounter >> 2);
        fire = true;
        break;
    case 47:
        doorway("l_well01.mfb", "wellover.mfb");
        break;
    case 51:
        doorway("l_farm01.mfb", "farmover.mfb");
        if (flags & 0x80000)
            for (const auto offset : flames)
                add("aargh.mfb", object.animationCounter % 21 / 3, offset);
        if (object.state != 1)
            add("cocker.mfb");
        if (object.state == 1)
            add("feed.mfb", object.frame);
        if (object.state == 2)
            add("cocker.mfb", object.frame);
        if (object.state == 3)
            add("cowshed.mfb");
        if (object.state == 4)
            add("pigsy.mfb");
        break;
    case 53:
        doorway("l_bake01.mfb", "bakeover.mfb");
        add("bakeanim.mfb", (object.animationCounter & 12) >> 2);
        fire = true;
        break;
    case 54:
        doorway("l_brew01.mfb", "brewover.mfb");
        if (object.activity == 100)
            add(object.frame < 3 ? "brewbig.mfb" : "brewsmal.mfb",
                object.frame < 3 ? object.frame : object.frame - 3);
        fire = true;
        break;
    case 66:
        add(night ? "l_tax01.mfb" : "ticktock.mfb");
        if (flags & 0x20000)
            add("taxover.mfb");
        fire = true;
        break;
    case 69:
        add("sign.mfb", object.frame);
        doorway("l_work01.mfb", "workover.mfb");
        flames = {{0, 0}, {-25, -10}, {10, -40}};
        fire = true;
        break;
    case 81:
        add("towout.mfb", (object.heading + 8) / 16);
        break;
    case 86:
        if (night)
            add("l_wiz01.mfb");
        break;
    case 145:
        doorway("l_arch01.mfb", "archdoor.mfb");
        flames = {{0, 0}, {-25, -10}, {10, -40}};
        fire = true;
        break;
    case 150:
        fire = true;
        break;
    case 152:
        if (flags & 0x20000)
            add("keepdoor.mfb");
        fire = true;
        break;
    case 154:
        if (flags & 0x20000)
            add("jaildoor.mfb");
        flames = {{-10, 0}, {-35, -10}, {0, -40}};
        fire = true;
        break;
    case 157:
        if (flags & 0x20000)
            add("stabdoor.mfb");
        fire = true;
        break;
    case 207:
        if (flags & 0x20000)
            add("footdoor.mfb");
        fire = true;
        break;
    case 221:
        add(object.timer ? "bellring.mfb" : "look_ov.mfb",
            object.timer ? (object.animationCounter & 12) >> 2 : object.frame);
        break;
    }
    if (fire && (flags & 0x80000))
        for (const auto offset : flames)
            add("aargh.mfb", object.animationCounter % 21 / 3, offset);
    return layers;
}
using BuildingPreview = SpritePreview;
inline BuildingPreview buildingPreview(assets::Sprites &art, const bb::MapObjectDisk &object)
{
    return composeSpriteLayers(art, object.playerColor,
                               buildingLayers(object, art.season(), art.night()));
}
} // namespace bbmission
