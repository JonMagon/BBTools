#include "mission_document.h"
#include "combat_target.h"
#include "corpse_appearance.h"
#include "firebomb.h"
#include "growth_timer.h"
#include "object_countdown.h"
#include "object_disease.h"
#include "object_paste_records.h"
#include "object_state.h"
#include "player_spells.h"
#include "unit_jobs.h"
#include "wheat_stage.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bbmission
{
namespace
{
void applyRoadStroke(NativeMap &map, const QList<QPoint> &tiles, bool present)
{
    QSet<QPoint> visited;
    for (const auto tile : tiles)
    {
        if (visited.contains(tile))
            continue;
        visited.insert(tile);
        try
        {
            map.setRoad(tile.x(), tile.y(), present);
        }
        catch (const std::exception &error)
        {
            throw std::runtime_error(QString("Tile (%1, %2): %3")
                                         .arg(tile.x())
                                         .arg(tile.y())
                                         .arg(QString::fromUtf8(error.what()))
                                         .toStdString());
        }
    }
}
void applyHeightStroke(NativeMap &map, const QList<QPoint> &tiles, bool raise)
{
    QSet<QPoint> visited;
    quint32 seed = 1;
    for (const auto tile : tiles)
    {
        if (visited.contains(tile))
            continue;
        visited.insert(tile);
        try
        {
            if (tile.x() < 1 || tile.y() < 1 || tile.x() >= map.header.width - 1 ||
                tile.y() >= map.header.height - 1)
                throw std::runtime_error("Height editing requires an interior map cell");
            const auto elevation = map.rows[tile.y()].tiles[tile.x()].elevation;
            if ((raise && elevation == 255) || (!raise && elevation == 0))
                continue;
            // Share deterministic random state across every stamp in this edit.
            seed = map.stampTerrain(tile, raise, seed).randomSeed;
        }
        catch (const std::exception &error)
        {
            throw std::runtime_error(QString("Height stamp (%1, %2): %3")
                                         .arg(tile.x())
                                         .arg(tile.y())
                                         .arg(QString::fromUtf8(error.what()))
                                         .toStdString());
        }
    }
}
// Editor metadata is keyed by exact mission content, never just a filename.
QString graphLayoutKey(const QByteArray &bytes)
{
    return "graphLayouts/v1/" +
           QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}
QMap<int, QPointF> readGraphLayout(const QByteArray &bytes)
{
    const auto data = QSettings().value(graphLayoutKey(bytes)).toByteArray();
    const auto json = QJsonDocument::fromJson(data);
    QMap<int, QPointF> positions;
    if (!json.isArray())
        return positions;
    const auto rows = json.array();
    if (rows.size() > bb::ChainCount * bb::BlockCount)
        return {};
    for (const auto &row : rows)
    {
        if (!row.isArray())
            return {};
        const auto values = row.toArray();
        if (values.size() != 3 || !values[0].isDouble() || !values[1].isDouble() ||
            !values[2].isDouble())
            return {};
        const double id = values[0].toDouble();
        const double x = values[1].toDouble(), y = values[2].toDouble();
        if (!std::isfinite(id) || id < 0 || id >= bb::ChainCount * bb::BlockCount ||
            id != std::floor(id) || !std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 1e7 ||
            std::abs(y) > 1e7 || positions.contains(int(id)))
            return {};
        positions[int(id)] = {x, y};
    }
    return positions;
}
qint32 fixed(double value)
{
    if (!std::isfinite(value) || value < 0 || value >= 32768)
        throw std::runtime_error("Position is outside the native coordinate range");
    return qint32(std::llround(value * 65536));
}
void positionInMap(const NativeMap &map, const QPointF &point)
{
    if (!std::isfinite(point.x()) || !std::isfinite(point.y()) || point.x() < 0 || point.y() < 0 ||
        point.x() >= map.header.width || point.y() >= map.header.height)
        throw std::runtime_error("Position is outside the map");
}
} // namespace
class MissionEdit : public QUndoCommand
{
  public:
    MissionEdit(MissionDocument &document, MissionDocument::State before,
                MissionDocument::State after, int undoSlot, int redoSlot, const QString &text,
                QMap<int, QPointF> beforePositions, QMap<int, QPointF> afterPositions,
                std::optional<QList<int>> undoSelection, std::optional<QList<int>> redoSelection)
        : QUndoCommand(text), document_(document), before_(std::move(before)),
          after_(std::move(after)), undoSlot_(undoSlot), redoSlot_(redoSlot),
          beforePositions_(std::move(beforePositions)), afterPositions_(std::move(afterPositions)),
          undoSelection_(std::move(undoSelection)), redoSelection_(std::move(redoSelection))
    {
    }
    void undo() override
    {
        document_.restore(before_, undoSlot_, beforePositions_);
        if (undoSelection_)
            emit document_.selectionRequested(*undoSelection_);
    }
    void redo() override
    {
        document_.restore(after_, redoSlot_, afterPositions_);
        if (redoSelection_)
            emit document_.selectionRequested(*redoSelection_);
    }

  private:
    MissionDocument &document_;
    MissionDocument::State before_, after_;
    int undoSlot_, redoSlot_;
    QMap<int, QPointF> beforePositions_, afterPositions_;
    std::optional<QList<int>> undoSelection_, redoSelection_;
};
MissionDocument::MissionDocument(QObject *parent) : QObject(parent)
{
    undo_.setUndoLimit(100);
    connect(&undo_, &QUndoStack::cleanChanged, this, [this](bool) { emit dirtyChanged(dirty()); });
}
MissionDocument::~MissionDocument()
{
    rememberGraphLayout();
}
void MissionDocument::rememberGraphLayout() const
{
    if (!map_)
        return;
    QSettings settings;
    const auto key = graphLayoutKey(currentIdentity_);
    if (graphPositions_.isEmpty())
    {
        settings.remove(key);
        return;
    }
    QJsonArray rows;
    for (auto it = graphPositions_.cbegin(); it != graphPositions_.cend(); ++it)
        rows.append(QJsonArray{it.key(), it.value().x(), it.value().y()});
    settings.setValue(key, QJsonDocument(rows).toJson(QJsonDocument::Compact));
}
void MissionDocument::newMission(const NewMissionOptions &options)
{
    auto fresh = std::make_shared<NativeMap>(NativeMap::createNew(options));
    const auto bytes = fresh->serialize();
    rememberGraphLayout();
    map_ = std::move(fresh);
    sourcePath_.clear();
    savedBytes_.clear();
    currentBytes_ = currentIdentity_ = bytes;
    currentSemantic_ = map_->scripts.semantic();
    graphPositions_.clear();
    undo_.clear();
    emit replaced();
    emit changed(-1);
    emit dirtyChanged(true);
}

void MissionDocument::load(const QByteArray &bytes, const QString &name, const QString &sourcePath)
{
    auto parsed = std::make_unique<NativeMap>(NativeMap::parse(bytes, name));
    if (parsed->serialize() != bytes)
        throw std::runtime_error("Mission failed lossless round-trip validation");
    rememberGraphLayout();
    map_ = std::move(parsed);
    sourcePath_ = sourcePath.isEmpty() ? QString{} : QFileInfo(sourcePath).absoluteFilePath();
    savedBytes_ = bytes;
    currentBytes_ = currentIdentity_ = bytes;
    currentSemantic_ = map_->scripts.semantic();
    graphPositions_ = readGraphLayout(bytes);
    undo_.clear();
    emit replaced();
    emit changed(-1);
    emit dirtyChanged(false);
}
QByteArray MissionDocument::bytes() const
{
    if (!map_)
        throw std::runtime_error("Open a mission first");
    if (currentBytes_.isNull())
        throw std::runtime_error("Connect every condition to a block before saving");
    return currentBytes_;
}
void MissionDocument::restore(const State &state, int slot, const QMap<int, QPointF> &positions)
{
    map_ = state.map;
    currentBytes_ = state.bytes;
    currentIdentity_ = state.identity;
    currentSemantic_ = state.semantic;
    graphPositions_ = positions;
    emit changed(slot);
    emit dirtyChanged(dirty());
}
int MissionDocument::apply(const QString &text, const std::function<int(NativeMap &)> &operation,
                           int undoSlot, const QMap<int, QPointF> *positions,
                           std::optional<QList<int>> undoSelection,
                           std::optional<QList<int>> redoSelection)
{
    if (!map_)
        throw std::runtime_error("Open a mission first");
    const State before{map_, currentBytes_, currentIdentity_, currentSemantic_};
    auto candidate = *map_;
    const int slot = operation(candidate);
    bool incomplete = false;
    for (const auto &chain : candidate.scripts.chains)
    {
        if (chain.current >= bb::BlockCount)
            throw std::runtime_error("Current block is outside the native block range");
        for (const auto &block : chain.blocks)
            for (const auto &event : block.events)
                incomplete |= !event.destination.has_value();
    }
    State after;
    after.semantic = candidate.scripts.semantic();
    const auto prefix = candidate.serializePrefix();
    // Validate the native map with its last valid script tail. Unconnected conditions
    // remain editor state only; bytes() and save() never expose this validation carrier.
    const auto validationBytes =
        incomplete ? prefix + candidate.scripts.source.mid(candidate.scripts.scriptStart)
                   : candidate.serialize();
    auto normalized =
        std::make_shared<NativeMap>(NativeMap::parse(validationBytes, map_->scripts.name));
    if (normalized->serialize() != validationBytes)
        throw std::runtime_error("Edited mission failed round-trip validation");
    normalized->scripts.chains = candidate.scripts.chains;
    after.map = std::move(normalized);
    if (incomplete)
        after.identity = QByteArray("script-draft:") +
                         QCryptographicHash::hash(
                             prefix + after.semantic +
                                 candidate.scripts.source.mid(candidate.scripts.scriptChainsEnd),
                             QCryptographicHash::Sha256);
    else
        after.bytes = after.identity = validationBytes;
    const auto afterPositions = positions ? *positions : graphPositions_;
    if (after.identity != before.identity || after.semantic != before.semantic ||
        afterPositions != graphPositions_)
        undo_.push(new MissionEdit(*this, before, after, undoSlot, slot, text, graphPositions_,
                                   afterPositions, std::move(undoSelection),
                                   std::move(redoSelection)));
    return slot;
}
void MissionDocument::editMap(const QString &description,
                              const std::function<void(NativeMap &)> &edit)
{
    apply(
        description,
        [&](NativeMap &map)
        {
            edit(map);
            return -1;
        },
        -1);
}
int MissionDocument::createIn(NativeMap &map, int objectClass, const QPointF &point, int owner,
                              int subtype, ObjectVariant variant)
{
    positionInMap(map, point);
    if (objectClass < 0 || objectClass > 255 || owner < 0 || owner > 4 || subtype < 0 ||
        subtype > 255)
        throw std::runtime_error("Invalid object class, player or unit type");
    if (variant.state < 0 || variant.state > 255 ||
        (variant.activity && (*variant.activity < 0 || *variant.activity > 255)))
        throw std::runtime_error("Variant is outside the native byte range");
    const auto activity =
        variant.activity ? std::optional<quint8>(quint8(*variant.activity)) : std::nullopt;
    const auto elevation = map.rows[int(point.y())].tiles[int(point.x())].elevation;
    const int slot = map.createObject(quint8(objectClass), fixed(point.x()), fixed(point.y()),
                                      qint32(elevation) * 65536, quint8(owner),
                                      quint8(variant.state), activity, 1, quint8(subtype));
    if (variant.generatorPreset)
        map.applyGeneratorPreset(slot, *variant.generatorPreset);
    return slot;
}
void MissionDocument::moveIn(NativeMap &map, int slot, const QPointF &point)
{
    positionInMap(map, point);
    if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
        throw std::runtime_error("Select a live object first");
    if (map.loadedObjectPosition(slot) == point)
        return;
    map.moveObject(slot, fixed(point.x()), fixed(point.y()));
}
int MissionDocument::create(int objectClass, const QPointF &point, int owner, int subtype,
                            ObjectVariant variant)
{
    return apply(
        "Place object", [&](NativeMap &map)
        { return createIn(map, objectClass, point, owner, subtype, variant); }, -1);
}
int MissionDocument::createVillage(const QPointF &position, int owner)
{
    return apply(
        "Place starting village",
        [&](NativeMap &map)
        {
            positionInMap(map, position);
            if (owner < 0 || owner > 4)
                throw std::runtime_error("Invalid village owner");
            return map.createVillage(fixed(position.x()), fixed(position.y()), quint8(owner));
        },
        -1);
}

QString MissionDocument::villagePlacementError(const QPointF &position, int owner) const
{
    if (!map_)
        return "Open a mission first";
    try
    {
        positionInMap(*map_, position);
        if (owner < 0 || owner > 4)
            throw std::runtime_error("Invalid village owner");
        auto candidate = *map_;
        candidate.createVillage(fixed(position.x()), fixed(position.y()), quint8(owner));
        return {};
    }
    catch (const std::exception &error)
    {
        return QString::fromUtf8(error.what());
    }
}

void MissionDocument::move(int slot, const QPointF &point)
{
    apply(
        "Move object",
        [&](NativeMap &map)
        {
            moveIn(map, slot, point);
            return slot;
        },
        slot);
}
void MissionDocument::moveObjects(const QList<int> &objectSlots, const QPointF &delta)
{
    apply(
        "Move objects",
        [&](NativeMap &map)
        {
            if (!std::isfinite(delta.x()) || !std::isfinite(delta.y()) ||
                std::abs(delta.x()) >= 32768 || std::abs(delta.y()) >= 32768)
                throw std::runtime_error(
                    "Group displacement is outside the native coordinate range");
            map.moveObjects(objectSlots, qint32(std::llround(delta.x() * 65536)),
                            qint32(std::llround(delta.y() * 65536)));
            return objectSlots.isEmpty() ? -1 : objectSlots.front();
        },
        objectSlots.isEmpty() ? -1 : objectSlots.front(), nullptr, objectSlots, objectSlots);
}
void MissionDocument::setRoad(QPoint tile, bool present)
{
    setRoads({tile}, present);
}
void MissionDocument::setRoads(const QList<QPoint> &tiles, bool present)
{
    if (!map_)
        throw std::runtime_error("Open a mission first");
    if (tiles.isEmpty())
        return;
    apply(
        present ? "Add road" : "Remove road",
        [&](NativeMap &map)
        {
            applyRoadStroke(map, tiles, present);
            return -1;
        },
        -1);
}
QString MissionDocument::roadEditError(QPoint tile, bool present) const
{
    return roadStrokeError({tile}, present);
}
QString MissionDocument::roadStrokeError(const QList<QPoint> &tiles, bool present) const
{
    if (!map_)
        return "Open a mission first";
    try
    {
        auto candidate = *map_;
        applyRoadStroke(candidate, tiles, present);
        return {};
    }
    catch (const std::exception &error)
    {
        return QString::fromUtf8(error.what());
    }
}
void MissionDocument::paintTerrain(const QList<QPoint> &tiles, int texture)
{
    if (!map_)
        throw std::runtime_error("Open a mission first");
    if (tiles.isEmpty())
        return;
    apply(
        "Paint terrain",
        [&](NativeMap &map)
        {
            map.paintTerrain(tiles, texture);
            return -1;
        },
        -1);
}
QString MissionDocument::terrainEditError(const QList<QPoint> &tiles, int texture) const
{
    if (!map_)
        return "Open a mission first";
    try
    {
        auto candidate = *map_;
        candidate.paintTerrain(tiles, texture);
        return {};
    }
    catch (const std::exception &error)
    {
        return QString::fromUtf8(error.what());
    }
}
void MissionDocument::stampTerrain(QPoint tile, bool raise)
{
    if (!map_)
        throw std::runtime_error("Open a mission first");
    apply(
        raise ? "Raise terrain" : "Lower terrain",
        [&](NativeMap &map)
        {
            map.stampTerrain(tile, raise);
            return -1;
        },
        -1);
}
QString MissionDocument::terrainHeightError(QPoint tile, bool raise) const
{
    if (!map_)
        return "Open a mission first";
    try
    {
        auto candidate = *map_;
        candidate.stampTerrain(tile, raise);
        return {};
    }
    catch (const std::exception &error)
    {
        return QString::fromUtf8(error.what());
    }
}
void MissionDocument::stampTerrainStroke(const QList<QPoint> &tiles, bool raise)
{
    if (!map_)
        throw std::runtime_error("Open a mission first");
    if (tiles.isEmpty())
        return;
    apply(
        raise ? "Raise terrain stroke" : "Lower terrain stroke",
        [&](NativeMap &map)
        {
            applyHeightStroke(map, tiles, raise);
            return -1;
        },
        -1);
}
QString MissionDocument::terrainHeightStrokeError(const QList<QPoint> &tiles, bool raise) const
{
    if (!map_)
        return "Open a mission first";
    try
    {
        auto candidate = *map_;
        applyHeightStroke(candidate, tiles, raise);
        return {};
    }
    catch (const std::exception &error)
    {
        return QString::fromUtf8(error.what());
    }
}
QMap<int, int> MissionDocument::pasteObjects(const ObjectCopyPlan &copy, QPoint tileDelta,
                                             const QList<int> &previousSelection)
{
    if (!map_)
        throw std::runtime_error("Open a mission first");
    const auto prepared = prepareObjectPasteRecords(copy, *map_, tileDelta);
    QList<int> selected;
    for (int slot : prepared.copy.selected)
        selected.append(prepared.slotMapping.value(slot));
    QMap<int, int> result;
    apply(
        "Paste objects",
        [&](NativeMap &map)
        {
            result = map.pasteObjects(copy, tileDelta);
            if (result != prepared.slotMapping)
                throw std::runtime_error("Object identities changed while preparing paste");
            return selected.front();
        },
        previousSelection.isEmpty() ? -1 : previousSelection.front(), nullptr, previousSelection,
        selected);
    return result;
}
void MissionDocument::remove(int slot)
{
    apply(
        "Delete object",
        [slot](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                throw std::runtime_error("Select a live object first");
            map.deleteSimpleObject(slot);
            return -1;
        },
        slot);
}
void MissionDocument::removeObjects(const QList<int> &objectSlots)
{
    apply(
        "Delete objects",
        [&](NativeMap &map)
        {
            map.deleteObjects(objectSlots);
            return -1;
        },
        objectSlots.isEmpty() ? -1 : objectSlots.front(), nullptr, objectSlots, QList<int>{});
}
void MissionDocument::setObjectsOwner(const QList<int> &objectSlots, int owner)
{
    auto requested = objectSlots;
    std::sort(requested.begin(), requested.end());
    requested.erase(std::unique(requested.begin(), requested.end()), requested.end());
    apply(
        "Change object owners",
        [&](NativeMap &map)
        {
            if (owner < 0 || owner > 4)
                throw std::runtime_error("Owner must be 0–4");
            if (requested.isEmpty())
                throw std::runtime_error("Select objects to change their owner");
            for (int slot : requested)
                if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                    throw std::runtime_error(
                        "The selection contains an object that no longer exists");
            for (int slot : requested)
                try
                {
                    map.changeObjectOwner(slot, quint8(owner));
                }
                catch (const std::exception &error)
                {
                    throw std::runtime_error(QString("Cannot change group owner: object #%1: %2")
                                                 .arg(slot)
                                                 .arg(QString::fromUtf8(error.what()))
                                                 .toStdString());
                }
            return requested.front();
        },
        requested.isEmpty() ? -1 : requested.front(), nullptr, requested, requested);
}
void MissionDocument::setObjectProperty(int slot, ObjectProperty property, qint64 value)
{
    apply(
        property == ObjectProperty::Disease        ? "Change disease"
        : property == ObjectProperty::Invulnerable ? "Change damage immunity"
                                                   : "Change object property",
        [&](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                throw std::runtime_error("Select a live object first");
            auto &object = map.objects[slot].disk;
            switch (property)
            {
            case ObjectProperty::Owner:
                if (value < 0 || value > 4)
                    throw std::runtime_error("Owner must be 0–4");
                map.changeObjectOwner(slot, quint8(value));
                break;
            case ObjectProperty::Subtype:
                if (value < 0 || value > 33)
                    throw std::runtime_error("Unit type must be 0–33");
                map.changeObjectSubtype(slot, quint8(value));
                break;
            case ObjectProperty::Elevation:
                if (value < INT32_MIN || value > INT32_MAX)
                    throw std::runtime_error("Elevation is outside the native range");
                map.setObjectElevation(slot, qint32(value));
                break;
            case ObjectProperty::State:
                if (object.objectClass == 78 && object.activity == 3)
                {
                    if (value < INT_MIN || value > INT_MAX)
                        throw std::runtime_error("Withering progress is outside the native range");
                    changeWheatWitheringProgress(object, int(value));
                    break;
                }
                if (object.objectClass == 144)
                {
                    if (value < 0 || value > 1)
                        throw std::runtime_error("Choose Available or Reserved for a visitor");
                    map.setSpringReserved(slot, value != 0);
                    break;
                }
                if (value == loadedAppearanceState(object, map.scripts.version))
                    break;
                if (object.objectClass == 37 || object.objectClass == 72)
                {
                    if (value != 0 && value != 1)
                        throw std::runtime_error(
                            "Choose one of the named visibility or trigger states");
                    if (bool(object.state) == bool(value))
                        break; // Preserve noncanonical true bytes on unchanged input.
                }
                if (object.objectClass == 24 && (value < 0 || value > 15))
                    throw std::runtime_error("Animation phase must be between 0 and 15");
                if (object.objectClass == 26 && (value < 0 || value > 3))
                    throw std::runtime_error("Probe animation substep must be between 0 and 3");
                if (object.objectClass == 28 && value != 0 && value != 1)
                    throw std::runtime_error("Choose the start or end animation target");
                if (object.objectClass == 110 && (value < 0 || value > 13))
                    throw std::runtime_error("Cow walk phase must be between 0 and 13");
                if (object.objectClass == 111 && value != 0 && value != 1)
                    throw std::runtime_error("Choose Head up or Pecking for the chicken pose");
                if (object.objectClass == 197 && value != 0 && value != 1)
                    throw std::runtime_error("Choose an ordinary or rock shadow");
                if (object.objectClass == 194 && value != 36 && value != 37 && value != 93)
                    throw std::runtime_error("Choose a spike trap, land mine or flame trap marker");
                if (value < 0 || value > 255 || (object.objectClass == 83 && value > 6) ||
                    (object.objectClass == 210 && value > 31))
                    throw std::runtime_error("State is outside the supported range for this class");
                // Native SetStat property 16 is a byte assignment; it does not
                // start an activity or rebuild construction/collision state.
                setSavedAppearanceState(object, map.scripts.version, quint8(value));
                break;
            case ObjectProperty::Disease:
                if (value < 0 || value > 255)
                    throw std::runtime_error("Invalid saved disease value");
                changeObjectDisease(object, int(value));
                break;
            case ObjectProperty::Invulnerable:
                if (value != 0 && value != 1)
                    throw std::runtime_error("Damage immunity must be enabled or disabled");
                // Native SetStat property20 changes only ObjectFlags bit23.
                object.flags =
                    qToLittleEndian(value ? qFromLittleEndian(object.flags) | 0x800000u
                                          : qFromLittleEndian(object.flags) & ~0x800000u);
                break;
            case ObjectProperty::Activity:
                if (value < 0 || value > 255)
                    throw std::runtime_error("Activity must be 0–255");
                map.changeObjectActivity(slot, quint8(value));
                break;
            }
            return slot;
        },
        slot);
}
void MissionDocument::setObjectStat(int slot, ObjectStat stat, qint64 value)
{
    QString label = "object parameter";
    for (const auto &spec : objectStatSpecs())
        if (spec.id == stat)
            label = QString::fromLatin1(spec.label);
    apply(
        "Change " + label,
        [&](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                throw std::runtime_error("Select a live object first");
            changeObjectStat(map, slot, stat, value);
            return slot;
        },
        slot);
}
void MissionDocument::setObjectsStat(const QList<int> &objectSlots, ObjectStat stat, qint64 value)
{
    auto requested = objectSlots;
    std::sort(requested.begin(), requested.end());
    requested.erase(std::unique(requested.begin(), requested.end()), requested.end());
    QString label = "object parameter";
    for (const auto &spec : objectStatSpecs())
        if (spec.id == stat)
            label = QString::fromLatin1(spec.label);
    apply(
        "Change group " + label,
        [&](NativeMap &map)
        {
            if (requested.isEmpty())
                throw std::runtime_error("Select objects to edit");
            for (int slot : requested)
            {
                if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                    throw std::runtime_error(
                        "The selection contains an object that no longer exists");
                try
                {
                    changeObjectStat(map, slot, stat, value);
                }
                catch (const std::exception &error)
                {
                    throw std::runtime_error(
                        QString("Cannot change group parameter: object #%1: %2")
                            .arg(slot)
                            .arg(QString::fromUtf8(error.what()))
                            .toStdString());
                }
            }
            return requested.front();
        },
        requested.isEmpty() ? -1 : requested.front(), nullptr, requested, requested);
}
void MissionDocument::setResourceCargo(int slot, ResourceCargo cargo)
{
    apply(
        "Edit resource cargo",
        [=](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[size_t(slot)].present)
                throw std::runtime_error("Select a live villager first");
            changeResourceCargo(map.objects[size_t(slot)].disk, cargo);
            return slot;
        },
        slot);
}
void MissionDocument::setHeldItem(int sourceSlot, int itemSlot)
{
    apply(
        itemSlot ? "Assign held item" : "Drop held item",
        [=](NativeMap &map)
        {
            map.setHeldItem(sourceSlot, itemSlot);
            return sourceSlot;
        },
        sourceSlot);
}
void MissionDocument::releasePrisoner(int slot)
{
    apply(
        "Release prisoner",
        [=](NativeMap &map)
        {
            map.releasePrisoner(slot);
            return slot;
        },
        slot);
}
void MissionDocument::setFirebombReload(int slot, int updates)
{
    apply(
        "Edit fireball launcher reload",
        [=](NativeMap &map)
        {
            changeFirebombReload(map, slot, updates);
            return slot;
        },
        slot);
}
void MissionDocument::setTurretAim(int slot, std::optional<QPoint> tile)
{
    apply(
        "Change turret aim",
        [=](NativeMap &map)
        {
            changeTurretAim(map, slot, tile);
            return slot;
        },
        slot);
}
void MissionDocument::setObjectCountdown(int slot, int updates)
{
    apply(
        "Change object countdown",
        [=](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                throw std::runtime_error("Select an existing timed object");
            changeObjectCountdown(map.objects[slot].disk, updates);
            return slot;
        },
        slot);
}
void MissionDocument::setLookoutDirection(int slot, int heading, LookoutDirectionEdit edit)
{
    apply(
        edit == LookoutDirectionEdit::Facing ? "Turn lookout post" : "Change lookout turn target",
        [=](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                throw std::runtime_error("Select an existing lookout post");
            changeLookoutDirection(map.objects[slot].disk, heading, edit);
            return slot;
        },
        slot);
}
void MissionDocument::setBoltTrapAmmunition(int slot, BoltTrapAmmo ammunition)
{
    apply(
        "Change launcher ammunition",
        [=](NativeMap &map)
        {
            map.setBoltTrapAmmunition(slot, ammunition);
            return slot;
        },
        slot);
}
void MissionDocument::setBoltTrapDirection(int slot, int quadrant)
{
    apply(
        "Turn bolt-trap launcher",
        [=](NativeMap &map)
        {
            map.setBoltTrapDirection(slot, quadrant);
            return slot;
        },
        slot);
}
void MissionDocument::setTrapLauncher(int slot, int launcherSlot)
{
    apply(
        "Change trigger launcher",
        [=](NativeMap &map)
        {
            map.setTrapLauncher(slot, launcherSlot);
            return slot;
        },
        slot);
}
void MissionDocument::setGrowthTimer(int slot, int updates)
{
    apply(
        "Change growth countdown",
        [=](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                throw std::runtime_error("Select a live growing object first");
            changeGrowthTimer(map.objects[slot].disk, updates);
            return slot;
        },
        slot);
}
void MissionDocument::setAnimalProduction(int slot, AnimalProductionMode mode, int updates)
{
    apply(
        "Change animal production",
        [=](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                throw std::runtime_error("Select a live animal first");
            changeAnimalProduction(map.objects[slot].disk, mode, updates);
            return slot;
        },
        slot);
}
void MissionDocument::setCorpseAppearance(int slot, int appearance)
{
    apply(
        "Change corpse appearance",
        [=](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                throw std::runtime_error("Select a live corpse record");
            auto loaded = map.loadedObjectDisk(slot);
            changeCorpseAppearance(loaded, appearance);
            auto &saved = map.objects[slot].disk;
            saved.activity = loaded.activity;
            setSavedAppearanceState(saved, map.scripts.version, loaded.state);
            return slot;
        },
        slot);
}
void MissionDocument::stopUnitMovement(int slot)
{
    apply(
        "Stop movement",
        [=](NativeMap &map)
        {
            map.stopUnitMovement(slot);
            // Editor cancellation also removes the dormant action reference:
            // otherwise the inspector still links the old item and prevents deletion.
            map.objects[slot].disk.actionTargetPointer = 0;
            return slot;
        },
        slot);
}
void MissionDocument::orderUnitToTile(int slot, QPoint destination, bool holdPosition)
{
    apply(
        "Move to tile",
        [=](NativeMap &map)
        {
            map.orderUnitToTile(slot, destination, holdPosition);
            map.objects[slot].disk.actionTargetPointer = 0;
            return slot;
        },
        slot);
}
void MissionDocument::orderWheatHarvest(int slot, int targetSlot)
{
    apply(
        "Harvest wheat",
        [=](NativeMap &map)
        {
            map.orderWheatHarvest(slot, targetSlot);
            return slot;
        },
        slot);
}
void MissionDocument::orderAppleHarvest(int slot, int targetSlot)
{
    apply(
        "Harvest apples",
        [=](NativeMap &map)
        {
            map.orderAppleHarvest(slot, targetSlot);
            return slot;
        },
        slot);
}
void MissionDocument::orderContextualObject(int slot, int targetSlot, bool forceAttack)
{
    if (!map_)
        throw std::runtime_error("Open a mission first");
    const auto label = map_->contextualAction(slot, targetSlot, forceAttack);
    apply(
        label,
        [=](NativeMap &map)
        {
            map.orderContextualObject(slot, targetSlot, forceAttack);
            return slot;
        },
        slot);
}
void MissionDocument::setActorHeading(int slot, int heading)
{
    if (heading < 0 || heading > 255)
        throw std::runtime_error("Heading must be 0–255");
    apply(
        "Rotate actor",
        [=](NativeMap &map)
        {
            map.setActorHeading(slot, quint8(heading));
            return slot;
        },
        slot);
}
void MissionDocument::orderCowFollow(int slot, int cowSlot, bool follow)
{
    apply(
        follow ? "Lead cow" : "Release cow",
        [=](NativeMap &map)
        {
            map.orderCowFollow(slot, cowSlot, follow);
            return slot;
        },
        slot);
}
void MissionDocument::setCombatTarget(int sourceSlot, int targetSlot)
{
    apply(
        "Change combat target",
        [&](NativeMap &map)
        {
            changeCombatTarget(map, sourceSlot, targetSlot);
            return sourceSlot;
        },
        sourceSlot);
}
void MissionDocument::setObjectJob(int slot, int job)
{
    apply(
        "Change job",
        [&](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                throw std::runtime_error("Select a live object first");
            changeUnitJob(map.objects[slot].disk, job);
            return slot;
        },
        slot);
}
void MissionDocument::setScripts(const std::array<bb::Chain, bb::ChainCount> &chains,
                                 const QMap<int, QPointF> &positions, const QString &description)
{
    apply(
        description,
        [&](NativeMap &map)
        {
            map.scripts.chains = chains;
            return -1;
        },
        -1, &positions);
}
QString MissionDocument::placementError(int objectClass, const QPointF &point, int owner,
                                        int subtype, ObjectVariant variant) const
{
    try
    {
        if (!map_)
            return "Open a mission first";
        auto candidate = *map_;
        createIn(candidate, objectClass, point, owner, subtype, variant);
        return {};
    }
    catch (const std::exception &error)
    {
        return QString::fromUtf8(error.what());
    }
}
QString MissionDocument::movementError(int slot, const QPointF &point) const
{
    try
    {
        if (!map_)
            return "Open a mission first";
        auto candidate = *map_;
        moveIn(candidate, slot, point);
        return {};
    }
    catch (const std::exception &error)
    {
        return QString::fromUtf8(error.what());
    }
}
void MissionDocument::setGeneratorOrders(int slot, const GeneratorOrders &orders)
{
    apply(
        "Edit generated-unit orders",
        [slot, &orders](NativeMap &map)
        {
            map.setGeneratorOrders(slot, orders);
            return slot;
        },
        slot);
}
void MissionDocument::setGeneratorSettings(int slot, const GeneratorSettings &settings)
{
    apply(
        "Edit generator",
        [slot, &settings](NativeMap &map)
        {
            map.setGeneratorSettings(slot, settings);
            return slot;
        },
        slot);
}
void MissionDocument::setWorldSettings(const WorldSettings &settings)
{
    apply(
        "Edit mission settings",
        [&settings](NativeMap &map)
        {
            map.setWorldSettings(settings);
            return -1;
        },
        -1);
}
void MissionDocument::setInitialView(QPoint point, bool tileCoordinates)
{
    apply(
        "Set starting view",
        [point, tileCoordinates](NativeMap &map)
        {
            if (tileCoordinates)
                map.setInitialViewTile(point);
            else
                map.setInitialView(point);
            return -1;
        },
        -1);
}

void MissionDocument::setObjectStock(int slot, int count)
{
    apply(
        "Edit stored output",
        [slot, count](NativeMap &map)
        {
            map.setObjectStock(slot, count);
            return slot;
        },
        slot);
}

void MissionDocument::setResidentName(int slot, const ResidentName &name)
{
    apply(
        "Rename resident",
        [=](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                throw std::runtime_error("Select an existing resident");
            changeResidentName(map.objects[slot].disk, name);
            return slot;
        },
        slot);
}
void MissionDocument::renameVillage(int slot, const QString &name)
{
    apply(
        "Rename village",
        [slot, &name](NativeMap &map)
        {
            map.renameVillage(slot, name);
            return slot;
        },
        slot);
}

void MissionDocument::setPlayers(const std::array<PlayerSettings, 4> &players)
{
    apply(
        "Edit players",
        [&players](NativeMap &map)
        {
            for (int id = 0; id < 4; ++id)
                map.setPlayerSettings(id, players[size_t(id)]);
            return -1;
        },
        -1);
}

void MissionDocument::setOrdinaryGateState(int slot, OrdinaryGateState state)
{
    apply(
        "Change ordinary gate state",
        [=](NativeMap &map)
        {
            map.setOrdinaryGateState(slot, state);
            return slot;
        },
        slot);
}
void MissionDocument::setOrdinaryGateDelay(int slot, int ticks)
{
    apply(
        "Change ordinary gate delay",
        [=](NativeMap &map)
        {
            map.setOrdinaryGateDelay(slot, ticks);
            return slot;
        },
        slot);
}
void MissionDocument::setMagicGateState(int slot, MagicGateState state)
{
    apply(
        "Change magic gate state",
        [=](NativeMap &map)
        {
            map.setMagicGateState(slot, state);
            return slot;
        },
        slot);
}

void MissionDocument::setSpringWaterLevel(int slot, int level)
{
    apply(
        "Change spring water level",
        [=](NativeMap &map)
        {
            map.setSpringWaterLevel(slot, level);
            return slot;
        },
        slot);
}
void MissionDocument::setSpringReservationTimeout(int slot, int updates)
{
    apply(
        "Change spring reservation timeout",
        [=](NativeMap &map)
        {
            map.setSpringReservationTimeout(slot, updates);
            return slot;
        },
        slot);
}
void MissionDocument::setSpellAvailability(const std::array<quint32, 5> &masks)
{
    apply(
        "Change spell availability",
        [=](NativeMap &map)
        {
            for (int id = 0; id < int(masks.size()); ++id)
                map.setPlayerSpellAvailability(id, masks[size_t(id)]);
            return -1;
        },
        -1);
}

void MissionDocument::setCasterSpellEnabled(int slot, int spellIndex, bool enabled)
{
    apply(
        enabled ? "Enable player spell" : "Disable player spell",
        [=](NativeMap &map)
        {
            if (slot <= 0 || slot >= int(map.objects.size()) || !map.objects[slot].present)
                throw std::runtime_error("Select a wizard or priest first");
            const auto &object = map.objects[slot].disk;
            if (object.objectClass != 103 || (object.unitType != 9 && object.unitType != 3))
                throw std::runtime_error("Spell rings belong to wizards and priests");
            if (object.owner >= 4)
                throw std::runtime_error("Neutral units have no editable player spell ring");
            const int first = object.unitType == 3 ? 16 : 0;
            if (spellIndex < first || spellIndex >= first + 7)
                throw std::runtime_error(
                    "This spell does not belong to the selected caster's ring");
            auto player = map.playerSettings(object.owner);
            auto mask = player.availableSpells.value_or(0);
            if (enabled)
                mask |= quint32(1) << spellIndex;
            else
                mask &= ~(quint32(1) << spellIndex);
            player.availableSpells = mask;
            map.setPlayerSettings(object.owner, player);
            return slot;
        },
        slot);
}

void MissionDocument::save(const QString &filename)
{
    const auto target = QFileInfo(filename).absoluteFilePath();
    if (QFileInfo(target).suffix().compare("mis", Qt::CaseInsensitive) != 0)
        throw std::runtime_error("Save the mission with a .MIS extension");
    // Do not silently replace a source modified by another program.
    const bool sameFile =
        target == sourcePath_ ||
        (!sourcePath_.isEmpty() &&
         QFileInfo(target).canonicalFilePath() == QFileInfo(sourcePath_).canonicalFilePath() &&
         !QFileInfo(target).canonicalFilePath().isEmpty());
    if (sameFile && (!QFileInfo::exists(target) || bb::readFile(target) != savedBytes_))
        throw std::runtime_error(
            "The mission file changed externally. Use Save As to keep both versions.");
    const auto output = bytes();
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly))
        throw std::runtime_error("Cannot open the mission for saving");
    if (QFileInfo::exists(target))
    {
        const auto previous = bb::readFile(target);
        if (previous != output)
        {
            QSaveFile backup(target + ".bak");
            if (!backup.open(QIODevice::WriteOnly) || backup.write(previous) != previous.size() ||
                !backup.commit())
                throw std::runtime_error("Cannot save the previous mission version to .bak; the "
                                         "mission was not replaced");
        }
    }
    if (file.write(output) != output.size() || !file.commit())
        throw std::runtime_error("Cannot save the mission");
    rememberGraphLayout();
    savedBytes_ = output;
    sourcePath_ = target;
    undo_.setClean();
    emit dirtyChanged(false);
}
} // namespace bbmission
