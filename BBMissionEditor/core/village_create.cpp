#include "native_map.h"
#include <stdexcept>
#include <utility>

namespace bbmission
{
int NativeMap::createVillage(qint32 x, qint32 y, quint8 owner)
{
    const int tx = x >> 16, ty = y >> 16;
    if (tx < 4 || ty < 9 || tx >= header.width - 6 || ty >= header.height - 6 ||
        (quint32(x) & 0xffff) != 0x8000 || (quint32(y) & 0xffff) != 0x8000)
        throw std::runtime_error(
            "Starting village needs cell centers and room for the full settlement");
    const qint32 z = qint32(rows[size_t(ty)].tiles[size_t(tx)].elevation) * 65536;
    NativeMap village = *this;
    // SpawnVillage (0x4214f0): flag first, campfire (including four residents
    // and a hut) second, spring last. Construction order determines slots.
    village.createObject(98, x + 2 * 65536, y - 3 * 65536, z, owner);
    const int campfire = village.createObject(143, x, y, z, owner);
    village.createObject(144, x - 65536, y + 2 * 65536, z, owner);
    *this = std::move(village);
    return campfire;
}
} // namespace bbmission
