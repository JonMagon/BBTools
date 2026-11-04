#include "resource_cargo.h"
#include <stdexcept>

namespace bbmission
{
const std::array<ResourceCargoSpec, 4> &resourceCargoSpecs()
{
    // OnArrival43fe30: production loads add fixed stock; carriedValue is not
    // their quantity. FindServiceBuilding446880 chooses an owned finished shop.
    static constexpr std::array<ResourceCargoSpec, 4> specs{
        {{ResourceCargo::None, "No cargo", 0, 0,
          "Choose one production load. Select No cargo to remove it; Undo restores it."},
         {ResourceCargo::Grain, "Grain", 53, 3,
          "One load supplies 3 stock to a bakery. The villager finds an owned bakery after "
          "loading."},
         {ResourceCargo::Apples, "Apples", 54, 4,
          "One load supplies 4 stock to a brewery. The villager finds an owned brewery after "
          "loading."},
         {ResourceCargo::RawMilk, "Raw milk", 51, 4,
          "One load supplies 4 stock to a farm. The villager finds an owned farm after loading."}}};
    return specs;
}
const ResourceCargoSpec *resourceCargoSpec(int value)
{
    for (const auto &spec : resourceCargoSpecs())
        if (int(spec.type) == value)
            return &spec;
    return nullptr;
}
QString resourceCargoEditError(const bb::MapObjectDisk &unit)
{
    if (!qFromLittleEndian(unit.inUse) || unit.objectClass != 103)
        return "Production cargo belongs to a villager";
    if (!resourceCargoSpec(unit.carriedResource))
        return unit.carriedResource == 13 || unit.carriedResource == 14
                   ? "Release the linked prisoner/corpse transport before changing production cargo"
                   : "This saved resource state is not a production load";
    if (qFromLittleEndian(unit.health) <= 0 ||
        (qFromLittleEndian(unit.flags) & (0x1000u | 0x1000000u)))
        return "Choose a living villager";
    if (unit.activity || unit.going || unit.pathPointer || unit.action || unit.goingToPointer ||
        unit.targetPointer || unit.insideBuildingPointer)
        return "Edit cargo on an idle villager outside buildings, with no current order or target";
    return {};
}
void changeResourceCargo(bb::MapObjectDisk &unit, ResourceCargo cargo)
{
    if (!resourceCargoSpec(int(cargo)))
        throw std::runtime_error("Choose grain, apples, raw milk or no cargo");
    if (unit.carriedResource == quint8(cargo))
        return;
    const auto error = resourceCargoEditError(unit);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    // Harvest/milking assign this byte. The later native AI chooses a receiver
    // and initializes its delivery value. Do not cancel work or invent a count.
    unit.carriedResource = quint8(cargo);
}
} // namespace bbmission
