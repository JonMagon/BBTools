#pragma once

namespace bbmission
{
// Normal authoring pairs used by the original campaign. SetSex itself is more
// permissive and does not change class, so existing files may contain other pairs.
inline constexpr int unitClassForSubtype(int subtype)
{
    if (subtype < 1 || subtype > 33)
        return 0;
    return subtype == 18 || (subtype >= 23 && subtype <= 31) ? 104 : 103;
}
inline constexpr bool isPlacementSubtype(int objectClass, int subtype)
{
    return (objectClass == 103 || objectClass == 104) && subtype != 26 &&
           unitClassForSubtype(subtype) == objectClass;
}
} // namespace bbmission
