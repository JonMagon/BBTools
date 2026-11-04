#pragma once
#include "format.h"

namespace bbmission
{
struct ResidentName
{
    QString firstName;
    QString surname;
};
bool residentNameApplies(const bb::MapObjectDisk &object);
ResidentName residentName(const bb::MapObjectDisk &object);
QString residentDisplayName(const bb::MapObjectDisk &object);
void changeResidentName(bb::MapObjectDisk &object, const ResidentName &name);
} // namespace bbmission
