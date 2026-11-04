#include "native_map.h"
#include <stdexcept>

namespace bbmission
{
namespace
{
bool loadedBolt(const bb::MapObjectDisk &launcher, const bb::MapObjectDisk &bolt)
{
    return bolt.objectClass == 71 && !bolt.activity && !bolt.going && !bolt.velocityX &&
           !bolt.velocityY && !bolt.velocityZ && !bolt.targetVelocityX && !bolt.targetVelocityY &&
           bolt.tileX == launcher.tileX && bolt.tileY == launcher.tileY &&
           qFromLittleEndian(bolt.positionX) == launcher.tileX * 65536 + 32768 &&
           qFromLittleEndian(bolt.positionY) == launcher.tileY * 65536 + 32768 &&
           qFromLittleEndian(bolt.positionZ) ==
               qint32(quint32(qFromLittleEndian(launcher.positionZ)) + 98304u) &&
           !(qFromLittleEndian(bolt.flags) & 0x1001000);
}
} // namespace
std::optional<BoltTrapAmmo> NativeMap::boltTrapAmmunition(int slot) const
{
    const int child = boltTrapProjectileSlot(slot);
    const auto &launcher = objects[slot].disk;
    if (launcher.activity == 22 && (!child || (child > 0 && objects[child].disk.objectClass == 71 &&
                                               objects[child].disk.activity == 23)))
        return BoltTrapAmmo::Spent;
    if (child > 0 && loadedBolt(launcher, objects[child].disk))
    {
        if (!launcher.activity)
            return BoltTrapAmmo::Loaded;
        if (launcher.activity == 21)
            return BoltTrapAmmo::FireOnFirstUpdate;
    }
    return {};
}
QString NativeMap::boltTrapAmmunitionError(int slot) const
{
    auto error = boltTrapDirectionError(slot);
    if (!error.isEmpty())
        return error.replace("cannot turn", "cannot change ammunition")
            .replace("for turning", "for ammunition edits");
    const auto &launcher = objects[slot].disk;
    if (launcher.owner > 4 || launcher.tileX >= header.width || launcher.tileY >= header.height)
        return "The saved launcher owner or position is outside the supported range";
    const int child = boltTrapProjectileSlot(slot);
    if (child > 0 && objects[child].disk.activity != 0 && objects[child].disk.activity != 23)
        return "The linked bolt has an unsupported saved activity";
    if (child > 0 && !objects[child].disk.activity)
    {
        const auto &bolt = objects[child].disk;
        if (bolt.going || bolt.pathPointer || bolt.velocityX || bolt.velocityY || bolt.velocityZ ||
            bolt.targetVelocityX || bolt.targetVelocityY)
            return "The unused linked bolt has unsupported saved movement";
    }
    return {};
}
void NativeMap::setBoltTrapAmmunition(int slot, BoltTrapAmmo ammunition)
{
    const auto error = boltTrapAmmunitionError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (ammunition != BoltTrapAmmo::Loaded && ammunition != BoltTrapAmmo::Spent &&
        ammunition != BoltTrapAmmo::FireOnFirstUpdate)
        throw std::runtime_error("Choose a supported launcher ammunition configuration");
    if (boltTrapAmmunition(slot) == ammunition)
        return;
    NativeMap edited = *this;
    const auto launcher = objects[slot].disk;
    const int child = boltTrapProjectileSlot(slot);
    if (ammunition == BoltTrapAmmo::Spent)
    {
        edited.objects[slot].disk.activity = 22;
        // A spent launcher retains an airborne linked bolt until it lands.
        // Remove only unused stationary ammo, using normal native deletion.
        if (child > 0 && !objects[child].disk.activity)
        {
            edited.objects[slot].disk.linkedObjectPointer = 0;
            edited.deleteObjectRecord(child);
        }
    }
    else
    {
        edited.objects[slot].disk.activity = 0;
        if (child <= 0 || !loadedBolt(launcher, objects[child].disk))
        {
            // OnArrival70 creates a fresh bolt at the tile center and replaces
            // the link, without deleting the former projectile or copying the
            // launcher's heading. Owner is the authored launcher's owner here.
            const int bolt = edited.createObjectRecord(
                71, launcher.tileX * 65536 + 32768, launcher.tileY * 65536 + 32768,
                qint32(quint32(qFromLittleEndian(launcher.positionZ)) + 98304u), launcher.owner, 0,
                {}, slot);
            edited.objects[slot].disk.linkedObjectPointer =
                qToLittleEndian(qFromLittleEndian(objectArray.savedBase) +
                                quint32(bolt * sizeof(bb::MapObjectDisk)));
        }
        // CleanupActivity has no side effects for the supported 0/21/22 states.
        edited.objects[slot].disk.activity = ammunition == BoltTrapAmmo::FireOnFirstUpdate ? 21 : 0;
    }
    *this = std::move(edited);
}
int NativeMap::boltTrapProjectileSlot(int slot) const
{
    if (slot <= 0 || slot >= int(objects.size()) || !objects[slot].present ||
        !qFromLittleEndian(objects[slot].disk.inUse) || objects[slot].disk.objectClass != 70)
        throw std::runtime_error("Choose an existing bolt-trap launcher");
    const quint32 pointer = qFromLittleEndian(objects[slot].disk.linkedObjectPointer);
    if (!pointer)
        return 0;
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
        return -1;
    const auto index = (pointer - base) / sizeof(bb::MapObjectDisk);
    if (!index || index >= objects.size() || !objects[index].present ||
        !qFromLittleEndian(objects[index].disk.inUse))
        return -1;
    return int(index);
}
QString NativeMap::boltTrapDirectionError(int slot) const
{
    if (slot <= 0 || slot >= int(objects.size()) || !objects[slot].present ||
        !qFromLittleEndian(objects[slot].disk.inUse) || objects[slot].disk.objectClass != 70)
        return "Choose an existing bolt-trap launcher";
    const auto &launcher = objects[slot].disk;
    if (qFromLittleEndian(launcher.health) <= 0 || (qFromLittleEndian(launcher.flags) & 0x1000))
        return "A dead launcher or one awaiting deletion cannot turn";
    if (launcher.activity != 0 && launcher.activity != 21 && launcher.activity != 22)
        return "This saved launcher activity is not supported for turning";
    const int child = boltTrapProjectileSlot(slot);
    if (child < 0)
        return "The saved projectile link cannot be resolved";
    if (child > 0 && (objects[child].disk.objectClass != 71 ||
                      (qFromLittleEndian(objects[child].disk.flags) & 0x1000)))
        return "The linked object is not an available bolt projectile";
    return {};
}
void NativeMap::setBoltTrapDirection(int slot, int quadrant)
{
    const auto error = boltTrapDirectionError(slot);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (quadrant < 0 || quadrant > 3)
        throw std::runtime_error("Choose one of the launcher's four directions");
    auto &launcher = objects[slot].disk;
    const quint8 heading = quint8((launcher.heading & 63) | (quadrant << 6));
    launcher.heading = heading;
    const int child = boltTrapProjectileSlot(slot);
    // Native cursor command 32 adds quarter turns and copies the resulting
    // heading to the linked bolt. It does not turn an airborne bolt's velocity.
    if (child > 0)
        objects[child].disk.heading = heading;
}
int NativeMap::trapLauncherSlot(int slot) const
{
    if (slot <= 0 || slot >= int(objects.size()) || !objects[slot].present ||
        !qFromLittleEndian(objects[slot].disk.inUse) || objects[slot].disk.objectClass != 72)
        throw std::runtime_error("Choose an existing bolt-trap trigger");
    const quint32 pointer = qFromLittleEndian(objects[slot].disk.homePointer);
    if (!pointer)
        return 0;
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    if (pointer < base || (pointer - base) % sizeof(bb::MapObjectDisk))
        return -1;
    const auto index = (pointer - base) / sizeof(bb::MapObjectDisk);
    if (!index || index >= objects.size() || !objects[index].present ||
        !qFromLittleEndian(objects[index].disk.inUse))
        return -1;
    return int(index);
}
void NativeMap::setTrapLauncher(int slot, int launcherSlot)
{
    const int previous = trapLauncherSlot(slot);
    auto &trigger = objects[slot].disk;
    if (qFromLittleEndian(trigger.flags) & 0x1000)
        throw std::runtime_error("A trigger awaiting deletion cannot change its launcher");
    if (launcherSlot < 0 || launcherSlot >= int(objects.size()) || launcherSlot == slot)
        throw std::runtime_error("Choose a bolt-trap launcher or None");
    if (launcherSlot)
    {
        const auto &launcher = objects[launcherSlot];
        if (!launcher.present || !qFromLittleEndian(launcher.disk.inUse) ||
            launcher.disk.objectClass != 70 || qFromLittleEndian(launcher.disk.health) <= 0 ||
            (qFromLittleEndian(launcher.disk.flags) & 0x1000))
            throw std::runtime_error("Choose a living bolt-trap launcher");
    }
    if (previous == launcherSlot)
        return;
    const quint32 base = qFromLittleEndian(objectArray.savedBase);
    const auto pointer = qToLittleEndian(base + quint32(slot * sizeof(bb::MapObjectDisk)));
    // SetHome453b20 clears an old peasant hut's matching occupant slot even
    // for an unusual non-resident record. Preserve that native repair behavior.
    if (previous > 0 && objects[previous].disk.objectClass == 2)
    {
        auto &house = objects[previous].disk;
        if (house.occupantPointer == pointer)
            house.occupantPointer = 0;
        else if (house.attackTargetPointer == pointer)
            house.attackTargetPointer = 0;
    }
    // Trigger ownership controls hostile contacts. The native home/launcher
    // reference does not require matching owners, and has no reciprocal link.
    trigger.homePointer =
        launcherSlot ? qToLittleEndian(base + quint32(launcherSlot * sizeof(trigger))) : 0;
}
} // namespace bbmission
