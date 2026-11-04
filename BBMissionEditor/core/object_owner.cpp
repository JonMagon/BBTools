#include "native_map.h"
#include "saved_players.h"
#include <stdexcept>

namespace bbmission
{
void NativeMap::changeObjectOwner(int slot, quint8 owner)
{
    // MapObject::ChangeOwner, 0x435070. The goal reservation changes for
    // every class. A linked object's owner/color are assigned directly.
    auto &disk = objects.at(size_t(slot)).disk;
    if (owner > 4 || disk.owner > 4)
    {
        throw std::runtime_error("Object owner must be 0–4");
    }
    if (owner == disk.owner)
    {
        return;
    }
    if (disk.goalX >= header.width || disk.goalY >= header.height)
    {
        throw std::runtime_error("Cannot change owner: saved goal is outside the native map");
    }
    const auto color = savedPlayerColor(afterObjects, owner);
    bb::MapObjectDisk *linked = nullptr;
    if (const auto pointer = qFromLittleEndian(disk.linkedObjectPointer))
    {
        const auto base = qFromLittleEndian(objectArray.savedBase);
        if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk) ||
            (pointer - base) / sizeof(bb::MapObjectDisk) >= objects.size())
        {
            throw std::runtime_error("Cannot change owner: invalid linked object reference");
        }
        const auto &entry = objects[(pointer - base) / sizeof(bb::MapObjectDisk)];
        if (!entry.present || !qFromLittleEndian(entry.disk.inUse))
        {
            throw std::runtime_error("Cannot change owner: linked object is absent");
        }
        linked = &objects[(pointer - base) / sizeof(bb::MapObjectDisk)].disk;
    }
    auto &goal = rows[size_t(disk.goalY)].tiles[size_t(disk.goalX)];
    goal.occupancyMask &= quint8(~(1 << disk.owner));
    disk.owner = owner;
    disk.playerColor = color;
    goal.occupancyMask |= quint8(1 << owner);
    if (linked)
    {
        linked->owner = owner;
        linked->playerColor = color;
    }
    // Native player object counters are rebuilt by loadmission/RecountObjects.
}
} // namespace bbmission
