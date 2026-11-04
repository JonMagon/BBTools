#pragma once
#include "map_view.h"
#include "mission_document.h"
#include "object_copy_plan.h"
#include "object_references.h"
#include <memory>

namespace bb
{
class Choice;
}

namespace bbmission
{
class ScriptPanel;
class RecoveryStore;
class RecoveryFile;
class LocalMcpServer;
class EditorWindow : public QMainWindow
{
    Q_OBJECT
  public:
    explicit EditorWindow();
    ~EditorWindow() override;
    void openMission(const QString &filename, bool campaign = false, bool discardChanges = false);
    void createMission(const NewMissionOptions &options = {}, bool discardChanges = false);
    void setGameDirectory(const QString &directory);
    QString gameDirectory() const
    {
        return gameDirectory_;
    }
    void enableRecovery(const QString &directory);
    bool setMcpEnabled(bool enabled);
    bool mcpEnabled() const;
    bool hasMission() const
    {
        return bool(map_);
    }
    MapView *mapView() const
    {
        return view_;
    }
    QJsonObject report() const;
    MissionDocument &document()
    {
        return document_;
    }

  protected:
    void closeEvent(QCloseEvent *event) override;

  private:
    std::unique_ptr<LocalMcpServer> mcpServer_;
    QAction *mcpAction_ = nullptr;
    void openDialog();
    void refreshRecentMissions();
    void rememberRecentMission(const QString &filename, bool campaign);
    QMenu *recentMissions_ = nullptr;
    void newMissionDialog();
    void editPlayers();
    void editSpellAvailability();
    void showWorldSettings();
    void refreshWorldSettings();
    bool commitWorldSettings();
    void openCampaign();
    void chooseGameDirectory();
    bool confirmDiscard();
    bool saveMission(bool saveAs = false);
    void recoverUnsavedMissions(bool automatic = false);
    bool restoreRecoveryFile(RecoveryFile &file);
    void refreshMap(int selectedSlot);
    void rememberMapCamera();
    void restoreMapCamera(quint64 generation);
    void updatePlacementBrush();
    void updateTileBrush();
    void updatePaletteThumbnails();
    void updatePlacementVariants(int objectClass);
    void updatePlacementSubtypes(int objectClass, int preferred = -1);
    ObjectVariant placementVariant() const;
    QIcon objectThumbnail(int objectClass, int subtype, int frame, int color, int activity = 0,
                          int heading = 0, int state = 0, int water = 0, int animationCounter = 0,
                          quint32 flags = 0, int timer = 0);
    void updateTitle();
    void rebuildObjectList();
    void filterObjectList();
    void locateListedObject(QListWidgetItem *item);
    void navigateObjectResults(int direction);
    void showObject(int slot);
    void deleteSelectedObject();
    void placeSimilarObject();
    void copySelectedObjects();
    void pasteCopiedObjects();
    void previewCopiedObjects(QPoint tile);
    std::optional<ObjectCopyPlan> pastePlan_;
    bool canPlaceSimilar(int slot) const;
    void startObjectPick(bb::Choice *field);
    void cancelObjectPick();
    void completeObjectPick(int slot);
    void startTilePick(QWidget *form, std::function<void(QPoint)> apply);
    void completeTilePick(QPoint tile);
    void updateScriptReferences();
    void openScriptReference(ScriptObjectReference reference);
    QString objectName(int slot) const;
    bool editSelectedProperty(ObjectProperty property, qint64 value);
    bool commitPropertyInputs();
    bool editVillageName();
    bool editResidentName();
    bool editStock();
    void updateStockEditor();
    void updatePropertyEditors();
    void showScripts();
    void showTileInspector();
    void inspectTile(QPoint tile);
    void refreshTileInspector();
    void stampInspectedTerrain(bool raise);
    void showMissionChecks();
    void refreshMissionChecks();
    void navigateMissionCheck(QTreeWidgetItem *item);
    bool commitScriptInputs();
    void performHistory(bool redo);
    QDockWidget *worldSettingsDock_ = nullptr;
    QWidget *worldSettingsPanel_ = nullptr;
    QLineEdit *worldTitle_ = nullptr;
    QLineEdit *worldTick_ = nullptr;
    QComboBox *worldTechnology_ = nullptr;
    QSpinBox *worldDisease_ = nullptr;
    QComboBox *worldBackground_ = nullptr;
    QComboBox *worldSeason_ = nullptr;
    QComboBox *worldPhase_ = nullptr;
    QLabel *worldClock_ = nullptr;
    QLabel *worldSettingsError_ = nullptr;
    QLabel *initialViewLabel_ = nullptr;
    bool updatingWorldSettings_ = false;
    QSettings preferences_;
    QString gameDirectory_;
    QString missionName_;
    MissionDocument document_;
    std::unique_ptr<RecoveryStore> recovery_;
    const NativeMap *map_ = nullptr;
    std::unique_ptr<assets::Sprites> art_;
    QJsonObject classes_;
    QJsonObject units_;
    QJsonArray activities_;
    QJsonArray states_;
    QHash<QString, QIcon> thumbnailCache_;
    int selectedSlot_ = -1;
    MapView *view_ = nullptr;
    QListWidget *objectList_ = nullptr;
    QLineEdit *search_ = nullptr;
    QLabel *objectSearchSummary_ = nullptr;
    QComboBox *objectOwnerFilter_ = nullptr;
    QComboBox *objectUnitFilter_ = nullptr;
    QPushButton *resetObjectFilters_ = nullptr;
    QAction *previousObjectAction_ = nullptr;
    QAction *nextObjectAction_ = nullptr;
    QLabel *positionX_ = nullptr;
    QLabel *positionY_ = nullptr;
    QDockWidget *inspectorDock_ = nullptr;
    QTabWidget *inspectorTabs_ = nullptr;
    QWidget *inspectorHeader_ = nullptr;
    QLabel *inspectorEmpty_ = nullptr;
    QLabel *inspectorName_ = nullptr;
    QLabel *inspectorMeta_ = nullptr;
    QGroupBox *groupProperties_ = nullptr;
    QComboBox *groupOwner_ = nullptr;
    QScrollArea *groupPropertiesScroll_ = nullptr;
    QComboBox *groupStat_ = nullptr;
    QLineEdit *groupStatValue_ = nullptr;
    QPushButton *groupStatApply_ = nullptr;
    QWidget *groupStatRow_ = nullptr;
    QLabel *groupStatHint_ = nullptr;
    qint64 groupStatMinimum_ = 0, groupStatMaximum_ = 0;
    QMap<int, qint64> groupStatValues_;
    std::optional<ObjectStat> groupStatId_;
    void refreshGroupStat();
    void updateGroupStatApply();
    void applyGroupStat();
    QLabel *inspectorImage_ = nullptr;
    bool updatingInspector_ = false;
    int preferredInspectorTab_ = 0;
    void updateInspectorHeader();
    QLabel *missionInfo_ = nullptr;
    QLabel *zoom_ = nullptr;
    QAction *gridAction_ = nullptr;
    QAction *selectAction_ = nullptr;
    QAction *placeAction_ = nullptr;
    QAction *inspectTileAction_ = nullptr;
    QAction *roadBrushAction_ = nullptr;
    QAction *terrainBrushAction_ = nullptr;
    QComboBox *terrainBrushMaterial_ = nullptr;
    QSpinBox *terrainBrushRadius_ = nullptr;
    QAction *heightBrushAction_ = nullptr;
    QDockWidget *tileDock_ = nullptr;
    QTreeWidget *tileProperties_ = nullptr;
    QLabel *tileImage_ = nullptr;
    QLabel *tileHint_ = nullptr;
    QGroupBox *stockGroup_ = nullptr;
    QGroupBox *corpseAppearanceGroup_ = nullptr;
    QComboBox *corpseAppearanceChoice_ = nullptr;
    QLabel *corpseAppearanceHint_ = nullptr;
    QGroupBox *movementGroup_ = nullptr;
    QGroupBox *workOrdersGroup_ = nullptr;
    QComboBox *workOrderChoice_ = nullptr;
    QPushButton *pickWorkTarget_ = nullptr;
    void updateWorkOrders();
    QLabel *workOrdersHint_ = nullptr;
    QPushButton *stopMovement_ = nullptr;
    QPushButton *moveTo_ = nullptr;
    QCheckBox *holdAfterMove_ = nullptr;
    int movementOrderSlot_ = -1;
    QLabel *movementHint_ = nullptr;
    QSpinBox *stockEditor_ = nullptr;
    QLabel *stockLabel_ = nullptr;
    QCheckBox *startingVillage_ = nullptr;
    QCheckBox *tileRoadEditor_ = nullptr;
    QLabel *tileEditHint_ = nullptr;
    QLabel *tileHeightLabel_ = nullptr;
    QLabel *tileHeightHint_ = nullptr;
    QPushButton *raiseTerrain_ = nullptr;
    QPushButton *lowerTerrain_ = nullptr;
    std::optional<QPoint> inspectedTile_;
    QAction *deleteAction_ = nullptr;
    QAction *similarAction_ = nullptr;
    QAction *copyObjectsAction_ = nullptr;
    QAction *pasteObjectsAction_ = nullptr;
    QAction *saveAction_ = nullptr;
    QAction *saveAsAction_ = nullptr;
    QListWidget *palette_ = nullptr;
    QFormLayout *placementFields_ = nullptr;
    QComboBox *placementPlayer_ = nullptr;
    QMap<int, int> placementOwners_;
    void updatePlacementOwner(int objectClass, int preferred = -1);
    QComboBox *placementSubtype_ = nullptr;
    QMap<int, int> placementSubtypes_;
    QComboBox *placementVariant_ = nullptr;
    QMap<int, int> placementVariants_;
    QLabel *placementVariantLabel_ = nullptr;
    int placementVariantClass_ = -1;
    QWidget *propertyEditors_ = nullptr;
    QWidget *objectStatsPanel_ = nullptr;
    QMap<ObjectStat, QSpinBox *> statEditors_;
    QMap<ObjectStat, QSlider *> statSliders_;
    QComboBox *diseaseEditor_ = nullptr;
    QMap<StatGroup, QGroupBox *> statGroups_;
    bool editSelectedStat(ObjectStat stat, qint64 value);
    void updateStatEditors();
    QComboBox *ownerEditor_ = nullptr;
    QComboBox *subtypeEditor_ = nullptr;
    QDoubleSpinBox *elevationEditor_ = nullptr;
    QLineEdit *villageNameEditor_ = nullptr;
    QLineEdit *residentFirstName_ = nullptr;
    QLineEdit *residentSurname_ = nullptr;
    QComboBox *stateChoice_ = nullptr;
    QSpinBox *stateNumber_ = nullptr;
    QSlider *wheatWitheringSlider_ = nullptr;
    QStackedWidget *stateEditor_ = nullptr;
    QComboBox *activityEditor_ = nullptr;
    QComboBox *jobEditor_ = nullptr;
    QFormLayout *behaviorFields_ = nullptr;
    QGroupBox *generatorGroup_ = nullptr;
    QComboBox *generatorClass_ = nullptr;
    QComboBox *generatorSubtype_ = nullptr;
    QMap<QString, QSpinBox *> generatorNumbers_;
    QFormLayout *generatorFields_ = nullptr;
    QLabel *generatorHint_ = nullptr;
    QGroupBox *generatorOrdersGroup_ = nullptr;
    QLabel *generatorOrdersAvailability_ = nullptr;
    QFormLayout *generatorOrdersFields_ = nullptr;
    QComboBox *generatorTarget_ = nullptr;
    QPushButton *pickGeneratorTarget_ = nullptr;
    QComboBox *generatorTargetMode_ = nullptr;
    QComboBox *generatorPlayerFilter_ = nullptr;
    QComboBox *generatorClassFilter_ = nullptr;
    QComboBox *generatorUnitFilter_ = nullptr;
    void updateGeneratorOrders();
    bool editGeneratorOrders();
    void updateGeneratorEditor();
    bool editGenerator();
    void updateJobEditor();
    bool editSelectedJob(int job);
    QLabel *propertyHint_ = nullptr;
    QCheckBox *invulnerable_ = nullptr;
    QComboBox *springWater_ = nullptr;
    QSpinBox *springTimeout_ = nullptr;
    bool editSpringTimeout();
    QLabel *referencesHint_ = nullptr;
    QGroupBox *firebombGroup_ = nullptr;
    QGroupBox *turretAimGroup_ = nullptr;
    QLabel *turretAimTile_ = nullptr;
    QPushButton *turretAimPick_ = nullptr;
    QPushButton *turretAimClear_ = nullptr;
    void updateTurretAimEditor();
    QLabel *firebombStatus_ = nullptr;
    QSpinBox *firebombReload_ = nullptr;
    QSlider *firebombReloadSlider_ = nullptr;
    void updateFirebombEditor();
    bool editFirebombReload();
    QGroupBox *combatGroup_ = nullptr;
    QComboBox *combatTarget_ = nullptr;
    QPushButton *pickCombatTarget_ = nullptr;
    int inspectorPickSlot_ = -1;
    enum class InspectorPickKind
    {
        Combat,
        Generator,
        HeldItem,
        Wheat,
        Apples,
        CowFollow,
        CowRelease,
        TrapLauncher
    };
    InspectorPickKind inspectorPickKind_ = InspectorPickKind::Combat;
    QGroupBox *resourceCargoGroup_ = nullptr;
    QComboBox *resourceCargoChoice_ = nullptr;
    QPushButton *releasePrisoner_ = nullptr;
    QLabel *resourceCargoHint_ = nullptr;
    void updateResourceCargoEditor();
    QGroupBox *growthGroup_ = nullptr;
    QSpinBox *growthCountdown_ = nullptr;
    QLabel *growthTarget_ = nullptr;
    QLabel *growthPose_ = nullptr;
    QGroupBox *objectCountdownGroup_ = nullptr;
    QSpinBox *objectCountdown_ = nullptr;
    QSlider *objectCountdownSlider_ = nullptr;
    void updateObjectCountdownEditor();
    bool editObjectCountdown();
    QGroupBox *trapTriggerGroup_ = nullptr;
    QComboBox *trapLauncher_ = nullptr;
    QPushButton *pickTrapLauncher_ = nullptr;
    void updateTrapTriggerEditor();
    void editTrapLauncher(int slot);
    QGroupBox *boltTrapGroup_ = nullptr;
    QComboBox *boltTrapFacing_ = nullptr;
    QComboBox *boltTrapAmmunition_ = nullptr;
    QLabel *boltTrapStatus_ = nullptr;
    void updateBoltTrapEditor();
    QGroupBox *lookoutDirectionGroup_ = nullptr;
    QComboBox *lookoutFacing_ = nullptr;
    QComboBox *lookoutTurnTarget_ = nullptr;
    void updateLookoutDirectionEditor();
    void editLookoutDirection(LookoutDirectionEdit edit);
    void updateGrowthEditor();
    bool editGrowthCountdown();
    QGroupBox *animalProductionGroup_ = nullptr;
    QComboBox *animalProductionMode_ = nullptr;
    QSpinBox *animalProductionCountdown_ = nullptr;
    QLabel *animalProductionHint_ = nullptr;
    void updateAnimalProductionEditor();
    bool editAnimalProductionCountdown();
    void updateCorpseAppearanceEditor();
    void updateMovementEditor();
    void createGateEditor();
    void updateGateEditor();
    void editGateState();
    QGroupBox *gateGroup_ = nullptr;
    QComboBox *gateMode_ = nullptr;
    QLabel *gateHint_ = nullptr;
    QLabel *gateModeLabel_ = nullptr;
    QLabel *gateDelayLabel_ = nullptr;
    QSpinBox *gateDelay_ = nullptr;
    QFormLayout *gateFields_ = nullptr;
    bool editGateDelay();
    bool editResourceCargo(ResourceCargo cargo);
    QGroupBox *heldItemGroup_ = nullptr;
    QComboBox *heldItemChoice_ = nullptr;
    QPushButton *pickHeldItem_ = nullptr;
    QPushButton *dropHeldItem_ = nullptr;
    void updateHeldItemEditor();
    bool editHeldItem(int slot);
    void updateCombatEditor();
    bool editCombatTarget(int slot);
    void startCombatPick();
    void startInspectorTargetPick(InspectorPickKind kind);
    QGroupBox *incomingOrdersGroup_ = nullptr;
    QListWidget *incomingOrdersList_ = nullptr;
    QGroupBox *objectLinksGroup_ = nullptr;
    QTreeWidget *objectLinksTree_ = nullptr;
    QLabel *objectLinksHint_ = nullptr;
    void updateObjectLinks();
    void followObjectLink(QTreeWidgetItem *item);
    QListWidget *scriptReferences_ = nullptr;
    ScriptPanel *scriptPanel_ = nullptr;
    QAction *scriptsAction_ = nullptr;
    QAction *checksAction_ = nullptr;
    QDockWidget *checksDock_ = nullptr;
    QTreeWidget *checkList_ = nullptr;
    QLabel *checksSummary_ = nullptr;
    QByteArray renderedPrefix_;
    quint64 cameraGeneration_ = 0;
    bool cameraPending_ = false;
    QPointer<bb::Choice> pickTarget_;
    QPointer<QPushButton> pickButton_;
    QMetaObject::Connection pickTargetDestroyed_;
    QPointer<QWidget> tilePickForm_;
    std::function<void(QPoint)> tilePickApply_;
    QShortcut *cancelPickShortcut_ = nullptr;
};
} // namespace bbmission
