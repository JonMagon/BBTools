#pragma once
#include "actor_art.h"
#include "animal_art.h"
#include "building_art.h"
#include "flagpost_art.h"
#include "projectile_art.h"
#include "scenario_marker.h"
#include "scenario_preview.h"
#include "tileart.hpp"
#include "weather_art.h"

namespace bbmission
{
// Shared saved-state appearance for live map sprites and paste previews.
// The caller supplies the frame loader to retain its own cache.
template <class Loader>
auto savedObjectPreview(const bb::MapObjectDisk &object, assets::Sprites &art, Loader load)
{
    const bool actor = object.objectClass == 103 || object.objectClass == 104;
    const char *file = actor ? actorFile(object.unitType) : assets::classSprite(object.objectClass);
    file = scenarioPreviewSprite(object.objectClass, object.activity, file, object.state);
    if (object.objectClass == 160)
    {
        file = object.activity == 85   ? "pot_gren.mfb"
               : object.activity == 86 ? "pot_blue.mfb"
                                       : "pot_red.mfb";
    }
    const auto spring =
        assets::tileSprite(45 + (object.water <= 3 ? object.water : 0), art.season());
    if (object.objectClass == 144)
        file = spring.mfb;
    // Original MapObject::Draw (0x4384b0) uses state_id as the mushroom frame.
    const auto pose = actor ? actorPose(object) : ActorPose{file, 0};
    if (actor)
        file = pose.file;
    auto frame = load(file,
                      actor                       ? pose.frame
                      : object.objectClass == 144 ? spring.frame
                      : object.objectClass == 83
                          ? object.state
                          : scenarioPreviewFrame(object.objectClass, object.frame, object.activity,
                                                 object.heading, object.state, art.season(),
                                                 object.animationCounter),
                      object.playerColor);
    if (actor && (pose.overlay || residentLamp(object, art.night()) || residentFlag(object)))
    {
        const auto preview = actorPreview(art, object);
        frame.image = preview.image;
        frame.anchor = preview.anchor;
    }
    else if (actor)
        frame.anchor.ry() -= pose.offsetY;
    if (hasAnimalLayers(object.objectClass))
    {
        const auto animal = animalPreview(art, object, true);
        frame.image = animal.image;
        frame.anchor = animal.anchor;
    }
    if (hasBuildingLayers(object.objectClass))
    {
        const auto building = buildingPreview(art, object);
        frame.image = building.image;
        frame.anchor = building.anchor;
    }
    if (hasWeatherLayers(object.objectClass))
    {
        const auto weather = weatherPreview(art, object);
        frame.image = weather.image;
        frame.anchor = weather.anchor;
    }
    if (hasProjectileLayers(object.objectClass))
    {
        const auto projectile = projectilePreview(art, object);
        frame.image = projectile.image;
        frame.anchor = projectile.anchor;
    }
    if (object.objectClass == 98)
    {
        const auto flag = flagpostPreview(art, object.playerColor, object.animationCounter);
        frame.image = flag.image;
        frame.anchor = flag.anchor;
    }
    if (object.objectClass == 171)
    {
        frame.image = generatorMarker();
        frame.anchor = {18, 33};
    }
    return frame;
}
} // namespace bbmission
