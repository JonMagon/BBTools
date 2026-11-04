#include "native_map.h"
#include "spatial_rules.h"
#include <algorithm>
#include <stdexcept>

namespace bbmission
{
void NativeMap::deleteObjects(const QList<int> &objectSlots)
{
    if (objectSlots.isEmpty())
        throw std::runtime_error("Select objects to delete");
    const auto base = qFromLittleEndian(objectArray.savedBase);
    const auto resolve = [&](quint32 saved)
    {
        const quint32 pointer = qFromLittleEndian(saved);
        if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
            return -1;
        const auto slot = (pointer - base) / sizeof(bb::MapObjectDisk);
        return slot && slot < objects.size() && objects[slot].present ? int(slot) : -1;
    };
    QSet<int> doomed;
    for (int slot : objectSlots)
    {
        if (slot <= 0 || slot >= int(objects.size()) || !objects[slot].present)
            throw std::runtime_error("The selection contains an object that no longer exists");
        doomed.insert(slot);
    }
    QMap<int, int> parents;
    // Match the existing root deletion's automatic companions. Do not detach
    // structural links: the individual native transition validates them.
    bool expanded = true;
    while (expanded)
    {
        expanded = false;
        const auto roots = doomed.values();
        for (int root : roots)
        {
            const auto &object = objects[root].disk;
            const int cls = object.objectClass;
            const int expected = cls == 150  ? 50
                                 : cls == 55 ? 197
                                 : cls == 67 ? 56
                                 : cls == 70 ? 71
                                             : -1;
            const int child = resolve(object.linkedObjectPointer);
            if (expected >= 0 && child > 0 && objects[child].disk.objectClass == expected)
            {
                parents[child] = root;
                if (!doomed.contains(child))
                {
                    doomed.insert(child);
                    expanded = true;
                }
            }
            if (!spatialRules[cls].building && !spatialRules[cls].finishedClass)
                continue;
            for (int i = 1; i < int(objects.size()); ++i)
            {
                const auto &entry = objects[i];
                if (entry.present &&
                    (entry.disk.objectClass == 114 || entry.disk.objectClass == 115 ||
                     entry.disk.objectClass == 116) &&
                    resolve(entry.disk.homePointer) == root)
                {
                    parents[i] = root;
                    if (!doomed.contains(i))
                    {
                        doomed.insert(i);
                        expanded = true;
                    }
                }
            }
        }
    }
    NativeMap removed = *this;
    constexpr auto references = std::array{
        &bb::MapObjectDisk::targetPointer,        &bb::MapObjectDisk::linkedObjectPointer,
        &bb::MapObjectDisk::workObjectPointer,    &bb::MapObjectDisk::goingToPointer,
        &bb::MapObjectDisk::homePointer,          &bb::MapObjectDisk::occupantPointer,
        &bb::MapObjectDisk::attackTargetPointer,  &bb::MapObjectDisk::insideBuildingPointer,
        &bb::MapObjectDisk::reachedObjectPointer, &bb::MapObjectDisk::spousePointer,
        &bb::MapObjectDisk::actionTargetPointer};
    for (int slot : doomed)
    {
        auto &object = removed.objects[slot].disk;
        for (auto member : references)
        {
            const int target = resolve(object.*member);
            if (!doomed.contains(target))
                continue;
            const bool structural =
                (member == &bb::MapObjectDisk::linkedObjectPointer &&
                 parents.value(target, -1) == slot) ||
                (member == &bb::MapObjectDisk::homePointer && parents.value(slot, -1) == target) ||
                (member == &bb::MapObjectDisk::insideBuildingPointer &&
                 parents.value(slot, -1) == target) ||
                (member == &bb::MapObjectDisk::occupantPointer && object.heldItemClass &&
                 (object.objectClass == 103 || object.objectClass == 104));
            if (!structural)
                object.*member = 0;
        }
    }
    auto pending = doomed.values();
    std::sort(pending.begin(), pending.end());
    while (!pending.isEmpty())
    {
        bool progress = false;
        QString failure = "Cannot delete the selected linked objects together";
        for (int i = 0; i < pending.size();)
        {
            const int slot = pending[i];
            if (!removed.objects[slot].present)
            {
                pending.removeAt(i);
                progress = true;
                continue;
            }
            const int parent = parents.value(slot, -1);
            if (parent > 0 && removed.objects[parent].present)
            {
                ++i;
                continue;
            }
            try
            {
                NativeMap attempt = removed;
                attempt.deleteSimpleObject(slot);
                removed = std::move(attempt);
                pending.removeAt(i);
                progress = true;
            }
            catch (const std::exception &error)
            {
                failure = QString("Cannot delete group: object #%1: %2")
                              .arg(slot)
                              .arg(QString::fromUtf8(error.what()));
                ++i;
            }
        }
        if (!progress)
            throw std::runtime_error(failure.toStdString());
    }
    *this = std::move(removed);
}
} // namespace bbmission
