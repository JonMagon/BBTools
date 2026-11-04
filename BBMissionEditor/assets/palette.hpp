#pragma once
// Palettes from the BEASTS.EXE resources (RT_BITMAP: the DIB colour table) and the derived
// tables the game builds from them: night, player colour, lighting.
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace bbmission::assets
{

using Rgb = std::array<uint8_t, 3>;
using Palette = std::array<Rgb, 256>;
using Lut = std::array<uint8_t, 256>;

extern const char *const kSeasons[4]; // SPRING, SUMMER, AUTUMN, WINTER
extern const int kTeamBase[5];        // first index of the 7-colour ramp for player colour 0..4
constexpr int kAnimFirst = 80;        // the ten entries Gfx::AnimatePalette rotates
constexpr int kAnimCount = 10;

// {(SPRING|SUMMER|AUTUMN|WINTER|PALETTE|...) -> 256 RGB} from the RT_BITMAP colour tables.
std::map<std::string, Palette> loadPalettes(const std::string &exePath);

// Index -> palette index: blue monochrome of the colour brightness; the animated entries are kept.
// Built from the 'PALETTE' resource, not from the season palette.
Lut nightLut(const Palette &rgb);

// Identity except the 7-entry ramp at index 121, moved to the ramp of `playerColor`.
Lut teamRemap(int playerColor);

// ReloadForLighting: preserves the transparent key and avoids mapping any pixel onto it.
// With no key the native code still pins index 0.
Lut lightingLut(const Lut &table, std::optional<int> transparentKey);

// Gfx::BuildShadeTable: subtract 32, then the nearest non-animated base-palette entry.
Lut shadeLut(const Palette &rgb);

} // namespace bbmission::assets
