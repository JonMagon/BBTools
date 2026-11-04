#include "object_countdown.h"
#include <stdexcept>

namespace bbmission
{
const ObjectCountdownSpec *objectCountdownSpec(quint8 objectClass)
{
    static const ObjectCountdownSpec specs[]{
        {81, "Turret reload",
         "Object updates until the turret can fire again. Zero means ready. Completing "
         "a reload resets the firing frame; it does not fire a rock. A saved destination is "
         "retained and may start aiming on the next update.",
         255, 0},
        {55, "Impact remains",
         "Remaining object updates before the impacted stone disappears. Available only after "
         "impact. Editing this countdown does not repeat impact damage or change the flight phase.",
         256},
        {56, "Impact remains",
         "Remaining object updates before the impacted fireball disappears. Available only after "
         "impact. Editing this countdown does not repeat damage or create another explosion.",
         256},
        {26, "Grounded lifetime",
         "Remaining object updates while touching the ground before removal. The counter pauses "
         "in the air. These are object updates, not seconds or slow updates. Animation phase and "
         "facing remain unchanged.",
         256},
        {28, "Animation switch",
         "Remaining object updates before the animation target switches between start and end. "
         "The original then repeats with 255 updates between switches. Editing the countdown "
         "preserves the current target and frame.",
         255},
        {194, "Detection marker lifetime",
         "Remaining object updates before this Detect traps marker disappears. This changes the "
         "marker's lifetime, not the underlying trap.",
         256},
        {227, "Food spell effect lifetime",
         "Remaining object updates before this food-spell effect disappears. These are object "
         "updates, not seconds or slow updates.",
         256},
        {221, "Alarm",
         "Remaining object updates of the lookout post's ringing bell. Zero means off. Enemy "
         "detection starts 128 updates and can ring the bell again. This changes the saved initial "
         "alarm, not whether the post detects enemies.",
         255, 0}};
    for (const auto &spec : specs)
        if (spec.objectClass == objectClass)
            return &spec;
    return nullptr;
}
int objectCountdownRemaining(const bb::MapObjectDisk &object)
{
    if (!objectCountdownSpec(object.objectClass))
        throw std::runtime_error("This object has no supported update countdown");
    if ((object.objectClass == 55 || object.objectClass == 56) && object.activity != 91)
        throw std::runtime_error("Impact lifetime is available only after the projectile has hit");
    // Probe checks zero before decrementing; timer0 expires on the next
    // grounded Update. The legacy animation replaces timer0 with255 first.
    if (object.objectClass == 221 || object.objectClass == 81)
        return object.timer;
    if (object.objectClass == 55 || object.objectClass == 56 || object.objectClass == 194 ||
        object.objectClass == 227)
        return object.timer ? object.timer : 256;
    return object.objectClass == 26 ? int(object.timer) + 1 : (object.timer ? object.timer : 255);
}
QString objectCountdownEditError(const bb::MapObjectDisk &object)
{
    if (!qFromLittleEndian(object.inUse) || !objectCountdownSpec(object.objectClass))
        return "Choose an existing object with a supported update countdown";
    if (qFromLittleEndian(object.flags) & 0x1000)
        return "An object already awaiting deletion cannot restart its countdown";
    if (object.objectClass == 81)
    {
        if ((qFromLittleEndian(object.flags) & 0x1000000) || object.insideBuildingPointer)
            return "A carried or contained turret cannot reload";
        if (object.activity)
            return "Finish or clear the saved firing phase before editing turret reload";
    }
    if ((object.objectClass == 55 || object.objectClass == 56) && object.activity != 91)
        return "Impact lifetime is available only after the projectile has hit";
    return {};
}
void changeObjectCountdown(bb::MapObjectDisk &object, int updates)
{
    const auto error = objectCountdownEditError(object);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    const auto spec = objectCountdownSpec(object.objectClass);
    if (updates < spec->minimum || updates > spec->maximum)
        throw std::runtime_error("Countdown is outside the supported range");
    if (updates == objectCountdownRemaining(object))
        return; // Preserve timer0's native alias and unrelated animation state.
    // Native turret Update's 1 -> 0 branch resets the firing frame. Complete
    // that transition without advancing heading, aiming or creating a rock.
    if (object.objectClass == 81 && !updates)
        object.frame = 0;
    // Detection/food effects decrement before testing zero, so raw0 means256.
    object.timer = object.objectClass == 26 ? quint8(updates - 1) : quint8(updates % 256);
}
} // namespace bbmission
