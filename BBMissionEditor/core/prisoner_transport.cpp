#include "native_map.h"
#include "unit_jobs.h"
#include <stdexcept>

namespace bbmission
{
QString NativeMap::prisonerReleaseError(int slot) const
{
    if (slot <= 0 || slot >= int(objects.size()) || !objects[slot].present ||
        !qFromLittleEndian(objects[slot].disk.inUse))
        return "Select a live prisoner carrier";
    const auto &carrier = objects[slot].disk;
    if (carrier.objectClass != 103 || carrier.carriedResource != 13)
        return "This villager is not escorting a prisoner";
    const auto base = qFromLittleEndian(objectArray.savedBase);
    const auto pointer = qFromLittleEndian(carrier.workObjectPointer);
    if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
        return "The prisoner reference is invalid";
    const auto prisoner = (pointer - base) / sizeof(bb::MapObjectDisk);
    if (!prisoner || prisoner >= objects.size() || prisoner == size_t(slot) ||
        !objects[prisoner].present || !qFromLittleEndian(objects[prisoner].disk.inUse) ||
        objects[prisoner].disk.objectClass != 103)
        return "The prisoner reference is invalid";
    for (int index : {slot, int(prisoner)})
    {
        const auto &unit = objects[index].disk;
        if (unit.unitType > 33)
            return "The transport has an unsupported unit type";
        if (unit.owner > 4 || unit.tileX >= header.width || unit.tileY >= header.height ||
            unit.goalX >= header.width || unit.goalY >= header.height)
            return "The transport has invalid owner or tile coordinates";
        if (unit.activity || unit.going || unit.insideBuildingPointer || unit.targetPointer ||
            unit.action || unit.goingToPointer || qFromLittleEndian(unit.health) <= 0 ||
            (qFromLittleEndian(unit.flags) & (0x1000u | 0x1000000u)))
            return "Release requires living, idle exterior units without active orders";
    }
    for (int other = 1; other < int(objects.size()); ++other)
    {
        const auto &entry = objects[other];
        if (other != slot && entry.present && qFromLittleEndian(entry.disk.inUse) &&
            (entry.disk.carriedResource == 13 || entry.disk.carriedResource == 14) &&
            qFromLittleEndian(entry.disk.workObjectPointer) == pointer)
            return "The prisoner is shared by multiple carriers";
    }
    return {};
}

void NativeMap::releasePrisoner(int slot)
{
    const auto error = prisonerReleaseError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    auto &carrier = objects[slot].disk;
    const auto index =
        (qFromLittleEndian(carrier.workObjectPointer) - qFromLittleEndian(objectArray.savedBase)) /
        sizeof(bb::MapObjectDisk);
    auto &prisoner = objects[index].disk;
    // UpdateAI444150's no-prison release branch. It retains workObjectPointer.
    carrier.carriedResource = 0;
    prisoner.crime = prisoner.crimeTimer = 0;
    prisoner.flags = qToLittleEndian(qFromLittleEndian(prisoner.flags) & ~quint32(0x40000));
    stopUnitMovement(int(index));
    changeUnitJob(prisoner, 0);
}
} // namespace bbmission
