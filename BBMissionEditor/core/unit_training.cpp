#include "unit_training.h"
#include "native_map.h"
#include "saved_players.h"
#include "spatial_rules.h"
#include <stdexcept>

namespace bbmission
{
void NativeMap::finishImmediateTraining(int slot, int target)
{
    auto &unit = objects[slot].disk;
    const auto &building = objects[target].disk;
    const auto spec = trainingSpec(building.objectClass);
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    const quint32 pointer = base + quint32(target * sizeof(bb::MapObjectDisk));
    unit.action = 0;
    // OnArrival requires actual containment, independently of Reached object.
    if (qFromLittleEndian(unit.insideBuildingPointer) != pointer)
        return;
    int buildings = 0, trained = 0;
    for (const auto &entry : objects)
    {
        if (!entry.present || !qFromLittleEndian(entry.disk.inUse) ||
            entry.disk.owner != building.owner)
            continue;
        buildings += entry.disk.objectClass == building.objectClass;
        trained += (entry.disk.objectClass == 103 || entry.disk.objectClass == 104) &&
                   entry.disk.unitType == spec->trainedType;
    }
    const bool release = unit.unitType == spec->trainedType;
    const int price = release ? 0 : spec->price;
    auto player = savedPlayer(afterObjects, unit.owner);
    const bool capacity = release || trained < spec->capacity * buildings;
    // Native load forces local player 0. AI players can spend into negative gold.
    const bool funds = unit.owner != 0 || qFromLittleEndian(player.gold) >= price;
    if (capacity && funds)
    {
        const auto resolve = [&](quint32 reference)
        {
            const quint32 value = qFromLittleEndian(reference);
            if (!value)
                return -1;
            if (value < base || (value - base) % sizeof(bb::MapObjectDisk))
                throw std::runtime_error("Invalid training family reference");
            const auto index = (value - base) / sizeof(bb::MapObjectDisk);
            if (!index || index >= objects.size() || !objects[index].present ||
                !qFromLittleEndian(objects[index].disk.inUse))
                throw std::runtime_error("Missing training family object");
            return int(index);
        };
        const auto detachHome = [&](int resident)
        {
            auto &actor = objects[resident].disk;
            const int home = resolve(actor.homePointer);
            if (home >= 0 && objects[home].disk.objectClass == 2)
            {
                auto &house = objects[home].disk;
                const quint32 residentPointer =
                    qToLittleEndian(base + quint32(resident * sizeof(bb::MapObjectDisk)));
                if (house.occupantPointer == residentPointer)
                    house.occupantPointer = 0;
                else if (house.attackTargetPointer == residentPointer)
                    house.attackTargetPointer = 0;
            }
            actor.homePointer = 0;
        };
        const int spouse = resolve(unit.spousePointer);
        if (spouse >= 0)
        {
            auto &partner = objects[spouse].disk;
            partner.flags =
                qToLittleEndian(qFromLittleEndian(partner.flags) & ~quint32(0x20000000));
            partner.spousePointer = 0;
            detachHome(spouse);
        }
        detachHome(slot);
        unit.spousePointer = 0;
        unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(0x20000000));
        applyUnitSubtypeFields(slot, quint8(release ? spec->inputType : spec->trainedType));
        unit.homePointer = release ? 0 : qToLittleEndian(pointer);
        unit.carriedResource = 0;
        player.gold =
            qToLittleEndian(qint32(quint32(qFromLittleEndian(player.gold)) - quint32(price)));
        player.outgoings =
            qToLittleEndian(qint32(quint32(qFromLittleEndian(player.outgoings)) + quint32(price)));
        replaceSavedPlayer(afterObjects, unit.owner, player);
    }
    // TrainAs also exits on insufficient funds/capacity; its arrival cache clears.
    const auto &rule = spatialRules[building.objectClass];
    const QPoint door(int(building.tileX) + rule.doorX, int(building.tileY) + rule.doorY);
    orderUnitToTile(slot, door);
    objects[slot].disk.reachedObjectPointer = 0;
}
} // namespace bbmission
