#include "object_links.h"
#include "unit_jobs.h"
#include "unit_training.h"
#include <limits>

namespace bbmission
{
QList<IncomingOrder> incomingOrders(const NativeMap &map, int targetSlot)
{
    QList<IncomingOrder> result;
    if (targetSlot <= 0 || targetSlot >= int(map.objects.size()) ||
        !map.objects[targetSlot].present)
        return result;
    const quint32 pointer = qToLittleEndian(qFromLittleEndian(map.objectArray.savedBase) +
                                            quint32(targetSlot * sizeof(bb::MapObjectDisk)));
    const auto &target = map.objects[targetSlot].disk;
    for (int i = 1; i < int(map.objects.size()); ++i)
    {
        const auto &entry = map.objects[i];
        const auto &source = entry.disk;
        if (i == targetSlot || !entry.present || !qFromLittleEndian(source.inUse) ||
            (qFromLittleEndian(source.flags) & 0x1000))
            continue;
        QString action;
        const auto generator = map.generatorOrders(i);
        if (generator && generator->targetSlot == targetSlot)
            action =
                generator->combatTarget ? "Generated units attack" : "Generated units approach";
        else if (source.targetPointer == pointer)
            action = "Attack";
        else if ((qFromLittleEndian(source.flags) & 0x4000000) &&
                 source.attackTargetPointer == pointer)
            action = "Guard";
        else if (source.goingToPointer == pointer ||
                 (source.action && source.actionTargetPointer == pointer))
        {
            switch (source.action)
            {
            case 2:
                action = trainingOrderLabel(source, target);
                if (action.isEmpty())
                    action = "Work / train";
                break;
            case 3:
                action = "Meet spouse";
                break;
            case 5:
                action = target.objectClass == 78   ? "Harvest wheat"
                         : target.objectClass == 79 ? "Harvest apples"
                                                    : "Use";
                break;
            case 6:
                action = "Lead cow";
                break;
            case 7:
                action = target.objectClass == 70 ? "Reload" : "Build";
                break;
            case 8:
                action = "Consume";
                break;
            case 9:
                action = target.objectClass == 214 ? "Rejuvenate" : "Pick up / activate";
                break;
            case 10:
                action = "Release cow";
                break;
            case 11:
                action = "Attend wedding";
                break;
            case 12:
                action = "Heal";
                break;
            case 13:
                action = "Preach";
                break;
            case 14:
                action = "Repair";
                break;
            case 15:
                action = "Demolish";
                break;
            case 16:
                action =
                    unitJobAllowed(source.unitType, int(UnitJob::Military)) ? "Guard" : "Approach";
                break;
            case 17:
                action = "Arrest";
                break;
            default:
                action = target.objectClass == 143   ? "Rest by campfire"
                         : target.objectClass == 144 ? "Drink / visit spring"
                                                     : "Visit / use";
                break;
            }
        }
        else if (source.activity && source.workObjectPointer == pointer)
        {
            if (source.objectClass == 110 && source.activity == 90)
                action = "Follow";
            else if (source.activity == 116)
                action = "Repair";
            else if (source.activity == 117)
                action = "Demolish";
            else if (source.activity == 9 || source.activity == 10 || source.activity == 11)
                action = "Build";
            else
                action = "Work";
        }
        if (!action.isEmpty())
            result.append(
                {i, action,
                 bool(source.going && (source.goingToPointer == pointer ||
                                       (source.action && source.actionTargetPointer == pointer)))});
    }
    return result;
}
QList<ObjectLink> objectLinks(const NativeMap &map, int sourceSlot)
{
    if (sourceSlot <= 0 || sourceSlot >= int(map.objects.size()) ||
        !map.objects[sourceSlot].present)
        return {};
    using Disk = bb::MapObjectDisk;
    struct Field
    {
        const char *label;
        quint32 Disk::*member;
    };
    static constexpr std::array<Field, 11> fields{{
        {"Target", &Disk::targetPointer},
        {"Linked object", &Disk::linkedObjectPointer},
        {"Work object", &Disk::workObjectPointer},
        {"Going to", &Disk::goingToPointer},
        {"Home", &Disk::homePointer},
        {"Occupant", &Disk::occupantPointer},
        {"Attack target", &Disk::attackTargetPointer},
        {"Inside building", &Disk::insideBuildingPointer},
        {"Reached object", &Disk::reachedObjectPointer},
        {"Spouse", &Disk::spousePointer},
        {"Action target", &Disk::actionTargetPointer},
    }};
    const auto &object = map.objects[sourceSlot].disk;
    const quint32 base = qFromLittleEndian(map.objectArray.savedBase);
    QList<ObjectLink> result;
    for (const auto &field : fields)
    {
        const quint32 pointer = qFromLittleEndian(object.*field.member);
        if (!pointer)
            continue;
        const bool carrier = object.objectClass == 103 || object.objectClass == 104;
        const bool transport = object.objectClass == 103 &&
                               (object.carriedResource == 13 || object.carriedResource == 14);
        const auto label =
            object.objectClass == 72 && field.member == &Disk::homePointer ? QString("Launcher")
            : transport && field.member == &Disk::workObjectPointer
                ? QString(object.carriedResource == 13 ? "Escorted prisoner" : "Carried corpse")
            : carrier && field.member == &Disk::occupantPointer && object.heldItemClass
                ? QString("Held artifact")
                : QString::fromLatin1(field.label);
        ObjectLink link{label, {}, false};
        if (pointer >= base && (pointer - base) % sizeof(Disk) == 0)
        {
            const auto slot = (pointer - base) / sizeof(Disk);
            if (slot <= std::numeric_limits<int>::max())
            {
                link.slot = int(slot);
                link.present = slot > 0 && slot < map.objects.size() && map.objects[slot].present &&
                               qFromLittleEndian(map.objects[slot].disk.inUse);
            }
        }
        result.push_back(link);
    }
    // Update follows workObjectPointer for these loads. Neither transport uses
    // the artifact Carried flag; prisoner release may retain a dormant link.
    const auto sourcePointer = base + quint32(sourceSlot) * quint32(sizeof(Disk));
    for (int slot = 1; slot < int(map.objects.size()); ++slot)
    {
        const auto &candidate = map.objects[size_t(slot)];
        if (slot != sourceSlot && candidate.present && qFromLittleEndian(candidate.disk.inUse) &&
            candidate.disk.objectClass == 103 &&
            (candidate.disk.carriedResource == 13 || candidate.disk.carriedResource == 14) &&
            qFromLittleEndian(candidate.disk.workObjectPointer) == sourcePointer)
            result.append(
                {candidate.disk.carriedResource == 13 ? "Escorting guard" : "Transporting priest",
                 slot, true});
    }
    if (qFromLittleEndian(object.flags) & 0x1000000)
    {
        const auto pointer = base + quint32(sourceSlot) * quint32(sizeof(Disk));
        for (int slot = 1; slot < int(map.objects.size()); ++slot)
        {
            const auto &candidate = map.objects[size_t(slot)];
            if (candidate.present && qFromLittleEndian(candidate.disk.inUse) &&
                (candidate.disk.objectClass == 103 || candidate.disk.objectClass == 104) &&
                candidate.disk.heldItemClass &&
                qFromLittleEndian(candidate.disk.occupantPointer) == pointer)
                result.append({"Carrier", slot, true});
        }
    }
    return result;
}
} // namespace bbmission
