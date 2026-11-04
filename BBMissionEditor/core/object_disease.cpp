#include "object_disease.h"
#include <stdexcept>
namespace bbmission
{
bool objectDiseaseApplies(const bb::MapObjectDisk &object)
{
    return object.objectClass == 103 || object.objectClass == 58 || object.objectClass == 110 ||
           object.objectClass == 111;
}
void changeObjectDisease(bb::MapObjectDisk &object, int disease)
{
    if (!qFromLittleEndian(object.inUse) || !objectDiseaseApplies(object))
        throw std::runtime_error(
            "Disease editing requires an existing villager, livestock or corpse");
    if (disease == object.disease)
        return; // Do not replace an unusual saved value merely by inspecting it.
    if (disease < 0 || disease > int(DiseaseId::Plague))
        throw std::runtime_error("Select None, Flu, Lurgititis or Plague");
    // Native RandomEvents/SlowTick/curse effects assign this field directly;
    // symptoms are handled on later SlowTick calls, without an activity change.
    object.disease = quint8(disease);
}
} // namespace bbmission
