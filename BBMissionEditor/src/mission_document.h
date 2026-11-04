#pragma once
#include "animal_production.h"
#include "lookout_direction.h"
#include "native_map.h"
#include "object_stats.h"
#include "resident_name.h"
#include "resource_cargo.h"
#include <QUndoStack>
#include <functional>
#include <memory>

namespace bbmission
{
enum class ObjectProperty
{
    Owner,
    Subtype,
    Elevation,
    State,
    Activity,
    Disease,
    Invulnerable
};

struct ObjectVariant
{
    int state = 0;
    std::optional<int> activity;
    std::optional<GeneratorPreset> generatorPreset;
};

class MissionDocument : public QObject
{
    Q_OBJECT
  public:
    explicit MissionDocument(QObject *parent = nullptr);
    ~MissionDocument() override;
    void rememberGraphLayout() const;
    void newMission(const NewMissionOptions &options = {});
    QMap<int, int> pasteObjects(const ObjectCopyPlan &copy, QPoint tileDelta,
                                const QList<int> &previousSelection = {});
    void load(const QByteArray &bytes, const QString &name, const QString &sourcePath = {});
    const NativeMap *map() const
    {
        return map_.get();
    }
    QUndoStack *undoStack()
    {
        return &undo_;
    }
    bool dirty() const
    {
        return map_ && (currentBytes_.isNull() || currentBytes_ != savedBytes_);
    }
    QString sourcePath() const
    {
        return sourcePath_;
    }
    QByteArray bytes() const;
    QByteArray recoveryData() const;
    static QString recoveryName(const QByteArray &data);
    void restoreRecovery(const QByteArray &data);
    QByteArray contentIdentity() const
    {
        return currentIdentity_;
    }
    int create(int objectClass, const QPointF &position, int owner, int subtype,
               ObjectVariant variant = {});
    int createVillage(const QPointF &position, int owner);
    QString villagePlacementError(const QPointF &position, int owner) const;
    void move(int slot, const QPointF &position);
    void moveObjects(const QList<int> &objectSlots, const QPointF &delta);
    void remove(int slot);
    void removeObjects(const QList<int> &objectSlots);
    void setRoad(QPoint tile, bool present);
    void setRoads(const QList<QPoint> &tiles, bool present);
    QString roadStrokeError(const QList<QPoint> &tiles, bool present) const;
    QString roadEditError(QPoint tile, bool present) const;
    void paintTerrain(const QList<QPoint> &tiles, int texture);
    QString terrainEditError(const QList<QPoint> &tiles, int texture) const;
    void stampTerrain(QPoint tile, bool raise);
    QString terrainHeightError(QPoint tile, bool raise) const;
    void stampTerrainStroke(const QList<QPoint> &tiles, bool raise);
    QString terrainHeightStrokeError(const QList<QPoint> &tiles, bool raise) const;
    QString placementError(int objectClass, const QPointF &position, int owner, int subtype,
                           ObjectVariant variant = {}) const;
    QString movementError(int slot, const QPointF &position) const;
    void save(const QString &filename);
    void editMap(const QString &description, const std::function<void(NativeMap &)> &edit);
    void setObjectProperty(int slot, ObjectProperty property, qint64 value);
    void setObjectsOwner(const QList<int> &objectSlots, int owner);
    void setObjectStat(int slot, ObjectStat stat, qint64 value);
    void setObjectsStat(const QList<int> &objectSlots, ObjectStat stat, qint64 value);
    void setCombatTarget(int sourceSlot, int targetSlot);
    void setHeldItem(int sourceSlot, int itemSlot);
    void setResourceCargo(int slot, ResourceCargo cargo);
    void releasePrisoner(int slot);
    void setCorpseAppearance(int slot, int appearance);
    void stopUnitMovement(int slot);
    void orderUnitToTile(int slot, QPoint destination, bool holdPosition = false);
    void orderWheatHarvest(int slot, int targetSlot);
    void orderAppleHarvest(int slot, int targetSlot);
    void orderContextualObject(int slot, int targetSlot, bool forceAttack = false);
    void orderCowFollow(int slot, int cowSlot, bool follow);
    void setActorHeading(int slot, int heading);
    void setObjectJob(int slot, int job);
    void setGeneratorOrders(int slot, const GeneratorOrders &orders);
    void setGeneratorSettings(int slot, const GeneratorSettings &settings);
    void setWorldSettings(const WorldSettings &settings);
    void setInitialView(QPoint point, bool tileCoordinates = true);
    void setObjectStock(int slot, int count);
    void setAnimalProduction(int slot, AnimalProductionMode mode, int updates = 0);
    void setGrowthTimer(int slot, int updates);
    void setObjectCountdown(int slot, int updates);
    void setFirebombReload(int slot, int updates);
    void setTurretAim(int slot, std::optional<QPoint> tile);
    void setLookoutDirection(int slot, int heading, LookoutDirectionEdit edit);
    void setTrapLauncher(int slot, int launcherSlot);
    void setBoltTrapDirection(int slot, int quadrant);
    void setBoltTrapAmmunition(int slot, BoltTrapAmmo ammunition);
    void setSpringWaterLevel(int slot, int level);
    void setSpringReservationTimeout(int slot, int updates);
    void renameVillage(int slot, const QString &name);
    void setResidentName(int slot, const ResidentName &name);
    void setPlayers(const std::array<PlayerSettings, 4> &players);
    void setCasterSpellEnabled(int slot, int spellIndex, bool enabled);
    void setSpellAvailability(const std::array<quint32, 5> &masks);
    void setMagicGateState(int slot, MagicGateState state);
    void setOrdinaryGateState(int slot, OrdinaryGateState state);
    void setOrdinaryGateDelay(int slot, int ticks);
    void setScripts(const std::array<bb::Chain, bb::ChainCount> &chains,
                    const QMap<int, QPointF> &positions, const QString &description);
    const QMap<int, QPointF> &graphPositions() const
    {
        return graphPositions_;
    }
  signals:
    void changed(int selectedSlot);
    void selectionRequested(const QList<int> &objectSlots);
    void dirtyChanged(bool dirty);
    void replaced();

  private:
    friend class MissionEdit;
    struct State
    {
        std::shared_ptr<const NativeMap> map;
        QByteArray bytes, identity, semantic;
    };
    void restore(const State &state, int slot, const QMap<int, QPointF> &positions);
    int apply(const QString &text, const std::function<int(NativeMap &)> &operation, int undoSlot,
              const QMap<int, QPointF> *positions = nullptr,
              std::optional<QList<int>> undoSelection = {},
              std::optional<QList<int>> redoSelection = {});
    static int createIn(NativeMap &map, int objectClass, const QPointF &position, int owner,
                        int subtype, ObjectVariant variant);
    static void moveIn(NativeMap &map, int slot, const QPointF &position);
    std::shared_ptr<const NativeMap> map_;
    QUndoStack undo_;
    QString sourcePath_;
    QByteArray savedBytes_;
    QByteArray currentBytes_;
    QByteArray currentIdentity_, currentSemantic_;
    QMap<int, QPointF> graphPositions_;
};
} // namespace bbmission
