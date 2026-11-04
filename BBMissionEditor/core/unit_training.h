#pragma once
#include "format.h"
#include <array>

namespace bbmission
{
struct TrainingSpec
{
    int buildingClass;
    int inputType;
    int trainedType;
    int price;
    const char *inputName;
    const char *trainedName;
    int capacity = 6; // ObjectTypes capacity, per owned building.
};
// OnArrival43fe30 -> TrainAs454fc0. Capacity/gold are checked on arrival.
inline constexpr std::array<TrainingSpec, 10> trainingSpecs{
    {{1, 1, 3, 150, "male peasant", "priest"},
     {66, 1, 5, 300, "male peasant", "taxman"},
     {69, 1, 4, 75, "male peasant", "builder"},
     {86, 1, 9, 800, "male peasant", "wizard"},
     {145, 1, 19, 200, "male peasant", "archer"},
     {150, 1, 20, 600, "male peasant", "minstrel"},
     {152, 1, 8, 400, "male peasant", "knight"},
     {154, 1, 6, 150, "male peasant", "guard"},
     {157, 8, 16, 600, "knight", "cavalier"},
     {207, 1, 7, 150, "male peasant", "footman"}}};
inline const TrainingSpec *trainingSpec(int objectClass)
{
    for (const auto &spec : trainingSpecs)
        if (spec.buildingClass == objectClass)
            return &spec;
    return nullptr;
}
inline QString trainingOrderLabel(const bb::MapObjectDisk &unit, const bb::MapObjectDisk &target)
{
    const auto spec = trainingSpec(target.objectClass);
    if (!spec || unit.objectClass != 103)
        return {};
    if (unit.unitType == spec->inputType)
        return QString("Train as %1").arg(spec->trainedName);
    if (unit.unitType == spec->trainedType)
        return QString("Return to %1").arg(spec->inputName);
    return {};
}
} // namespace bbmission
