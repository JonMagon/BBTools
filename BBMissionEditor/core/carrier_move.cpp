#include "native_map.h"
#include <stdexcept>
#include <utility>

namespace bbmission
{
void NativeMap::moveItemCarrier(int slot, qint32 x, qint32 y, bool interior)
{
    const auto &carrier = objects.at(size_t(slot)).disk;
    const auto reject = [slot](const QString &message)
    {
        throw std::runtime_error(
            QString("Cannot move carrier #%1: %2").arg(slot).arg(message).toStdString());
    };
    if (carrier.activity)
    {
        reject("the carrier must not be actively working");
    }
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    const auto resolve = [&](quint32 pointer)
    {
        const quint64 offset = quint64(pointer) - base;
        const auto index = offset / sizeof(bb::MapObjectDisk);
        if (!pointer || pointer < base || offset % sizeof(bb::MapObjectDisk) ||
            index >= objects.size() || index == size_t(slot) || !objects[size_t(index)].present ||
            !qFromLittleEndian(objects[size_t(index)].disk.inUse))
        {
            reject("invalid carried-object reference");
        }
        return int(index);
    };
    QVector<int> companions;
    // Update follows work_object for prisoner/corpse transport before held items.
    if (carrier.carriedResource == 13 || carrier.carriedResource == 14)
    {
        const int index = resolve(qFromLittleEndian(carrier.workObjectPointer));
        const auto &cargo = objects[size_t(index)].disk;
        if ((carrier.carriedResource == 14 && cargo.objectClass != 58) ||
            (carrier.carriedResource == 13 &&
             (cargo.objectClass != 103 || cargo.activity || cargo.going ||
              qFromLittleEndian(cargo.pathPointer))) ||
            qFromLittleEndian(cargo.linkedObjectPointer))
        {
            reject("invalid corpse/prisoner transport state");
        }
        companions.append(index);
    }
    if (carrier.heldItemClass)
    {
        const int index = resolve(qFromLittleEndian(carrier.occupantPointer));
        const auto &item = objects[size_t(index)].disk;
        if (item.objectClass != carrier.heldItemClass ||
            !(qFromLittleEndian(item.flags) & 0x1000000) ||
            qFromLittleEndian(item.linkedObjectPointer) || companions.contains(index))
        {
            reject("the held-item record does not match the carrier");
        }
        companions.append(index);
    }
    for (int companion : companions)
    {
        const quint32 pointer = base + quint32(companion) * quint32(sizeof(bb::MapObjectDisk));
        for (size_t index = 0; index < objects.size(); ++index)
        {
            const auto &entry = objects[index];
            const auto &other = entry.disk;
            if (index == size_t(slot) || !entry.present || !qFromLittleEndian(other.inUse) ||
                (other.objectClass != 103 && other.objectClass != 104))
            {
                continue;
            }
            if ((other.heldItemClass && qFromLittleEndian(other.occupantPointer) == pointer) ||
                ((other.carriedResource == 13 || other.carriedResource == 14) &&
                 qFromLittleEndian(other.workObjectPointer) == pointer))
            {
                reject("a carried object is shared by multiple carriers");
            }
        }
    }
    NativeMap moved = *this;
    moved.validateStandingUnitMove(slot, x, y, true, interior);
    moved.moveSimpleObject(slot, x, y, interior);
    for (int companion : companions)
    {
        // Match Update's MoveTo: XY follows the carrier, Z/flags stay unchanged.
        moved.objects[size_t(companion)].disk.insideBuildingPointer = 0;
        moved.moveSimpleObject(companion, x, y, interior);
    }
    *this = std::move(moved);
}

bool NativeMap::hasTransportCarrier(int slot) const
{
    const quint32 pointer = qFromLittleEndian(objectArray.savedBase) +
                            quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
    for (const auto &entry : objects)
    {
        const auto &other = entry.disk;
        if (entry.present && qFromLittleEndian(other.inUse) &&
            (other.objectClass == 103 || other.objectClass == 104) &&
            (other.carriedResource == 13 || other.carriedResource == 14) &&
            qFromLittleEndian(other.workObjectPointer) == pointer)
        {
            return true;
        }
    }
    return false;
}
} // namespace bbmission
