#include "lookout_direction.h"
#include <stdexcept>

namespace bbmission
{
QString lookoutDirectionError(const bb::MapObjectDisk &object, LookoutDirectionEdit edit)
{
    if (object.objectClass != 221 || !qFromLittleEndian(object.inUse))
        return "Choose an existing lookout post";
    if (qFromLittleEndian(object.health) <= 0 || (qFromLittleEndian(object.flags) & 0x1000))
        return "Choose a living lookout post that is not awaiting deletion";
    // Update turns by four without snapping. An off-step legacy heading can
    // oscillate forever around a cardinal target. Facing explicitly settles it.
    if (edit == LookoutDirectionEdit::TurnTarget && (object.heading & 3))
        return "Choose Facing first to align this saved direction with the post's turn steps";
    return {};
}
void changeLookoutDirection(bb::MapObjectDisk &object, int heading, LookoutDirectionEdit edit)
{
    const auto error = lookoutDirectionError(object, edit);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (heading < 0 || heading > 192 || (heading % 64))
        throw std::runtime_error("Choose one of the lookout post's four directions");
    if (edit == LookoutDirectionEdit::Facing)
    {
        if (object.heading == heading && object.generatorMaximum == heading)
            return; // Keep an unchanged legacy pose intact.
        object.heading = quint8(heading);
        object.generatorMaximum = quint8(heading);
        object.frame = quint8(heading / 32);
    }
    else
    {
        // Native UpdateAI changes gen_max without changing the current pose.
        // The next Update advances heading and selects the turning frame.
        object.generatorMaximum = quint8(heading);
    }
}
} // namespace bbmission
