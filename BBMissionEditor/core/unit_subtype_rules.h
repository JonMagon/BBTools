#pragma once
#include <array>
#include <cstdint>

namespace bbmission
{
struct UnitSubtypeRule
{
    std::uint16_t health;
    std::uint8_t attackStyle, attackRange, vision, speed;
    bool standStillAllowed;
};

// SexTypes initialized by original InitGameTables (0x40d020).
inline constexpr std::array<UnitSubtypeRule, 34> unitSubtypeRules = {{
    {255, 0, 4, 7, 128, false},   // 0
    {148, 12, 4, 7, 128, true},   // 1
    {96, 12, 4, 7, 128, true},    // 2
    {180, 0, 10, 7, 128, true},   // 3
    {200, 0, 4, 7, 128, true},    // 4
    {160, 0, 4, 7, 128, true},    // 5
    {100, 0, 1, 7, 180, true},    // 6
    {180, 9, 2, 7, 128, true},    // 7
    {220, 8, 1, 7, 100, true},    // 8
    {190, 0, 6, 7, 80, true},     // 9
    {100, 0, 6, 7, 128, true},    // 10
    {80, 0, 4, 7, 40, true},      // 11
    {80, 0, 4, 7, 40, true},      // 12
    {30, 0, 4, 7, 160, true},     // 13
    {30, 0, 4, 7, 160, true},     // 14
    {200, 7, 6, 7, 40, false},    // 15
    {255, 20, 1, 7, 128, true},   // 16
    {100, 19, 6, 7, 80, false},   // 17
    {240, 21, 1, 7, 60, false},   // 18
    {255, 6, 10, 12, 128, true},  // 19
    {255, 0, 4, 7, 128, true},    // 20
    {255, 0, 4, 7, 128, true},    // 21
    {255, 7, 6, 7, 128, false},   // 22
    {100, 13, 1, 7, 200, false},  // 23
    {60, 14, 1, 7, 140, false},   // 24
    {60, 22, 1, 7, 180, false},   // 25
    {200, 23, 2, 12, 140, false}, // 26
    {300, 16, 1, 7, 140, false},  // 27
    {60, 14, 1, 7, 220, false},   // 28
    {160, 13, 1, 7, 200, false},  // 29
    {200, 17, 5, 7, 220, false},  // 30
    {200, 18, 20, 7, 0, false},   // 31
    {164, 0, 4, 7, 100, true},    // 32
    {148, 0, 4, 7, 100, true},    // 33
}};
} // namespace bbmission
