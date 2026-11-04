#include "corpse_appearance.h"
#include "native_map.h"
#include "object_references.h"
#include "object_slots.h"
#include "object_state.h"
#include "saved_players.h"
#include "spatial_rules.h"
#include "wheat_stage.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace bbmission
{
namespace
{
struct ObjectCreationRule
{
    quint8 objectClass;
    qint16 health;
    qint32 height;
    bool invulnerable;
    quint8 attackStyle = 0;
    quint8 attackRange = 0;
    quint8 terrainMask = 0;
    quint8 initialFrame = 0;
};

// ObjectTypes defaults and the class-specific Init branches. Keep each class's
// parameters together so adding a palette entry cannot shift another's health.
constexpr std::array<ObjectCreationRule, 123> objectCreationRules = {{
    {0, 130, 131072, false},
    {1, 1200, 131072, false, 0, 10},
    {2, 400, 65536, false, 0, 10},
    {5, 110, 131072, false},
    {6, 120, 131072, false},
    {7, 800, 65536, false},
    {25, 400, 65536, false},
    {29, 200, 65536, true},
    {39, 30, 131072, false},
    {40, 1000, 0, false},
    {41, 30, 0, false},
    {47, 500, 65536, false, 0, 10},
    {48, 30, 65536, false},
    {49, 30, 65536, false},
    {50, 10, 65536, false, 0, 0},
    {51, 600, 65536, false, 0, 10},
    {53, 800, 65536, false, 0, 10},
    {54, 700, 65536, false, 0, 10},
    {55, 2000, 0, false},
    {56, 2000, 0, false},
    {57, 1000, 0, false},
    {58, 1000, 65536, false},
    {60, 30, 65536, false},
    {66, 800, 65536, false, 0, 10},
    {67, 80, 65536, false, 7, 8},
    {69, 800, 65536, false, 0, 10, 0, 1},
    {70, 30, 65536, false},
    {71, 800, 65536, false},
    {72, 30, 65536, false},
    {74, 100, 65536, false},
    {75, 400, 262144, false, 0, 20},
    {78, 30, 65536, false},
    {79, 120, 131072, false},
    {80, 30, 65536, false},
    {81, 300, 524288, false, 0, 12},
    {82, 200, 65536, false, 0, 0, 0, 1},
    {83, 100, 65536, true},
    {86, 800, 262144, false, 0, 10},
    {87, 130, 131072, false},
    {88, 130, 131072, false},
    {89, 130, 131072, false},
    {90, 130, 131072, false},
    {94, 30, 65536, false},
    {95, 30, 65536, false},
    {96, 30, 65536, false},
    {98, 30, 65536, false},
    {99, 130, 131072, false},
    {103, 200, 65536, false, 0, 10, 64},
    {104, 200, 65536, false, 0, 10, 4},
    {110, 80, 65536, false, 0, 6, 68},
    {111, 30, 65536, false, 0, 0, 5},
    {113, 400, 65536, false, 0, 10},
    {114, 100, 65536, false, 0, 0},
    {115, 100, 65536, false, 0, 0},
    {116, 100, 65536, false, 0, 0},
    {117, 800, 65536, false, 0, 10},
    {118, 500, 65536, false, 0, 10},
    {119, 600, 65536, false, 0, 10},
    {122, 200, 65536, false},
    {123, 800, 65536, false, 0, 10},
    {124, 700, 65536, false, 0, 10},
    {126, 800, 65536, false, 0, 10},
    {127, 1200, 131072, false, 0, 10},
    {128, 200, 65536, false},
    {129, 200, 65536, false},
    {130, 200, 65536, false},
    {131, 120, 131072, false},
    {134, 30, 65536, false},
    {136, 400, 65536, false, 0, 10},
    {137, 400, 65536, false, 0, 10},
    {138, 150, 262144, false, 0, 0},
    {143, 800, 65536, false},
    {144, 30, 65536, false},
    {145, 800, 65536, false, 0, 10},
    {146, 800, 65536, false, 0, 10},
    {150, 800, 65536, false, 0, 10},
    {151, 800, 65536, false, 0, 10},
    {152, 800, 65536, false, 0, 10},
    {153, 800, 65536, false, 0, 10},
    {154, 800, 65536, false, 0, 10},
    {155, 800, 65536, false, 0, 10},
    {157, 400, 65536, false, 0, 10},
    {158, 400, 65536, false, 0, 10},
    {159, 30, 65536, true},
    {160, 30, 65536, true},
    {161, 30, 65536, true},
    {162, 400, 65536, true, 0, 10},
    {163, 30, 65536, true},
    {164, 200, 0, false},
    {169, 200, 65536, false, 0, 0, 0, 1},
    {170, 200, 65536, false},
    {171, 30, 0, false},
    {172, 30, 65536, true},
    {174, 30, 65536, true},
    {175, 800, 65536, false, 0, 10},
    {176, 30, 65536, true},
    {177, 30, 0, true},
    {178, 30, 0, true},
    {179, 200, 131072, false},
    {190, 100, 131072, false},
    {191, 30, 0, false},
    {192, 30, 0, true},
    {193, 30, 0, true},
    {197, 30, 65536, true},
    {198, 30, 0, true},
    {199, 30, 0, true},
    {200, 30, 0, true},
    {207, 800, 65536, false, 0, 10},
    {208, 800, 65536, false, 0, 10},
    {210, 30, 0, true},
    {211, 30, 0, true},
    {212, 30, 0, true},
    {213, 130, 0, true},
    {214, 130, 262144, true},
    {215, 120, 131072, false},
    {216, 120, 131072, false},
    {217, 130, 0, true},
    {218, 120, 131072, false},
    {219, 200, 65536, false},
    {220, 200, 65536, false},
    {221, 400, 262144, false, 0, 20},
    {225, 400, 65536, false, 0, 20},
    {226, 30, 65536, false},
}};
} // namespace

const std::array<quint8, 123> creatableObjectClasses = []
{
    std::array<quint8, objectCreationRules.size()> classes{};
    std::transform(objectCreationRules.begin(), objectCreationRules.end(), classes.begin(),
                   [](const ObjectCreationRule &rule) { return rule.objectClass; });
    return classes;
}();

quint8 objectCreationFrame(quint8 objectClass)
{
    const auto found = std::find_if(objectCreationRules.begin(), objectCreationRules.end(),
                                    [objectClass](const ObjectCreationRule &rule)
                                    { return rule.objectClass == objectClass; });
    return found == objectCreationRules.end() ? 0 : found->initialFrame;
}

int NativeMap::createObject(quint8 objectClass, qint32 x, qint32 y, qint32 z, quint8 owner,
                            quint8 state, std::optional<quint8> activity, quint32 scatterSeed,
                            quint8 subtype)
{
    if (std::find(creatableObjectClasses.begin(), creatableObjectClasses.end(), objectClass) ==
        creatableObjectClasses.end())
        throw std::runtime_error("Creating this object class is not supported yet");
    if (objectClass == 98 || objectClass == 144)
    {
        const int tx = x >> 16, ty = y >> 16;
        if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height)
            throw std::runtime_error("Village object position is outside the map");
        const auto &tile = rows[size_t(ty)].tiles[size_t(tx)];
        if (z != qint32(tile.elevation) * 65536 || !(terrainFlags[tile.texture] & 4) ||
            tile.occupancyMask || (qFromLittleEndian(tile.flags) & 0x404))
            throw std::runtime_error(
                "Village flagposts and springs require clear ground without reservations");
        if (objectClass == 144 &&
            (tx < 4 || ty < 4 || tx >= header.width - 4 || ty >= header.height - 4))
            throw std::runtime_error("Spring terrain needs a four-cell map margin");
        NativeMap created = *this;
        const int slot = created.createObjectRecord(objectClass, x, y, z, owner, state, activity);
        if (objectClass == 144)
            created.paintBuildingTerrain({QPoint(tx, ty)}, 45, scatterSeed);
        *this = std::move(created);
        return slot;
    }
    if (spatialRules[objectClass].building || spatialRules[objectClass].finishedClass)
    {
        if (subtype || state || activity.value_or(0))
            throw std::runtime_error("New buildings require default subtype, state and activity");
        NativeMap created = *this;
        created.validateBuildingPlacement(objectClass, x, y, z);
        created.paintBuildingYard(objectClass, x >> 16, y >> 16, scatterSeed);
        const int slot = created.createObjectRecord(objectClass, x, y, z, owner, state, activity);
        if (spatialRules[objectClass].finishedClass)
            created.spawnBuildPiles(slot);
        else
            created.spawnBuildingChildren(slot);
        *this = std::move(created);
        return slot;
    }
    if (objectClass == 103 || objectClass == 104)
    {
        NativeMap created = *this;
        const int slot =
            created.createUnit(objectClass, x, y, z, owner, subtype, scatterSeed, state, activity);
        *this = std::move(created);
        return slot;
    }
    if (subtype)
    {
        throw std::runtime_error("New non-unit objects require subtype zero");
    }
    if (objectClass == 70)
    {
        NativeMap created = *this;
        const int slot = created.createObjectRecord(objectClass, x, y, z, owner, state, activity);
        if (qint64(z) + 98304 > std::numeric_limits<qint32>::max())
            throw std::runtime_error(
                "Bolt trap companion height exceeds the native coordinate range");
        created.spawnBuildingChildren(slot);
        *this = std::move(created);
        return slot;
    }
    if (objectClass == 143)
    {
        NativeMap created = *this;
        const int slot = created.createObjectRecord(143, x, y, z, owner, state, activity);
        // Init(campfire): these are independent objects, not linked companions.
        const std::array<QPoint, 4> offsets{{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};
        for (int i = 0; i < int(offsets.size()); ++i)
        {
            const qint32 cx = x + offsets[i].x() * 65536;
            const qint32 cy = y + offsets[i].y() * 65536;
            const int tx = cx >> 16, ty = cy >> 16;
            if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height ||
                z != qint32(created.rows[size_t(ty)].tiles[size_t(tx)].elevation) * 65536 ||
                !(terrainFlags[created.rows[size_t(ty)].tiles[size_t(tx)].texture] & 4))
                throw std::runtime_error(
                    "Campfire residents need clear land at the campfire's height");
            const int resident =
                created.createUnit(103, cx, cy, z, owner, i < 2 ? 1 : 2, scatterSeed);
            created.objects[size_t(resident)].disk.age = 12;
        }
        created.createObject(2, x, y - 5 * 65536, z, owner, 0, {}, scatterSeed);
        *this = std::move(created);
        return slot;
    }
    if (objectClass == 95)
    {
        NativeMap created = *this;
        const int root = created.createObjectRecord(objectClass, x, y, z, owner, state, activity);
        created.paintEggTerrain(x >> 16, y >> 16, scatterSeed);
        *this = std::move(created);
        return root;
    }
    if (objectClass == 55 || objectClass == 67)
    {
        const qint32 lift = objectClass == 67 ? 0x7fff : 0;
        if (qint64(z) + lift > std::numeric_limits<qint32>::max())
        {
            throw std::runtime_error("Linked companion elevation exceeds native fixed-point range");
        }
        NativeMap created = *this;
        const int root = created.createObjectRecord(objectClass, x, y, z, owner, state, activity);
        const int companion =
            created.createObjectRecord(objectClass == 55 ? 197 : 56, x, y, z + lift, owner, 0, {});
        if (objectClass == 55)
        {
            created.objects[size_t(companion)].disk.state = 1;
        }
        created.objects[size_t(root)].disk.linkedObjectPointer =
            qToLittleEndian(qFromLittleEndian(created.objectArray.savedBase) +
                            quint32(companion) * quint32(sizeof(bb::MapObjectDisk)));
        *this = std::move(created);
        return root;
    }
    if (objectClass != 40)
    {
        return createObjectRecord(objectClass, x, y, z, owner, state, activity);
    }
    if (qint64(z) + 32 * 65536 > std::numeric_limits<qint32>::max())
    {
        throw std::runtime_error("Skulls airstrike elevation exceeds native fixed-point range");
    }
    NativeMap created = *this;
    const int root = created.createObjectRecord(40, x, y, z, owner, state, activity);
    // Init(skulls), 0x435340: one centered strike, then six offsets. The CRT
    // consumes Y before X. Unsigned arithmetic preserves the original wrap.
    const auto randomOffset = [&scatterSeed]()
    {
        scatterSeed = scatterSeed * 214013u + 2531011u;
        return int((scatterSeed >> 16) & 0x7fff) % 7 - 3;
    };
    for (int index = 0; index < 7; ++index)
    {
        const int dy = index ? randomOffset() : 0;
        const int dx = index ? randomOffset() : 0;
        created.createObjectRecord(41, x + dx * 65536, y + dy * 65536, z + (20 + index * 2) * 65536,
                                   owner, 0, {});
    }
    *this = std::move(created);
    return root;
}

int NativeMap::createUnit(quint8 objectClass, qint32 x, qint32 y, qint32 z, quint8 owner,
                          quint8 subtype, quint32 &scatterSeed, quint8 state,
                          std::optional<quint8> activity)
{
    subtype = subtype ? subtype : (objectClass == 103 ? 1 : 23);
    if (subtype > 33 || subtype == 26)
    {
        throw std::runtime_error("New units require subtype 1–33, excluding linked demons (26)");
    }
    const int slot = createObjectRecord(objectClass, x, y, z, owner, state, activity);
    auto &disk = objects[size_t(slot)].disk;
    disk.maximumHealth = qToLittleEndian(qint16(255));
    disk.clickLeft = qToLittleEndian(qint16(-4));
    disk.clickTop = qToLittleEndian(qint16(-24));
    disk.clickRight = qToLittleEndian(qint16(4));
    disk.clickBottom = qToLittleEndian(qint16(10));
    if (objectClass == 103)
    {
        // Init first sets male_peasant, then InitNewborn balances the owner's
        // boys/girls. A local CRT seed makes authoring reproducible on export.
        int males = 1, females = 0;
        for (const auto &entry : objects)
        {
            if (entry.present && entry.disk.owner == owner &&
                (entry.disk.objectClass == 103 || entry.disk.objectClass == 104))
            {
                males += entry.disk.unitType == 1 || entry.disk.unitType == 13;
                females += entry.disk.unitType == 2 || entry.disk.unitType == 14;
            }
        }
        const auto random = [&scatterSeed]()
        {
            scatterSeed = scatterSeed * 214013u + 2531011u;
            return (scatterSeed >> 16) & 0x7fff;
        };
        bool boy;
        if (!males || (females > males && random() % 2 == 0))
        {
            boy = true;
        }
        else
        {
            boy = (females >= males || random() % 2 != 0) && random() % 2 == 0;
        }
        disk.unitType = 1;
        applyObjectSubtype(slot, boy ? 13 : 14, true);
        disk.health = disk.maximumHealth = qToLittleEndian(qint16(40));
        disk.maximumFaith = 128;
        disk.faith = 64;
        disk.fertility = 14;
        disk.food = quint8(random() % 32 + 64);
        disk.water = quint8(random() % 32 + 64);
        incrementSavedBirths(afterObjects, owner);
    }
    // Match Create followed by explicit SetSex, including same-subtype calls.
    applyObjectSubtype(slot, subtype, true);
    return slot;
}

int NativeMap::createObjectRecord(quint8 objectClass, qint32 x, qint32 y, qint32 z, quint8 owner,
                                  quint8 state, std::optional<quint8> activity, int creationParent)
{
    // ObjectManager::Create (0x433ba0), MapObject::Init (0x435340).
    const auto found = std::find_if(objectCreationRules.begin(), objectCreationRules.end(),
                                    [objectClass](const ObjectCreationRule &rule)
                                    { return rule.objectClass == objectClass; });
    if (found == objectCreationRules.end())
    {
        throw std::runtime_error("Creating this object class is not supported yet");
    }
    if ((objectClass == 83 && state > 6) || (objectClass == 72 && state > 1) ||
        (objectClass != 83 && objectClass != 58 && objectClass != 72 && state != 0))
    {
        throw std::runtime_error("New mushrooms require state 0–6, trap triggers 0–1; other new "
                                 "objects require state zero");
    }
    const quint8 initialActivity = activity.value_or(objectClass == 160  ? 84
                                                     : objectClass == 58 ? 37
                                                                         : 0);
    if ((objectClass == 160 && (initialActivity < 84 || initialActivity > 86)) ||
        (objectClass == 58 && !corpseAppearance(initialActivity, state)) ||
        (objectClass == 78 && initialActivity > 3) ||
        (objectClass != 160 && objectClass != 58 && objectClass != 78 && initialActivity != 0))
    {
        throw std::runtime_error(
            "Choose a supported corpse appearance or potion activity 84–86; "
            "wheat requires stage 0–3; other new objects require activity zero");
    }
    const quint8 color = savedPlayerColor(afterObjects, owner);
    const int tx = x >> 16, ty = y >> 16;
    if (tx < 0 || ty < 0 || tx >= header.width || ty >= header.height)
    {
        throw std::runtime_error("New object position is outside the native map");
    }
    const auto &rule = spatialRules[objectClass];
    if (creationParent >= 0)
        validateBuildingChildPlacement(creationParent, objectClass, x, y, z, owner);
    else if (rule.building || rule.finishedClass)
        validateBuildingPlacement(objectClass, x, y, z);
    else
    {
        for (int cell = 0; cell < 49; ++cell)
        {
            if (cell != 24 &&
                !(rule.collisionEnabled && (rule.collisionCells & (quint64(1) << cell))))
            {
                continue;
            }
            const int cx = tx + cell % 7 - 3, cy = ty + cell / 7 - 3;
            if (cx < 0 || cy < 0 || cx >= header.width || cy >= header.height)
            {
                throw std::runtime_error(
                    "New object collision footprint is outside the native map");
            }
            const auto &tile = rows[size_t(cy)].tiles[size_t(cx)];
            if (objectClass == 74 &&
                (z != qint32(tile.elevation) * 65536 || !(terrainFlags[tile.texture] & 0x0c) ||
                 tile.occupancyMask || (qFromLittleEndian(tile.flags) & 0x300407)))
                throw std::runtime_error("Bridges require clear land or water at ground height");
            const quint32 occupiedMask = hasOccupiedFootprint(objectClass) || objectClass == 134 ||
                                                 objectClass == 95 || objectClass == 98 ||
                                                 objectClass == 144
                                             ? 0x300003u
                                             : 0x100003u;
            if (objectClass != 41 && objectClass != 197 && objectClass != 56 &&
                (tile.blockers || (qFromLittleEndian(tile.flags) & occupiedMask)))
            {
                throw std::runtime_error("New object destination is occupied");
            }
        }
        for (const auto &entry : objects)
        {
            if (objectClass != 41 && objectClass != 197 && objectClass != 56 && entry.present &&
                qFromLittleEndian(entry.disk.inUse) && entry.disk.objectClass != 41 &&
                entry.disk.objectClass != 197 && entry.disk.objectClass != 56 &&
                entry.disk.tileX == tx && entry.disk.tileY == ty &&
                !(qFromLittleEndian(entry.disk.flags) & 0x1000000))
            {
                throw std::runtime_error("New object destination contains another object");
            }
        }
    }
    const int slot = availableObjectSlots(*this, 1).front();
    if (slot >= int(objects.size()))
    {
        objects.resize(size_t(slot + 1));
        objectArray.slotCount = qToLittleEndian(qint32(objects.size()));
    }
    const auto base = qFromLittleEndian(objectArray.savedBase);
    if (!base)
    {
        throw std::runtime_error("Native object array has no saved base address");
    }
    auto &entry = objects[size_t(slot)];
    entry = {};
    entry.present = 1;
    auto &disk = entry.disk;
    disk.inUse = qToLittleEndian(quint32(1));
    if (creationParent >= 0 && (objectClass == 114 || objectClass == 115))
        disk.homePointer = qToLittleEndian(base + quint32(creationParent) * quint32(sizeof(disk)));
    disk.slotIndex = qToLittleEndian(qint32(slot));
    disk.objectClass = objectClass;
    // Native Init picks rand()%7 for mushrooms. An authored MIS stores the
    // chosen variant; using explicit state keeps repeated exports deterministic.
    setSavedAppearanceState(disk, scripts.version, state);
    disk.activity = initialActivity;
    disk.frame = found->initialFrame;
    if (objectClass == 78)
    {
        // Placement starts from the native freshly sown record. Selecting
        // winter withering applies the same seed as winter's first SlowTick.
        disk.activity = 0;
        changeWheatStage(disk, WheatStage(initialActivity));
    }
    disk.owner = owner;
    disk.playerColor = color;
    disk.positionX = qToLittleEndian(x);
    disk.positionY = qToLittleEndian(y);
    disk.positionZ = qToLittleEndian(z);
    disk.tileX = disk.previousTileX = disk.pathX = disk.goalX = disk.originalGoalX = quint8(tx);
    disk.tileY = disk.previousTileY = disk.pathY = disk.goalY = disk.originalGoalY = quint8(ty);
    disk.tileZ = quint8(z >> 16);
    disk.health = disk.maximumHealth = disk.previousHealth = qToLittleEndian(found->health);
    disk.objectHeight = qToLittleEndian(found->height);
    disk.attackStyle = found->attackStyle;
    disk.attackRange = found->attackRange;
    disk.terrainMask = found->terrainMask;
    if (found->invulnerable)
    {
        disk.flags = qToLittleEndian(quint32(0x800000));
    }
    disk.stuckTimer = 72;
    disk.visionRadius = 7;
    disk.thinkTimer = 1;
    disk.food = disk.water = 64;
    disk.fertility = 2;
    disk.wealth = qToLittleEndian(qint32(1000));
    disk.intelligence = disk.maximumIntelligence = disk.maximumLaw = 255;
    disk.speed = disk.maximumSpeed = disk.law = disk.happiness = disk.maximumHappiness =
        disk.fitness = 128;
    if (tx || ty)
    {
        qint32 factor = qint32(((qint64(128) * 65536 / 48) * 98304 + 0x8000) >> 16);
        if (rows[size_t(ty)].tiles[size_t(tx)].road)
        {
            factor = qint32((qint64(factor) * 80000 + 0x8000) >> 16);
        }
        disk.speedFactor = qToLittleEndian(factor);
    }
    if (objectClass == 25)
    {
        disk.clickLeft = qToLittleEndian(qint16(-5));
        disk.clickTop = qToLittleEndian(qint16(-40));
        disk.clickRight = qToLittleEndian(qint16(5));
    }
    if (objectClass == 58)
        disk.clickTop = qToLittleEndian(qint16(-26));
    // Init(tower_turret) uses the original towout.mfb height (43), while
    // rendering the turret itself with towreal.mfb.
    if (objectClass == 81)
        disk.clickTop = qToLittleEndian(qint16(-43));
    if (objectClass == 71)
    {
        disk.clickLeft = disk.clickTop = qToLittleEndian(qint16(-20));
        disk.clickRight = disk.clickBottom = qToLittleEndian(qint16(20));
    }
    if (objectClass == 169)
        disk.clickTop = qToLittleEndian(qint16(-16));
    if (objectClass == 176)
    {
        disk.clickTop = qToLittleEndian(qint16(-8));
        disk.clickBottom = qToLittleEndian(qint16(16));
    }
    if (objectClass == 111)
    {
        disk.timer = 20;
        disk.clickRight = qToLittleEndian(qint16(20));
    }
    if (objectClass == 94 || objectClass == 95 || objectClass == 96 || objectClass == 134)
    {
        disk.timer = 6;
    }
    if (objectClass == 110)
    {
        disk.clickLeft = qToLittleEndian(qint16(-5));
        disk.clickTop = qToLittleEndian(qint16(-20));
        disk.clickRight = qToLittleEndian(qint16(5));
    }
    if (objectClass == 55)
    {
        disk.clickLeft = disk.clickTop = qToLittleEndian(qint16(-5));
        disk.clickRight = disk.clickBottom = qToLittleEndian(qint16(5));
    }
    if (objectClass == 164 || objectClass == 56)
    {
        disk.clickLeft = disk.clickTop = qToLittleEndian(qint16(-10));
        disk.clickRight = disk.clickBottom = qToLittleEndian(qint16(10));
    }
    if (objectClass == 98)
    {
        disk.flagpost.villageNamePointer = qToLittleEndian(quint32(1));
        disk.heading = 128;
        disk.clickLeft = qToLittleEndian(qint16(-40));
        disk.clickTop = qToLittleEndian(qint16(-60));
        disk.clickRight = qToLittleEndian(qint16(40));
        bb::VillageNameDisk village{};
        std::memcpy(village.text.data(), "strange village", 15);
        entry.auxiliary = QByteArray(reinterpret_cast<const char *>(&village), sizeof(village));
    }
    if (objectClass == 144)
        disk.water = 0;
    const quint32 pointer = base + quint32(slot) * quint32(sizeof(bb::MapObjectDisk));
    disk.nextPointer = objectArray.listHead;
    if (const auto head = qFromLittleEndian(objectArray.listHead))
    {
        if (head < base || (head - base) % sizeof(bb::MapObjectDisk) ||
            (head - base) / sizeof(bb::MapObjectDisk) >= objects.size())
        {
            throw std::runtime_error("Invalid native object list head");
        }
        objects[(head - base) / sizeof(bb::MapObjectDisk)].disk.previousPointer =
            qToLittleEndian(pointer);
    }
    objectArray.listHead = qToLittleEndian(pointer);
    if (hasOccupiedFootprint(objectClass) || objectClass == 134 || objectClass == 95 ||
        objectClass == 98 || objectClass == 144)
    {
        // MarkFootprint (0x448490): these classes claim Occupied without a
        // collider. Init(young_tree) sets it too; Init(cross) also sets Building.
        auto &flags = rows[size_t(ty)].tiles[size_t(tx)].flags;
        flags = qToLittleEndian(qFromLittleEndian(flags) |
                                quint32(objectClass == 57 ? 0x200002 : 0x200000));
    }
    if (rule.bridge)
    {
        auto &flags = rows[size_t(ty)].tiles[size_t(tx)].flags;
        flags = qToLittleEndian(qFromLittleEndian(flags) | quint32(4));
    }
    if (rule.blocksTile)
    {
        auto &flags = rows[size_t(ty)].tiles[size_t(tx)].flags;
        flags = qToLittleEndian(qFromLittleEndian(flags) | quint32(1));
    }
    for (int cell = 0; cell < 49; ++cell)
    {
        if ((!rule.finishedClass || initialActivity) && rule.collisionEnabled &&
            (rule.collisionCells & (quint64(1) << cell)))
        {
            ++rows[size_t(ty + cell / 7 - 3)].tiles[size_t(tx + cell % 7 - 3)].blockers;
        }
    }
    // A child's MarkFootprint can resolve containment at its building's entrance.
    // Construction sites are not buildings, so their piles do not acquire this link.
    if (creationParent >= 0 &&
        spatialRules[objects[size_t(creationParent)].disk.objectClass].building &&
        (qFromLittleEndian(rows[size_t(ty)].tiles[size_t(tx)].flags) & 0x100000))
        disk.insideBuildingPointer =
            qToLittleEndian(base + quint32(creationParent) * quint32(sizeof(disk)));
    if (rule.building || rule.finishedClass)
        initializeBuilding(slot);
    resortObject(slot);
    if (objectClass == 29 || objectClass == 82 || objectClass == 129 || objectClass == 169 ||
        objectClass == 219)
        refreshWallConnections(objectClass, tx, ty, tx, ty);
    if (objectClass == 74)
        refreshBridgeConnections(tx, ty, tx, ty);
    revealObjectSight(slot);
    return slot;
}
} // namespace bbmission
