#include "held_item.h"
#include "native_map.h"
#include <stdexcept>

namespace bbmission
{
int NativeMap::heldItemSlot(int slot) const
{
    if (slot <= 0 || slot >= int(objects.size()) || !objects[size_t(slot)].present)
        throw std::runtime_error("Select a live unit first");
    const auto &unit = objects[size_t(slot)].disk;
    if (!unit.heldItemClass)
        return 0;
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    const quint32 pointer = qFromLittleEndian(unit.occupantPointer);
    if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
        return -1;
    const auto index = (pointer - base) / sizeof(bb::MapObjectDisk);
    return index > 0 && index < objects.size() && objects[index].present &&
                   qFromLittleEndian(objects[index].disk.inUse)
               ? int(index)
               : -1;
}

void NativeMap::setHeldItem(int slot, int itemSlot)
{
    if (slot <= 0 || slot >= int(objects.size()) || !objects[size_t(slot)].present ||
        !qFromLittleEndian(objects[size_t(slot)].disk.inUse))
        throw std::runtime_error("Select a live unit first");
    const auto &source = objects[size_t(slot)].disk;
    if (source.objectClass != 103 && source.objectClass != 104)
        throw std::runtime_error("Held items belong to villagers or creatures");
    const int previous = heldItemSlot(slot);
    if (itemSlot >= 0 && previous == itemSlot)
        return;
    if (qFromLittleEndian(source.health) <= 0 ||
        (qFromLittleEndian(source.flags) & (0x1000u | 0x1000000u)) ||
        qFromLittleEndian(source.insideBuildingPointer))
        throw std::runtime_error("Edit held items on a living unit outside buildings");
    const auto validateItem = [&](int index, bool held)
    {
        if (index <= 0 || index >= int(objects.size()) || index == slot ||
            !objects[size_t(index)].present ||
            !qFromLittleEndian(objects[size_t(index)].disk.inUse))
            throw std::runtime_error("The held-item reference is invalid");
        const auto &item = objects[size_t(index)].disk;
        if (!isHeldArtifactClass(item.objectClass) ||
            (held && item.objectClass != source.heldItemClass) ||
            bool(qFromLittleEndian(item.flags) & 0x1000000u) != held ||
            (qFromLittleEndian(item.flags) & 0x1000u) || item.going || item.pathPointer ||
            item.linkedObjectPointer || item.insideBuildingPointer)
            throw std::runtime_error(
                "Choose an available carried artifact, not a resource or consumable");
        const auto pointer = qFromLittleEndian(objectArray.savedBase) +
                             quint32(index) * quint32(sizeof(bb::MapObjectDisk));
        for (int other = 1; other < int(objects.size()); ++other)
            if (other != slot && objects[size_t(other)].present &&
                qFromLittleEndian(objects[size_t(other)].disk.inUse) &&
                objects[size_t(other)].disk.heldItemClass &&
                qFromLittleEndian(objects[size_t(other)].disk.occupantPointer) == pointer)
                throw std::runtime_error("This artifact already belongs to another carrier");
    };
    if (previous)
        validateItem(previous, true);
    if (itemSlot)
        validateItem(itemSlot, false);
    NativeMap edited = *this;
    auto &unit = edited.objects[size_t(slot)].disk;
    const auto x = qFromLittleEndian(unit.positionX), y = qFromLittleEndian(unit.positionY);
    if (previous)
    {
        // Update follows the carrier before the item is dropped or replaced.
        edited.moveSimpleObject(previous, x, y);
        auto &item = edited.objects[size_t(previous)].disk;
        item.flags = qToLittleEndian(qFromLittleEndian(item.flags) & ~quint32(0x1000000));
        if (unit.heldItemClass == 211)
            unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) & ~quint32(0x2000000));
        unit.heldItemClass = 0;
        // SetHeldItem intentionally leaves occupantPointer pointing at the
        // previous item after a drop; the class byte determines whether it is used.
    }
    if (itemSlot)
    {
        auto &item = edited.objects[size_t(itemSlot)].disk;
        unit.occupantPointer =
            qToLittleEndian(qFromLittleEndian(objectArray.savedBase) +
                            quint32(itemSlot) * quint32(sizeof(bb::MapObjectDisk)));
        unit.heldItemClass = item.objectClass;
        item.flags = qToLittleEndian(qFromLittleEndian(item.flags) | quint32(0x1000000));
        if (unit.heldItemClass == 211)
            unit.flags = qToLittleEndian(qFromLittleEndian(unit.flags) | quint32(0x2000000));
        edited.moveSimpleObject(itemSlot, x, y);
    }
    *this = std::move(edited);
}
} // namespace bbmission
