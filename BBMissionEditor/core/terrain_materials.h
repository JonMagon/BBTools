#pragma once
#include <array>
#include <cstdint>

namespace bbmission
{
struct TerrainMaterial
{
    int texture;
    const char *name;
    int variants;
    int edgeFirst = -1;
};

// MapObject::Init's terrain brushes call PaintTextureCircle with these bases.
// SetTileTexture selects visual variants within each listed family.
inline constexpr std::array<TerrainMaterial, 8> terrainMaterials{{
    {0, "Grass", 6},
    {53, "Light grass", 6, 81},
    {6, "Water", 2, 11},
    {131, "Mud", 1, 115},
    {227, "Rock", 5, 98},
    {79, "Sand", 1, 63},
    {225, "Forest", 2, 234},
    {200, "Green forest", 2, 202},
}};

inline constexpr const TerrainMaterial *terrainMaterial(int texture)
{
    for (const auto &material : terrainMaterials)
        if (material.texture == texture)
            return &material;
    return nullptr;
}
// Edge ranges match the seven BlendTileEdgesFor groups in terrain_paint.cpp.
inline constexpr const TerrainMaterial *terrainMaterialForTexture(int texture)
{
    for (const auto &material : terrainMaterials)
        if ((texture >= material.texture && texture < material.texture + material.variants) ||
            (material.edgeFirst >= 0 && texture >= material.edgeFirst &&
             texture < material.edgeFirst + 16))
            return &material;
    return nullptr;
}
inline constexpr bool isKnownTerrainSurface(int texture, std::uint32_t flags)
{
    return (flags & (4 | 8)) || (texture >= 98 && texture <= 113) ||
           (texture >= 200 && texture <= 217) || (texture >= 225 && texture <= 231) ||
           (texture >= 234 && texture <= 250);
}
} // namespace bbmission
