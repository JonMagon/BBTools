#include "firebomb.h"
#include <limits>
#include <stdexcept>

namespace bbmission
{
QString firebombReloadError(const NativeMap &map, int slot)
{
    if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present ||
        !map.objects[slot].disk.inUse || map.objects[slot].disk.objectClass != 67)
        return "Choose an existing fireball launcher";
    const auto &source = map.objects[slot].disk;
    if (qFromLittleEndian(source.flags) & 0x1001000 || source.insideBuildingPointer)
        return "A carried, contained or disappearing launcher cannot reload";
    if (source.activity)
        return source.activity == 58 ? "Wait for the firing animation before editing reload time"
                                     : "This saved launcher phase does not support reload edits";
    const auto pointer = qFromLittleEndian(source.linkedObjectPointer);
    if (pointer)
    {
        const auto base = qFromLittleEndian(map.objectArray.savedBase);
        if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk) ||
            (pointer - base) / sizeof(bb::MapObjectDisk) >= map.objects.size())
            return "The linked fireball reference is invalid";
        const auto &projectile = map.objects[(pointer - base) / sizeof(bb::MapObjectDisk)];
        if (!projectile.present || !projectile.disk.inUse || projectile.disk.objectClass != 56)
            return "The linked object is not a live fireball";
    }
    return {};
}
void changeFirebombReload(NativeMap &map, int slot, int updates)
{
    const auto error = firebombReloadError(map, slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (updates < 0 || updates > 255)
        throw std::runtime_error("Reload time must be 0 (Ready) to 255 object updates");
    const auto source = map.objects[slot].disk;
    if (updates == source.timer)
        return;
    if (updates)
    {
        // This changes the saved countdown only. Expiry is left to original
        // Update, which overwrites the link without deleting the old fireball.
        map.objects[slot].disk.timer = quint8(updates);
        return;
    }
    // Author the same completion as the 1 -> 0 branch of Update449c50,
    // without ticking the rest of the world or entering the firing animation.
    NativeMap edited = map;
    const auto add = [](qint32 saved, int offset)
    {
        const auto result = qint64(qFromLittleEndian(saved)) + offset;
        if (result < std::numeric_limits<qint32>::min() ||
            result > std::numeric_limits<qint32>::max())
            throw std::runtime_error(
                "Replacement fireball position exceeds native fixed-point bounds");
        return qint32(result);
    };
    const int projectile =
        edited.createObject(56, add(source.positionX, 1024), add(source.positionY, 1024),
                            add(source.positionZ, 0x7fff), source.owner);
    auto &launcher = edited.objects[slot].disk;
    launcher.linkedObjectPointer =
        qToLittleEndian(qFromLittleEndian(edited.objectArray.savedBase) +
                        quint32(projectile) * quint32(sizeof(bb::MapObjectDisk)));
    launcher.frame = launcher.timer = 0;
    map = std::move(edited);
}
} // namespace bbmission
