#pragma once
#include "native_map.h"
#include "object_references.h"
#include <memory>

namespace bbmission
{
inline constexpr auto ObjectCopyMimeType = "application/x-bbmissioneditor-objects";
struct ObjectCopyLink
{
    int sourceSlot;
    int targetSlot;
    ObjectLinkKind kind;
    bool internal;
    bool operator==(const ObjectCopyLink &) const = default;
};

// Immutable source state: later edits, Undo or replacing the open mission must
// not change what was copied. External relationships are recorded explicitly;
// this plan does not silently clear or attach them to the destination mission.
struct ObjectCopyPlan
{
    std::shared_ptr<const NativeMap> source;
    QList<int> selected;
    QList<int> members;
    QMap<int, int> structuralParents;
    QList<ObjectCopyLink> links;
    QPoint anchorTile;

    QPoint translatedTile(int slot, QPoint delta, QSize destinationSize) const;
    QPoint translatedPosition(int slot, QPoint delta, QSize destinationSize) const;
};

ObjectCopyPlan planObjectCopy(const NativeMap &source, const QList<int> &selection);
// Explicit opt-in: include outgoing referenced objects and their structural
// families. Incoming-only references do not pull unrelated actors into the copy.
ObjectCopyPlan includeReferencedObjects(const ObjectCopyPlan &copy);
QByteArray encodeObjectCopyPlan(const ObjectCopyPlan &plan);
ObjectCopyPlan decodeObjectCopyPlan(const QByteArray &bytes);
} // namespace bbmission
