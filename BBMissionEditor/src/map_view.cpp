#include "map_view.h"
#include "actor_art.h"
#include "actor_heading.h"
#include "animal_art.h"
#include "bakery_art.h"
#include "building_art.h"
#include "corpse_appearance.h"
#include "flagpost_art.h"
#include "map_overlays.h"
#include "object_footprint.h"
#include "object_paste_records.h"
#include "object_state.h"
#include "occlusion_art.h"
#include "saved_object_art.h"
#include "scenario_marker.h"
#include "scenario_preview.h"
#include "spatial_rules.h"
#include "tables.hpp"
#include "terrain_foreground.h"
#include "tile_brush.h"
#include "tileart.hpp"
#include <QBitmap>
#include <cmath>

namespace bbmission
{
namespace
{
QPointF project(double x, double y, double z = 0)
{
    return {(x - y) * 39, (x + y) * 20 - z * 11};
}
class ObjectItem : public QGraphicsPixmapItem
{
  public:
    explicit ObjectItem(const QPixmap &image) : QGraphicsPixmapItem(image)
    {
        setFlag(ItemIsSelectable);
        setShapeMode(MaskShape);
        setTransformationMode(Qt::FastTransformation);
    }
    QGraphicsPixmapItem *disease = nullptr;
    quint8 diseaseCounter = 0;
    bool orderTarget = false;
    bool incomingOrder = false;
    bool containsSelected = false;
    bool terrainOnly = false;
    bool interior = false;
    bool pickHovered = false;
    bool hovered = false;
    bool pickValid = true;
    QPainterPath shape() const override
    {
        return interior ? QPainterPath{} : QGraphicsPixmapItem::shape();
    }
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override
    {
        if (interior)
            return;
        auto clean = *option;
        clean.state &= ~QStyle::State_Selected;
        if (!terrainOnly)
            QGraphicsPixmapItem::paint(painter, &clean, widget);
        if (pickHovered || isSelected() || orderTarget || incomingOrder || containsSelected ||
            hovered)
        {
            QPixmap tint(pixmap().size());
            tint.fill(Qt::transparent);
            QPainter overlay(&tint);
            overlay.drawPixmap(0, 0, pixmap());
            overlay.setCompositionMode(QPainter::CompositionMode_SourceIn);
            overlay.fillRect(tint.rect(), pickHovered    ? (pickValid ? QColor(80, 190, 255, 150)
                                                                      : QColor(255, 90, 90, 155))
                                          : isSelected() ? QColor(255, 212, 60, 125)
                                          : orderTarget || incomingOrder || containsSelected
                                              ? QColor(80, 190, 255, 100)
                                              : QColor(130, 210, 255, 75));
            overlay.end();
            painter->drawPixmap(offset(), tint);
        }
    }
};
class OccludedEntityItem : public QGraphicsPixmapItem
{
  public:
    OccludedEntityItem(ObjectItem *source, const QImage &cover) : source_(source)
    {
        const auto entity = source->pixmap().toImage();
        setPixmap(
            QPixmap::fromImage(occludedEntityImage(entity, cover, QColor(200, 226, 245, 160))));
        selected_ =
            QPixmap::fromImage(occludedEntityImage(entity, cover, QColor(255, 212, 60, 210)));
        target_ = QPixmap::fromImage(occludedEntityImage(entity, cover, QColor(80, 190, 255, 185)));
        hovered_ =
            QPixmap::fromImage(occludedEntityImage(entity, cover, QColor(130, 210, 255, 195)));
        setShapeMode(MaskShape);
        outline_ = smoothOcclusionOutline(QGraphicsPixmapItem::shape());
        setTransformationMode(Qt::FastTransformation);
        setAcceptedMouseButtons(Qt::NoButton);
        setCursor(Qt::ArrowCursor);
    }
    void setViewScale(double scale)
    {
        prepareGeometryChange();
        viewScale_ = qMax(.05, scale);
        update();
    }
    QRectF boundingRect() const override
    {
        const double pad = 3 / viewScale_;
        return QGraphicsPixmapItem::boundingRect().adjusted(-pad, -pad, pad, pad);
    }
    QPainterPath shape() const override
    {
        const auto mask = QGraphicsPixmapItem::shape().simplified();
        QPainterPathStroker stroke;
        stroke.setWidth(3 / viewScale_);
        return mask.united(stroke.createStroke(mask));
    }
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        painter->drawPixmap(offset(),
                            source_->isSelected() ? selected_
                            : source_->pickHovered || source_->orderTarget || source_->incomingOrder
                                ? target_
                            : source_->hovered ? hovered_
                                               : pixmap());
        const auto outline = outline_.translated(offset());
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setBrush(Qt::NoBrush);
        QPen under(QColor(10, 22, 31, 240), 3);
        under.setCosmetic(true);
        painter->setPen(under);
        painter->drawPath(outline);
        QPen edge(source_->isSelected() ? QColor("#ffe978") : QColor("#d4f4ff"), 1.4, Qt::DashLine);
        edge.setCosmetic(true);
        edge.setCapStyle(Qt::RoundCap);
        edge.setJoinStyle(Qt::RoundJoin);
        edge.setDashPattern({3, 2});
        painter->setPen(edge);
        painter->drawPath(outline);
    }

  private:
    ObjectItem *source_;
    QPixmap selected_, target_, hovered_;
    double viewScale_ = 1;
    QPainterPath outline_;
};
class RotationHandle : public QGraphicsPathItem
{
  public:
    QRectF boundingRect() const override
    {
        return path().controlPointRect().adjusted(-4, -4, 4, 4);
    }
    QPainterPath shape() const override
    {
        QPainterPathStroker stroke;
        stroke.setWidth(6);
        return stroke.createStroke(path());
    }
};
class GridChunkItem : public QGraphicsItem
{
  public:
    GridChunkItem(const std::vector<MapRow> &rows, bool winter, int x, int y)
        : rows_(rows), winter_(winter), firstX_(x), firstY_(y),
          lastX_(qMin(x + 8, int(rows[y].tiles.size()))), lastY_(qMin(y + 8, int(rows.size())))
    {
        setData(1, "grid-chunk");
        setAcceptedMouseButtons(Qt::NoButton);
        setFlag(ItemUsesExtendedStyleOption);
        setCacheMode(DeviceCoordinateCache);
        bounds_ = QPolygonF{project(firstX_, firstY_, 0), project(lastX_, firstY_, 0),
                            project(lastX_, lastY_, 0), project(firstX_, lastY_, 0)}
                      .boundingRect();
        int lowest = 255;
        for (int yy = firstY_; yy < lastY_; ++yy)
            for (int xx = firstX_; xx < lastX_; ++xx)
            {
                const int elevation = rows_[yy].tiles[xx].elevation;
                highestElevation_ = qMax(highestElevation_, elevation);
                lowest = qMin(lowest, elevation);
            }
        bounds_.setTop(bounds_.top() - highestElevation_ * 11);
        bounds_.setBottom(bounds_.bottom() - lowest * 11);
        bounds_.adjust(-4, -4, 4, 4);
    }
    QRectF boundingRect() const override
    {
        return bounds_;
    }
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *) override
    {
        QVector<QLineF> lines;
        painter->setBrush(Qt::NoBrush);
        if (!winter_)
        {
            QPen pen(QColor(240, 245, 250, 45));
            pen.setCosmetic(true);
            painter->setRenderHint(QPainter::Antialiasing, false);
            painter->setPen(pen);
        }
        for (int y = firstY_; y < lastY_; ++y)
        {
            const int first =
                qMax(firstX_, qMax(int(std::ceil(option->exposedRect.left() / 39 + y - 1)),
                                   int(std::ceil((option->exposedRect.top() - 40) / 20 - y))));
            const int last =
                qMin(lastX_ - 1,
                     qMin(int(std::floor(option->exposedRect.right() / 39 + y + 1)),
                          int(std::floor(
                              (option->exposedRect.bottom() + highestElevation_ * 11) / 20 - y))));
            for (int x = first; x <= last; ++x)
            {
                const int z = rows_[y].tiles[x].elevation;
                QPolygonF cell{project(x, y, z), project(x + 1, y, z), project(x + 1, y + 1, z),
                               project(x, y + 1, z)};
                if (!option->exposedRect.intersects(cell.boundingRect()))
                    continue;
                if (!winter_)
                {
                    painter->drawPolygon(cell);
                    continue;
                }
                lines.append(QLineF(cell[1], cell[0]));
                lines.append(QLineF(cell[0], cell[3]));
                if (x + 1 == int(rows_[y].tiles.size()) || rows_[y].tiles[x + 1].elevation != z)
                {
                    lines.append(QLineF(cell[1], cell[2]));
                }
                if (y + 1 == int(rows_.size()) || rows_[y + 1].tiles[x].elevation != z)
                {
                    lines.append(QLineF(cell[3], cell[2]));
                }
            }
        }
        if (!winter_)
        {
            return;
        }
        painter->setRenderHint(QPainter::Antialiasing);
        QPen under(QColor(12, 24, 34, 145), 2.2);
        under.setCosmetic(true);
        painter->setPen(under);
        painter->drawLines(lines);
        QPen light(QColor(237, 247, 255, 155), .8);
        light.setCosmetic(true);
        painter->setPen(light);
        painter->drawLines(lines);
    }

  private:
    const std::vector<MapRow> &rows_;
    QRectF bounds_;
    int highestElevation_ = 0;
    bool winter_ = false;
    int firstX_, firstY_, lastX_, lastY_;
};
class GridItem : public QGraphicsItem
{
  public:
    GridItem(const NativeMap &map, bool winter) : rows_(map.rows)
    {
        setZValue(900);
        setData(1, "ground-grid");
        setAcceptedMouseButtons(Qt::NoButton);
        setFlag(ItemHasNoContents);
        // Bound each device cache independently: small chunks also keep scene
        // exports from allocating a full-map device pixmap. Leave higher user/
        // application cache limits intact; the shared cache remains bounded.
        QPixmapCache::setCacheLimit(qMax(QPixmapCache::cacheLimit(), 96 * 1024));
        for (int y = 0; y < int(rows_.size()); y += 8)
            for (int x = 0; x < int(rows_[y].tiles.size()); x += 8)
            {
                auto chunk = new GridChunkItem(rows_, winter, x, y);
                chunk->setParentItem(this);
                bounds_ = bounds_.united(chunk->boundingRect());
            }
    }
    QRectF boundingRect() const override
    {
        return bounds_;
    }
    void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override {}

  private:
    std::vector<MapRow> rows_;
    QRectF bounds_;
};
} // namespace
MapView::MapView(QWidget *parent) : QGraphicsView(parent)
{
    setScene(&scene_);
    setBackgroundBrush(QColor("#20262c"));
    setFrameShape(QFrame::NoFrame);
    setTransformationAnchor(AnchorUnderMouse);
    setResizeAnchor(AnchorViewCenter);
    // Fractionally scaled terrain can sample different texel columns when Qt
    // repaints clipped dirty regions. Repaint the viewport consistently so
    // selection overlays do not leave stripes in the surrounding ground.
    setViewportUpdateMode(FullViewportUpdate);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    diseasePreviewTimer_.setObjectName("diseasePreviewTimer");
    diseasePreviewTimer_.setInterval(28);
    connect(&diseasePreviewTimer_, &QTimer::timeout, this,
            [this]
            {
                ++diseasePreviewTick_;
                for (int slot : diseaseSlots_)
                    if (auto object = static_cast<ObjectItem *>(objects_.value(slot)))
                        if (object->disease)
                        {
                            const int frame =
                                (quint8(object->diseaseCounter + diseasePreviewTick_) % 18) / 3;
                            object->disease->setPixmap(diseaseFrames_[size_t(frame)]);
                            object->disease->setData(2, frame);
                        }
            });
    connect(this, &MapView::zoomChanged, this,
            [this](double scale)
            {
                for (auto ghost : occlusionGhosts_)
                    static_cast<OccludedEntityItem *>(ghost)->setViewScale(scale);
            });
    connect(&scene_, &QGraphicsScene::selectionChanged, this, &MapView::selectionUpdated);
}
void MapView::selectionUpdated()
{
    if (updatingMap_)
        return;
    setUnitRoute({});
    setTurretAim();
    setOrderTarget(-1, {});
    clearIncomingOrders();
    refreshSelectedFootprint();
    refreshRotationHandle();
    refreshOccupantSelection();
    updateOcclusionHighlights();
    const auto selected = selectedObjects();
    emit objectSelected(selected.size() == 1 ? selected.front() : -1);
}
void MapView::updateMarquee(QPoint point)
{
    const QRect rectangle(marqueeStart_, point);
    marquee_->setGeometry(rectangle.normalized());
    if ((point - marqueeStart_).manhattanLength() < QApplication::startDragDistance())
        return;
    marquee_->show();
    auto selected = marqueeSelection_;
    for (auto item : scene_.items(mapToScene(rectangle.normalized()), Qt::IntersectsItemShape,
                                  Qt::DescendingOrder, viewportTransform()))
    {
        if (!marqueeCandidates_.contains(item))
            continue;
        const int slot = item->data(0).toInt();
        const auto role = item->data(1).toString();
        if (objects_.contains(slot) &&
            (objects_[slot] == item || role == "occluded-entity" || role == "building-occupant"))
            if (!selected.contains(slot))
                selected.append(slot);
    }
    selectObjects(selected);
}
void MapView::cancelMarquee()
{
    if (!marqueeActive_)
        return;
    marqueeActive_ = false;
    marquee_->hide();
    selectObjects(marqueeSelection_);
    marqueeSelection_.clear();
    marqueeCandidates_.clear();
    pickRelease_ = true;
}
MapView::~MapView()
{
    // Scene teardown can emit selectionChanged after the owning window's
    // inspector and document have already been destroyed.
    disconnect(&scene_, nullptr, this, nullptr);
}
void MapView::setMap(const NativeMap &map, assets::Sprites &art, bool resetView)
{
    clearObjectHover();
    cancelMarquee();
    QScopedValueRollback<bool> updating(updatingMap_, true);
    cancelActorRotation(false);
    clearIncomingOrders();
    qDeleteAll(occlusionGhosts_);
    occlusionGhosts_.clear();
    occlusionEntities_.clear();
    qDeleteAll(occupantBadges_);
    occupantBadges_.clear();
    containingBuildings_.clear();
    delete rotationHandle_;
    rotationHandle_ = nullptr;
    delete orderHandle_;
    orderHandle_ = nullptr;
    draggingOrder_ = false;
    actorSnapshots_.clear();
    setUnitRoute({});
    setTurretAim();
    setOrderTarget(-1, {});
    qDeleteAll(groupFootprints_);
    groupFootprints_.clear();
    delete selectedFootprint_;
    selectedFootprint_ = nullptr;
    clearTileStroke();
    const bool restorePlacement = !resetView && brushClass_ >= 0 && ghost_ && ghost_->isVisible();
    const auto oldTransform = transform();
    const auto oldCenter = mapToScene(viewport()->rect().center());
    const auto oldSceneRect = scene_.sceneRect();
    const int oldHorizontalScroll = horizontalScrollBar()->value();
    const int oldVerticalScroll = verticalScrollBar()->value();
    removeGhost();
    clearTileHighlight();
    draggingSlot_ = -1;
    dragging_ = false;
    previewKnown_ = false;
    locations_.clear();
    auto oldHeights = std::move(heights_);
    heights_.clear();
    maximumHeight_ = 0;
    for (const auto &row : map.rows)
    {
        QVector<quint8> heights;
        for (const auto &tile : row.tiles)
        {
            heights.push_back(tile.elevation);
            maximumHeight_ = qMax(maximumHeight_, int(tile.elevation));
        }
        heights_.push_back(heights);
    }
    const QSize mapSize(map.header.width, map.header.height);
    bool resetScene = resetView || renderedArt_ != &art || renderedSize_ != mapSize ||
                      tiles_.size() != map.rows.size();
    if (!resetScene)
        for (size_t y = 0; y < map.rows.size(); ++y)
            resetScene |= tiles_[y].size() != map.rows[y].tiles.size();
    const bool lightingChanged =
        renderedArt_ != &art || renderedSeason_ != art.season() || renderedNight_ != art.night();
    resetScene |= lightingChanged;
    if (!resetScene)
    {
        size_t changed = 0, total = 0;
        for (size_t y = 0; y < map.rows.size(); ++y)
            for (size_t x = 0; x < map.rows[y].tiles.size(); ++x)
            {
                const auto &tile = map.rows[y].tiles[x];
                const auto &visual = tiles_[y][x];
                ++total;
                changed += visual.texture != tile.texture || visual.road != tile.road ||
                           visual.height != tile.elevation;
            }
        // Qt can clear a scene efficiently in bulk; deleting many indexed
        // items individually makes large terrain edits disproportionately slow.
        resetScene = changed > total / 4;
    }
    const bool gridVisible = resetView || !grid_ || grid_->isVisible();
    clearObjectPickHover();
    if (resetScene)
    {
        scene_.clear();
        grid_ = nullptr;
        tiles_.clear();
        tiles_.resize(map.rows.size());
        for (size_t y = 0; y < map.rows.size(); ++y)
            tiles_[y].resize(map.rows[y].tiles.size());
        objects_.clear();
    }
    diseaseSlots_.clear();
    renderedArt_ = &art;
    renderedSeason_ = art.season();
    renderedNight_ = art.night();
    renderedSize_ = mapSize;
    objectCount_ = missingSprites_ = 0;
    struct Frame
    {
        QPixmap image;
        QPoint anchor;
        QPixmap foreground;
    };
    QMap<QString, Frame> cache;
    auto load = [&](const char *file, int frame, int color) -> Frame
    {
        const auto key = QString("%1:%2:%3").arg(file ? file : "").arg(frame).arg(color);
        if (cache.contains(key))
            return cache[key];
        assets::Image image;
        const auto sheet = file ? art.mfb(file) : nullptr;
        Frame result;
        if (sheet && art.rgba(file, frame < 0 ? sheet->frameCount() - 1 : frame, color, image))
        {
            result.image = QPixmap::fromImage(
                QImage(image.rgba.data(), image.w, image.h, QImage::Format_RGBA8888).copy());
            result.anchor = {sheet->hx(), sheet->hy()};
            result.foreground = terrainForeground(file, frame < 0 ? sheet->frameCount() - 1 : frame,
                                                  *sheet, result.image);
        }
        cache.insert(key, result);
        return result;
    };
    // Draw4384b0 overlays buzz at exactly the object's draw origin. Preview
    // animation changes scene pixels only; it never advances the mission clock.
    if (lightingChanged || diseaseFrames_[0].isNull())
        for (size_t i = 0; i < diseaseFrames_.size(); ++i)
        {
            const auto buzz = load("buzz.mfb", int(i), 0);
            diseaseFrames_[i] = buzz.image;
            diseaseAnchor_ = buzz.anchor;
        }
    auto addTile = [&](const assets::TileRef &ref, const QPointF &point, double depth)
    {
        const auto frame = load(ref.mfb, ref.frame, 0);
        if (frame.image.isNull())
        {
            ++missingSprites_;
            return static_cast<QGraphicsPixmapItem *>(nullptr);
        }
        auto item = scene_.addPixmap(frame.image);
        item->setOffset(-frame.anchor);
        item->setPos(point);
        item->setZValue(depth);
        item->setData(1, "terrain-surface");
        item->setAcceptedMouseButtons(Qt::NoButton);
        return item;
    };
    bool terrainChanged = false;
    for (int y = 0; y < int(map.rows.size()); ++y)
    {
        for (int x = 0; x < int(map.rows[y].tiles.size()); ++x)
        {
            const auto &tile = map.rows[y].tiles[x];
            const auto point = project(x, y, tile.elevation) + QPointF(0, 39);
            // Preserve the original row-major tie order even when a cell is replaced.
            const double depth = (x + y) * 0.01 + y * 0.0000001;
            auto &visual = tiles_[size_t(y)][size_t(x)];
            const bool moved = visual.height != tile.elevation;
            if (lightingChanged || visual.texture != tile.texture || moved)
            {
                terrainChanged = true;
                delete visual.terrainItem;
                delete visual.foregroundItem;
                visual.foregroundItem = nullptr;
                visual.terrainItem =
                    addTile(assets::tileSprite(tile.texture, art.season()), point, depth);
                const auto ref = assets::tileSprite(tile.texture, art.season());
                const auto frame = load(ref.mfb, ref.frame, 0);
                visual.foregroundSource = frame.foreground;
                if (!frame.foreground.isNull())
                {
                    visual.foregroundItem = scene_.addPixmap(frame.foreground);
                    visual.foregroundItem->setOffset(-frame.anchor);
                    visual.foregroundItem->setPos(point);
                    visual.foregroundItem->setZValue(901 + depth);
                    visual.foregroundItem->setAcceptedMouseButtons(Qt::NoButton);
                    visual.foregroundItem->setData(1, "terrain-foreground");
                }
            }
            else if (!visual.terrainItem)
                ++missingSprites_;
            const auto road = assets::roadSprite(tile.road);
            if (lightingChanged || visual.road != tile.road || moved)
            {
                terrainChanged = true;
                delete visual.roadItem;
                visual.roadItem = road.valid() ? addTile(road, point, depth + 0.001) : nullptr;
            }
            else if (road.valid() && !visual.roadItem)
                ++missingSprites_;
            visual.texture = tile.texture;
            visual.road = tile.road;
            visual.height = tile.elevation;
        }
    }
    if (terrainChanged)
    {
        QVector<QGraphicsPixmapItem *> surfaces;
        QVector<TerrainRaisedLayer> layers;
        for (const auto &row : tiles_)
            for (const auto &tile : row)
            {
                if (tile.terrainItem)
                    surfaces.append(tile.terrainItem);
                if (tile.roadItem)
                    surfaces.append(tile.roadItem);
                if (tile.foregroundItem)
                    layers.append(
                        {tile.foregroundItem, tile.foregroundSource, tile.terrainItem->zValue()});
            }
        refreshTerrainForeground(surfaces, layers);
    }
    for (int slot = 0; slot < int(map.objects.size()); ++slot)
    {
        const auto &entry = map.objects[slot];
        if (!entry.present)
            continue;
        const auto object = map.loadedObjectDisk(slot);
        const bool actor = object.objectClass == 103 || object.objectClass == 104;
        if (actor)
            actorSnapshots_[slot] = object;
        if ((actor || object.objectClass == 95 || object.objectClass == 96 ||
             object.objectClass == 110 || object.objectClass == 111 || object.objectClass == 58 ||
             object.objectClass == 171) &&
            !object.insideBuildingPointer)
            occlusionEntities_.insert(slot);
        auto frame = savedObjectPreview(object, art, load);
        if (frame.image.isNull())
        {
            ++missingSprites_;
            frame.image = QPixmap(22, 30);
            frame.image.fill(Qt::transparent);
            QPainter painter(&frame.image);
            painter.setPen(QColor("#ffd15e"));
            painter.drawEllipse(1, 1, 20, 28);
            painter.drawText(frame.image.rect(), Qt::AlignCenter, "?");
            frame.anchor = {11, 30};
        }
        const auto position = map.loadedObjectPosition(slot);
        const double z = qFromLittleEndian(object.positionZ) / 65536.0;
        auto item = static_cast<ObjectItem *>(objects_.value(slot));
        if (!item)
        {
            item = new ObjectItem(frame.image);
            scene_.addItem(item);
        }
        else
            item->setPixmap(frame.image);
        item->interior = actor && object.insideBuildingPointer;
        item->terrainOnly = object.objectClass == 144;
        if (object.objectClass == 144)
        {
            // Draw has no spring branch: the actual visible water is terrain.
            // Retain a terrain-shaped hit mask and selection tint without
            // drawing an unrelated crate or hiding other objects under a tile.
            item->terrainOnly = true;
            const auto relative = project(position.x() - object.tileX, position.y() - object.tileY);
            frame.anchor += QPoint(qRound(relative.x()), qRound(relative.y()) - 40);
        }
        // Editor-only silhouette of the future building. Native site records
        // and their independently rendered material piles remain unchanged.
        item->setOpacity(spatialRules[object.objectClass].finishedClass ? 0.42 : 1.0);
        item->setOffset(-frame.anchor);
        item->setPos(project(position.x(), position.y(), z) - QPointF(0, 1));
        item->setZValue(1000 + position.x() + position.y() + slot * 0.000001);
        item->setData(1, object.objectClass == 171 ? "editor-generator" : QString{});
        item->setData(0, slot);
        item->setVisible(!(qFromLittleEndian(object.flags) & 0x1000000));
        const bool showsDisease =
            !item->interior && object.disease &&
            (object.objectClass == 103 ||
             (object.objectClass == 58 && corpseSprite(object.activity, object.state)));
        if (showsDisease && !diseaseFrames_[0].isNull())
        {
            if (!item->disease)
            {
                item->disease = new QGraphicsPixmapItem(item);
                item->disease->setAcceptedMouseButtons(Qt::NoButton);
                item->disease->setData(1, "disease-effect");
                item->disease->setData(0, slot);
                item->disease->setZValue(.1);
            }
            item->diseaseCounter = object.animationCounter;
            const int phase = (quint8(object.animationCounter + diseasePreviewTick_) % 18) / 3;
            item->disease->setPixmap(diseaseFrames_[size_t(phase)]);
            item->disease->setData(2, phase);
            item->disease->setOffset(-diseaseAnchor_);
            diseaseSlots_.insert(slot);
        }
        else
        {
            delete item->disease;
            item->disease = nullptr;
        }
        const auto name = assets::className(object.objectClass);
        item->setToolTip(
            QString("#%1 %2 · player %3").arg(slot).arg(name ? name : "unknown").arg(object.owner));
        if (object.objectClass == 171)
            item->setToolTip(item->toolTip() + "\nEditor marker: invisible during gameplay");
        objects_[slot] = item;
        locations_[slot] = {position, z, object.objectClass};
        ++objectCount_;
    }
    for (auto it = objects_.begin(); it != objects_.end();)
    {
        if (it.key() >= int(map.objects.size()) || !map.objects[size_t(it.key())].present)
        {
            delete it.value();
            it = objects_.erase(it);
        }
        else
            ++it;
    }
    // Physical containment comes from Inside building, never Home or Reached.
    // Keep occupants discoverable even when their native sprite is behind a roof.
    QMap<int, int> occupantRows;
    const quint32 base = qFromLittleEndian(map.objectArray.savedBase);
    for (auto it = actorSnapshots_.cbegin(); it != actorSnapshots_.cend(); ++it)
    {
        const quint32 pointer = qFromLittleEndian(it->insideBuildingPointer);
        if (pointer < base || !pointer || (pointer - base) % sizeof(bb::MapObjectDisk))
            continue;
        const int building = int((pointer - base) / sizeof(bb::MapObjectDisk));
        auto host = objects_.value(building);
        if (!host || building <= 0 || building == it.key())
            continue;
        containingBuildings_[it.key()] = building;
        auto badge = new QGraphicsRectItem;
        badge->setRect(0, 0, 40, 42);
        auto icon = *it;
        icon.activity = icon.going = icon.carriedResource = icon.fleeing = icon.state = 0;
        const bool wasNight = art.night();
        art.setTime(art.season(), false);
        const auto appearance = actorPreview(art, icon);
        art.setTime(art.season(), wasNight);
        auto portrait = new QGraphicsPixmapItem(
            appearance.image.scaled(34, 34, Qt::KeepAspectRatio, Qt::FastTransformation), badge);
        portrait->setPos((40 - portrait->pixmap().width()) / 2.,
                         (42 - portrait->pixmap().height()) / 2.);
        portrait->setAcceptedMouseButtons(Qt::NoButton);
        const int row = occupantRows[building]++;
        int count = 0;
        for (const auto &resident : actorSnapshots_)
            count += resident.insideBuildingPointer == it->insideBuildingPointer;
        badge->setPos(host->scenePos() + QPointF((row % 6 - std::min(count, 6) / 2.) * 44,
                                                 host->boundingRect().top() - 48 - (row / 6) * 46));
        auto origin = new QGraphicsLineItem(badge);
        origin->setLine(
            QLineF(QPointF(badge->rect().width() / 2, badge->rect().height()),
                   host->scenePos() + QPointF(0, host->boundingRect().top() + 20) - badge->pos()));
        QPen originPen(QColor("#69ccea"), 1, Qt::DashLine);
        originPen.setCosmetic(true);
        origin->setPen(originPen);
        origin->setAcceptedMouseButtons(Qt::NoButton);
        origin->setData(1, "occupant-building-link");
        origin->setData(0, it.key());
        origin->setZValue(-1);
        badge->setZValue(110000);
        badge->setCursor(Qt::ArrowCursor);
        badge->setData(0, it.key());
        badge->setData(1, "building-occupant");
        badge->setData(2, building);
        badge->setToolTip(QString("Resident #%1 in building #%2 · drag onto the map to move out")
                              .arg(it.key())
                              .arg(building));
        scene_.addItem(badge);
        occupantBadges_[it.key()] = badge;
    }
    refreshOccupantSelection();
    refreshOcclusion();
    if (!grid_ || oldHeights != heights_)
    {
        delete grid_;
        grid_ = new GridItem(map, art.season() == 3);
        grid_->setVisible(gridVisible);
        scene_.addItem(grid_);
    }
    scene_.setSceneRect(scene_.itemsBoundingRect().adjusted(-100, -100, 100, 100));
    if (resetView)
        fitMap();
    else
    {
        setTransform(oldTransform);
        if (scene_.sceneRect() == oldSceneRect)
        {
            // centerOn rounds scroll positions, which otherwise shifts the
            // camera by a pixel on each ordinary edit at fractional zoom.
            horizontalScrollBar()->setValue(oldHorizontalScroll);
            verticalScrollBar()->setValue(oldVerticalScroll);
        }
        else
            centerOn(oldCenter);
    }
    if (diseaseSlots_.isEmpty())
        diseasePreviewTimer_.stop();
    else
        diseasePreviewTimer_.start();
    refreshSelectedFootprint();
    refreshRotationHandle();
    if (restorePlacement)
        updatePreview(previewPointerScene_);
}
void MapView::fitMap()
{
    if (strokeDrawing_)
        clearTileStroke();
    if (scene_.sceneRect().isEmpty())
        return;
    fitInView(scene_.sceneRect(), Qt::KeepAspectRatio);
    emit zoomChanged(transform().m11());
}
void MapView::setGridVisible(bool visible)
{
    if (grid_)
        grid_->setVisible(visible);
}
void MapView::updateOcclusionHighlights()
{
    for (auto ghost : occlusionGhosts_)
        ghost->update();
}
void MapView::refreshOcclusion()
{
    qDeleteAll(occlusionGhosts_);
    occlusionGhosts_.clear();
    for (int slot : occlusionEntities_)
    {
        auto source = static_cast<ObjectItem *>(objects_.value(slot));
        if (!source || !source->isVisible() || source->pixmap().isNull())
            continue;
        QImage cover(source->pixmap().size(), QImage::Format_ARGB32_Premultiplied);
        cover.fill(Qt::transparent);
        QPainter painter(&cover);
        const auto origin = source->scenePos() + source->offset();
        bool overlaps = false;
        for (auto item : objects_)
        {
            auto front = static_cast<ObjectItem *>(item);
            if (front == source || !front->isVisible() || front->terrainOnly ||
                front->zValue() <= source->zValue() ||
                front->data(1).toString() == "editor-generator" ||
                !front->sceneBoundingRect().intersects(source->sceneBoundingRect()))
                continue;
            painter.setOpacity(front->opacity());
            painter.drawPixmap(front->scenePos() + front->offset() - origin, front->pixmap());
            overlaps = true;
        }
        painter.end();
        if (!overlaps)
            continue;
        const auto mask =
            occludedEntityImage(source->pixmap().toImage(), cover, QColor(200, 226, 245, 160));
        bool hidden = false;
        for (int y = 0; y < mask.height() && !hidden; ++y)
            for (int x = 0; x < mask.width(); ++x)
                if (qAlpha(mask.pixel(x, y)))
                {
                    hidden = true;
                    break;
                }
        if (!hidden)
            continue;
        auto ghost = new OccludedEntityItem(source, cover);
        ghost->setViewScale(transform().m11());
        ghost->setOffset(source->offset());
        ghost->setPos(source->scenePos());
        ghost->setZValue(100003 + slot * .000001);
        ghost->setData(0, slot);
        ghost->setData(1, "occluded-entity");
        ghost->setToolTip(source->toolTip() + "\nOccluded entity · click to select, drag to move");
        scene_.addItem(ghost);
        occlusionGhosts_[slot] = ghost;
    }
}
void MapView::refreshOccupantSelection()
{
    for (auto item : objects_)
        if (auto object = static_cast<ObjectItem *>(item); object->containsSelected)
        {
            object->containsSelected = false;
            object->update();
        }
    QSet<int> openBuildings;
    for (auto item : scene_.selectedItems())
    {
        const int slot = item->data(0).toInt();
        openBuildings.insert(containingBuildings_.value(slot, slot));
    }
    for (auto it = occupantBadges_.begin(); it != occupantBadges_.end(); ++it)
    {
        const bool selected = objects_.value(it.key()) && objects_.value(it.key())->isSelected();
        it.value()->setVisible(openBuildings.contains(containingBuildings_.value(it.key(), -1)));
        if (selected)
            if (auto host = static_cast<ObjectItem *>(
                    objects_.value(containingBuildings_.value(it.key(), -1))))
            {
                host->containsSelected = true;
                host->update();
            }
        for (auto child : it.value()->childItems())
            if (child->data(1).toString() == "occupant-building-link")
                child->setVisible(selected);
        const bool hovered = it.key() == hoveredSlot_;
        it.value()->setBrush(QColor(selected ? "#695c24" : hovered ? "#355e78" : "#203544"));
        it.value()->setPen(QPen(QColor(selected ? "#ffd43c" : hovered ? "#b0e6ff" : "#69bbde"), 1));
    }
}
QList<int> MapView::selectedObjects() const
{
    QList<int> objectSlots;
    for (auto item : scene_.selectedItems())
        if (objects_.value(item->data(0).toInt()) == item)
            objectSlots.append(item->data(0).toInt());
    std::sort(objectSlots.begin(), objectSlots.end());
    return objectSlots;
}
void MapView::selectObjects(const QList<int> &objectSlots)
{
    auto requested = objectSlots;
    std::sort(requested.begin(), requested.end());
    requested.erase(std::unique(requested.begin(), requested.end()), requested.end());
    if (requested == selectedObjects())
        return;
    {
        QSignalBlocker block(&scene_);
        scene_.clearSelection();
        for (int slot : requested)
            if (auto item = objects_.value(slot))
                item->setSelected(true);
    }
    selectionUpdated();
}
void MapView::selectObject(int slot, bool center)
{
    scene_.clearSelection();
    if (auto item = objects_.value(slot))
    {
        item->setSelected(true);
        if (!item->isVisible())
            emit objectSelected(slot);
        if (center)
            centerOn(occupantBadges_.contains(slot) ? occupantBadges_.value(slot) : item);
    }
    refreshOccupantSelection();
}
void MapView::setZoom(double scale)
{
    if (strokeDrawing_)
        clearTileStroke();
    const double current = transform().m11();
    scale = qBound(0.05, scale, 6.0);
    QGraphicsView::scale(scale / current, scale / current);
    emit zoomChanged(scale);
}
void MapView::clearIncomingOrders()
{
    for (int slot : incomingSources_)
        if (auto object = static_cast<ObjectItem *>(objects_.value(slot)))
        {
            object->incomingOrder = false;
            object->setData(4, false);
            object->update();
        }
    incomingSources_.clear();
    for (auto item : incomingOverlays_)
        delete item;
    incomingOverlays_.clear();
    updateOcclusionHighlights();
}
void MapView::setIncomingOrders(const NativeMap &map, int target,
                                const QList<IncomingOrder> &orders)
{
    clearIncomingOrders();
    auto destination = objects_.value(target);
    if (!destination)
        return;
    int routeIndex = 0;
    for (const auto &order : orders)
    {
        auto object = static_cast<ObjectItem *>(objects_.value(order.source));
        if (!object)
            continue;
        object->incomingOrder = true;
        object->setData(4, true);
        object->update();
        incomingSources_.append(order.source);
        QPainterPath path;
        path.moveTo(object->scenePos());
        const auto route =
            order.travelling ? map.savedUnitMovementRoute(order.source) : QList<QPoint>{};
        if (route.size() > 1)
        {
            for (int i = 1; i < route.size(); ++i)
            {
                const auto tile = route[i];
                if (tile.y() >= 0 && tile.y() < heights_.size() && tile.x() >= 0 &&
                    tile.x() < heights_[tile.y()].size())
                    path.lineTo(
                        project(tile.x() + .5, tile.y() + .5, heights_[tile.y()][tile.x()]));
            }
        }
        else
            path.lineTo(destination->scenePos());
        // Keep coincident routes apart, with a stable lane for each source.
        // Offset only the display geometry; saved waypoints remain untouched.
        const QColor colors[]{QColor("#67d6f5"), QColor("#ffc979"), QColor("#c2a0ff"),
                              QColor("#83e5ad")};
        const auto color = colors[routeIndex % 4];
        if (orders.size() > 1 && path.elementCount() > 1)
        {
            const qreal lane = (routeIndex - (orders.size() - 1) * .5) * 5.0;
            QPainterPath separated;
            separated.moveTo(path.elementAt(0));
            QList<QPointF> points;
            for (int i = 0; i < path.elementCount(); ++i)
            {
                const QPointF point = path.elementAt(i);
                if (points.isEmpty() || QLineF(points.last(), point).length() > .001)
                    points.append(point);
            }
            const auto normal = [](QPointF from, QPointF to)
            {
                const auto delta = to - from;
                const auto length = std::hypot(delta.x(), delta.y());
                return QPointF(-delta.y() / length, delta.x() / length);
            };
            for (int i = 0; i < points.size() && points.size() > 1; ++i)
            {
                const auto previous =
                    i ? normal(points[i - 1], points[i]) : normal(points[0], points[1]);
                const auto next =
                    i + 1 < points.size() ? normal(points[i], points[i + 1]) : previous;
                const auto sum = previous + next;
                // Bounded miter: keep a lane around bends without spikes at
                // reversals. Offset perpendicular to the route, not screen Y.
                const qreal denominator = 1 + QPointF::dotProduct(previous, next);
                const auto offset = denominator > .5 ? sum / denominator : previous;
                separated.lineTo(points[i] + offset * lane);
            }
            separated.lineTo(path.currentPosition());
            path = separated;
        }
        ++routeIndex;
        QPen pen(color, 1.5, order.travelling ? Qt::DashLine : Qt::DotLine);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        pen.setCosmetic(true);
        auto line = new ContrastPathItem(path);
        line->setPen(pen);
        scene_.addItem(line);
        line->setZValue(100000);
        line->setAcceptedMouseButtons(Qt::NoButton);
        line->setData(1, "incoming-order-route");
        line->setData(0, order.source);
        incomingOverlays_.append(line);
        const int inside = containingBuildings_.value(order.source, -1);
        auto label =
            new QGraphicsSimpleTextItem(inside >= 0 ? QString("#%1 · %2 · from building #%3")
                                                          .arg(order.source)
                                                          .arg(order.action)
                                                          .arg(inside)
                                                    : order.action,
                                        inside >= 0 ? nullptr : object);
        if (inside >= 0)
        {
            scene_.addItem(label);
            label->setZValue(110001);
        }
        label->setFlag(QGraphicsItem::ItemIgnoresTransformations);
        label->setAcceptedMouseButtons(Qt::NoButton);
        auto font = label->font();
        font.setBold(true);
        font.setPixelSize(11);
        label->setFont(font);
        label->setBrush(color);
        label->setPen(QPen(QColor("#142c3a"), .7));
        if (auto badge = occupantBadges_.value(order.source))
            label->setPos(badge->scenePos() + QPointF(0, -18));
        else
            label->setPos(-label->boundingRect().width() / 2, object->boundingRect().top() - 18);
        label->setData(1, "incoming-order-label");
        label->setData(0, order.source);
        incomingOverlays_.append(label);
    }
    updateOcclusionHighlights();
}
void MapView::setOrderTarget(int slot, const QString &action)
{
    setAdditionalCombatTarget(-1);
    delete combatTargetLine_;
    combatTargetLine_ = nullptr;
    if (auto old = static_cast<ObjectItem *>(objects_.value(orderTargetSlot_)))
    {
        old->orderTarget = false;
        old->setData(3, false);
        old->update();
    }
    delete orderTargetLabel_;
    orderTargetLabel_ = nullptr;
    orderTargetSlot_ = -1;
    updateOcclusionHighlights();
    auto object = static_cast<ObjectItem *>(objects_.value(slot));
    if (!object || action.isEmpty())
        return;
    orderTargetSlot_ = slot;
    if (action == "Attack")
    {
        const auto selected = scene_.selectedItems();
        if (selected.size() == 1 && selected.front() != object)
        {
            QPen pen(QColor("#8fd5ff"), 1.7, Qt::DotLine);
            pen.setCosmetic(true);
            combatTargetLine_ =
                new ContrastLineItem(QLineF(selected.front()->scenePos(), object->scenePos()));
            combatTargetLine_->setPen(pen);
            scene_.addItem(combatTargetLine_);
            combatTargetLine_->setData(1, "combat-target-line");
            combatTargetLine_->setAcceptedMouseButtons(Qt::NoButton);
            combatTargetLine_->setZValue(998);
            combatTargetLine_->setToolTip("Combat target; pursuit is calculated by the game");
        }
    }
    object->orderTarget = true;
    updateOcclusionHighlights();
    object->setData(3, true);
    object->update();
    orderTargetLabel_ = new QGraphicsSimpleTextItem(action, object);
    orderTargetLabel_->setData(1, "order-target-label");
    orderTargetLabel_->setData(0, slot);
    orderTargetLabel_->setAcceptedMouseButtons(Qt::NoButton);
    orderTargetLabel_->setFlag(QGraphicsItem::ItemIgnoresTransformations);
    auto font = orderTargetLabel_->font();
    font.setBold(true);
    font.setPixelSize(12);
    orderTargetLabel_->setFont(font);
    orderTargetLabel_->setBrush(QColor("#a9e3ff"));
    orderTargetLabel_->setPen(QPen(QColor("#142c3a"), .7));
    orderTargetLabel_->setPos(-orderTargetLabel_->boundingRect().width() / 2,
                              object->boundingRect().top() - 20);
    orderTargetLabel_->setZValue(.3);
}
void MapView::setAdditionalCombatTarget(int slot)
{
    delete combatTargetLine_;
    combatTargetLine_ = nullptr;
    delete additionalCombatLabel_;
    additionalCombatLabel_ = nullptr;
    if (additionalCombatSlot_ != orderTargetSlot_)
        if (auto old = static_cast<ObjectItem *>(objects_.value(additionalCombatSlot_)))
        {
            old->orderTarget = false;
            old->setData(3, false);
            old->update();
        }
    additionalCombatSlot_ = -1;
    auto object = static_cast<ObjectItem *>(objects_.value(slot));
    const auto selected = scene_.selectedItems();
    if (!object || selected.size() != 1 || selected.front() == object)
    {
        updateOcclusionHighlights();
        return;
    }
    additionalCombatSlot_ = slot;
    object->orderTarget = true;
    object->setData(3, true);
    object->update();
    QPen pen(QColor("#8fd5ff"), 1.7, Qt::DotLine);
    pen.setCosmetic(true);
    combatTargetLine_ =
        new ContrastLineItem(QLineF(selected.front()->scenePos(), object->scenePos()));
    combatTargetLine_->setPen(pen);
    scene_.addItem(combatTargetLine_);
    combatTargetLine_->setData(1, "combat-target-line");
    combatTargetLine_->setAcceptedMouseButtons(Qt::NoButton);
    combatTargetLine_->setZValue(998);
    combatTargetLine_->setToolTip("Saved combat target; the game decides when to pursue or attack");
    additionalCombatLabel_ = new QGraphicsSimpleTextItem("Attack", object);
    additionalCombatLabel_->setData(1, "additional-combat-label");
    additionalCombatLabel_->setFlag(QGraphicsItem::ItemIgnoresTransformations);
    additionalCombatLabel_->setAcceptedMouseButtons(Qt::NoButton);
    additionalCombatLabel_->setBrush(QColor("#a9e3ff"));
    additionalCombatLabel_->setPen(QPen(QColor("#142c3a"), .7));
    additionalCombatLabel_->setPos(-additionalCombatLabel_->boundingRect().width() / 2,
                                   object->boundingRect().top() -
                                       (slot == orderTargetSlot_ ? 36 : 20));
    updateOcclusionHighlights();
}
void MapView::setTurretAim(std::optional<QPoint> tile, QPointF source, double elevation)
{
    delete turretAim_;
    turretAim_ = nullptr;
    if (!tile || tile->y() < 0 || tile->y() >= heights_.size() || tile->x() < 0 ||
        tile->x() >= heights_[tile->y()].size())
        return;
    const double x = tile->x(), y = tile->y(), z = heights_[tile->y()][tile->x()];
    const auto goal = project(x + .5, y + .5, z);
    // Match the original rock's launch position, not a resident's route origin.
    QPainterPath path(project(source.x() - .5, source.y() + .5, elevation + 4));
    path.lineTo(goal);
    path.moveTo(project(x, y, z));
    path.lineTo(project(x + 1, y, z));
    path.lineTo(project(x + 1, y + 1, z));
    path.lineTo(project(x, y + 1, z));
    path.closeSubpath();
    turretAim_ = new ContrastPathItem(path);
    QPen pen(QColor("#8fd5ff"), 1.7, Qt::DotLine, Qt::RoundCap, Qt::RoundJoin);
    pen.setCosmetic(true);
    turretAim_->setPen(pen);
    turretAim_->setZValue(100000);
    turretAim_->setData(1, "turret-aim");
    turretAim_->setAcceptedMouseButtons(Qt::NoButton);
    turretAim_->setToolTip(
        "Fixed firing tile; this line is not a movement route or projectile trajectory");
    scene_.addItem(turretAim_);
    auto label = new QGraphicsSimpleTextItem(
        QString("Fire at (%1, %2)").arg(tile->x()).arg(tile->y()), turretAim_);
    label->setFlag(QGraphicsItem::ItemIgnoresTransformations);
    label->setBrush(QColor("#a9e3ff"));
    label->setPen(QPen(QColor("#142c3a"), .7));
    label->setAcceptedMouseButtons(Qt::NoButton);
    label->setPos(goal + QPointF(8, -20));
}
void MapView::setUnitRoute(const QList<QPoint> &route, std::optional<QPointF> start,
                           double startElevation)
{
    delete unitRoute_;
    unitRoute_ = nullptr;
    if (route.isEmpty())
        return;
    QPainterPath path;
    for (int i = 0; i < route.size(); ++i)
    {
        const auto cell = route[i];
        if (cell.y() < 0 || cell.y() >= heights_.size() || cell.x() < 0 ||
            cell.x() >= heights_[cell.y()].size())
            return;
        const auto point =
            !i && start ? project(start->x(), start->y(), startElevation)
                        : project(cell.x() + .5, cell.y() + .5, heights_[cell.y()][cell.x()]);
        if (!i)
            path.moveTo(point);
        else
            path.lineTo(point);
    }
    if (route.size() == 1 && start)
        path.lineTo(project(route.front().x() + .5, route.front().y() + .5,
                            heights_[route.front().y()][route.front().x()]));
    const auto goal = path.currentPosition();
    path.addEllipse(goal, 4, 4);
    unitRoute_ = new ContrastPathItem(path);
    unitRoute_->setPen(QPen(QColor("#57dcf5"), 2, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
    scene_.addItem(unitRoute_);
    auto pen = unitRoute_->pen();
    pen.setCosmetic(true);
    unitRoute_->setPen(pen);
    unitRoute_->setZValue(100000);
    unitRoute_->setData(1, "unit-route");
    unitRoute_->setAcceptedMouseButtons(Qt::NoButton);
}
void MapView::restoreCamera(double scale, QPointF center)
{
    if (strokeDrawing_)
        clearTileStroke();
    if (!std::isfinite(scale) || scale < .001 || scale > 6 || !std::isfinite(center.x()) ||
        !std::isfinite(center.y()))
        return;
    setTransform(QTransform::fromScale(scale, scale));
    centerOn(center);
    emit zoomChanged(scale);
}
void MapView::wheelEvent(QWheelEvent *event)
{
    cancelMarquee();
    if (event->angleDelta().y())
    {
        // Tool modes consume mouse moves, so Qt's AnchorUnderMouse cache can
        // still refer to a previous cursor position. Anchor this wheel event
        // explicitly instead of relying on that cache.
        const auto cursor = event->position();
        const auto before = viewportTransform().inverted().map(cursor);
        const auto anchor = transformationAnchor();
        setTransformationAnchor(NoAnchor);
        setZoom(transform().m11() * std::pow(1.0015, event->angleDelta().y()));
        const auto after = viewportTransform().inverted().map(cursor);
        const auto offset = transform().map(before) - transform().map(after);
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() + qRound(offset.x()));
        verticalScrollBar()->setValue(verticalScrollBar()->value() + qRound(offset.y()));
        setTransformationAnchor(anchor);
        if (pastingObjects_ || brushClass_ >= 0)
            updatePreview(mapToScene(cursor.toPoint()));
        else if (tileBrush_)
            updateTileStroke(mapToScene(cursor.toPoint()), false);
        else if (tilePicking_ || tileInspecting_)
            updateTilePreview(mapToScene(cursor.toPoint()));
        else
            updateObjectHover(cursor.toPoint());
    }
    event->accept();
}

namespace
{
bool characterClass(int cls)
{
    return cls == 96 || cls == 103 || cls == 104 || cls == 110 || cls == 111;
}
QPointF characterPoint(const QPointF &point)
{
    const double a = std::round(point.x() - point.y());
    const double b = std::round(point.x() + point.y());
    return {(b + a) / 2, (b - a) / 2};
}
} // namespace
QPointF MapView::worldPoint(const QPointF &point, double elevation) const
{
    const double a = point.x() / 39;
    const double b = (point.y() + elevation * 11 + 1) / 20;
    return {(b + a) / 2, (b - a) / 2};
}
double MapView::groundHeight(const QPointF &point) const
{
    const int x = int(std::floor(point.x())), y = int(std::floor(point.y()));
    if (y < 0 || y >= int(heights_.size()) || x < 0 || x >= heights_[y].size())
        return 0;
    return heights_[y][x];
}
QPointF MapView::placementPoint(const QPointF &scenePoint) const
{
    auto point = worldPoint(scenePoint, 0);
    for (int z = maximumHeight_; z >= 0; --z)
    {
        const auto candidate = worldPoint(scenePoint, z);
        if (groundHeight(candidate) == z)
        {
            point = candidate;
            break;
        }
    }
    if (characterClass(brushClass_))
        return characterPoint(point);
    const double offset = usesTileCornerAnchor(quint8(brushClass_)) ? 0 : .5;
    return {std::floor(point.x()) + offset, std::floor(point.y()) + offset};
}
void MapView::updateFootprint(QGraphicsPathItem *&item, int objectClass, QPointF position,
                              QColor color, const QString &role)
{
    if (!showsBuildingFootprint(objectClass))
    {
        delete item;
        item = nullptr;
        return;
    }
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    for (const auto cell : objectFootprintCells(objectClass, position))
    {
        const double z = groundHeight(QPointF(cell) + QPointF(.5, .5));
        path.addPolygon(
            QPolygonF{project(cell.x(), cell.y(), z), project(cell.x() + 1, cell.y(), z),
                      project(cell.x() + 1, cell.y() + 1, z), project(cell.x(), cell.y() + 1, z)});
        path.closeSubpath();
    }
    if (!item)
    {
        item = scene_.addPath(path);
        item->setAcceptedMouseButtons(Qt::NoButton);
        item->setZValue(role == "object-footprint" ? 998 : 999);
        item->setData(1, role);
    }
    item->setPath(path);
    QPen pen(color);
    pen.setCosmetic(true);
    pen.setWidthF(1.2);
    item->setPen(pen);
    color.setAlpha(65);
    item->setBrush(color);
    item->show();
}
void MapView::refreshSelectedFootprint()
{
    qDeleteAll(groupFootprints_);
    groupFootprints_.clear();
    const auto group = selectedObjects();
    if (group.size() > 1)
    {
        delete selectedFootprint_;
        selectedFootprint_ = nullptr;
        for (int slot : group)
            if (locations_.contains(slot))
            {
                auto &item = groupFootprints_[slot];
                const auto &location = locations_[slot];
                updateFootprint(item, location.objectClass, location.point, QColor("#ffd43c"),
                                "object-footprint");
            }
        return;
    }
    const auto selected = scene_.selectedItems();
    if (!selected.isEmpty())
    {
        const int slot = selected.front()->data(0).toInt();
        if (locations_.contains(slot))
        {
            const auto &location = locations_[slot];
            updateFootprint(selectedFootprint_, location.objectClass, location.point,
                            QColor("#ffd43c"), "object-footprint");
            return;
        }
    }
    delete selectedFootprint_;
    selectedFootprint_ = nullptr;
}
void MapView::refreshRotationHandle()
{
    delete orderHandle_;
    orderHandle_ = nullptr;
    delete rotationHandle_;
    rotationHandle_ = nullptr;
    if (pastingObjects_ || brushClass_ >= 0 || picking_ || tilePicking_ || tileInspecting_ ||
        tileBrush_)
        return;
    const auto selected = scene_.selectedItems();
    if (selected.size() != 1)
        return;
    const int slot = selected.front()->data(0).toInt();
    if (!actorSnapshots_.contains(slot) || !actorHeadingError(actorSnapshots_[slot]).isEmpty() ||
        !selected.front()->isVisible())
        return;
    // A separate arrow outside the rotation arc authors orders; dragging the
    // sprite itself continues to reposition the mission object.
    QPainterPath orderPath;
    orderPath.moveTo(45, 7);
    orderPath.lineTo(59, -7);
    orderPath.moveTo(49, -7);
    orderPath.lineTo(59, -7);
    orderPath.lineTo(59, 3);
    orderHandle_ = new ContrastPathItem(QTransform::fromScale(.5, .5).map(orderPath));
    QPen orderPen(QColor("#8fd5ff"), 2);
    // The shaft ends at the chevron. Square caps would project beyond its
    // corner, especially in the wider contrast underlay.
    orderPen.setCapStyle(Qt::FlatCap);
    orderPen.setJoinStyle(Qt::MiterJoin);
    orderHandle_->setPen(orderPen);
    scene_.addItem(orderHandle_);
    orderHandle_->setAcceptedMouseButtons(Qt::NoButton);
    orderHandle_->setData(1, "actor-order-handle");
    orderHandle_->setData(0, slot);
    orderHandle_->setPos(occupantBadges_.contains(slot)
                             ? occupantBadges_.value(slot)->scenePos() + QPointF(20, 40)
                             : selected.front()->scenePos());
    orderHandle_->setZValue(100004);
    orderHandle_->setToolTip(
        "Drag to a tile or object to assign an order · Alt: ground only · Ctrl: attack");
    if (containingBuildings_.contains(slot))
        return;
    auto handle = new RotationHandle;
    handle->setAcceptedMouseButtons(Qt::NoButton);
    handle->setData(1, "actor-rotation-handle");
    handle->setData(0, slot);
    handle->setToolTip("Drag the isometric arc to rotate · Escape cancels");
    handle->setPos(selected.front()->scenePos());
    handle->setZValue(100004);
    QPen pen(QColor("#8fd5ff"), 1);
    handle->setPen(pen);
    const int heading = rotatingActor_ == slot ? rotationHeading_ : actorSnapshots_[slot].heading;
    const double radians = heading * 3.14159265358979323846 / 128.;
    const double dx = -std::sin(radians), dy = std::cos(radians);
    // Construct the control in the horizontal map plane, then apply the same
    // 39:20 isometric foreshortening as the terrain. This is a rotation
    // control, not a gaze-direction pointer.
    const double angle = std::atan2(-(dx + dy), dx - dy) * 180 / 3.14159265358979323846;
    QPainterPath path;
    const QRectF circle(-36, -36, 72, 72);
    path.arcMoveTo(circle, angle - 45);
    path.arcTo(circle, angle - 45, -270);
    const auto tip = path.currentPosition();
    const double endAngle = (angle + 45) * 3.14159265358979323846 / 180.;
    const QPointF tangent(std::sin(endAngle), std::cos(endAngle));
    const QPointF normal(-tangent.y(), tangent.x());
    path.moveTo(tip - tangent * 9 + normal * 5);
    path.lineTo(tip);
    path.lineTo(tip - tangent * 9 - normal * 5);
    handle->setPath(QTransform::fromScale(.5, 10. / 39.).map(path));
    scene_.addItem(handle);
    rotationHandle_ = handle;
}
double MapView::rotationAngle(QPoint point) const
{
    const auto origin = mapFromScene(objects_.value(rotatingActor_)->scenePos());
    const QPointF delta = point - origin;
    const double dx = delta.x() / 78. + delta.y() / 40.;
    const double dy = delta.y() / 40. - delta.x() / 78.;
    return std::atan2(-dx, dy);
}
void MapView::showRotationHeading(int slot, int heading, bool exactSnapshot)
{
    auto object = static_cast<ObjectItem *>(objects_.value(slot));
    if (!object || !actorSnapshots_.contains(slot) || !renderedArt_)
        return;
    auto actor = actorSnapshots_[slot];
    if (!exactSnapshot)
        applyActorHeading(actor, quint8(heading));
    const auto preview = actorPreview(*renderedArt_, actor);
    if (preview.image.isNull())
        return;
    object->setPixmap(preview.image);
    object->setOffset(-preview.anchor);
    refreshOcclusion();
}
void MapView::cancelActorRotation(bool restore)
{
    if (rotatingActor_ < 0)
        return;
    const int slot = rotatingActor_;
    rotatingActor_ = -1;
    if (restore)
        showRotationHeading(slot, 0, true);
    viewport()->setCursor(Qt::ArrowCursor);
    if (restore)
        refreshRotationHandle();
}
void MapView::removeGhost()
{
    qDeleteAll(groupPreviewFootprints_);
    groupPreviewFootprints_.clear();
    qDeleteAll(groupGhosts_);
    groupGhosts_.clear();
    delete previewFootprint_;
    previewFootprint_ = nullptr;
    delete ghost_;
    ghost_ = nullptr;
    previewKnown_ = false;
}
void MapView::makeGhost(const QPixmap &image, const QPointF &offset)
{
    removeGhost();
    ghost_ = scene_.addPixmap(image);
    ghost_->setOffset(offset);
    ghost_->setOpacity(0.65);
    ghost_->setZValue(100001);
    ghost_->setAcceptedMouseButtons(Qt::NoButton);
    auto tint = new QGraphicsColorizeEffect;
    tint->setStrength(0.25);
    ghost_->setGraphicsEffect(tint);
}
void MapView::setPreviewValid(bool valid)
{
    previewValid_ = valid;
    for (auto item : groupPreviewFootprints_)
        if (item)
        {
            const auto color = valid ? QColor("#69ed8a") : QColor("#ff4747");
            auto pen = item->pen();
            pen.setColor(color);
            item->setPen(pen);
            auto fill = color;
            fill.setAlpha(65);
            item->setBrush(fill);
        }
    for (auto item : groupGhosts_)
        static_cast<QGraphicsColorizeEffect *>(item->graphicsEffect())
            ->setColor(valid ? QColor("#69ed8a") : QColor("#ff4747"));
    if (!ghost_)
        return;
    auto effect = static_cast<QGraphicsColorizeEffect *>(ghost_->graphicsEffect());
    effect->setColor(valid ? QColor("#69ed8a") : QColor("#ff4747"));
    if (previewFootprint_)
    {
        const auto color = valid ? QColor("#69ed8a") : QColor("#ff4747");
        auto pen = previewFootprint_->pen();
        pen.setColor(color);
        previewFootprint_->setPen(pen);
        auto fill = color;
        fill.setAlpha(65);
        previewFootprint_->setBrush(fill);
    }
}
void MapView::setPlacementBrush(int objectClass, int subtype, int color, assets::Sprites &art,
                                int frame, int activity, int state)
{
    clearObjectHover();
    if (pastingObjects_)
        clearPlacementBrush();
    cancelActorRotation();
    const bool restorePreview = brushClass_ >= 0 && ghost_ && ghost_->isVisible();
    frame = scenarioPreviewFrame(objectClass, frame, activity, 0, 0, art.season());
    setTileBrush(false);
    setTileInspecting(false);
    clearTileHighlight();
    brushClass_ = objectClass;
    const char *file = objectClass == 103 || objectClass == 104
                           ? actorFile(subtype)
                           : assets::classSprite(quint8(objectClass));
    if (objectClass == 103 || objectClass == 104)
    {
        bb::MapObjectDisk actor{};
        actor.objectClass = quint8(objectClass);
        actor.unitType = quint8(subtype);
        actor.activity = quint8(activity);
        actor.state = quint8(state);
        const auto pose = actorPose(actor);
        file = pose.file;
        frame = pose.frame;
    }
    file = scenarioPreviewSprite(objectClass, activity, file, state);
    if (objectClass == 160)
        file = activity == 85 ? "pot_gren.mfb" : activity == 86 ? "pot_blue.mfb" : "pot_red.mfb";
    if (objectClass == 144)
    {
        const auto spring = assets::tileSprite(45, art.season());
        file = spring.mfb;
        frame = spring.frame;
    }
    assets::Image image;
    const auto sheet = file ? art.mfb(file) : nullptr;
    if (sheet && art.rgba(file, frame < 0 ? sheet->frameCount() - 1 : frame, color, image))
    {
        brushImage_ = QPixmap::fromImage(
            QImage(image.rgba.data(), image.w, image.h, QImage::Format_RGBA8888).copy());
        brushAnchor_ = {sheet->hx(), sheet->hy() - (objectClass == 144 ? 20 : 0)};
    }
    else
    {
        brushImage_ = QPixmap(24, 32);
        brushImage_.fill(QColor("#e1b54a"));
        brushAnchor_ = {12, 32};
    }
    if (objectClass == 98)
    {
        const auto flag = flagpostPreview(art, color);
        brushImage_ = flag.image;
        brushAnchor_ = flag.anchor;
    }
    if (hasBuildingLayers(objectClass))
    {
        bb::MapObjectDisk object{};
        object.objectClass = quint8(objectClass);
        object.playerColor = quint8(color);
        object.frame = quint8(frame);
        object.state = quint8(state);
        object.activity = quint8(activity);
        const auto building = buildingPreview(art, object);
        brushImage_ = building.image;
        brushAnchor_ = building.anchor;
    }
    if (objectClass == 171)
    {
        brushImage_ = generatorMarker();
        brushAnchor_ = {18, 33};
    }
    removeGhost();
    if (restorePreview)
        updatePreview(previewPointerScene_);
    viewport()->setCursor(Qt::CrossCursor);
    refreshRotationHandle();
}
void MapView::showObjectPastePreview(const ObjectPasteRecords &prepared, assets::Sprites &art)
{
    struct Frame
    {
        QPixmap image;
        QPoint anchor;
    };
    const auto load = [&](const char *file, int frame, int color)
    {
        Frame result;
        assets::Image image;
        const auto sheet = file ? art.mfb(file) : nullptr;
        if (sheet && art.rgba(file, frame < 0 ? sheet->frameCount() - 1 : frame, color, image))
        {
            result.image = QPixmap::fromImage(
                QImage(image.rgba.data(), image.w, image.h, QImage::Format_RGBA8888).copy());
            result.anchor = {sheet->hx(), sheet->hy()};
        }
        return result;
    };
    for (auto record = prepared.records.begin(); record != prepared.records.end(); ++record)
    {
        auto object = record->disk;
        if (prepared.destination &&
            legacyAppearanceState(object, prepared.destination->scripts.version))
        {
            object.state = object.unitType;
            object.unitType = 0;
        }
        if (qFromLittleEndian(object.flags) & 0x1000000)
            continue;
        auto &item = groupGhosts_[record.key()];
        if (!item)
        {
            auto frame = savedObjectPreview(object, art, load);
            if (object.objectClass == 144)
            {
                const auto relative =
                    project(qFromLittleEndian(object.positionX) / 65536.0 - object.tileX,
                            qFromLittleEndian(object.positionY) / 65536.0 - object.tileY);
                frame.anchor += QPoint(qRound(relative.x()), qRound(relative.y()) - 40);
            }
            if (frame.image.isNull())
            {
                frame.image = QPixmap(22, 30);
                frame.image.fill(QColor("#e1b54a"));
                frame.anchor = {11, 30};
            }
            item = scene_.addPixmap(frame.image);
            item->setOffset(-frame.anchor);
            item->setOpacity(spatialRules[object.objectClass].finishedClass ? .35 : .65);
            item->setAcceptedMouseButtons(Qt::NoButton);
            item->setData(1, "paste-preview");
            item->setData(0, record.key());
            auto tint = new QGraphicsColorizeEffect;
            tint->setStrength(.25);
            item->setGraphicsEffect(tint);
        }
        const QPointF position(qFromLittleEndian(object.positionX) / 65536.0,
                               qFromLittleEndian(object.positionY) / 65536.0);
        item->setPos(
            project(position.x(), position.y(), qFromLittleEndian(object.positionZ) / 65536.0) -
            QPointF(0, 1));
        item->setZValue(100001 + position.x() + position.y());
        item->show();
        updateFootprint(groupPreviewFootprints_[record.key()], object.objectClass, position,
                        QColor(previewValid_ ? "#69ed8a" : "#ff4747"), "paste-footprint");
    }
    setPreviewValid(previewValid_);
}
void MapView::clearObjectPastePreview()
{
    removeGhost();
}
void MapView::beginObjectPaste()
{
    setObjectPicking(false);
    setTilePicking(false);
    setTileBrush(false);
    setTileInspecting(false);
    clearPlacementBrush();
    pastingObjects_ = true;
    refreshRotationHandle();
    viewport()->setCursor(Qt::CrossCursor);
    setFocus();
    updatePreview(mapToScene(viewport()->mapFromGlobal(QCursor::pos())));
}
void MapView::clearPlacementBrush()
{
    clearObjectHover();
    const bool wasPasting = pastingObjects_;
    pastingObjects_ = false;
    cancelActorRotation();
    clearTileHighlight();
    brushClass_ = -1;
    draggingSlot_ = -1;
    dragging_ = false;
    removeGhost();
    viewport()->unsetCursor();
    refreshRotationHandle();
    if (wasPasting)
        emit objectPasteCancelled();
}
void MapView::updatePreview(const QPointF &scenePoint)
{
    previewPointerScene_ = scenePoint;
    if (pastingObjects_)
    {
        const auto point = placementPoint(scenePoint);
        const QPoint tile(int(std::floor(point.x())), int(std::floor(point.y())));
        if (!previewKnown_ || previewPoint_ != QPointF(tile))
        {
            previewKnown_ = true;
            previewPoint_ = tile;
            emit objectPasteHovered(tile);
        }
        return;
    }
    if (brushClass_ >= 0)
    {
        const auto point = placementPoint(scenePoint);
        if (!ghost_)
        {
            makeGhost(brushImage_, -brushAnchor_);
            if (spatialRules[brushClass_].finishedClass)
                ghost_->setOpacity(0.42);
        }
        ghost_->setVisible(true);
        ghost_->setPos(project(point.x(), point.y(), groundHeight(point)) - QPointF(0, 1));
        updateFootprint(previewFootprint_, brushClass_, point,
                        QColor(previewValid_ ? "#69ed8a" : "#ff4747"), "placement-footprint");
        if (!previewKnown_ || point != previewPoint_)
        {
            previewKnown_ = true;
            previewPoint_ = point;
            emit placementHovered(point);
        }
    }
    else if (dragging_ && locations_.contains(draggingSlot_))
    {
        const auto location = locations_[draggingSlot_];
        const auto raw = worldPoint(scenePoint - grabOffset_, location.elevation);
        auto point = characterClass(location.objectClass)
                         ? characterPoint(raw)
                         : location.point + QPointF(std::round(raw.x() - location.point.x()),
                                                    std::round(raw.y() - location.point.y()));
        if (!characterClass(location.objectClass) &&
            usesTileCornerAnchor(quint8(location.objectClass)))
            point = QPointF(std::floor(location.point.x()), std::floor(location.point.y())) +
                    QPointF(std::round(raw.x() - location.point.x()),
                            std::round(raw.y() - location.point.y()));
        const auto group = selectedObjects();
        if (group.size() > 1)
            point = location.point + QPointF(std::round(raw.x() - location.point.x()),
                                             std::round(raw.y() - location.point.y()));
        int building = -1;
        if (group.size() <= 1 && location.objectClass == 103)
            for (auto item : items(mapFromScene(scenePoint)))
            {
                if (item->data(1).toString() == "occluded-entity" ||
                    item->data(1).toString() == "building-occupant")
                    continue;
                if (auto candidate = dynamic_cast<ObjectItem *>(item))
                {
                    const int slot = candidate->data(0).toInt();
                    if (slot == draggingSlot_ || !locations_.contains(slot))
                        continue;
                    const auto &target = locations_[slot];
                    const auto &rule = spatialRules[target.objectClass];
                    if (rule.building && !rule.finishedClass)
                    {
                        building = slot;
                        point = {std::floor(target.point.x()) + rule.spawnX + .5,
                                 std::floor(target.point.y()) + rule.spawnY + .5};
                        break;
                    }
                    break;
                }
            }
        setOrderTarget(building, building >= 0 ? "Move inside" : QString{});
        if (!ghost_)
        {
            auto original = static_cast<QGraphicsPixmapItem *>(objects_[draggingSlot_]);
            makeGhost(original->pixmap(), original->offset());
            if (spatialRules[location.objectClass].finishedClass)
                ghost_->setOpacity(0.42);
        }
        ghost_->setVisible(true);
        ghost_->setPos(project(point.x(), point.y(), location.elevation) - QPointF(0, 1));
        for (int slot : group)
        {
            if (slot == draggingSlot_ || !locations_.contains(slot))
                continue;
            auto item = groupGhosts_.value(slot);
            if (!item)
            {
                auto source = static_cast<QGraphicsPixmapItem *>(objects_.value(slot));
                item = scene_.addPixmap(source->pixmap());
                item->setOffset(source->offset());
                item->setOpacity(.65);
                item->setZValue(100001);
                item->setAcceptedMouseButtons(Qt::NoButton);
                item->setData(1, "group-movement-preview");
                auto effect = new QGraphicsColorizeEffect;
                effect->setStrength(.25);
                item->setGraphicsEffect(effect);
                groupGhosts_.insert(slot, item);
            }
            const auto position = locations_[slot].point + point - location.point;
            updateFootprint(groupPreviewFootprints_[slot], locations_[slot].objectClass, position,
                            QColor(previewValid_ ? "#69ed8a" : "#ff4747"), "placement-footprint");
            item->setPos(project(position.x(), position.y(), locations_[slot].elevation) -
                         QPointF(0, 1));
        }
        setPreviewValid(previewValid_);
        updateFootprint(previewFootprint_, location.objectClass, point,
                        QColor(previewValid_ ? "#69ed8a" : "#ff4747"), "placement-footprint");
        if (!previewKnown_ || point != previewPoint_)
        {
            previewKnown_ = true;
            previewPoint_ = point;
            emit movementHovered(draggingSlot_, point);
        }
    }
}
void MapView::clearObjectHover()
{
    if (hoveredSlot_ < 0)
        return;
    if (auto object = dynamic_cast<ObjectItem *>(objects_.value(hoveredSlot_)))
    {
        object->hovered = false;
        object->setData(5, false);
        object->update();
    }
    hoveredSlot_ = -1;
    refreshOccupantSelection();
    updateOcclusionHighlights();
    viewport()->setCursor(Qt::ArrowCursor);
}
void MapView::updateObjectHover(QPoint point)
{
    if (pastingObjects_ || brushClass_ >= 0 || picking_ || tilePicking_ || tileInspecting_ ||
        tileBrush_ || panning_ || dragging_ || marqueeActive_ || rotatingActor_ >= 0 || space_)
    {
        clearObjectHover();
        return;
    }
    const int slot = viewport()->rect().contains(point) ? objectAtPointer(point) : -1;
    if (slot != hoveredSlot_)
    {
        clearObjectHover();
        if (auto object = dynamic_cast<ObjectItem *>(objects_.value(slot)))
        {
            hoveredSlot_ = slot;
            object->hovered = true;
            object->setData(5, true);
            object->update();
            refreshOccupantSelection();
            updateOcclusionHighlights();
        }
    }
    if (hoveredSlot_ >= 0 && viewport()->cursor().shape() != Qt::ArrowCursor)
        viewport()->setCursor(Qt::ArrowCursor);
}
void MapView::clearObjectPickHover()
{
    if (auto item = dynamic_cast<ObjectItem *>(objects_.value(pickHoveredSlot_)))
    {
        item->pickHovered = false;
        item->update();
    }
    pickHoveredSlot_ = -1;
    updateOcclusionHighlights();
}
void MapView::updateObjectPickHover(QPoint point)
{
    clearObjectPickHover();
    pickHoveredSlot_ = objectAtPointer(point);
    if (auto object = static_cast<ObjectItem *>(objects_.value(pickHoveredSlot_)))
    {
        object->pickHovered = true;
        object->update();
    }
    updateOcclusionHighlights();
    const auto item = objects_.value(pickHoveredSlot_);
    const auto error =
        item && objectPickValidator_ ? objectPickValidator_(pickHoveredSlot_) : QString{};
    if (auto object = dynamic_cast<ObjectItem *>(item))
    {
        object->pickValid = error.isEmpty();
        object->update();
    }
    if (!error.isEmpty())
    {
        showPickHint(item->toolTip() + "\n" + error + "\nChoose another object · Esc: cancel");
        viewport()->setCursor(Qt::ForbiddenCursor);
        return;
    }
    showPickHint(item ? "Click to pick " + item->toolTip() + "\nEsc or right click: cancel"
                      : "Pick an object from the map\nHover an object, then click · Esc or right "
                        "click: cancel");
    viewport()->setCursor(item ? Qt::PointingHandCursor : Qt::CrossCursor);
}
void MapView::showPickHint(const QString &text)
{
    if (!pickHint_)
    {
        pickHint_ = new QLabel(viewport());
        pickHint_->setObjectName("mapPickHint");
        pickHint_->setTextFormat(Qt::PlainText);
        pickHint_->setWordWrap(true);
        pickHint_->setAttribute(Qt::WA_TransparentForMouseEvents);
        pickHint_->setStyleSheet(
            "QLabel {background:#203b38;color:#d6fff0;border:1px solid #70efce;"
            "border-radius:5px;padding:9px;font-weight:bold;}");
    }
    pickHint_->setText(text);
    pickHint_->setMaximumWidth(qMax(120, viewport()->width() - 24));
    pickHint_->adjustSize();
    pickHint_->move(12, 12);
    pickHint_->show();
    pickHint_->raise();
}
void MapView::setObjectPicking(bool enabled)
{
    cancelActorRotation();

    if (picking_ == enabled)
        return;
    if (enabled)
    {
        setTileBrush(false);
        setTileInspecting(false);
        setTilePicking(false);
        clearPlacementBrush();
    }
    picking_ = enabled;
    if (!enabled)
        objectPickValidator_ = {};
    clearObjectPickHover();
    if (pickHint_)
        pickHint_->setVisible(enabled);
    if (enabled)
        updateObjectPickHover(viewport()->mapFromGlobal(QCursor::pos()));
    viewport()->setCursor(enabled ? Qt::CrossCursor : Qt::ArrowCursor);
    refreshRotationHandle();
}
QPoint MapView::tileAtScene(QPointF point) const
{
    for (int z = maximumHeight_; z >= 0; --z)
    {
        const auto candidate = worldPoint(point - QPointF(0, 1), z);
        const int x = int(std::floor(candidate.x())), y = int(std::floor(candidate.y()));
        if (y >= 0 && y < int(heights_.size()) && x >= 0 && x < heights_[y].size() &&
            heights_[y][x] == z)
            return {x, y};
    }
    return {-1, -1};
}
void MapView::setTilePicking(bool enabled)
{
    cancelActorRotation();
    if (!enabled)
        draggingOrder_ = false;

    if (tilePicking_ == enabled)
        return;
    if (enabled)
    {
        setTileBrush(false);
        setTileInspecting(false);
        setObjectPicking(false);
        clearPlacementBrush();
    }
    tilePicking_ = enabled;
    if (enabled)
        updateTilePreview(mapToScene(viewport()->mapFromGlobal(QCursor::pos())));
    else if (pickHint_)
        pickHint_->hide();
    if (!enabled)
    {
        delete tilePreview_;
        tilePreview_ = nullptr;
    }
    viewport()->setCursor(enabled ? Qt::CrossCursor : Qt::ArrowCursor);
    refreshRotationHandle();
}
void MapView::setTileInspecting(bool enabled)
{
    cancelActorRotation();

    if (tileInspecting_ == enabled)
        return;
    if (enabled)
    {
        setTileBrush(false);
        setObjectPicking(false);
        setTilePicking(false);
        clearPlacementBrush();
    }
    tileInspecting_ = enabled;
    clearTileHighlight();
    viewport()->setCursor(enabled ? Qt::CrossCursor : Qt::ArrowCursor);
    refreshRotationHandle();
}
void MapView::setRoadBrush(bool enabled)
{
    setTileBrush(enabled);
    roadBrush_ = enabled;
    erasingTile_ = false;
}
void MapView::setHeightBrush(bool enabled)
{
    setTileBrush(enabled);
    heightBrush_ = enabled;
    erasingTile_ = false;
}
void MapView::setTileBrush(bool enabled, QColor color, int radius)
{
    cancelActorRotation();
    roadBrush_ = false;
    heightBrush_ = false;
    erasingTile_ = false;
    if (!enabled && !tileBrush_)
        return;
    clearTileStroke();
    clearTileHighlight();
    if (enabled)
    {
        setTileInspecting(false);
        setObjectPicking(false);
        setTilePicking(false);
        clearPlacementBrush();
    }
    tileBrush_ = enabled;
    strokeColor_ = color;
    tileBrushRadius_ = qBound(0, radius, MaximumTerrainBrushRadius);
    viewport()->setCursor(enabled ? Qt::CrossCursor : Qt::ArrowCursor);
    refreshRotationHandle();
}
void MapView::clearTileStroke()
{
    strokeDrawing_ = false;
    strokeCells_.clear();
    strokeVisited_.clear();
    strokeLastTile_.reset();
    strokePreviewCenter_.reset();
    delete strokePreview_;
    strokePreview_ = nullptr;
}
void MapView::appendTileLine(QPoint tile)
{
    auto append = [this](QPoint point)
    {
        for (const auto cell : circularTileFootprint(point, tileBrushRadius_))
            if (!strokeVisited_.contains(cell))
            {
                strokeVisited_.insert(cell);
                strokeCells_.push_back(cell);
            }
    };
    if (strokeCells_.isEmpty())
    {
        append(tile);
        strokeLastTile_ = tile;
        return;
    }
    // Walk grid boundaries instead of joining diagonally, so a fast drag still
    // authors a connected, cardinal road path.
    auto point = *strokeLastTile_;
    const int nx = std::abs(tile.x() - point.x()), ny = std::abs(tile.y() - point.y());
    const int sx = tile.x() > point.x() ? 1 : -1, sy = tile.y() > point.y() ? 1 : -1;
    int ix = 0, iy = 0;
    while (ix < nx || iy < ny)
    {
        const int crossingX = (1 + 2 * ix) * ny, crossingY = (1 + 2 * iy) * nx;
        // Break exact corner ties in opposite order when travelling backwards.
        // Retracing a straight segment therefore uses the same cells.
        if (ix < nx && (iy == ny || crossingX < crossingY || (crossingX == crossingY && sx > 0)))
        {
            point.rx() += sx;
            ++ix;
        }
        else
        {
            point.ry() += sy;
            ++iy;
        }
        append(point);
    }
    strokeLastTile_ = tile;
}
void MapView::setTileStrokeValid(bool valid)
{
    const QColor color = valid ? strokeColor_ : QColor("#ff4747");
    QPen pen(color, 2);
    pen.setCosmetic(true);
    auto fill = color;
    fill.setAlpha(65);
    if (strokePreview_)
    {
        strokePreview_->setPen(pen);
        strokePreview_->setBrush(fill);
    }
    if (tilePreview_)
    {
        tilePreview_->setPen(pen);
        tilePreview_->setBrush(fill);
    }
}
void MapView::updateTileStroke(QPointF position, bool append)
{
    const auto tile = tileAtScene(position);
    if (tile.x() < 0)
    {
        if (tilePreview_)
            tilePreview_->hide();
        if (strokePreview_ && !strokeDrawing_)
            strokePreview_->hide();
        emit tileStrokeHovered({QPoint(-1, -1)});
        return;
    }
    // Large footprints need no new validation while moving within the same cell.
    // Map, tool and size changes clear this cache together with the draft stroke.
    if (strokePreview_ && strokePreview_->isVisible() &&
        ((append && strokeLastTile_ == tile) ||
         (!append && !strokeDrawing_ && strokePreviewCenter_ == tile)))
        return;
    strokePreviewCenter_ = tile;
    highlightTile(tile, QColor("#69ed8a"));
    if (append)
        appendTileLine(tile);
    const auto cells =
        strokeDrawing_ ? strokeCells_ : circularTileFootprint(tile, tileBrushRadius_);
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    for (const auto point : cells)
    {
        const int x = point.x(), y = point.y();
        // Keep out-of-map cells in the request so the whole footprint is rejected.
        // Only draw polygons for cells that have a known ground height.
        if (y < 0 || y >= int(heights_.size()) || x < 0 || x >= heights_[y].size())
            continue;
        const int z = heights_[y][x];
        path.addPolygon({project(x, y, z), project(x + 1, y, z), project(x + 1, y + 1, z),
                         project(x, y + 1, z)});
        path.closeSubpath();
    }
    if (!strokePreview_)
    {
        strokePreview_ = scene_.addPath({});
        strokePreview_->setAcceptedMouseButtons(Qt::NoButton);
        strokePreview_->setZValue(100001);
    }
    strokePreview_->setPath(path);
    strokePreview_->show();
    emit tileStrokeHovered(cells);
}
int MapView::objectAtPointer(QPoint point) const
{
    for (auto item : items(point))
    {
        if (auto object = dynamic_cast<ObjectItem *>(item))
            return object->data(0).toInt();
        if (item->parentItem())
            item = item->parentItem();
        if (item->data(1).toString() == "building-occupant" ||
            item->data(1).toString() == "occluded-entity")
            return item->data(0).toInt();
    }
    return -1;
}
void MapView::updateTilePreview(QPointF point, Qt::KeyboardModifiers modifiers)
{
    tilePickForceAttack_ = modifiers.testFlag(Qt::ControlModifier);
    tilePickObject_ =
        modifiers.testFlag(Qt::AltModifier) ? -1 : objectAtPointer(mapFromScene(point));
    const auto tile = tileAtScene(point);
    if (tilePicking_)
    {
        showPickHint(
            tile.x() >= 0
                ? QString(draggingOrder_
                              ? "Release to assign order (%1, %2)\nEsc or right click: cancel"
                              : "Click to pick tile (%1, %2)\nEsc or right click: cancel")
                      .arg(tile.x())
                      .arg(tile.y())
                : "Pick a tile from the map\nMove onto the map · Esc or right click: cancel");
        tileHoverCursor_ = tile.x() >= 0 ? Qt::CrossCursor : Qt::ForbiddenCursor;
    }
    if (tile.x() < 0)
    {
        if (tilePreview_)
            tilePreview_->hide();
        if (!tileInspecting_)
            emit tilePickHovered(tile);
        if (tilePicking_ && viewport()->cursor().shape() != tileHoverCursor_)
            viewport()->setCursor(tileHoverCursor_);
        return;
    }
    highlightTile(tile, QColor(tileInspecting_ ? "#ffd36a" : "#70efce"));
    if (!tileInspecting_)
        emit tilePickHovered(tile);
    if (tilePicking_ && viewport()->cursor().shape() != tileHoverCursor_)
        viewport()->setCursor(tileHoverCursor_);
}
void MapView::setTileHoverFeedback(bool objectTarget, bool valid)
{
    tileHoverCursor_ = !valid         ? Qt::ForbiddenCursor
                       : objectTarget ? Qt::PointingHandCursor
                                      : Qt::CrossCursor;
    if ((objectTarget || !valid) && tilePreview_)
        tilePreview_->hide();
}
void MapView::highlightTile(QPoint tile, QColor color)
{
    QPen pen(color, 2);
    pen.setCosmetic(true);
    auto fill = color;
    fill.setAlpha(65);
    if (!tilePreview_)
    {
        tilePreview_ = scene_.addPolygon({}, pen, fill);
        tilePreview_->setData(1, "tile-preview");
        tilePreview_->setAcceptedMouseButtons(Qt::NoButton);
        tilePreview_->setZValue(100002);
    }
    tilePreview_->setPen(pen);
    tilePreview_->setBrush(fill);
    const int x = tile.x(), y = tile.y(), z = heights_[y][x];
    tilePreview_->setPolygon(
        {project(x, y, z), project(x + 1, y, z), project(x + 1, y + 1, z), project(x, y + 1, z)});
    tilePreview_->show();
}

void MapView::clearTileHighlight()
{
    delete tilePreview_;
    tilePreview_ = nullptr;
}
bool MapView::markTile(QPoint tile)
{
    if (tile.y() < 0 || tile.y() >= int(heights_.size()) || tile.x() < 0 ||
        tile.x() >= heights_[tile.y()].size())
        return false;
    highlightTile(tile, QColor("#ffd36a"));
    return true;
}
bool MapView::showTile(QPoint tile)
{
    if (tile.y() < 0 || tile.y() >= int(heights_.size()) || tile.x() < 0 ||
        tile.x() >= heights_[tile.y()].size())
        return false;
    setTileBrush(false);
    setTileInspecting(false);
    setTilePicking(false);
    highlightTile(tile, QColor("#ffd36a"));
    centerOn(project(tile.x() + .5, tile.y() + .5, heights_[tile.y()][tile.x()]));
    return true;
}
void MapView::contextMenuEvent(QContextMenuEvent *event)
{
    if (roadBrush_)
    {
        event->accept();
        return;
    }
    event->accept();
    if (suppressPickContextMenu_)
    {
        suppressPickContextMenu_ = false;
        return;
    }
    if (pastingObjects_ || brushClass_ >= 0 || tileBrush_ || picking_ || tilePicking_ ||
        tileInspecting_ || panning_ || dragging_ || draggingSlot_ >= 0)
        return;
    if (event->reason() == QContextMenuEvent::Keyboard)
    {
        const auto selected = scene_.selectedItems();
        if (!selected.isEmpty())
            emit objectContextRequested(selected.front()->data(0).toInt(),
                                        viewport()->mapToGlobal(mapFromScene(
                                            selected.front()->sceneBoundingRect().center())));
        return;
    }
    for (auto item : items(event->pos()))
        if (item->flags().testFlag(QGraphicsItem::ItemIsSelectable))
        {
            emit objectContextRequested(item->data(0).toInt(), event->globalPos());
            return;
        }
}
void MapView::mousePressEvent(QMouseEvent *event)
{
    clearObjectHover();
    if (pastingObjects_ && !space_ && event->button() == Qt::LeftButton)
    {
        const auto point = placementPoint(mapToScene(event->pos()));
        emit objectPasteRequested({int(std::floor(point.x())), int(std::floor(point.y()))});
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton)
        pickRelease_ = false;
    suppressPickContextMenu_ = false;
    if (marqueeActive_ && event->button() == Qt::RightButton)
    {
        cancelMarquee();
        suppressPickContextMenu_ = true;
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && orderHandle_ && !space_)
        for (auto item : items(event->pos()))
            if (item == orderHandle_)
            {
                const int slot = orderHandle_->data(0).toInt();
                emit actorOrderDragRequested(slot);
                draggingOrder_ = tilePicking_;
                if (draggingOrder_)
                    updateTilePreview(mapToScene(event->pos()), event->modifiers());
                event->accept();
                return;
            }
    if (event->button() == Qt::LeftButton && rotationHandle_ && !space_)
        for (auto item : items(event->pos()))
            if (item == rotationHandle_)
            {
                rotatingActor_ = rotationHandle_->data(0).toInt();
                rotationStartHeading_ = rotationHeading_ = actorSnapshots_[rotatingActor_].heading;
                rotationStartAngle_ = rotationAngle(event->pos());
                viewport()->setCursor(Qt::CrossCursor);
                event->accept();
                return;
            }
    if (event->button() == Qt::RightButton && !roadBrush_ && !heightBrush_)
    {
        if (picking_ || tilePicking_)
        {
            suppressPickContextMenu_ = true;
            emit objectPickingCancelled();
        }
        event->accept();
        return;
    }
    if (event->button() == Qt::MiddleButton || (space_ && event->button() == Qt::LeftButton))
    {
        clearTileStroke();
        pendingLeftPan_ = false;
        draggingSlot_ = -1;
        dragging_ = false;
        removeGhost();
        panning_ = true;
        panButton_ = event->button();
        lastPan_ = event->pos();
        viewport()->setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    if (tileBrush_ && (event->button() == Qt::LeftButton ||
                       ((roadBrush_ || heightBrush_) && event->button() == Qt::RightButton)))
    {
        clearTileStroke();
        strokeButton_ = event->button();
        erasingTile_ = (roadBrush_ || heightBrush_) && strokeButton_ == Qt::RightButton;
        if (roadBrush_ || heightBrush_)
            strokeColor_ = QColor(erasingTile_ ? "#ffc06a" : "#69ed8a");
        pickRelease_ = true;
        if (terrainSampling_ && event->modifiers().testFlag(Qt::ControlModifier))
        {
            updateTileStroke(mapToScene(event->pos()), false);
            emit terrainSampleRequested(tileAtScene(mapToScene(event->pos())));
            event->accept();
            return;
        }
        if (tileAtScene(mapToScene(event->pos())).x() >= 0)
        {
            strokeDrawing_ = true;
            updateTileStroke(mapToScene(event->pos()), true);
        }
        event->accept();
        return;
    }
    if (tileInspecting_ && event->button() == Qt::LeftButton)
    {
        pickRelease_ = true;
        const auto tile = tileAtScene(mapToScene(event->pos()));
        if (tile.x() >= 0)
        {
            highlightTile(tile, QColor("#ffd36a"));
            emit tileInspected(tile);
        }
        event->accept();
        return;
    }
    if (!tilePicking_ && event->button() == Qt::LeftButton)
        clearTileHighlight();
    if (tilePicking_ && event->button() == Qt::LeftButton)
    {
        pickRelease_ = true;
        tilePickForceAttack_ = event->modifiers().testFlag(Qt::ControlModifier);
        tilePickObject_ =
            event->modifiers().testFlag(Qt::AltModifier) ? -1 : objectAtPointer(event->pos());
        const auto tile = tileAtScene(mapToScene(event->pos()));
        if (tile.x() >= 0)
            emit tilePicked(tile);
        event->accept();
        return;
    }
    if (picking_ && event->button() == Qt::LeftButton)
    {
        pickRelease_ = true;
        const int slot = objectAtPointer(event->pos());
        if (slot >= 0)
        {
            if (objectPickValidator_ && !objectPickValidator_(slot).isEmpty())
                updateObjectPickHover(event->pos());
            else
                emit objectPicked(slot);
        }
        event->accept();
        return;
    }
    if (brushClass_ >= 0 && event->button() == Qt::LeftButton)
    {
        const auto point = placementPoint(mapToScene(event->pos()));
        emit placementRequested(point);
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton)
    {
        for (auto item : items(event->pos()))
        {
            if (item->parentItem())
                item = item->parentItem();
            if (item->data(1).toString() == "occluded-entity")
            {
                const int slot = item->data(0).toInt();
                pendingLeftPan_ = false;
                if (event->modifiers().testFlag(Qt::ShiftModifier))
                {
                    auto source = objects_.value(slot);
                    source->setSelected(!source->isSelected());
                    event->accept();
                    return;
                }
                if (!objects_.value(slot)->isSelected() || selectedObjects().size() <= 1)
                    selectObject(slot, false);
                if (auto source = objects_.value(slot))
                {
                    draggingSlot_ = slot;
                    dragStart_ = event->pos();
                    grabOffset_ = mapToScene(event->pos()) - source->pos();
                }
                event->accept();
                return;
            }
            if (item->data(1).toString() == "building-occupant")
            {
                const int slot = item->data(0).toInt();
                draggingSlot_ = slot;
                dragStart_ = event->pos();
                grabOffset_ = QPointF{};
                previewKnown_ = false;
                pendingLeftPan_ = false;
                if (event->modifiers().testFlag(Qt::ShiftModifier))
                {
                    auto source = objects_.value(slot);
                    source->setSelected(!source->isSelected());
                    draggingSlot_ = -1;
                }
                else if (!objects_.value(slot)->isSelected() || selectedObjects().size() <= 1)
                    selectObject(slot, false);
                if (draggingSlot_ >= 0 && selectedObjects().size() > 1)
                    grabOffset_ = mapToScene(event->pos()) - objects_.value(slot)->pos();
                event->accept();
                return;
            }
        }
        bool object = false;
        for (auto item : items(event->pos()))
            object |= item->flags().testFlag(QGraphicsItem::ItemIsSelectable);
        if (!object)
        {
            if (event->modifiers().testFlag(Qt::ShiftModifier))
            {
                if (!marquee_)
                {
                    marquee_ = new QRubberBand(QRubberBand::Rectangle, viewport());
                    marquee_->setObjectName("objectSelectionMarquee");
                    marquee_->setAttribute(Qt::WA_TransparentForMouseEvents);
                }
                pickRelease_ = false;
                marqueeStart_ = event->pos();
                marqueeSelection_ = selectedObjects();
                marqueeCandidates_.clear();
                for (auto item : scene_.items())
                {
                    const auto role = item->data(1).toString();
                    if (item->isVisible() && !item->shape().isEmpty() &&
                        (item->flags().testFlag(QGraphicsItem::ItemIsSelectable) ||
                         role == "occluded-entity" || role == "building-occupant"))
                        marqueeCandidates_.insert(item);
                }
                marqueeActive_ = true;
                pendingLeftPan_ = false;
                draggingSlot_ = -1;
                setFocus(Qt::MouseFocusReason);
                event->accept();
                return;
            }
            // Defer deselection until release: dragging empty space pans while
            // retaining the selected object and its inspector.
            pendingLeftPan_ = true;
            panButton_ = Qt::LeftButton;
            leftPanStart_ = lastPan_ = event->pos();
            draggingSlot_ = -1;
            event->accept();
            return;
        }
    }
    if (event->button() == Qt::LeftButton)
        for (auto item : items(event->pos()))
            if (item->flags().testFlag(QGraphicsItem::ItemIsSelectable))
            {
                if (event->modifiers().testFlag(Qt::ShiftModifier))
                {
                    item->setSelected(!item->isSelected());
                    draggingSlot_ = -1;
                    event->accept();
                    return;
                }
                if (item->isSelected() && selectedObjects().size() > 1)
                {
                    draggingSlot_ = item->data(0).toInt();
                    dragStart_ = event->pos();
                    grabOffset_ = mapToScene(event->pos()) - item->pos();
                    event->accept();
                    return;
                }
                break;
            }
    QGraphicsView::mousePressEvent(event);
    if (event->button() == Qt::LeftButton)
    {
        draggingSlot_ = -1;
        for (auto item : items(event->pos()))
        {
            if (item->flags().testFlag(QGraphicsItem::ItemIsSelectable))
            {
                draggingSlot_ = item->data(0).toInt();
                dragStart_ = event->pos();
                grabOffset_ = mapToScene(event->pos()) - item->pos();
                break;
            }
        }
    }
}
void MapView::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() != Qt::NoButton)
        clearObjectHover();
    if (marqueeActive_)
    {
        if (event->buttons().testFlag(Qt::LeftButton))
            updateMarquee(event->pos());
        else
            cancelMarquee();
        event->accept();
        return;
    }
    if (rotatingActor_ >= 0)
    {
        if (!event->buttons().testFlag(Qt::LeftButton))
            cancelActorRotation();
        else
        {
            rotationHeading_ = (rotationStartHeading_ +
                                qRound((rotationAngle(event->pos()) - rotationStartAngle_) * 128 /
                                       3.14159265358979323846)) &
                               255;
            showRotationHeading(rotatingActor_, rotationHeading_);
            refreshRotationHandle();
        }
        event->accept();
        return;
    }
    if (pendingLeftPan_)
    {
        if (!event->buttons().testFlag(Qt::LeftButton))
            pendingLeftPan_ = false;
        else if ((event->pos() - leftPanStart_).manhattanLength() >=
                 QApplication::startDragDistance())
        {
            pendingLeftPan_ = false;
            panning_ = true;
            viewport()->setCursor(Qt::ClosedHandCursor);
        }
        else
        {
            event->accept();
            return;
        }
    }
    if (panning_)
    {
        const auto delta = event->pos() - lastPan_;
        lastPan_ = event->pos();
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
        event->accept();
        return;
    }
    if (tileBrush_)
    {
        if (strokeDrawing_ && !event->buttons().testFlag(strokeButton_))
            clearTileStroke();
        updateTileStroke(mapToScene(event->pos()), strokeDrawing_);
        event->accept();
        return;
    }
    if (picking_)
    {
        updateObjectPickHover(event->pos());
        event->accept();
        return;
    }
    if (tilePicking_ || tileInspecting_)
    {
        updateTilePreview(mapToScene(event->pos()), event->modifiers());
        event->accept();
        return;
    }
    if (draggingSlot_ >= 0 && event->buttons().testFlag(Qt::LeftButton) &&
        (event->pos() - dragStart_).manhattanLength() >= QApplication::startDragDistance())
    {
        dragging_ = true;
        viewport()->setCursor(Qt::SizeAllCursor);
    }
    if (pastingObjects_ || brushClass_ >= 0 || dragging_)
    {
        updatePreview(mapToScene(event->pos()));
        event->accept();
        return;
    }
    QGraphicsView::mouseMoveEvent(event);
    updateObjectHover(event->pos());
}
void MapView::mouseReleaseEvent(QMouseEvent *event)
{
    if (marqueeActive_ && event->button() == Qt::LeftButton)
    {
        updateMarquee(event->pos());
        marqueeActive_ = false;
        pickRelease_ = false;
        marquee_->hide();
        marqueeSelection_.clear();
        marqueeCandidates_.clear();
        event->accept();
        return;
    }
    if (draggingOrder_ && event->button() == Qt::LeftButton)
    {
        draggingOrder_ = false;
        pickRelease_ = false;
        if (tilePicking_)
        {
            tilePickForceAttack_ = event->modifiers().testFlag(Qt::ControlModifier);
            tilePickObject_ =
                event->modifiers().testFlag(Qt::AltModifier) ? -1 : objectAtPointer(event->pos());
            const auto tile = tileAtScene(mapToScene(event->pos()));
            if (tile.x() >= 0)
                emit tilePicked(tile);
        }
        event->accept();
        return;
    }

    if (rotatingActor_ >= 0 && event->button() == Qt::LeftButton)
    {
        const int slot = rotatingActor_, heading = rotationHeading_;
        const bool changed = heading != rotationStartHeading_;
        cancelActorRotation();
        if (changed)
            emit actorRotationRequested(slot, heading);
        event->accept();
        return;
    }
    if (tileBrush_ && strokeDrawing_ && event->button() == strokeButton_)
    {
        const bool inside = tileAtScene(mapToScene(event->pos())).x() >= 0;
        updateTileStroke(mapToScene(event->pos()), true);
        const auto cells = strokeCells_;
        clearTileStroke();
        pickRelease_ = false;
        if (inside)
            emit tileStrokeRequested(cells);
        event->accept();
        return;
    }
    if (event->button() == Qt::RightButton)
    {
        pickRelease_ = false;
        event->accept();
        return;
    }
    if (pickRelease_ && event->button() == Qt::LeftButton)
    {
        pickRelease_ = false;
        event->accept();
        return;
    }
    if (pendingLeftPan_ && event->button() == Qt::LeftButton)
    {
        pendingLeftPan_ = false;
        panButton_ = Qt::NoButton;
        scene_.clearSelection();
        event->accept();
        return;
    }
    if (panning_ && event->button() == panButton_)
    {
        panning_ = false;
        panButton_ = Qt::NoButton;
        viewport()->setCursor(pastingObjects_ || brushClass_ >= 0 || tileBrush_ || picking_ ||
                                      tilePicking_ || tileInspecting_
                                  ? Qt::CrossCursor
                                  : Qt::ArrowCursor);
        event->accept();
        return;
    }
    if (dragging_ && event->button() == Qt::LeftButton)
    {
        updatePreview(mapToScene(event->pos()));
        const int slot = draggingSlot_;
        const auto point = previewPoint_;
        dragging_ = false;
        draggingSlot_ = -1;
        removeGhost();
        viewport()->setCursor(Qt::ArrowCursor);
        emit movementRequested(slot, point);
        event->accept();
        return;
    }
    draggingSlot_ = -1;
    if (pastingObjects_ || brushClass_ >= 0)
    {
        event->accept();
        return;
    }
    QGraphicsView::mouseReleaseEvent(event);
    updateObjectHover(event->pos());
}
void MapView::keyPressEvent(QKeyEvent *event)
{
    if (marqueeActive_ && event->key() == Qt::Key_Escape)
    {
        cancelMarquee();
        event->accept();
        return;
    }
    if (tilePicking_ && (event->key() == Qt::Key_Alt || event->key() == Qt::Key_Control))
    {
        updateTilePreview(mapToScene(viewport()->mapFromGlobal(QCursor::pos())),
                          event->modifiers() | (event->key() == Qt::Key_Alt ? Qt::AltModifier
                                                                            : Qt::ControlModifier));
        event->accept();
        return;
    }
    if (rotatingActor_ >= 0 && event->key() == Qt::Key_Escape)
    {
        cancelActorRotation();
        pickRelease_ = true;
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Space)
    {
        clearTileStroke();
        space_ = true;
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape)
    {
        if (pastingObjects_)
        {
            clearPlacementBrush();
            event->accept();
            return;
        }
        if (pendingLeftPan_ || panning_)
        {
            const bool suppressRelease = panButton_ == Qt::LeftButton;
            pendingLeftPan_ = panning_ = false;
            panButton_ = Qt::NoButton;
            viewport()->setCursor(pastingObjects_ || brushClass_ >= 0 || tileBrush_ || picking_ ||
                                          tilePicking_ || tileInspecting_
                                      ? Qt::CrossCursor
                                      : Qt::ArrowCursor);
            pickRelease_ = suppressRelease;
            event->accept();
            return;
        }
        clearTileHighlight();
        if (tileBrush_)
        {
            setTileBrush(false);
            emit placementCancelled();
            event->accept();
            return;
        }
        if (tileInspecting_)
        {
            setTileInspecting(false);
            emit placementCancelled();
            event->accept();
            return;
        }
        if (picking_ || tilePicking_)
        {
            emit objectPickingCancelled();
            event->accept();
            return;
        }
        const bool hadDrag = dragging_;
        dragging_ = false;
        draggingSlot_ = -1;
        removeGhost();
        if (brushClass_ >= 0)
            emit placementCancelled();
        else if (!hadDrag)
            scene_.clearSelection();
        if (hadDrag)
        {
            emit movementPreviewCancelled();
            pickRelease_ = true;
            viewport()->setCursor(Qt::ArrowCursor);
        }
        event->accept();
        return;
    }
    QGraphicsView::keyPressEvent(event);
}
void MapView::keyReleaseEvent(QKeyEvent *event)
{
    if (tilePicking_ && (event->key() == Qt::Key_Alt || event->key() == Qt::Key_Control))
    {
        updateTilePreview(
            mapToScene(viewport()->mapFromGlobal(QCursor::pos())),
            event->modifiers() &
                ~(event->key() == Qt::Key_Alt ? Qt::AltModifier : Qt::ControlModifier));
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Space)
    {
        space_ = false;
        event->accept();
        return;
    }
    QGraphicsView::keyReleaseEvent(event);
}
bool MapView::viewportEvent(QEvent *event)
{
    if (event->type() == QEvent::Leave)
        clearObjectHover();
    return QGraphicsView::viewportEvent(event);
}
void MapView::leaveEvent(QEvent *event)
{
    clearObjectHover();
    if (pastingObjects_)
    {
        for (auto item : groupGhosts_)
            item->hide();
        for (auto item : groupPreviewFootprints_)
            if (item)
                item->hide();
        previewKnown_ = false;
    }
    if (picking_)
        updateObjectPickHover(QPoint(-100, -100));
    if (tilePicking_)
        updateTilePreview(QPointF(-100000, -100000));
    if (strokePreview_ && !strokeDrawing_)
        strokePreview_->hide();
    if ((tilePicking_ || tileInspecting_ || tileBrush_) && tilePreview_)
        tilePreview_->hide();
    if (ghost_ && !dragging_)
    {
        ghost_->hide();
        if (previewFootprint_)
            previewFootprint_->hide();
    }
    QGraphicsView::leaveEvent(event);
}
void MapView::focusOutEvent(QFocusEvent *event)
{
    clearObjectHover();
    cancelMarquee();
    cancelActorRotation();
    if (draggingOrder_)
    {
        draggingOrder_ = false;
        emit objectPickingCancelled();
    }
    clearTileStroke();
    if (dragging_)
        emit movementPreviewCancelled();
    space_ = pendingLeftPan_ = panning_ = dragging_ = false;
    panButton_ = Qt::NoButton;
    viewport()->setCursor(pastingObjects_ || brushClass_ >= 0 || tileBrush_ || picking_ ||
                                  tilePicking_ || tileInspecting_
                              ? Qt::CrossCursor
                              : Qt::ArrowCursor);
    draggingSlot_ = -1;
    removeGhost();
    QGraphicsView::focusOutEvent(event);
}
} // namespace bbmission
