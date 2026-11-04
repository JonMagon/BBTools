#pragma once
#include "object_copy_plan.h"

namespace bbmission
{
// Prepared records, not a native map ready for Save: footprint/reservation
// validation, native draw-list insertion and relationship decisions are still
// required before these records can be committed to a destination document.
struct ObjectPasteRecords
{
    ObjectCopyPlan copy;
    std::shared_ptr<const NativeMap> destination;
    QPoint tileDelta;
    QMap<int, int> slotMapping;
    QMap<int, MapObject> records;
    QList<ObjectCopyLink> externalLinks;
};

ObjectPasteRecords prepareObjectPasteRecords(const ObjectCopyPlan &copy,
                                             const NativeMap &destination, QPoint tileDelta);
} // namespace bbmission
