#pragma once
#include <QList>

namespace bbmission
{
class NativeMap;
// Reserves identities only in the returned plan. The map remains unchanged.
QList<int> availableObjectSlots(const NativeMap &map, int count);
} // namespace bbmission
