#include "native_map.h"
#include <stdexcept>

namespace bbmission
{
namespace
{
const bb::MapObjectDisk &spring(const NativeMap &map, int slot)
{
    if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[size_t(slot)].present ||
        !qFromLittleEndian(map.objects[size_t(slot)].disk.inUse) ||
        map.objects[size_t(slot)].disk.objectClass != 144)
        throw std::runtime_error("Select a live water spring");
    const auto &object = map.objects[size_t(slot)].disk;
    if (object.tileX >= map.header.width || object.tileY >= map.header.height ||
        (qFromLittleEndian(object.positionX) >> 16) != object.tileX ||
        (qFromLittleEndian(object.positionY) >> 16) != object.tileY ||
        (qFromLittleEndian(object.flags) & 0x1001000))
        throw std::runtime_error("The spring has an invalid, carried or removed position");
    return object;
}
} // namespace
void NativeMap::setSpringWaterLevel(int slot, int level)
{
    const auto &object = spring(*this, slot);
    if (level < 0 || level > 3)
        throw std::runtime_error("Spring water level must be 0–3");
    if (object.water == level && rows[object.tileY].tiles[object.tileX].texture == 45 + level)
        return;
    if (object.tileX < 4 || object.tileY < 4 || object.tileX >= header.width - 4 ||
        object.tileY >= header.height - 4)
        throw std::runtime_error("Spring terrain needs a four-cell map margin");
    // SlowTick(spring) and OnArrival(spring) pair the water byte with tile45–48.
    // Preserve the visitor reservation and its remaining timeout independently.
    const QPoint tile(object.tileX, object.tileY);
    NativeMap changed = *this;
    changed.objects[size_t(slot)].disk.water = quint8(level);
    if (object.water != level && !object.state)
        changed.objects[size_t(slot)].disk.timer = 5;
    changed.paintBuildingTerrain({tile}, quint8(45 + level), 1);
    *this = std::move(changed);
}
void NativeMap::setSpringReserved(int slot, bool reserved)
{
    const auto &object = spring(*this, slot);
    if ((object.state != 0) == reserved)
        return; // Keep noncanonical true values and in-progress timeout intact.
    auto &edited = objects[size_t(slot)].disk;
    edited.state = quint8(reserved);
    if (reserved)
        edited.timer = 5; // Normal timeout installed by SlowTick while refilling.
}
void NativeMap::setSpringReservationTimeout(int slot, int updates)
{
    const auto &object = spring(*this, slot);
    if (!object.state)
        throw std::runtime_error("Only a reserved spring uses a visitor timeout");
    if (updates < 1 || updates > 256)
        throw std::runtime_error("Spring reservation timeout must be 1–256 slow updates");
    objects[size_t(slot)].disk.timer = quint8(updates == 256 ? 0 : updates);
}
} // namespace bbmission
