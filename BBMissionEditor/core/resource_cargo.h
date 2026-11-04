#pragma once
#include "format.h"
#include <array>

namespace bbmission
{
enum class ResourceCargo : quint8
{
    None = 0,
    Cow = 2,
    Chicken = 4,
    Grain = 6,
    Barrel = 8,
    Apples = 10,
    RawMilk = 19
};
struct ResourceCargoSpec
{
    ResourceCargo type;
    const char *label;
    quint8 destinationClass;
    int stockGain;
    const char *description;
};
const std::array<ResourceCargoSpec, 4> &resourceCargoSpecs();
const ResourceCargoSpec *resourceCargoSpec(int value);
QString resourceCargoEditError(const bb::MapObjectDisk &unit);
void changeResourceCargo(bb::MapObjectDisk &unit, ResourceCargo cargo);
} // namespace bbmission
