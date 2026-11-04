#pragma once
#include "format.h"

namespace bbmission
{
#pragma pack(push, 1)

struct SavedAiGroupDisk
{
    quint8 enemyPlayer;
    quint8 reservedBeforeTarget;
    qint32 targetSlot;
    quint8 state;
    quint8 reservedAfterState;
};

// Native GamePlayer disk layout. Named fields support fresh initialization;
// unknown members remain reserved and existing files are preserved byte for byte.
struct SavedPlayerReferencesDisk
{
    qint32 flagpostSlot;
    std::array<char, 64> name;
    qint32 humanControlled;
    quint8 id;
    quint8 color;
    qint32 gold;
    std::array<quint16, 21> prices;
    std::array<quint8, 6> punishments;
    std::array<quint16, 256> objectCounts;
    std::array<quint8, 64> buildMenu;
    quint8 buildMenuCount;
    std::array<quint8, 64> aiWantedUnits;
    quint8 reservedBeforeSexShares;
    std::array<qint32, 64> sexShares;
    std::array<SavedAiGroupDisk, 10> aiGroups;
    quint8 outcome;
    quint8 selectedCount;
    std::array<qint32, 32> selectedObjects;
    std::array<quint8, 10> groupSizes;
    std::array<std::array<qint32, 32>, 10> groups;
    qint32 lastAttackedTime;
    std::array<quint8, 32> spellEnabled;
    std::array<quint16, 256> unitCounts;
    quint32 banFlags;
    qint32 aiMode;
    qint32 aiState;
    qint32 reservedAiState;
    qint32 aiTargetX, aiTargetY;
    qint32 aiEnemyPlayer;
    qint32 aiEnemyBaseX, aiEnemyBaseY;
    std::array<qint32, 5> aiHostility;
    qint32 areaX1, areaY1, areaX2, areaY2;
    qint32 averageAge, averageHappiness, averageFitness;
    qint32 births;
    qint32 deaths, marriages, retirements;
    qint32 income, outgoings, taxCollected, tradeRevenue;
    qint32 crimes, convictions, eggsSold;
    qint32 waterServed, breadServed, milkServed, ciderServed;
    quint32 specialFlags; // Native GamePlayer::weird_flags.
    qint32 armyStrength;
    qint32 aiPriorityTimer, aiPrioritySex, aiAttackGroup;
    std::array<quint8, 92> reservedTail;
};

#pragma pack(pop)
static_assert(sizeof(SavedAiGroupDisk) == 8);
static_assert(sizeof(SavedPlayerReferencesDisk) == sizeof(bb::PlayerDisk));
static_assert(offsetof(SavedPlayerReferencesDisk, specialFlags) == 3216);
static_assert(offsetof(SavedPlayerReferencesDisk, color) == 73);
static_assert(offsetof(SavedPlayerReferencesDisk, gold) == 74);
static_assert(offsetof(SavedPlayerReferencesDisk, aiGroups) == 1024);
static_assert(offsetof(SavedPlayerReferencesDisk, spellEnabled) == 2528);
static_assert(offsetof(SavedPlayerReferencesDisk, areaX1) == 3128);
static_assert(offsetof(SavedPlayerReferencesDisk, outcome) == 1104);
static_assert(offsetof(SavedPlayerReferencesDisk, selectedObjects) == 1106);
static_assert(offsetof(SavedPlayerReferencesDisk, groups) == 1244);
static_assert(offsetof(SavedPlayerReferencesDisk, births) == 3156);

SavedPlayerReferencesDisk savedPlayer(const QByteArray &afterObjects, int id);
void replaceSavedPlayer(QByteArray &afterObjects, int id, const SavedPlayerReferencesDisk &player);
quint8 savedPlayerColor(const QByteArray &afterObjects, quint8 owner);
void clearSavedFlagpostCache(QByteArray &afterObjects, int slot);
void incrementSavedBirths(QByteArray &afterObjects, quint8 owner);

QMap<int, QString> savedObjectReferences(const QByteArray &afterObjects, quint32 savedBase,
                                         int version);
} // namespace bbmission
