#pragma once
#include "format.h"
#include "sprite_layers.h"

namespace bbmission
{
inline bool hasWeatherLayers(int cls)
{
    return cls == 42 || cls == 43 || cls == 44;
}
// Original MapObject::Draw4384b0. Offsets are screen-space offsets from drawXY,
// not changes to saved elevation or terrain.
inline QList<SpriteLayer> weatherLayers(const bb::MapObjectDisk &object)
{
    if (object.objectClass == 44)
        return {{"equake.mfb", 12, {}}};
    if ((object.objectClass != 42 && object.objectClass != 43) || object.state > 2)
        return {};
    const int cloudFrame = object.state == 1 ? 3 : object.frame >> 2;
    QList<SpriteLayer> layers{{"blkcloud.mfb", cloudFrame, {}}};
    if (object.state == 1)
    {
        if (object.objectClass == 42)
            layers.append({"lgtning.mfb", object.frame, {0, -80}});
        else if (object.activity == 17)
            layers.append({"rain.mfb", object.frame >> 2, {0, -80}});
    }
    layers.append({"cloud.mfb", cloudFrame, {0, -80}});
    return layers;
}
inline SpritePreview weatherPreview(assets::Sprites &art, const bb::MapObjectDisk &object)
{
    return composeSpriteLayers(art, object.playerColor, weatherLayers(object));
}
} // namespace bbmission
