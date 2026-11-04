#include "object_paste_spatial.h"
#include "spatial_rules.h"
#include <algorithm>
#include <stdexcept>

namespace bbmission
{
namespace
{
QList<int> nativeList(const NativeMap &map)
{
    QList<int> result;
    QSet<int> seen;
    const auto base = qFromLittleEndian(map.objectArray.savedBase);
    quint32 previous = 0;
    for (auto pointer = qFromLittleEndian(map.objectArray.listHead); pointer;)
    {
        if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
            throw std::runtime_error("Invalid native draw-list reference");
        const auto index = (pointer - base) / sizeof(bb::MapObjectDisk);
        if (!index || index >= map.objects.size() || seen.contains(int(index)))
            throw std::runtime_error("Invalid or cyclic native draw list");
        const auto &entry = map.objects[index];
        if (!entry.present || !entry.disk.inUse ||
            qFromLittleEndian(entry.disk.previousPointer) != previous)
            throw std::runtime_error("Inconsistent native draw-list links");
        result.append(int(index));
        seen.insert(int(index));
        previous = pointer;
        pointer = qFromLittleEndian(entry.disk.nextPointer);
    }
    return result;
}
} // namespace
QMap<int, int> NativeMap::pasteObjects(const ObjectCopyPlan &copy, QPoint tileDelta,
                                       ObjectPasteRecords *preview)
{
    if (preview)
        *preview = {};
    const auto prepared = prepareObjectPasteRecords(copy, *this, tileDelta);
    if (preview)
        *preview = prepared;
    for (const auto &link : prepared.externalLinks)
        if (prepared.copy.members.contains(link.sourceSlot))
            throw std::runtime_error("The copy has external object relationships; explicitly "
                                     "include referenced objects before pasting");
    const auto conflicts = objectPasteConflicts(prepared);
    if (!conflicts.isEmpty())
    {
        const auto &conflict = conflicts.front();
        throw std::runtime_error(QString("Cannot paste object #%1 at (%2, %3): %4")
                                     .arg(conflict.sourceSlot)
                                     .arg(conflict.tile.x())
                                     .arg(conflict.tile.y())
                                     .arg(conflict.reason)
                                     .toStdString());
    }
    const auto unitClaims = prepareObjectPasteUnitClaims(prepared);
    const auto colliders = prepareObjectPasteColliderClaims(prepared);
    const auto ground = prepareObjectPasteGroundClaims(prepared);
    auto order = nativeList(*prepared.copy.source);
    order.erase(std::remove_if(order.begin(), order.end(),
                               [&](int slot) { return !prepared.slotMapping.contains(slot); }),
                order.end());
    if (order.size() != prepared.copy.members.size())
        throw std::runtime_error("A copied object is missing from the source draw list");
    nativeList(*this);
    NativeMap edited = *this;
    const auto lastSlot = prepared.records.lastKey();
    if (lastSlot >= int(edited.objects.size()))
        edited.objects.resize(size_t(lastSlot + 1));
    edited.objectArray.slotCount = qToLittleEndian(qint32(edited.objects.size()));
    for (auto entry = prepared.records.begin(); entry != prepared.records.end(); ++entry)
        edited.objects[size_t(entry.key())] = entry.value();
    // Claims are validated against the original destination. Applying units
    // first preserves overlaps already present inside the copied group.
    applyObjectPasteUnitClaims(edited, unitClaims);
    applyObjectPasteColliderClaims(edited, colliders);
    edited.applyPasteGroundClaims(ground);
    const auto base = qFromLittleEndian(edited.objectArray.savedBase);
    // Reverse source order preserves relative order for equal-depth sprites:
    // native insertion starts at the head before ResortByDepth.
    for (auto item = order.crbegin(); item != order.crend(); ++item)
    {
        const int slot = prepared.slotMapping.value(*item);
        auto &object = edited.objects[size_t(slot)].disk;
        const auto pointer = base + quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
        object.previousPointer = 0;
        object.nextPointer = edited.objectArray.listHead;
        if (const auto head = qFromLittleEndian(edited.objectArray.listHead))
            edited.objects[(head - base) / sizeof(bb::MapObjectDisk)].disk.previousPointer =
                qToLittleEndian(pointer);
        edited.objectArray.listHead = qToLittleEndian(pointer);
        edited.resortObject(slot);
        edited.revealObjectSight(slot);
    }
    for (auto entry = prepared.records.begin(); entry != prepared.records.end(); ++entry)
    {
        const auto &object = edited.objects[size_t(entry.key())].disk;
        const auto cls = object.objectClass;
        if (cls == 29 || cls == 82 || cls == 129 || cls == 169 || cls == 219)
            edited.refreshWallConnections(cls, object.tileX, object.tileY, object.tileX,
                                          object.tileY);
        if (cls == 74)
            edited.refreshBridgeConnections(object.tileX, object.tileY, object.tileX, object.tileY);
        if (hasBuildingEntrance(cls))
            edited.connectBuildingRoad(entry.key());
    }
    nativeList(edited);
    *this = std::move(edited);
    return prepared.slotMapping;
}
} // namespace bbmission
