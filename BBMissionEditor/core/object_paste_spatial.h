#pragma once
#include "object_paste_records.h"

namespace bbmission
{
struct ObjectPasteConflict
{
    int sourceSlot;
    QPoint tile;
    QString reason;
};
// Destination validation only: no footprints, terrain or reservations are
// written. A clear result does not commit the prepared records or resolve links.
QList<ObjectPasteConflict> objectPasteConflicts(const ObjectPasteRecords &prepared);
struct ObjectPasteUnitClaim
{
    QPoint tile;
    bool standing = false;
    quint8 reservations = 0;
};
// These are only mobile-unit claims; building/collision claims and object
// insertion must be applied in the same enclosing paste transaction.
QList<ObjectPasteUnitClaim> prepareObjectPasteUnitClaims(const ObjectPasteRecords &prepared);
void applyObjectPasteUnitClaims(NativeMap &map, const QList<ObjectPasteUnitClaim> &claims);
struct ObjectPasteColliderClaim
{
    QPoint tile;
    int count = 0;
};
QList<ObjectPasteColliderClaim>
prepareObjectPasteColliderClaims(const ObjectPasteRecords &prepared);
void applyObjectPasteColliderClaims(NativeMap &map, const QList<ObjectPasteColliderClaim> &claims);
struct ObjectPasteGroundClaim
{
    QPoint tile;
    quint32 flags = 0;
    bool road = false;
    int texture = -1; // Only building-yard cells; -1 preserves destination terrain.
};
QList<ObjectPasteGroundClaim> prepareObjectPasteGroundClaims(const ObjectPasteRecords &prepared);
} // namespace bbmission
