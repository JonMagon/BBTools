#pragma once
#include "format.h"

namespace bbmission
{
enum class DiseaseId : quint8
{
    None = 0,
    Flu = 1,
    Lurgititis = 2,
    Plague = 3
};
struct DiseaseChoice
{
    DiseaseId id;
    const char *label;
};
inline constexpr std::array<DiseaseChoice, 4> diseaseChoices{{{DiseaseId::None, "None"},
                                                              {DiseaseId::Flu, "Flu"},
                                                              {DiseaseId::Lurgititis, "Lurgititis"},
                                                              {DiseaseId::Plague, "Plague"}}};
bool objectDiseaseApplies(const bb::MapObjectDisk &object);
void changeObjectDisease(bb::MapObjectDisk &object, int disease);
} // namespace bbmission
