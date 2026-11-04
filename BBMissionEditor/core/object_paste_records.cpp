#include "object_paste_records.h"
#include "object_slots.h"
#include "object_state.h"
#include "saved_players.h"
#include "spatial_rules.h"
#include <limits>
#include <stdexcept>

namespace bbmission
{
namespace
{
[[noreturn]] void reject(int slot, const QString &reason)
{
    throw std::runtime_error(
        QString("Cannot paste object #%1: %2").arg(slot).arg(reason).toStdString());
}
void shiftPair(int slot, quint8 &x, quint8 &y, QPoint delta, QSize size, bool required = false)
{
    if (!required && !x && !y)
        return;
    const qint64 nx = qint64(x) + delta.x(), ny = qint64(y) + delta.y();
    if (nx < 0 || ny < 0 || nx >= size.width() || ny >= size.height() || nx > 255 || ny > 255)
        reject(slot, "a saved movement/order coordinate would leave the destination map");
    x = quint8(nx);
    y = quint8(ny);
}
} // namespace

ObjectPasteRecords prepareObjectPasteRecords(const ObjectCopyPlan &copy,
                                             const NativeMap &destination, QPoint tileDelta)
{
    if (!copy.source)
        throw std::runtime_error("The object copy has no source snapshot");
    ObjectPasteRecords result;
    result.copy = planObjectCopy(*copy.source, copy.selected);
    result.tileDelta = tileDelta;
    const auto &source = *result.copy.source;
    const auto identities = availableObjectSlots(destination, result.copy.members.size());
    for (qsizetype index = 0; index < identities.size(); ++index)
        result.slotMapping.insert(result.copy.members[index], identities[index]);
    const QSize size(destination.header.width, destination.header.height);
    const auto base = qFromLittleEndian(destination.objectArray.savedBase);
    QMap<int, int> heightParents = result.copy.structuralParents;
    for (const auto &link : result.copy.links)
    {
        if (!link.internal)
            result.externalLinks.append(link);
        else if (link.kind == ObjectLinkKind::InsideBuilding)
            heightParents.insert(link.sourceSlot, link.targetSlot);
    }
    QMap<int, qint64> zDeltas;
    QSet<int> visiting;
    const auto zDelta = [&](auto &&self, int slot) -> qint64
    {
        if (zDeltas.contains(slot))
            return zDeltas[slot];
        if (visiting.contains(slot))
            reject(slot, "structural/containment height dependencies contain a cycle");
        visiting.insert(slot);
        qint64 delta;
        if (heightParents.contains(slot))
            delta = self(self, heightParents[slot]);
        else
        {
            const auto tile = result.copy.translatedTile(slot, tileDelta, size);
            const auto &original = source.objects[size_t(slot)].disk;
            delta = (int(destination.rows[size_t(tile.y())].tiles[size_t(tile.x())].elevation) -
                     int(source.rows[original.tileY].tiles[original.tileX].elevation)) *
                    qint64(65536);
        }
        visiting.remove(slot);
        zDeltas.insert(slot, delta);
        return delta;
    };
    for (int slot : result.copy.members)
    {
        const auto &original = source.objects[size_t(slot)];
        auto object = original;
        // Canonical runtime appearance first, then encode the destination's
        // disk convention. Before109, corpse/mushroom state occupies sex.
        object.disk = source.loadedObjectDisk(slot);
        auto &disk = object.disk;
        setSavedAppearanceState(disk, destination.scripts.version, disk.state);
        const auto position = result.copy.translatedPosition(slot, tileDelta, size);
        if (disk.objectClass == 83 && destination.scripts.version < 125 &&
            ((quint32(position.x()) & 0xffff) != 0x8000 ||
             (quint32(position.y()) & 0xffff) != 0x8000))
            reject(slot, "this destination MIS version centers mushrooms; fractional placement "
                         "requires version125 or newer");
        const qint64 z = qint64(qFromLittleEndian(disk.positionZ)) + zDelta(zDelta, slot);
        if (z < std::numeric_limits<qint32>::min() || z > std::numeric_limits<qint32>::max())
            reject(slot, "height would exceed the native coordinate range");
        disk.positionX = qToLittleEndian(qint32(position.x()));
        disk.positionY = qToLittleEndian(qint32(position.y()));
        disk.positionZ = qToLittleEndian(qint32(z));
        disk.tileX = quint8(position.x() >> 16);
        disk.tileY = quint8(position.y() >> 16);
        disk.tileZ = quint8(z >> 16);
        const bool moving = disk.going != 0;
        shiftPair(slot, disk.pathX, disk.pathY, tileDelta, size, moving);
        shiftPair(slot, disk.goalX, disk.goalY, tileDelta, size,
                  spatialRules[disk.objectClass].blocksTile);
        shiftPair(slot, disk.originalGoalX, disk.originalGoalY, tileDelta, size, moving);
        shiftPair(slot, disk.previousTileX, disk.previousTileY, tileDelta, size, moving);
        shiftPair(slot, disk.destinationX, disk.destinationY, tileDelta, size);
        disk.slotIndex = qToLittleEndian(qint32(result.slotMapping[slot]));
        disk.inUse = qToLittleEndian(quint32(1));
        disk.playerColor = savedPlayerColor(destination.afterObjects, disk.owner);
        for (const auto &link : objectLinkSpecs)
            disk.*link.member = 0;
        // Allocation markers cause native load to allocate independent storage;
        // the actual path/name/stock bytes remain in this record's auxiliary data.
        if (disk.pathPointer)
            disk.pathPointer = qToLittleEndian(quint32(1));
        if (disk.stockPointer)
            disk.stockPointer = qToLittleEndian(quint32(1));
        if (disk.objectClass == 98)
            disk.flagpost.villageNamePointer = qToLittleEndian(quint32(1));
        disk.nextPointer = disk.previousPointer = disk.spritePointer = 0;
        // Incoming attackers outside the copied group are not new attackers of
        // its clone. Rebuild this byte from the remapped physical target graph.
        disk.attackerCount = 0;
        disk.sortDepth = qToLittleEndian(
            qint32(qint64(position.x()) + position.y() + qMin(z, qint64(4 * 65536))));
        disk.previousRectLeft.fill(0);
        disk.previousRectTop.fill(0);
        disk.previousRectRight.fill(0);
        disk.previousRectBottom.fill(0);
        disk.screenLeft = disk.screenTop = disk.screenRight = disk.screenBottom = 0;
        disk.drawX = disk.drawY = 0;
        disk.onScreen = disk.redrawCount = disk.selectedByMask = 0;
        object.originalPacked.clear();
        object.originalDecoded.clear();
        result.records.insert(result.slotMapping[slot], std::move(object));
    }
    for (const auto &link : result.copy.links)
    {
        if (!link.internal)
            continue;
        auto &object = result.records[result.slotMapping[link.sourceSlot]].disk;
        for (const auto &spec : objectLinkSpecs)
            if (spec.kind == link.kind)
                object.*spec.member =
                    qToLittleEndian(base + quint32(result.slotMapping[link.targetSlot]) *
                                               quint32(sizeof(bb::MapObjectDisk)));
        if (link.kind == ObjectLinkKind::Target)
        {
            auto &count = result.records[result.slotMapping[link.targetSlot]].disk.attackerCount;
            if (count == 255)
                reject(link.targetSlot,
                       "the copied physical-target graph has more than 255 attackers");
            ++count;
        }
    }
    result.destination = std::make_shared<const NativeMap>(destination);
    return result;
}
} // namespace bbmission
