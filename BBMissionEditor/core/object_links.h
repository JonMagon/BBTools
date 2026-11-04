#pragma once
#include "native_map.h"

namespace bbmission
{
struct ObjectLink
{
    QString role;
    std::optional<int> slot;
    bool present = false;
};
QList<ObjectLink> objectLinks(const NativeMap &map, int sourceSlot);
struct IncomingOrder
{
    int source;
    QString action;
    bool travelling;
};
QList<IncomingOrder> incomingOrders(const NativeMap &map, int targetSlot);
} // namespace bbmission
