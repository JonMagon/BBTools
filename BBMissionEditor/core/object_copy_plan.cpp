#include "object_copy_plan.h"
#include "held_item.h"
#include "spatial_rules.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace bbmission
{
namespace
{
[[noreturn]] void reject(int slot, const QString &reason)
{
    throw std::runtime_error(
        QString("Cannot copy object #%1: %2").arg(slot).arg(reason).toStdString());
}
bool live(const NativeMap &map, int slot)
{
    return slot > 0 && slot < int(map.objects.size()) && map.objects[size_t(slot)].present &&
           qFromLittleEndian(map.objects[size_t(slot)].disk.inUse);
}
int resolve(const NativeMap &map, quint32 saved)
{
    const quint64 pointer = qFromLittleEndian(saved);
    const quint64 base = qFromLittleEndian(map.objectArray.savedBase);
    if (!pointer || pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
        return -1;
    const quint64 slot = (pointer - base) / sizeof(bb::MapObjectDisk);
    if (slot >= map.objects.size() || !live(map, int(slot)))
        return -1;
    return int(slot);
}
void validateMember(const NativeMap &map, int slot)
{
    const auto &entry = map.objects[size_t(slot)];
    const auto &object = entry.disk;
    if (object.owner > 4)
        reject(slot, "invalid owner");
    if (object.tileX >= map.header.width || object.tileY >= map.header.height)
        reject(slot, "saved tile is outside the map");
    const auto position = map.loadedObjectPosition(slot);
    if (position.x() < 0 || position.y() < 0 || position.x() >= map.header.width ||
        position.y() >= map.header.height || int(position.x()) != object.tileX ||
        int(position.y()) != object.tileY)
        reject(slot, "position and saved tile disagree");
    const qsizetype auxiliary = (object.pathPointer ? object.pathLength : 0) +
                                (object.objectClass == 98 ? sizeof(bb::VillageNameDisk) : 0) +
                                (object.stockPointer ? sizeof(bb::StockWordDisk) : 0);
    if (entry.auxiliary.size() != auxiliary)
        reject(slot, "saved path, village name or stock storage is incomplete");
}
} // namespace

ObjectCopyPlan planObjectCopy(const NativeMap &source, const QList<int> &selection)
{
    if (selection.isEmpty())
        throw std::runtime_error("Select objects to copy");
    ObjectCopyPlan result;
    QSet<int> members;
    for (int slot : selection)
    {
        if (!live(source, slot))
            reject(slot, "the object no longer exists");
        if (!members.contains(slot))
            result.selected.append(slot);
        members.insert(slot);
    }
    bool expanded;
    QMap<int, int> transportParents;
    do
    {
        expanded = false;
        const auto family = [&](int parent, int child, bool structural = true)
        {
            if (!members.contains(parent) && !members.contains(child))
                return;
            auto &parents = structural ? result.structuralParents : transportParents;
            if (parents.contains(child) && parents[child] != parent)
                reject(child, "multiple parents claim the same companion");
            parents[child] = parent;
            for (int slot : {parent, child})
                if (!members.contains(slot))
                {
                    members.insert(slot);
                    expanded = true;
                }
        };
        for (int slot = 1; slot < int(source.objects.size()); ++slot)
        {
            if (!live(source, slot))
                continue;
            const auto &object = source.objects[size_t(slot)].disk;
            if (object.objectClass == 103 || object.objectClass == 104)
            {
                const auto cargo = [&](quint32 saved, int expected, bool hidden)
                {
                    const int child = resolve(source, saved);
                    if (!members.contains(slot) && !members.contains(child))
                        return;
                    if (child <= 0 || child == slot ||
                        source.objects[size_t(child)].disk.objectClass != expected ||
                        (hidden && !(qFromLittleEndian(source.objects[size_t(child)].disk.flags) &
                                     0x1000000)))
                        reject(slot, "the carried-object record does not match its carrier");
                    // Native transport follows XY but retains the carried
                    // record's own saved Z. This is not a building-height dependency.
                    family(slot, child, false);
                };
                if (object.heldItemClass)
                    cargo(object.occupantPointer, object.heldItemClass, true);
                if (object.carriedResource == 13 || object.carriedResource == 14)
                    cargo(object.workObjectPointer, object.carriedResource == 14 ? 58 : 103, false);
            }
            const int expected = object.objectClass == 150  ? 50
                                 : object.objectClass == 55 ? 197
                                 : object.objectClass == 67 ? 56
                                 : object.objectClass == 70 ? 71
                                                            : -1;
            const int linked = resolve(source, object.linkedObjectPointer);
            if (linked > 0 && expected >= 0 &&
                source.objects[size_t(linked)].disk.objectClass == expected)
                family(slot, linked);
            if (object.objectClass == 114 || object.objectClass == 115 || object.objectClass == 116)
            {
                const int parent = resolve(source, object.homePointer);
                if (parent > 0)
                {
                    const auto &rule =
                        spatialRules[source.objects[size_t(parent)].disk.objectClass];
                    if (rule.building || rule.finishedClass)
                        family(parent, slot);
                }
            }
        }
    } while (expanded);
    result.members = members.values();
    std::sort(result.members.begin(), result.members.end());
    for (int slot : result.members)
    {
        validateMember(source, slot);
        const auto &object = source.objects[size_t(slot)].disk;
        if (isHeldArtifactClass(object.objectClass) &&
            (qFromLittleEndian(object.flags) & 0x1000000) && !transportParents.contains(slot))
            reject(slot, "the carried artifact has no valid carrier");
    }
    for (int slot = 1; slot < int(source.objects.size()); ++slot)
    {
        if (!live(source, slot))
            continue;
        const auto &object = source.objects[size_t(slot)].disk;
        for (const auto &link : objectLinkSpecs)
        {
            const auto pointer = object.*link.member;
            if (!pointer)
                continue;
            const int target = resolve(source, pointer);
            if (members.contains(slot) && target < 0)
                reject(slot, QString("%1 reference cannot be resolved").arg(link.name));
            if (members.contains(slot) || members.contains(target))
                result.links.append(
                    {slot, target, link.kind, members.contains(slot) && members.contains(target)});
        }
    }
    const auto &anchor = source.objects[size_t(result.selected.front())].disk;
    result.anchorTile = {anchor.tileX, anchor.tileY};
    result.source = std::make_shared<const NativeMap>(source);
    return result;
}

ObjectCopyPlan includeReferencedObjects(const ObjectCopyPlan &copy)
{
    if (!copy.source)
        throw std::runtime_error("The object copy has no source snapshot");
    auto result = planObjectCopy(*copy.source, copy.selected);
    for (;;)
    {
        QSet<int> members(result.members.begin(), result.members.end());
        auto queue = result.members;
        for (qsizetype index = 0; index < queue.size(); ++index)
        {
            const int slot = queue[index];
            for (const auto &spec : objectLinkSpecs)
            {
                const auto saved = result.source->objects[size_t(slot)].disk.*spec.member;
                if (!saved)
                    continue;
                const int target = resolve(*result.source, saved);
                if (target < 0)
                    reject(slot, QString("%1 reference cannot be resolved").arg(spec.name));
                if (!members.contains(target))
                {
                    members.insert(target);
                    queue.append(target);
                }
            }
        }
        if (members.size() == result.members.size())
            return result;
        auto selection = members.values();
        std::sort(selection.begin(), selection.end());
        // Retain the original anchor while making reference inclusion explicit
        // in the new selection, so later validation cannot silently drop it.
        selection.removeAll(copy.selected.front());
        selection.prepend(copy.selected.front());
        result = planObjectCopy(*copy.source, selection);
    }
}
QPoint ObjectCopyPlan::translatedTile(int slot, QPoint delta, QSize destinationSize) const
{
    const auto position = translatedPosition(slot, delta, destinationSize);
    return {position.x() >> 16, position.y() >> 16};
}
QPoint ObjectCopyPlan::translatedPosition(int slot, QPoint delta, QSize destinationSize) const
{
    if (!source || !members.contains(slot) || !live(*source, slot) ||
        destinationSize.width() <= 0 || destinationSize.height() <= 0)
        reject(slot, "invalid copy plan or destination dimensions");
    const auto original = source->loadedObjectPosition(slot);
    const qint64 x = qRound64(original.x() * 65536) + qint64(delta.x()) * 65536;
    const qint64 y = qRound64(original.y() * 65536) + qint64(delta.y()) * 65536;
    if (x < 0 || y < 0 || x > std::numeric_limits<qint32>::max() ||
        y > std::numeric_limits<qint32>::max() || x >= qint64(destinationSize.width()) * 65536 ||
        y >= qint64(destinationSize.height()) * 65536)
        reject(slot, "the destination leaves the map");
    return {qint32(x), qint32(y)};
}
} // namespace bbmission
