#pragma once
#include <array>
#include <cstdint>

namespace bbmission
{
struct SpatialRule
{
    bool building;
    bool bridge;
    bool blocksTile;
    std::uint8_t finishedClass;
    std::uint64_t collisionCells;
    bool collisionEnabled;
    std::array<std::uint64_t, 2> footprintCells;
    int spawnX;
    int spawnY;
    int stepX;
    int stepY;
    // Exterior approach point used by GoToObject(target, false).
    int doorX;
    int doorY;
};

// ObjectManager::CreateAtTile (0x42e4e0) places these sprite anchors at
// the integer tile origin; other classes use its half-tile center.
constexpr bool usesTileCornerAnchor(std::uint8_t objectClass)
{
    return objectClass == 78 || objectClass == 111 || objectClass == 114 || objectClass == 115 ||
           objectClass == 217 || objectClass == 229;
}

// The point flags set by MarkFootprint (0x448490), independently of collision.
constexpr bool hasOccupiedFootprint(std::uint8_t objectClass)
{
    return objectClass == 49 || objectClass == 57 || objectClass == 78 || objectClass == 111;
}

// Only classes whose relocation has been checked against native footprint logic.
constexpr bool supportsBuildingRelocation(std::uint8_t objectClass)
{
    switch (objectClass)
    {
    case 1:   // Church
    case 2:   // Peasant hut
    case 47:  // Well
    case 51:  // Farm
    case 53:  // Bakery
    case 54:  // Brewery
    case 66:  // Town hall
    case 69:  // Builders guild
    case 73:  // Legacy chapel (Init creates an entrance)
    case 75:  // Tower
    case 86:  // Wizards guild
    case 113: // Peasant hut site
    case 117: // Bakery site
    case 118: // Well site
    case 119: // Farm site
    case 122: // Stone wall site
    case 123: // Builders guild site
    case 124: // Brewery site
    case 126: // Town hall site
    case 127: // Church site
    case 128: // Bolt trap site
    case 130: // Fence site
    case 135: // Legacy castle (Init creates an entrance)
    case 136: // Cabin
    case 137: // Cabin site
    case 138: // Execution block
    case 145: // Archers guild
    case 146: // Archers guild site
    case 150: // Minstrels guild
    case 151: // Minstrels guild site
    case 152: // Knights guild
    case 153: // Knights guild site
    case 154: // Prison
    case 155: // Prison site
    case 157: // Stables
    case 158: // Stables site
    case 162: // Teleport temple
    case 166: // Trebuchet construction site
    case 170: // Gate site
    case 175: // Wizards guild site
    case 207: // Footmans guild
    case 208: // Footmans guild site
    case 221: // Lookout post
    case 225: // Lookout post site
        return true;
    default:
        return false;
    }
}

// These Init branches mark the footprint but do not create a doorway.
constexpr bool hasBuildingEntrance(std::uint8_t objectClass)
{
    switch (objectClass)
    {
    case 75:
    case 122:
    case 128:
    case 130:
    case 138:
    case 162:
    case 166:
    case 170:
    case 221:
    case 225:
        return false;
    default:
        return true;
    }
}

extern const std::array<SpatialRule, 256> spatialRules;
extern const std::array<std::uint32_t, 256> terrainFlags;
} // namespace bbmission
