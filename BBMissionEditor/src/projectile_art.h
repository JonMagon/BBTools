#pragma once
#include "format.h"
#include "sprite_layers.h"

namespace bbmission
{
inline bool hasProjectileLayers(int cls)
{
    return cls == 56 || cls == 222;
}
// Native Draw uses the same two layers in flight and after impact. Saved frame
// and activity do not choose their images; animationCounter selects the flame.
inline QList<SpriteLayer> projectileLayers(const bb::MapObjectDisk &object)
{
    if (!hasProjectileLayers(object.objectClass))
        return {};
    return {{"fireball.mfb", 0, {}}, {"flames.mfb", object.animationCounter >> 2, {}}};
}
inline SpritePreview projectilePreview(assets::Sprites &art, const bb::MapObjectDisk &object)
{
    return composeSpriteLayers(art, object.playerColor, projectileLayers(object));
}
} // namespace bbmission
