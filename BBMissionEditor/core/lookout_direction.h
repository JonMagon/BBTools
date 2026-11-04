#pragma once
#include "format.h"

namespace bbmission
{
enum class LookoutDirectionEdit
{
    Facing,
    TurnTarget
};
QString lookoutDirectionError(const bb::MapObjectDisk &object, LookoutDirectionEdit edit);
void changeLookoutDirection(bb::MapObjectDisk &object, int heading, LookoutDirectionEdit edit);
} // namespace bbmission
