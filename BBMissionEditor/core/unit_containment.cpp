#include "native_map.h"
#include "spatial_rules.h"

namespace bbmission
{
void NativeMap::refreshUnitContainment(int slot)
{
    auto &unit = objects[size_t(slot)].disk;
    if (!(qFromLittleEndian(rows[unit.tileY].tiles[unit.tileX].flags) & 0x100000))
    {
        unit.insideBuildingPointer = 0;
        return;
    }
    if (unit.insideBuildingPointer)
        return;
    // MarkFootprint448490 -> GetBuildingByFootprint434020 walks the native
    // depth list and returns the first matching finished building footprint.
    const auto base = qFromLittleEndian(objectArray.savedBase);
    auto pointer = qFromLittleEndian(objectArray.listHead);
    QSet<int> visited;
    while (pointer)
    {
        if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
            throw std::runtime_error("The building depth list is invalid");
        const auto index = (pointer - base) / sizeof(bb::MapObjectDisk);
        if (!index || index >= objects.size() || !objects[index].present ||
            !qFromLittleEndian(objects[index].disk.inUse) || visited.contains(int(index)))
            throw std::runtime_error("The building depth list is invalid");
        visited.insert(int(index));
        const auto &building = objects[index].disk;
        const auto &rule = spatialRules[building.objectClass];
        const int dx = int(unit.tileX) - building.tileX, dy = int(unit.tileY) - building.tileY;
        const int x = dx + 5, y = dy + 5;
        if (rule.building && dx != -5 && dy != -5 && x >= 0 && y >= 0 && x < 11 && y < 11 &&
            (rule.footprintCells[size_t((y * 11 + x) / 64)] & (quint64(1) << ((y * 11 + x) % 64))))
        {
            unit.insideBuildingPointer = qToLittleEndian(pointer);
            return;
        }
        pointer = qFromLittleEndian(building.nextPointer);
    }
}
QString NativeMap::unitContainmentError(const bb::MapObjectDisk &unit) const
{
    const auto pointer = qFromLittleEndian(unit.insideBuildingPointer);
    if (!pointer)
        return {};
    const auto base = qFromLittleEndian(objectArray.savedBase);
    if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
        return "The containing-building reference is invalid";
    const auto slot = (pointer - base) / sizeof(bb::MapObjectDisk);
    if (!slot || slot >= objects.size() || !objects[slot].present ||
        !qFromLittleEndian(objects[slot].disk.inUse))
        return "The containing building is not present";
    const auto &building = objects[slot].disk;
    const auto &rule = spatialRules[building.objectClass];
    if (!rule.building || rule.finishedClass)
        return "The containing object is not a supported finished building";
    // This is a cache, not an invariant tying the current tile to a building.
    // CleanupActivity7 can move XY without refreshing it; a native same-tile
    // stop preserves that transient reference. Validate its identity, and let
    // ordinary MarkFootprint updates refresh it when a new path starts.
    return {};
}
} // namespace bbmission
