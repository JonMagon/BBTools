#pragma once
#include "format.h"

namespace bbmission
{
struct ObjectCountdownSpec
{
    quint8 objectClass;
    const char *title;
    const char *description;
    int maximum;
    int minimum = 1;
};
const ObjectCountdownSpec *objectCountdownSpec(quint8 objectClass);
int objectCountdownRemaining(const bb::MapObjectDisk &object);
QString objectCountdownEditError(const bb::MapObjectDisk &object);
void changeObjectCountdown(bb::MapObjectDisk &object, int updates);
} // namespace bbmission
