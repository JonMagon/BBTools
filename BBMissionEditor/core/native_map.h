#pragma once
#include "format.h"
#include "generator_settings.h"
#include "world_settings.h"
#include <optional>

namespace bbmission
{
struct ObjectPasteGroundClaim;
struct ObjectCopyPlan;
struct ObjectPasteRecords;
enum class BuildingWork
{
    Repair,
    Demolish
};
enum class MagicGateState
{
    Closed,
    Open,
    Opening,
    Closing
};
enum class OrdinaryGateState
{
    AlwaysOpen,
    AutomaticClosed,
    AutomaticOpen
};
enum class BoltTrapAmmo
{
    Loaded,
    Spent,
    FireOnFirstUpdate
};
using MapTileDisk = bb::MapTileDisk;

struct MapRow
{
    QByteArray originalPacked;
    QByteArray originalDecoded;
    std::vector<MapTileDisk> tiles;
};

struct MapObject
{
    quint8 present = 0;
    bb::MapObjectDisk disk{};
    QByteArray originalPacked;
    QByteArray originalDecoded;
    QByteArray auxiliary;
};

struct PlayerSettings
{
    QString name;
    qint32 gold = 0;
    int color = 0;
    bool humanControlled = false;
    std::optional<int> restrictions;        // Low three native ban flags; omitted preserves them.
    std::optional<quint32> availableSpells; // Known spell-ring indices; omitted preserves them.
    std::optional<int> specialRules; // Four documented weird_flags bits; omitted preserves them.
};

struct TerrainHeightResult
{
    quint32 randomSeed;
    int changedCells;
};

extern const std::array<quint8, 123> creatableObjectClasses;
quint8 objectCreationFrame(quint8 objectClass);

struct NewMissionOptions
{
    QString title = "Untitled mission";
    quint32 randomSeed = 1;
};

class NativeMap
{
  public:
    bb::Mission scripts;
    bb::MapHeaderDisk header{};
    bb::ObjectArrayDisk objectArray{};
    std::vector<MapRow> rows;
    std::vector<MapObject> objects;
    QByteArray afterObjects;

    static NativeMap createNew(const NewMissionOptions &options = {});
    static NativeMap parse(const QByteArray &bytes, const QString &name = {});
    QByteArray serialize() const;
    QByteArray serializePrefix() const;
    QByteArray prefixHash() const;
    void save(const QString &filename) const;
    void applyGeneratorPreset(int slot, GeneratorPreset preset);
    std::optional<GeneratorOrders> generatorOrders(int slot) const;
    void setGeneratorOrders(int slot, const GeneratorOrders &orders);
    std::optional<GeneratorSettings> generatorSettings(int slot) const;
    void setGeneratorSettings(int slot, const GeneratorSettings &settings);
    void changeObjectActivity(int slot, quint8 activity);
    QString magicGateStateError(int slot) const;
    std::optional<MagicGateState> magicGateState(int slot) const;
    void setMagicGateState(int slot, MagicGateState state);
    QString ordinaryGateStateError(int slot) const;
    std::optional<OrdinaryGateState> ordinaryGateState(int slot) const;
    void setOrdinaryGateState(int slot, OrdinaryGateState state);
    void setOrdinaryGateDelay(int slot, int ticks);
    void changeObjectSubtype(int slot, quint8 subtype);
    void changeObjectOwner(int slot, quint8 owner);
    WorldSettings worldSettings() const;
    void setWorldSettings(const WorldSettings &settings);
    bb::CameraDisk savedCamera() const;
    QPoint initialView() const;
    void setInitialView(QPoint point);
    void setInitialViewTile(QPoint tile);
    PlayerSettings playerSettings(int id) const;
    void setPlayerSettings(int id, const PlayerSettings &settings);
    void setPlayerSpellAvailability(int id, quint32 mask);
    std::optional<quint16> objectStock(int slot) const;
    void setObjectStock(int slot, int count);
    void setSpringWaterLevel(int slot, int level);
    void setSpringReserved(int slot, bool reserved);
    void setSpringReservationTimeout(int slot, int updates);
    QString villageName(int slot) const;
    void renameVillage(int slot, const QString &name);
    void deleteSimpleObject(int slot);
    void deleteObjects(const QList<int> &objectSlots);
    int createObject(quint8 objectClass, qint32 x, qint32 y, qint32 z = 0, quint8 owner = 4,
                     quint8 state = 0, std::optional<quint8> activity = {}, quint32 scatterSeed = 1,
                     quint8 subtype = 0);
    // Compatibility entry point for existing native-map callers.
    int createSimpleObject(quint8 objectClass, qint32 x, qint32 y, qint32 z = 0, quint8 owner = 4,
                           quint8 state = 0, std::optional<quint8> activity = {},
                           quint32 scatterSeed = 1, quint8 subtype = 0)
    {
        return createObject(objectClass, x, y, z, owner, state, activity, scatterSeed, subtype);
    }
    int createVillage(qint32 x, qint32 y, quint8 owner);
    int heldItemSlot(int slot) const;
    void setHeldItem(int slot, int itemSlot);
    QString prisonerReleaseError(int slot) const;
    void releasePrisoner(int slot);
    QString stopUnitMovementError(int slot) const;
    void stopUnitMovement(int slot);
    QString unitMovementOrderError(int slot) const;
    QString mobileMovementOrderError(int slot) const;
    QList<QPoint> unitMovementRoute(int slot, QPoint destination) const;
    QList<QPoint> savedUnitMovementRoute(int slot) const;
    void orderUnitToTile(int slot, QPoint destination, bool holdPosition = false);
    QString gatheringOrderError(int slot) const;
    void orderWheatHarvest(int slot, int targetSlot);
    void orderAppleHarvest(int slot, int targetSlot);
    void orderArtifactPickup(int slot, int itemSlot);
    void orderFountainUse(int slot, int fountainSlot);
    void orderTrapReload(int slot, int launcherSlot);
    int trapLauncherSlot(int slot) const;
    void setTrapLauncher(int slot, int launcherSlot);
    int boltTrapProjectileSlot(int slot) const;
    QString boltTrapDirectionError(int slot) const;
    void setBoltTrapDirection(int slot, int quadrant);
    std::optional<BoltTrapAmmo> boltTrapAmmunition(int slot) const;
    QString boltTrapAmmunitionError(int slot) const;
    void setBoltTrapAmmunition(int slot, BoltTrapAmmo ammunition);
    void orderConsumption(int slot, int itemSlot);
    void orderObjectVisit(int slot, int targetSlot);
    void orderGuardObject(int slot, int targetSlot);
    void orderTraining(int slot, int targetSlot);
    void orderBuildingWork(int slot, int buildingSlot, BuildingWork work);
    int constructionWorkPoint(int slot, int targetSlot) const;
    void orderConstruction(int slot, int targetSlot);
    QString contextualAction(int slot, int targetSlot, bool forceAttack = false) const;
    void orderContextualObject(int slot, int targetSlot, bool forceAttack = false);
    void setActorHeading(int slot, quint8 heading);
    QString cowOrderError(int slot) const;
    void orderCowFollow(int slot, int cowSlot, bool follow);
    void moveObject(int slot, qint32 x, qint32 y);
    void moveObjects(const QList<int> &objectSlots, qint32 dx, qint32 dy);
    void applyPasteGroundClaims(const QList<ObjectPasteGroundClaim> &claims);
    // Optional preview records are prepared by this operation and published
    // before placement validation, so rejected placements can still be drawn.
    // They are output only, never trusted as an input to native insertion.
    QMap<int, int> pasteObjects(const ObjectCopyPlan &copy, QPoint tileDelta,
                                ObjectPasteRecords *preview = nullptr);
    void setObjectElevation(int slot, qint32 z);
    void setRoad(int x, int y, bool present);
    void paintTerrain(const QList<QPoint> &tiles, int texture, quint32 seed = 1);
    TerrainHeightResult stampTerrain(QPoint tile, bool raise, quint32 seed = 1);
    QPointF loadedObjectPosition(int slot) const;
    bb::MapObjectDisk loadedObjectDisk(int slot) const;

  private:
    QString unitContainmentError(const bb::MapObjectDisk &unit) const;
    void refreshUnitContainment(int slot);
    void writeSavedCamera(const bb::CameraDisk &camera);
    void validateOccupiedPointFootprint(int slot) const;
    static QByteArray packRecord(const QByteArray &decoded);
    void revealObjectSight(int slot);
    void moveObjectWithRoutes(int slot, qint32 x, qint32 y);
    void refreshRoutesAfterMove(const QSet<int> &moved, const QSet<int> &relocatedResidents = {});
    void moveObjectPosition(int slot, qint32 x, qint32 y, bool interior = false,
                            bool movingOrigin = false);
    void moveUnitWithRoute(int slot, qint32 x, qint32 y);
    void validateBuildingPlacement(quint8 objectClass, qint32 x, qint32 y, qint32 z) const;
    void paintBuildingYard(quint8 objectClass, int x, int y, quint32 seed);
    void paintBuildingTerrain(const QList<QPoint> &cells, quint8 texture, quint32 seed);
    void initializeBuilding(int slot);
    void markBuildingPlacement(int slot);
    void spawnBuildPiles(int slot);
    void spawnBuildingChildren(int slot);
    void validateBuildingChildPlacement(int parent, quint8 objectClass, qint32 x, qint32 y,
                                        qint32 z, quint8 owner) const;
    void connectBuildingRoad(int slot);
    QList<QPoint> buildingFootprint(int slot) const;
    void validateBuildingRemoval(int slot) const;
    void unmarkBuilding(int slot);
    void applyObjectSubtype(int slot, quint8 subtype, bool initialize);
    void applyUnitSubtypeFields(int slot, quint8 subtype);
    void finishImmediateTraining(int slot, int target);
    void paintEggTerrain(int x, int y, quint32 seed);
    void deleteObjectRecord(int slot, bool consumedApple = false);
    void orderGathering(int slot, int targetSlot, bool apples);
    int createUnit(quint8 objectClass, qint32 x, qint32 y, qint32 z, quint8 owner, quint8 subtype,
                   quint32 &scatterSeed, quint8 state = 0, std::optional<quint8> activity = {});
    int createObjectRecord(quint8 objectClass, qint32 x, qint32 y, qint32 z, quint8 owner,
                           quint8 state, std::optional<quint8> activity, int creationParent = -1);
    void resortObject(int slot);
    void moveBuilding(int slot, qint32 x, qint32 y);
    void moveBoltTrap(int slot, qint32 x, qint32 y);
    void moveWall(int slot, qint32 x, qint32 y);
    void moveBridge(int slot, qint32 x, qint32 y);
    void moveOccupiedPoint(int slot, qint32 x, qint32 y);
    void moveItemCarrier(int slot, qint32 x, qint32 y, bool interior = false);
    bool hasTransportCarrier(int slot) const;
    void validateStandingUnitMove(int slot, qint32 x, qint32 y, bool heldArtifact = false,
                                  bool interior = false, bool movingOrigin = false) const;
    void refreshBridgeConnections(int oldX, int oldY, int newX, int newY);
    void refreshWallConnections(quint8 objectClass, int oldX, int oldY, int newX, int newY);
    void moveSimpleObject(int slot, qint32 x, qint32 y, bool interior = false);
    void addRoad(int x, int y);
    void refreshRoadShapes(int x, int y);
};
} // namespace bbmission
