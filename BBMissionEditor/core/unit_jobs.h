#pragma once
#include "format.h"
#include <array>

namespace bbmission
{
enum class UnitJob : quint8
{
    None = 0,
    HarvestGrain = 1,
    GatherApples = 2,
    MilkCows = 4,
    ConstructBuildings = 5,
    BuryCorpses = 8,
    StandStill = 22,
    Maintenance = 23,
    Monster = 24,
    Military = 26
};
struct UnitJobSet
{
    std::array<UnitJob, 4> jobs{};
    int count = 0;
};
// SexTypes.jobs/job_count, verified through the native SexType structure.
inline constexpr UnitJobSet unitJobsForSubtype(int subtype)
{
    using J = UnitJob;
    switch (subtype)
    {
    case 1:
        return {{J::StandStill, J::HarvestGrain, J::GatherApples, J::ConstructBuildings}, 4};
    case 2:
        return {{J::StandStill, J::HarvestGrain, J::GatherApples, J::MilkCows}, 4};
    case 3:
        return {{J::StandStill, J::BuryCorpses}, 2};
    case 4:
        return {{J::StandStill, J::ConstructBuildings, J::Maintenance}, 3};
    case 7:
    case 8:
    case 9:
    case 16:
    case 19:
        return {{J::StandStill, J::Military}, 2};
    case 5:
    case 6:
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
    case 20:
    case 21:
    case 32:
    case 33:
        return {{J::StandStill}, 1};
    case 18:
    case 23:
    case 24:
    case 27:
    case 28:
    case 29:
    case 30:
        return {{J::Monster}, 1};
    default:
        return {};
    }
}
inline constexpr bool unitJobAllowed(int subtype, int job)
{
    if (subtype < 0 || subtype > 33)
        return false;
    if (job == int(UnitJob::None))
        return true;
    const auto set = unitJobsForSubtype(subtype);
    for (int i = 0; i < set.count; ++i)
        if (int(set.jobs[i]) == job)
            return true;
    return false;
}
const char *unitJobLabel(int job);
const char *unitJobDescription(int job);
void changeUnitJob(bb::MapObjectDisk &object, int job);
} // namespace bbmission
