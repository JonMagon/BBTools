#include "saved_players.h"
#include <cstring>
#include <stdexcept>

namespace bbmission
{
namespace
{
qint32 savedDeletionCount(const QByteArray &afterObjects)
{
    // SaveMission writes the deletion queue followed by five GamePlayer records.
    if (afterObjects.size() < qsizetype(sizeof(qint32)))
    {
        throw std::runtime_error("Missing saved deletion queue");
    }
    qint32 count;
    std::memcpy(&count, afterObjects.constData(), sizeof(count));
    count = qFromLittleEndian(count);
    if (count < 0 || count > 1024 ||
        afterObjects.size() < qsizetype(sizeof(count) + size_t(count) * sizeof(quint32) +
                                        5 * sizeof(SavedPlayerReferencesDisk)))
    {
        throw std::runtime_error("Invalid saved deletion queue or player records");
    }
    return count;
}
} // namespace

SavedPlayerReferencesDisk savedPlayer(const QByteArray &afterObjects, int id)
{
    if (id < 0 || id > 4)
        throw std::runtime_error("Player must be 0–4");
    const auto count = savedDeletionCount(afterObjects);
    const qsizetype offset =
        sizeof(count) + size_t(count) * sizeof(quint32) + id * sizeof(SavedPlayerReferencesDisk);
    SavedPlayerReferencesDisk player;
    std::memcpy(&player, afterObjects.constData() + offset, sizeof(player));
    return player;
}

void replaceSavedPlayer(QByteArray &afterObjects, int id, const SavedPlayerReferencesDisk &player)
{
    savedPlayer(afterObjects, id); // Validate index and complete records before mutation.
    const auto count = savedDeletionCount(afterObjects);
    const qsizetype offset =
        sizeof(count) + size_t(count) * sizeof(quint32) + id * sizeof(SavedPlayerReferencesDisk);
    std::memcpy(afterObjects.data() + offset, &player, sizeof(player));
}

quint8 savedPlayerColor(const QByteArray &afterObjects, quint8 owner)
{
    if (owner > 4)
    {
        throw std::runtime_error("Object owner must be 0–4");
    }
    if (owner == 4)
    {
        return 4;
    }
    const auto count = savedDeletionCount(afterObjects);
    const qsizetype start = sizeof(count) + size_t(count) * sizeof(quint32);
    SavedPlayerReferencesDisk player;
    std::memcpy(&player, afterObjects.constData() + start + owner * sizeof(player), sizeof(player));
    if (player.color > 4)
    {
        throw std::runtime_error("Saved player color must be 0–4");
    }
    return player.color;
}

void clearSavedFlagpostCache(QByteArray &afterObjects, int slot)
{
    const auto count = savedDeletionCount(afterObjects);
    const qsizetype start = sizeof(count) + size_t(count) * sizeof(quint32);
    for (int id = 0; id < 5; ++id)
    {
        const auto offset = start + id * sizeof(SavedPlayerReferencesDisk);
        SavedPlayerReferencesDisk player;
        std::memcpy(&player, afterObjects.constData() + offset, sizeof(player));
        if (qFromLittleEndian(player.flagpostSlot) == slot)
        {
            player.flagpostSlot = 0;
            std::memcpy(afterObjects.data() + offset, &player, sizeof(player));
        }
    }
}

void incrementSavedBirths(QByteArray &afterObjects, quint8 owner)
{
    if (owner > 4)
    {
        throw std::runtime_error("Object owner must be 0–4");
    }
    const auto count = savedDeletionCount(afterObjects);
    const qsizetype start =
        sizeof(count) + size_t(count) * sizeof(quint32) + owner * sizeof(SavedPlayerReferencesDisk);
    SavedPlayerReferencesDisk player;
    std::memcpy(&player, afterObjects.constData() + start, sizeof(player));
    player.births = qToLittleEndian(quint32(qFromLittleEndian(player.births)) + 1u);
    std::memcpy(afterObjects.data() + start, &player, sizeof(player));
}

QMap<int, QString> savedObjectReferences(const QByteArray &afterObjects, quint32 savedBase,
                                         int version)
{
    const auto count = savedDeletionCount(afterObjects);
    QMap<int, QString> result;
    const auto add = [&](qint32 saved, const QString &description)
    {
        const int slot = qFromLittleEndian(saved);
        if (slot >= 0 && slot < 5000)
        {
            result.insert(slot, description);
        }
    };
    for (int i = 0; i < count; ++i)
    {
        quint32 pointer;
        std::memcpy(&pointer,
                    afterObjects.constData() + sizeof(count) + size_t(i) * sizeof(pointer),
                    sizeof(pointer));
        pointer = qFromLittleEndian(pointer);
        if (!pointer || pointer < savedBase || (pointer - savedBase) % sizeof(bb::MapObjectDisk) ||
            (pointer - savedBase) / sizeof(bb::MapObjectDisk) >= 5000)
        {
            throw std::runtime_error("Cannot verify a saved deletion-queue object reference");
        }
        result.insert(int((pointer - savedBase) / sizeof(bb::MapObjectDisk)),
                      QString("saved deletion queue entry %1").arg(i + 1));
    }
    const qsizetype start = sizeof(count) + size_t(count) * sizeof(quint32);
    for (int player = 0; player < 5; ++player)
    {
        SavedPlayerReferencesDisk disk;
        std::memcpy(&disk, afterObjects.constData() + start + player * sizeof(disk), sizeof(disk));
        // loadmission discards selection/group counts before MAPV1.14 and
        // always clears flagpostSlot (then lazily rediscovers it by owner);
        // those cached saved values are not live links.
        if (version < 114)
        {
            disk.selectedCount = 0;
            disk.groupSizes.fill(0);
        }
        if (disk.selectedCount > disk.selectedObjects.size())
        {
            throw std::runtime_error("Cannot verify an invalid saved player selection");
        }
        for (int i = 0; i < disk.selectedCount; ++i)
        {
            add(disk.selectedObjects[size_t(i)], QString("player %1 saved selection").arg(player));
        }
        for (int group = 0; group < int(disk.groups.size()); ++group)
        {
            const int size = disk.groupSizes[size_t(group)];
            if (size > int(disk.groups[size_t(group)].size()))
            {
                throw std::runtime_error("Cannot verify an invalid saved player group");
            }
            for (int i = 0; i < size; ++i)
            {
                add(disk.groups[size_t(group)][size_t(i)],
                    QString("player %1 saved group %2").arg(player).arg(group));
            }
            // Native ResetAiGroupsTargeting clears state but retains the target
            // slot. Reserve it even when inactive, preserving saved semantics.
            add(disk.aiGroups[size_t(group)].targetSlot,
                QString("player %1 AI group %2 target").arg(player).arg(group));
        }
    }
    return result;
}
} // namespace bbmission
