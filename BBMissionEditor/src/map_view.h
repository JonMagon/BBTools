#pragma once
#include "native_map.h"
#include "object_links.h"
#include "sprites.hpp"
#include <QtWidgets>
#include <functional>
#include <memory>

namespace bbmission
{
struct ObjectPasteRecords;
class MapView : public QGraphicsView
{
    Q_OBJECT
  public:
    explicit MapView(QWidget *parent = nullptr);
    ~MapView() override;
    void setMap(const NativeMap &map, assets::Sprites &art, bool resetView = true);
    void fitMap();
    void setGridVisible(bool visible);
    int objectCount() const
    {
        return objectCount_;
    }
    int missingSpriteCount() const
    {
        return missingSprites_;
    }
    void selectObject(int slot, bool center = true);
    QList<int> selectedObjects() const;
    void selectObjects(const QList<int> &objectSlots);
    void setPlacementBrush(int objectClass, int subtype, int color, assets::Sprites &art,
                           int frame = 0, int activity = 0, int state = 0);
    void clearPlacementBrush();
    void showObjectPastePreview(const ObjectPasteRecords &prepared, assets::Sprites &art);
    void beginObjectPaste();
    void clearObjectPastePreview();
    void setPreviewValid(bool valid);
    void setZoom(double scale);
    void restoreCamera(double scale, QPointF center);
    void setObjectPicking(bool enabled);
    void setObjectPickValidator(std::function<QString(int)> validator)
    {
        objectPickValidator_ = std::move(validator);
    }
    void setTerrainSamplingEnabled(bool enabled)
    {
        terrainSampling_ = enabled;
    }
    void setTilePicking(bool enabled);
    void setTileInspecting(bool enabled);
    void setTileBrush(bool enabled, QColor color = QColor("#69ed8a"), int radius = 0);
    void setRoadBrush(bool enabled);
    void setHeightBrush(bool enabled);
    bool tileBrushErasing() const
    {
        return erasingTile_;
    }
    void setTileStrokeValid(bool valid);
    QPoint tileAtScene(QPointF point) const;
    bool showTile(QPoint tile);
    bool markTile(QPoint tile);
    void setTileHoverFeedback(bool objectTarget, bool valid = true);
    int tilePickObject() const
    {
        return tilePickObject_;
    }
    bool tilePickForceAttack() const
    {
        return tilePickForceAttack_;
    }
    bool orderDragActive() const
    {
        return draggingOrder_;
    }
    void setOrderTarget(int slot, const QString &action);
    void setAdditionalCombatTarget(int slot);
    void setTurretAim(std::optional<QPoint> tile = {}, QPointF source = {}, double elevation = 0);
    void setIncomingOrders(const NativeMap &map, int target, const QList<IncomingOrder> &orders);
    void clearIncomingOrders();
    void setUnitRoute(const QList<QPoint> &route, std::optional<QPointF> start = {},
                      double startElevation = 0);
  signals:
    void objectSelected(int slot);
    void actorRotationRequested(int slot, int heading);
    void actorOrderDragRequested(int slot);
    void objectContextRequested(int slot, QPoint globalPosition);
    void objectPicked(int slot);
    void terrainSampleRequested(QPoint tile);
    void tilePicked(QPoint tile);
    void tileInspected(QPoint tile);
    void tileStrokeHovered(QList<QPoint> tiles);
    void tileStrokeRequested(QList<QPoint> tiles);
    void tilePickHovered(QPoint tile);
    void objectPickingCancelled();
    void zoomChanged(double scale);
    void placementHovered(QPointF point);
    void placementRequested(QPointF point);
    void movementHovered(int slot, QPointF point);
    void movementRequested(int slot, QPointF point);
    void movementPreviewCancelled();
    void placementCancelled();
    void objectPasteHovered(QPoint tile);
    void objectPasteRequested(QPoint tile);
    void objectPasteCancelled();

  protected:
    bool viewportEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

  private:
    QPointF worldPoint(const QPointF &scenePoint, double elevation) const;
    QPointF placementPoint(const QPointF &scenePoint) const;
    void updatePreview(const QPointF &scenePoint);
    void updateFootprint(QGraphicsPathItem *&item, int objectClass, QPointF position, QColor color,
                         const QString &role);
    void refreshSelectedFootprint();
    void selectionUpdated();
    void updateMarquee(QPoint point);
    void cancelMarquee();
    QRubberBand *marquee_ = nullptr;
    bool marqueeActive_ = false;
    QPoint marqueeStart_;
    QList<int> marqueeSelection_;
    QSet<QGraphicsItem *> marqueeCandidates_;
    QGraphicsPathItem *selectedFootprint_ = nullptr;
    QMap<int, QGraphicsPathItem *> groupFootprints_;
    QMap<int, QGraphicsPathItem *> groupPreviewFootprints_;
    QGraphicsPathItem *previewFootprint_ = nullptr;
    QGraphicsPathItem *unitRoute_ = nullptr;
    Qt::CursorShape tileHoverCursor_ = Qt::CrossCursor;
    QGraphicsPathItem *turretAim_ = nullptr;
    int orderTargetSlot_ = -1;
    QGraphicsSimpleTextItem *orderTargetLabel_ = nullptr;
    QGraphicsLineItem *combatTargetLine_ = nullptr;
    QGraphicsSimpleTextItem *additionalCombatLabel_ = nullptr;
    int additionalCombatSlot_ = -1;
    void refreshOccupantSelection();
    QMap<int, QGraphicsRectItem *> occupantBadges_;
    QMap<int, int> containingBuildings_;
    QVector<QGraphicsItem *> incomingOverlays_;
    QList<int> incomingSources_;
    bool updatingMap_ = false;
    void removeGhost();
    void makeGhost(const QPixmap &image, const QPointF &offset);
    double groundHeight(const QPointF &point) const;
    struct ObjectLocation
    {
        QPointF point;
        double elevation;
        int objectClass;
    };
    QMap<int, ObjectLocation> locations_;
    std::vector<QVector<quint8>> heights_;
    int maximumHeight_ = 0;
    QGraphicsPixmapItem *ghost_ = nullptr;
    QMap<int, QGraphicsPixmapItem *> groupGhosts_;
    QPixmap brushImage_;
    QPoint brushAnchor_;
    int brushClass_ = -1;
    bool pastingObjects_ = false;
    int draggingSlot_ = -1;
    bool dragging_ = false;
    QPoint dragStart_;
    QPointF grabOffset_;
    QPointF previewPoint_;
    QPointF previewPointerScene_;
    bool previewKnown_ = false;
    bool previewValid_ = true;
    QGraphicsScene scene_;
    struct TileVisual
    {
        int texture = -1;
        int road = -1;
        int height = -1;
        QGraphicsPixmapItem *terrainItem = nullptr;
        QGraphicsPixmapItem *foregroundItem = nullptr;
        QPixmap foregroundSource;
        QGraphicsPixmapItem *roadItem = nullptr;
    };
    std::vector<std::vector<TileVisual>> tiles_;
    assets::Sprites *renderedArt_ = nullptr;
    int renderedSeason_ = -1;
    bool renderedNight_ = false;
    QSize renderedSize_;
    QGraphicsItem *grid_ = nullptr;
    QMap<int, QGraphicsItem *> objects_;
    QMap<int, bb::MapObjectDisk> actorSnapshots_;
    QMap<int, QGraphicsPixmapItem *> occlusionGhosts_;
    QSet<int> occlusionEntities_;
    void refreshOcclusion();
    void updateOcclusionHighlights();
    QGraphicsPathItem *rotationHandle_ = nullptr;
    QGraphicsPathItem *orderHandle_ = nullptr;
    bool draggingOrder_ = false;
    int rotatingActor_ = -1;
    int rotationHeading_ = 0;
    int rotationStartHeading_ = 0;
    double rotationStartAngle_ = 0;
    void refreshRotationHandle();
    void showRotationHeading(int slot, int heading, bool exactSnapshot = false);
    void cancelActorRotation(bool restore = true);
    double rotationAngle(QPoint point) const;
    QTimer diseasePreviewTimer_;
    std::array<QPixmap, 6> diseaseFrames_;
    QPoint diseaseAnchor_;
    QSet<int> diseaseSlots_;
    quint8 diseasePreviewTick_ = 0;
    bool picking_ = false;
    std::function<QString(int)> objectPickValidator_;
    int pickHoveredSlot_ = -1;
    QLabel *pickHint_ = nullptr;
    void showPickHint(const QString &text);
    bool suppressPickContextMenu_ = false;
    void updateObjectPickHover(QPoint point);
    void clearObjectPickHover();
    void updateObjectHover(QPoint point);
    void clearObjectHover();
    int hoveredSlot_ = -1;
    bool tilePicking_ = false;
    int tilePickObject_ = -1;
    bool tilePickForceAttack_ = false;
    int objectAtPointer(QPoint point) const;
    bool tileInspecting_ = false;
    bool tileBrush_ = false;
    bool roadBrush_ = false;
    bool heightBrush_ = false;
    bool erasingTile_ = false;
    Qt::MouseButton strokeButton_ = Qt::NoButton;
    bool terrainSampling_ = false;
    QColor strokeColor_ = QColor("#69ed8a");
    int tileBrushRadius_ = 0;
    std::optional<QPoint> strokePreviewCenter_;
    bool strokeDrawing_ = false;
    QList<QPoint> strokeCells_;
    QSet<QPoint> strokeVisited_;
    std::optional<QPoint> strokeLastTile_;
    QGraphicsPathItem *strokePreview_ = nullptr;
    void clearTileStroke();
    void updateTileStroke(QPointF point, bool append);
    void appendTileLine(QPoint tile);
    QGraphicsPolygonItem *tilePreview_ = nullptr;
    void updateTilePreview(QPointF point, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
    void highlightTile(QPoint tile, QColor color);
    void clearTileHighlight();
    bool pickRelease_ = false;
    bool panning_ = false;
    Qt::MouseButton panButton_ = Qt::NoButton;
    bool pendingLeftPan_ = false;
    QPoint leftPanStart_;
    bool space_ = false;
    QPoint lastPan_;
    int objectCount_ = 0;
    int missingSprites_ = 0;
};
} // namespace bbmission
