#include "growth_timer.h"
#include <stdexcept>

namespace bbmission
{
int growthTargetClass(quint8 objectClass)
{
    switch (objectClass)
    {
    case 95:
        return 111;
    case 96:
        return 110;
    case 134:
        return 6;
    default:
        return -1;
    }
}
int growthUpdatesRemaining(const bb::MapObjectDisk &object)
{
    if (growthTargetClass(object.objectClass) < 0)
        throw std::runtime_error("Select a chick, newborn calf or young tree");
    // SlowTick decrements before checking zero; saved0 wraps to255.
    return object.timer ? object.timer : 256;
}
QString growthTimerEditError(const bb::MapObjectDisk &object)
{
    if (!qFromLittleEndian(object.inUse) || growthTargetClass(object.objectClass) < 0)
        return "Select a live chick, newborn calf or young tree";
    return {};
}
void changeGrowthTimer(bb::MapObjectDisk &object, int updates)
{
    const auto error = growthTimerEditError(object);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (updates < 1 || updates > 256)
        throw std::runtime_error("Growth countdown must be between 1 and 256 slow updates");
    if (updates == growthUpdatesRemaining(object))
        return; // Preserve unusual saved birth poses on unchanged input.
    object.timer = updates == 256 ? 0 : quint8(updates);
    // Native chick/calf SlowTick switches to frame1 on reaching timer3. Author
    // the normal pose for the selected point in that growth sequence.
    if (object.objectClass == 95 || object.objectClass == 96)
        object.frame = updates <= 3 ? 1 : 0;
}
} // namespace bbmission
