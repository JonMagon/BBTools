#pragma once
#include "format.h"
#include "unit_classes.h"

namespace bbmission
{
inline QString actorHeadingError(const bb::MapObjectDisk &object)
{
    if ((object.objectClass != 103 && object.objectClass != 104) ||
        unitClassForSubtype(object.unitType) != object.objectClass ||
        !qFromLittleEndian(object.inUse))
        return "Choose an existing resident or creature";
    if (object.activity || qFromLittleEndian(object.health) <= 0 ||
        (qFromLittleEndian(object.flags) & 0x1001000))
        return "Rotate a living resident or creature in a walking or idle pose";
    return {};
}
inline void applyActorHeading(bb::MapObjectDisk &object, quint8 heading)
{
    object.heading = heading;
    // Native UpdateAI444150 randomizes idle resident state_id across12 poses;
    // it is not an angle. Rotation must preserve pose/animation state.
}
} // namespace bbmission
