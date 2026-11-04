#include "generator_settings.h"
#include "native_map.h"
#include "unit_classes.h"
#include <limits>
#include <stdexcept>

namespace bbmission
{
void NativeMap::applyGeneratorPreset(int slot, GeneratorPreset preset)
{
    if (preset == GeneratorPreset::NativeDefaults)
        return;
    if (preset != GeneratorPreset::WaspHive || objects.at(size_t(slot)).disk.objectClass != 226)
        throw std::runtime_error("The wasp hive preset requires a hive generator");
    // Authoring defaults, applied after the unchanged native constructor.
    auto settings = generatorSettings(slot).value();
    settings.objectClass = 104;
    settings.subtype = 24;
    settings.period = 16;
    settings.populationLimit = 3;
    settings.emissionLimit = 0;
    settings.emitted = settings.timer = 0;
    settings.destinationX = settings.destinationY = 0;
    auto configured = *this;
    configured.setGeneratorSettings(slot, settings);
    // Keep the hive as a combat anchor and allow the creature's autonomous
    // prey search. The ordinary null-target order would set forced idle.
    configured.setGeneratorOrders(slot, GeneratorOrders{slot, true, 0, 0, 0});
    *this = std::move(configured);
}
std::optional<GeneratorOrders> NativeMap::generatorOrders(int slot) const
{
    if (!generatorSettings(slot))
        return std::nullopt;
    const auto &disk = objects.at(size_t(slot)).disk;
    const quint32 pointer = qFromLittleEndian(disk.attackTargetPointer);
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    int target = pointer ? -1 : 0;
    if (pointer >= base && pointer && (pointer - base) % sizeof(bb::MapObjectDisk) == 0)
    {
        const auto candidate = (pointer - base) / sizeof(bb::MapObjectDisk);
        if (candidate > 0 && candidate < objects.size() && objects[candidate].present &&
            qFromLittleEndian(objects[candidate].disk.inUse))
            target = int(candidate);
    }
    return GeneratorOrders{target, bool(qFromLittleEndian(disk.flags) & 0x04000000),
                           disk.attackPlayer, disk.attackClass, disk.attackUnitType};
}
void NativeMap::setGeneratorOrders(int slot, const GeneratorOrders &orders)
{
    const auto previous = generatorOrders(slot);
    if (!previous)
        throw std::runtime_error("Select a generator, hive or zombie tomb");
    if (orders.playerFilter < 0 || orders.playerFilter > 255 || orders.classFilter < 0 ||
        orders.classFilter > 255 || orders.unitFilter < 0 || orders.unitFilter > 255)
        throw std::runtime_error("Generator filters must fit a byte");
    if ((orders.playerFilter != previous->playerFilter && orders.playerFilter > 5) ||
        (orders.unitFilter != previous->unitFilter && orders.unitFilter > 33))
        throw std::runtime_error("Choose a known player or unit filter");
    const bool changed =
        orders.targetSlot != previous->targetSlot || orders.combatTarget != previous->combatTarget;
    quint32 pointer = qFromLittleEndian(objects.at(size_t(slot)).disk.attackTargetPointer);
    if (changed)
    {
        if (orders.targetSlot < 0 || orders.targetSlot >= int(objects.size()) ||
            (orders.targetSlot &&
             (!objects[size_t(orders.targetSlot)].present ||
              !qFromLittleEndian(objects[size_t(orders.targetSlot)].disk.inUse))))
            throw std::runtime_error("Choose an existing object or no target");
        if (orders.combatTarget && !orders.targetSlot)
            throw std::runtime_error("Choose an object before enabling combat-target inheritance");
        const quint64 address = orders.targetSlot
                                    ? quint64(qFromLittleEndian(objectArray.savedBase)) +
                                          quint64(orders.targetSlot) * sizeof(bb::MapObjectDisk)
                                    : 0;
        if (address > std::numeric_limits<quint32>::max())
            throw std::runtime_error("Generator target reference exceeds the saved address space");
        pointer = quint32(address);
    }
    auto &disk = objects.at(size_t(slot)).disk;
    if (changed)
    {
        disk.attackTargetPointer = qToLittleEndian(pointer);
        const auto flags = qFromLittleEndian(disk.flags);
        disk.flags = qToLittleEndian(orders.combatTarget ? flags | quint32(0x04000000)
                                                         : flags & ~quint32(0x04000000));
    }
    disk.attackPlayer = quint8(orders.playerFilter);
    disk.attackClass = quint8(orders.classFilter);
    disk.attackUnitType = quint8(orders.unitFilter);
}
std::optional<GeneratorSettings> NativeMap::generatorSettings(int slot) const
{
    const auto &entry = objects.at(size_t(slot));
    const auto &disk = entry.disk;
    if (!entry.present || !qFromLittleEndian(disk.inUse) ||
        (disk.objectClass != 171 && disk.objectClass != 191 && disk.objectClass != 226))
        return std::nullopt;
    const bool tomb = disk.objectClass == 191;
    return GeneratorSettings{disk.heading,
                             disk.generatorMaximum,
                             tomb ? 104 : disk.generatorClass,
                             tomb ? 18 : disk.unitType,
                             tomb ? 0 : disk.animationTimer,
                             tomb ? 0 : disk.state,
                             disk.timer,
                             disk.pathX,
                             disk.pathY};
}
void NativeMap::setGeneratorSettings(int slot, const GeneratorSettings &settings)
{
    const auto previous = generatorSettings(slot);
    if (!previous)
        throw std::runtime_error("Select a generator, hive or zombie tomb");
    for (int value : {settings.period, settings.populationLimit, settings.objectClass,
                      settings.subtype, settings.emissionLimit, settings.emitted, settings.timer,
                      settings.destinationX, settings.destinationY})
        if (value < 0 || value > 255)
            throw std::runtime_error("Generator fields must fit a byte (0–255)");
    if ((settings.destinationX != previous->destinationX &&
         settings.destinationX >= header.width) ||
        (settings.destinationY != previous->destinationY && settings.destinationY >= header.height))
        throw std::runtime_error("Generator destination must be inside the map");
    auto &disk = objects.at(size_t(slot)).disk;
    const bool tomb = disk.objectClass == 191;
    if (tomb && (settings.objectClass != 104 || settings.subtype != 18 ||
                 settings.emissionLimit != 0 || settings.emitted != 0))
        throw std::runtime_error("Zombie tombs always create neutral zombies at night");
    const bool unit = settings.objectClass == 103 || settings.objectClass == 104;
    if (!tomb && unit &&
        (settings.objectClass != previous->objectClass || settings.subtype != previous->subtype) &&
        unitClassForSubtype(settings.subtype) != settings.objectClass)
        throw std::runtime_error("Choose a unit type belonging to the generated class");
    disk.heading = quint8(settings.period);
    disk.generatorMaximum = quint8(settings.populationLimit);
    disk.timer = quint8(settings.timer);
    disk.pathX = quint8(settings.destinationX);
    disk.pathY = quint8(settings.destinationY);
    if (!tomb)
    {
        disk.generatorClass = quint8(settings.objectClass);
        disk.unitType = quint8(settings.subtype);
        disk.animationTimer = quint8(settings.emissionLimit);
        disk.state = quint8(settings.emitted);
    }
    // SlowTick consumes these saved fields directly. Do not reset activity,
    // attack templates, progress, links, or scheduling while editing a period.
}
} // namespace bbmission
