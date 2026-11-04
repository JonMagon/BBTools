#pragma once
#include "format.h"
#include <array>

namespace bbmission
{
enum class ObjectStat
{
    Health,
    MaximumHealth,
    Age,
    Food,
    Water,
    Intelligence,
    MaximumIntelligence,
    Wealth,
    Law,
    MaximumLaw,
    Faith,
    MaximumFaith,
    Happiness,
    MaximumHappiness,
    Fertility,
    Fitness,
    Speed,
    MaximumSpeed,
    CowBreedingReserve
};
enum class StatScope
{
    Health,
    Unit,
    Villager,
    AgingUnit,
    Cow,
    Mobile
};
enum class StatGroup
{
    Vitals,
    Needs,
    Attributes
};
struct ObjectStatSpec
{
    ObjectStat id;
    const char *label;
    const char *widgetName;
    const char *description;
    qint64 minimum, maximum;
    StatScope scope;
    StatGroup group;
    qint64 (*read)(const bb::MapObjectDisk &);
    void (*write)(bb::MapObjectDisk &, qint64);
};
const std::array<ObjectStatSpec, 19> &objectStatSpecs();
bool objectStatApplies(const bb::MapObjectDisk &object, const ObjectStatSpec &spec);
class NativeMap;
void changeObjectStat(NativeMap &map, int slot, ObjectStat stat, qint64 value);
void changeObjectStat(bb::MapObjectDisk &object, ObjectStat stat, qint64 value);
} // namespace bbmission
