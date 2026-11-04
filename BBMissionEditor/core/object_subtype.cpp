#include "native_map.h"
#include "unit_subtype_rules.h"
#include <algorithm>
#include <stdexcept>

namespace bbmission
{
void NativeMap::changeObjectSubtype(int slot, quint8 subtype)
{
    applyObjectSubtype(slot, subtype, false);
}

void NativeMap::applyObjectSubtype(int slot, quint8 subtype, bool initialize)
{
    auto &disk = objects.at(size_t(slot)).disk;
    if (subtype == disk.unitType && !initialize)
    {
        return;
    }
    if (subtype >= unitSubtypeRules.size())
    {
        throw std::runtime_error("Subtype must be a confirmed unit type (0–33)");
    }
    // Native SetSex has a direct-assignment branch for these generators.
    if (disk.objectClass == 171 || disk.objectClass == 191)
    {
        disk.unitType = subtype;
        return;
    }
    if ((disk.objectClass != 103 && disk.objectClass != 104) || !subtype ||
        (!disk.unitType && !initialize) || disk.unitType >= unitSubtypeRules.size())
    {
        throw std::runtime_error(
            "Subtype changes currently require a villager, creature or supported generator");
    }
    if (subtype == 26 || disk.unitType == 26)
    {
        throw std::runtime_error(
            "Demon subtype transitions require shadow creation/removal and are not supported yet");
    }
    if (disk.activity || disk.going || disk.pathPointer || disk.insideBuildingPointer ||
        disk.linkedObjectPointer || disk.workObjectPointer || disk.goingToPointer ||
        disk.heldItemClass || disk.carriedResource || (qFromLittleEndian(disk.flags) & 0x1000000) ||
        hasTransportCarrier(slot))
    {
        throw std::runtime_error(
            "Subtype changes require an idle exterior unit without cargo or linked objects");
    }
    if ((disk.unitType == 4 || disk.unitType == 5 || disk.unitType == 6) && disk.homePointer)
    {
        throw std::runtime_error("Changing this worker subtype requires native workplace "
                                 "detachment; unassign its home first");
    }
    if (disk.tileX >= header.width || disk.tileY >= header.height)
    {
        throw std::runtime_error("Cannot change subtype outside the native map");
    }
    applyUnitSubtypeFields(slot, subtype);
}
void NativeMap::applyUnitSubtypeFields(int slot, quint8 subtype)
{
    auto &disk = objects.at(size_t(slot)).disk;
    // MapObject::SetSex, 0x437f30; transient redraw state is not serialized anew.
    const auto &rule = unitSubtypeRules[subtype];
    const auto oldMaximum = qFromLittleEndian(disk.maximumHealth);
    const double ratio = oldMaximum ? double(qFromLittleEndian(disk.health)) / oldMaximum : 0.0;
    const auto health = qint16(quint16(qint64(double(rule.health) * ratio)));
    disk.health = qToLittleEndian(std::min(health, qint16(rule.health)));
    disk.maximumHealth = qToLittleEndian(qint16(rule.health));
    disk.unitType = subtype;
    disk.attackStyle = rule.attackStyle;
    disk.attackRange = rule.attackRange;
    disk.visionRadius = std::max(quint8(7), rule.vision);
    disk.maximumSpeed = disk.speed = rule.speed;
    qint32 factor = qint32(((qint64(disk.speed) * 65536 / 48) * 98304 + 0x8000) >> 16);
    if (rows[size_t(disk.tileY)].tiles[size_t(disk.tileX)].road)
    {
        factor = qint32((qint64(factor) * 80000 + 0x8000) >> 16);
    }
    disk.speedFactor = qToLittleEndian(factor);
    auto flags = qFromLittleEndian(disk.flags);
    const auto setJob = [&](quint8 job)
    {
        if (disk.job == 26 && job != 26)
        {
            flags &= ~quint32(0x4000000);
        }
        disk.job = job == 22 && rule.standStillAllowed ? 22 : 0;
    };
    bool adult = false;
    switch (subtype)
    {
    case 1:
    case 2:
    case 4:
    case 5:
    case 6:
        flags &= ~quint32(0x200000);
        setJob(0);
        adult = true;
        break;
    case 3:
    case 32:
    case 33:
        flags |= 0x200000;
        adult = true;
        break;
    case 7:
    case 8:
    case 9:
    case 16:
    case 19:
    case 20:
        setJob(22);
        flags |= 0x200000;
        adult = true;
        break;
    default:
        setJob(0);
        break;
    }
    disk.flags = qToLittleEndian(flags);
    if (adult && disk.age < 12)
    {
        disk.age = 12;
    }
    if (disk.owner == 4 && disk.objectClass == 103)
    {
        disk.visionRadius += 12;
    }
    // Saved player class/sex counters are recomputed by the native loader.
}
} // namespace bbmission
