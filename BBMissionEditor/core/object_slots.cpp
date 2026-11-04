#include "object_slots.h"
#include "native_map.h"
#include "object_references.h"
#include "saved_players.h"
#include <limits>
#include <stdexcept>

namespace bbmission
{
QList<int> availableObjectSlots(const NativeMap &map, int count)
{
    if (count < 1 || count > 4999)
        throw std::runtime_error("Choose between 1 and 4999 new object identities");
    const auto references = scriptObjectReferences(map.scripts);
    if (!references.unverified.isEmpty())
        throw std::runtime_error(("Cannot assign a new object slot: cannot verify references in " +
                                  references.unverified)
                                     .toStdString());
    QSet<int> reserved;
    for (auto it = references.bySlot.cbegin(); it != references.bySlot.cend(); ++it)
        reserved.insert(it.key());
    const auto base = qFromLittleEndian(map.objectArray.savedBase);
    if (!base)
        throw std::runtime_error("Native object array has no saved base address");
    const auto players = savedObjectReferences(map.afterObjects, base, map.scripts.version);
    for (auto it = players.cbegin(); it != players.cend(); ++it)
        reserved.insert(it.key());
    for (int slot = 0; slot < int(map.objects.size()); ++slot)
    {
        const auto &entry = map.objects[size_t(slot)];
        if (entry.present)
            reserved.insert(slot);
        if (!entry.present || !qFromLittleEndian(entry.disk.inUse))
            continue;
        for (const auto saved : objectReferences(entry.disk))
        {
            const quint64 pointer = qFromLittleEndian(saved);
            if (pointer >= base && (pointer - base) % sizeof(bb::MapObjectDisk) == 0)
            {
                const auto index = (pointer - base) / sizeof(bb::MapObjectDisk);
                if (index < 5000)
                    reserved.insert(int(index));
            }
        }
    }
    QList<int> result;
    for (int slot = 1; slot < 5000 && result.size() < count; ++slot)
    {
        if (reserved.contains(slot))
            continue;
        if (quint64(base) + quint64(slot) * sizeof(bb::MapObjectDisk) >
            std::numeric_limits<quint32>::max())
            throw std::runtime_error("New object identity exceeds the native pointer range");
        result.append(slot);
    }
    if (result.size() != count)
        throw std::runtime_error("No unreferenced free native object slot is available");
    return result;
}
} // namespace bbmission
