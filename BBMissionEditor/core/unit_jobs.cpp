#include "unit_jobs.h"
#include <stdexcept>

namespace bbmission
{
const char *unitJobLabel(int job)
{
    switch (job)
    {
    case 0:
        return "No assigned job";
    case 1:
        return "Harvest grain";
    case 2:
        return "Gather apples";
    case 4:
        return "Milk cows";
    case 5:
        return "Construct buildings";
    case 8:
        return "Bury corpses";
    case 22:
        return "Stand still";
    case 23:
        return "Maintenance";
    case 24:
        return "Monster behavior";
    case 26:
        return "Military";
    default:
        return "Unknown job";
    }
}
const char *unitJobDescription(int job)
{
    switch (job)
    {
    case 0:
        return "No job is assigned. The unit's AI decides what to do next.";
    case 22:
        return "Stand still. Non-neutral villagers skip normal decisions, including seeking food "
               "and water; reserves still deplete. This does not cancel an ongoing action or path.";
    default:
        return "The AI uses this job when choosing its next task. Current activity, work links and "
               "paths are preserved.";
    }
}
void changeUnitJob(bb::MapObjectDisk &object, int job)
{
    if (object.objectClass != 103 && object.objectClass != 104)
        throw std::runtime_error("Jobs are available for villagers and creatures");
    if (job < 0 || job > 255 || object.unitType > 33)
        throw std::runtime_error("Job or unit type is outside the supported range");
    if (job == object.job)
        return;
    if (!unitJobAllowed(object.unitType, job))
        throw std::runtime_error("This unit type cannot perform that job");
    // MapObject::SetJob (0x438220). The picker exposes only supported jobs plus
    // native job_none; invalid choices are rejected instead of silently falling back.
    if (object.job == int(UnitJob::Military) && job != int(UnitJob::Military))
        object.flags = qToLittleEndian(qFromLittleEndian(object.flags) & ~quint32(0x4000000));
    object.job = quint8(job);
}
} // namespace bbmission
