#pragma once
#include "format.h"

namespace bbmission
{
// loadmission415ed0: before109, mushrooms and corpses store the Draw selector
// in sex, then load it into state_id and clear sex. Keep saved bytes lossless.
inline bool legacyAppearanceState(const bb::MapObjectDisk &object, int version)
{
    return version < 109 && (object.objectClass == 58 || object.objectClass == 83);
}
inline quint8 loadedAppearanceState(const bb::MapObjectDisk &object, int version)
{
    return legacyAppearanceState(object, version) ? object.unitType : object.state;
}
inline void setSavedAppearanceState(bb::MapObjectDisk &object, int version, quint8 state)
{
    if (legacyAppearanceState(object, version))
        object.unitType = state;
    else
        object.state = state;
}
} // namespace bbmission
