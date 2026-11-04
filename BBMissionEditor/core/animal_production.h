#pragma once
#include "format.h"

namespace bbmission
{
enum class AnimalProductionMode
{
    Ready,
    Recovering,
    Paused
};
AnimalProductionMode animalProductionMode(const bb::MapObjectDisk &object);
QString animalProductionEditError(const bb::MapObjectDisk &object);
void changeAnimalProduction(bb::MapObjectDisk &object, AnimalProductionMode mode, int updates = 0);
} // namespace bbmission
