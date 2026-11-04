#include "corpse_appearance.h"
#include <stdexcept>

namespace bbmission
{
QString corpseAppearanceEditError(const bb::MapObjectDisk &object)
{
    if (!qFromLittleEndian(object.inUse) || object.objectClass != 58)
        return "Select a live corpse record";
    // CleanupActivity454de0 has side effects for these activity numbers, even
    // on a malformed/nonstandard corpse. Do not silently discard that work.
    if (object.activity == 6 || object.activity == 7 || object.activity == 9 ||
        object.activity == 10 || object.activity == 11)
        return "This saved corpse has a work/movement activity requiring separate cleanup";
    return {};
}
void changeCorpseAppearance(bb::MapObjectDisk &object, int appearance)
{
    if (appearance < 0 || appearance >= int(corpseAppearances.size()))
        throw std::runtime_error("Choose a corpse appearance from the list");
    const auto error = corpseAppearanceEditError(object);
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    const auto &chosen = corpseAppearances[size_t(appearance)];
    // SetActivity454ed0 preserves frame/timer. State is the Draw selector;
    // unitType, disease, references and transport state remain untouched.
    object.activity = chosen.activity;
    object.state = chosen.state;
}
} // namespace bbmission
