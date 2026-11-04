#pragma once
#include <QtGlobal>
#include <algorithm>
#include <array>

namespace bbmission
{
// OnArrival's persistent held-item cases; potions and gold are consumed instead.
inline constexpr std::array<quint8, 11> heldArtifactClasses{159, 172, 174, 177, 178, 192,
                                                            193, 198, 200, 211, 212};
inline bool isHeldArtifactClass(int cls)
{
    return std::find(heldArtifactClasses.begin(), heldArtifactClasses.end(), cls) !=
           heldArtifactClasses.end();
}
} // namespace bbmission
