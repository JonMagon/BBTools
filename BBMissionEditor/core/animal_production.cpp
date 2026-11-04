#include "animal_production.h"
#include <stdexcept>

namespace bbmission
{
AnimalProductionMode animalProductionMode(const bb::MapObjectDisk &object)
{
    if (object.objectClass == 110)
        return object.timer ? AnimalProductionMode::Recovering : AnimalProductionMode::Ready;
    if (object.objectClass == 111)
    {
        if (object.activity == 92)
            return AnimalProductionMode::Ready;
        return object.timer ? AnimalProductionMode::Recovering : AnimalProductionMode::Paused;
    }
    throw std::runtime_error("Select a cow or chicken");
}
QString animalProductionEditError(const bb::MapObjectDisk &object)
{
    if (!qFromLittleEndian(object.inUse) ||
        (object.objectClass != 110 && object.objectClass != 111))
        return "Select a live cow or chicken";
    if (object.objectClass == 111 && object.activity != 0 && object.activity != 92)
        return "This chicken has a nonstandard activity; production editing would replace it";
    return {};
}
void changeAnimalProduction(bb::MapObjectDisk &object, AnimalProductionMode mode, int updates)
{
    const auto error = animalProductionEditError(object);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (mode != AnimalProductionMode::Ready && mode != AnimalProductionMode::Recovering &&
        mode != AnimalProductionMode::Paused)
        throw std::runtime_error("Choose a production state from the list");
    if (mode == AnimalProductionMode::Paused && object.objectClass != 111)
        throw std::runtime_error("A cow has no separate paused production state");
    if (mode == AnimalProductionMode::Recovering && (updates < 1 || updates > 255))
        throw std::runtime_error("Production countdown must be between 1 and 255 slow updates");
    if (mode == animalProductionMode(object) &&
        (mode != AnimalProductionMode::Recovering || updates == object.timer))
        return; // Preserve noncanonical ready records with a saved timer.
    // SlowTick cow decrements timer to ready0. Chicken expiry calls SetActivity92;
    // OnArrival egg collection calls SetActivity0 and stores timer20. Neither
    // activity has CleanupActivity side effects; other chicken activities reject.
    object.timer = mode == AnimalProductionMode::Recovering ? quint8(updates) : 0;
    if (object.objectClass == 111)
        object.activity = mode == AnimalProductionMode::Ready ? 92 : 0;
}
} // namespace bbmission
