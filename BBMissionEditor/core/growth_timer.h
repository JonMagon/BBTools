#pragma once
#include "format.h"

namespace bbmission
{
int growthTargetClass(quint8 objectClass);
int growthUpdatesRemaining(const bb::MapObjectDisk &object);
QString growthTimerEditError(const bb::MapObjectDisk &object);
void changeGrowthTimer(bb::MapObjectDisk &object, int updates);
} // namespace bbmission
