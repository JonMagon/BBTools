#include "spatial_rules.h"

namespace bbmission
{
// Mechanical properties and footprint geometry recovered from InitGameTables
// (0x40d020). These rules do not depend on remake data at runtime.
const std::array<SpatialRule, 256> spatialRules = {{
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 0
    {true,
     false,
     false,
     0,
     0x1D3A7C00000ULL,
     true,
     {0xFC1F800000000000ULL, 0x3F07E0ULL},
     -1,
     1,
     -1,
     2,
     -1,
     3}, // 1
    {true,
     false,
     false,
     0,
     0x50A1C00000ULL,
     true,
     {0x1C00000000000000ULL, 0x700E0ULL},
     -1,
     1,
     -1,
     2,
     -1,
     3},                                                                               // 2
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 3
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 4
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},  // 5
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},  // 6
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 7
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 8
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 9
    {false, false, false, 0, 0xC1800000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 10
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 11
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 12
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 13
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 14
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 15
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},  // 16
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 17
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 18
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 19
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 20
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 21
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 22
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 23
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},  // 24
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 25
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 26
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 27
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 28
    {false,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                                       // 29
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 30
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 31
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 32
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},          // 33
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 34
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 35
    {false, false, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 36
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 37
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 38
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},          // 39
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 40
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 41
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 42
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 43
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 44
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 45
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 46
    {true,
     false,
     false,
     0,
     0x50A1C00000ULL,
     true,
     {0x1C00000000000000ULL, 0x700E0ULL},
     -1,
     1,
     -1,
     2,
     -1,
     3},                                                                              // 47
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 48
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 49
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 50
    {true,
     false,
     false,
     0,
     0x50A1C00000ULL,
     true,
     {0x3E07C00000000000ULL, 0x7C0F81F0ULL},
     -1,
     2,
     -1,
     3,
     -1,
     4},                                                                         // 51
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 52
    {true,
     false,
     false,
     0,
     0xE1C0870000ULL,
     true,
     {0x3807000000000000ULL, 0xE01C0ULL},
     0,
     0,
     1,
     0,
     2,
     0}, // 53
    {true,
     false,
     false,
     0,
     0xF1E0C78000ULL,
     true,
     {0x3C07800000000000ULL, 0x780F01E0ULL},
     0,
     0,
     1,
     0,
     2,
     0},                                                                                       // 54
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 55
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 56
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 57
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 58
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 59
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},          // 60
    {false, false, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 61
    {false, false, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 62
    {false, false, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 63
    {false, false, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 64
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 65
    {true,
     false,
     false,
     0,
     0x50A1C00000ULL,
     true,
     {0x3E07C00000000000ULL, 0x7C0F81F0ULL},
     -1,
     2,
     -1,
     3,
     -1,
     4}, // 66
    {false,
     false,
     false,
     0,
     0x83820000ULL,
     true,
     {0x3802000000000000ULL, 0x80ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                         // 67
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 68
    {true,
     false,
     false,
     0,
     0x1C0870000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     1,
     0,
     2,
     0}, // 69
    {false,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                                      // 70
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},              // 71
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},              // 72
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},              // 73
    {false, true, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 74
    {true,
     false,
     false,
     0,
     0x1C3870000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 75
    {false,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                                       // 76
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 77
    {false, false, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 78
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},          // 79
    {false,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 80
    {false,
     false,
     false,
     0,
     0xC1800000ULL,
     true,
     {0x1800000000000000ULL, 0xC0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                                       // 81
    {false, false, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 82
    {false, false, false, 0, 0x0ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},                // 83
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 84
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 85
    {true,
     false,
     false,
     0,
     0x50A1C00000ULL,
     true,
     {0x1C00000000000000ULL, 0x700E0ULL},
     -1,
     1,
     -1,
     2,
     -1,
     3},                                                                                 // 86
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},    // 87
    {false, false, false, 0, 0xC1800000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},   // 88
    {false, false, false, 0, 0x70E1C00000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 89
    {false, false, false, 0, 0x70E1C00000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 90
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},         // 91
    {false,
     false,
     false,
     0,
     0x0ULL,
     false,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                                       // 92
    {false, false, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 93
    {false, false, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 94
    {false, false, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 95
    {false, false, false, 0, 0x0ULL, true, {0x1000000000000000ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 96
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},               // 97
    {false,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                                 // 98
    {false, false, false, 0, 0x70E1C00000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 99
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},    // 100
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},         // 101
    {false, false, false, 0, 0x0ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},          // 102
    {false, false, true, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},          // 103
    {false, false, true, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},          // 104
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},         // 105
    {false, false, false, 0, 0x0ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},          // 106
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},         // 107
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},         // 108
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},         // 109
    {false, false, true, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},          // 110
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                         // 111
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 112
    {false,
     false,
     false,
     2,
     0x50A1C00000ULL,
     true,
     {0x1C00000000000000ULL, 0x700E0ULL},
     -1,
     1,
     -1,
     2,
     -1,
     3},                                                                         // 113
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 114
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 115
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 116
    {false,
     false,
     false,
     53,
     0xE1C0870000ULL,
     true,
     {0x3807000000000000ULL, 0xE01C0ULL},
     0,
     0,
     1,
     0,
     2,
     0}, // 117
    {false,
     false,
     false,
     47,
     0x50A1C00000ULL,
     false,
     {0x1C00000000000000ULL, 0x700E0ULL},
     -1,
     1,
     -1,
     2,
     -1,
     3}, // 118
    {false,
     false,
     false,
     51,
     0x50A1C00000ULL,
     true,
     {0x3E07C00000000000ULL, 0x7C0F81F0ULL},
     -1,
     2,
     -1,
     3,
     -1,
     4},                                                                         // 119
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 120
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 121
    {false,
     false,
     false,
     29,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 122
    {false,
     false,
     false,
     69,
     0x1C0870000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     1,
     0,
     2,
     0}, // 123
    {false,
     false,
     false,
     54,
     0xF1E0C78000ULL,
     true,
     {0x3C07800000000000ULL, 0x780F01E0ULL},
     0,
     0,
     1,
     0,
     2,
     0},                                                                         // 124
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 125
    {false,
     false,
     false,
     66,
     0x50A1C00000ULL,
     true,
     {0x3E07C00000000000ULL, 0x7C0F81F0ULL},
     -1,
     2,
     -1,
     3,
     -1,
     4}, // 126
    {false,
     false,
     false,
     1,
     0x1D3A7C00000ULL,
     true,
     {0xFC1F800000000000ULL, 0x3F07E0ULL},
     -1,
     1,
     -1,
     2,
     -1,
     3}, // 127
    {false,
     false,
     false,
     70,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 128
    {false,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 129
    {false,
     false,
     false,
     129,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                              // 130
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 131
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 132
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 133
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                         // 134
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 135
    {true,
     false,
     false,
     0,
     0x50A1C00000ULL,
     true,
     {0x3E07C00000000000ULL, 0x7C0F81F0ULL},
     -1,
     2,
     -1,
     3,
     -1,
     4}, // 136
    {false,
     false,
     false,
     136,
     0x50A1C00000ULL,
     true,
     {0x3E07C00000000000ULL, 0x7C0F81F0ULL},
     -1,
     2,
     -1,
     3,
     -1,
     4}, // 137
    {true,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                              // 138
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 139
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 140
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 141
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 142
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 143
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 144
    {true,
     false,
     false,
     0,
     0x142870000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     0,
     1,
     0,
     2}, // 145
    {false,
     false,
     false,
     145,
     0x142870000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     0,
     1,
     0,
     2},                                                                         // 146
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 147
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 148
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 149
    {true,
     false,
     false,
     0,
     0x70A1400000ULL,
     true,
     {0x1C00000000000000ULL, 0x700E0ULL},
     -1,
     1,
     -1,
     0,
     -1,
     -1}, // 150
    {false,
     false,
     false,
     150,
     0x70A1400000ULL,
     true,
     {0x1C00000000000000ULL, 0x700E0ULL},
     -1,
     1,
     -1,
     0,
     -1,
     -1}, // 151
    {true,
     false,
     false,
     0,
     0x1B366CF8000ULL,
     true,
     {0x7C0F800000000000ULL, 0x1B03E0ULL},
     0,
     0,
     0,
     1,
     0,
     2}, // 152
    {false,
     false,
     false,
     152,
     0x1B366CF8000ULL,
     true,
     {0x7C0F800000000000ULL, 0x1B03E0ULL},
     0,
     0,
     0,
     1,
     0,
     2}, // 153
    {true,
     false,
     false,
     0,
     0x142870000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     0,
     1,
     0,
     2}, // 154
    {false,
     false,
     false,
     154,
     0x142870000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     0,
     1,
     0,
     2},                                                                         // 155
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 156
    {true,
     false,
     false,
     0,
     0x1C0870000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     1,
     0,
     2,
     0}, // 157
    {false,
     false,
     false,
     157,
     0x1C0870000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     1,
     0,
     2,
     0}, // 158
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 159
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 160
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 161
    {true,
     false,
     false,
     0,
     0xC207000000ULL,
     true,
     {0x7000000000000000ULL, 0x1C0380ULL},
     1,
     1,
     0,
     0,
     2,
     2},                                                                              // 162
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 163
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 164
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 165
    {false,
     false,
     false,
     104,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                         // 166
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 167
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 168
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 169
    {false,
     false,
     false,
     169,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 170
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 171
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 172
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 173
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 174
    {false,
     false,
     false,
     86,
     0x50A1C00000ULL,
     true,
     {0x1C00000000000000ULL, 0x700E0ULL},
     -1,
     1,
     -1,
     2,
     -1,
     3}, // 175
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 176
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 177
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                              // 178
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 179
    {false,
     false,
     false,
     0,
     0x0ULL,
     false,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 180
    {false,
     false,
     false,
     0,
     0x0ULL,
     false,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 181
    {false,
     false,
     false,
     0,
     0x0ULL,
     false,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 182
    {false,
     false,
     false,
     0,
     0x0ULL,
     false,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 183
    {false,
     false,
     false,
     0,
     0x0ULL,
     false,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 184
    {false,
     false,
     false,
     0,
     0x0ULL,
     false,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 185
    {false,
     false,
     false,
     0,
     0x0ULL,
     false,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                         // 186
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 187
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 188
    {false,
     false,
     false,
     0,
     0x0ULL,
     false,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                              // 189
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 190
    {false,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 191
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 192
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                         // 193
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 194
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 195
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 196
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 197
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 198
    {false,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 199
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                         // 200
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 201
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 202
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 203
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 204
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 205
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 206
    {true,
     false,
     false,
     0,
     0x50A1C00000ULL,
     true,
     {0x1C00000000000000ULL, 0x700E0ULL},
     -1,
     1,
     -1,
     2,
     -1,
     3}, // 207
    {false,
     false,
     false,
     207,
     0x50A1C00000ULL,
     true,
     {0x1C00000000000000ULL, 0x700E0ULL},
     -1,
     1,
     -1,
     2,
     -1,
     3},                                                                         // 208
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 209
    {false,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 210
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 211
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                              // 212
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 213
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 214
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 215
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 216
    {false, false, false, 0, 0x0ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},       // 217
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 218
    {false,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 219
    {false,
     false,
     false,
     0,
     0x1000000ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0}, // 220
    {true,
     false,
     false,
     0,
     0x1C3870000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     0,
     1,
     0,
     2},                                                                         // 221
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 222
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 223
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 224
    {false,
     false,
     false,
     221,
     0x1C3870000ULL,
     true,
     {0x3807000000000000ULL, 0x1C0ULL},
     0,
     0,
     0,
     1,
     0,
     2}, // 225
    {false,
     false,
     false,
     0,
     0x0ULL,
     true,
     {0x1000000000000000ULL, 0x0ULL},
     0,
     0,
     0,
     0,
     0,
     0},                                                                              // 226
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 227
    {false, false, false, 0, 0x1000000ULL, true, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0}, // 228
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 229
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 230
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 231
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 232
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 233
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 234
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 235
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 236
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 237
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 238
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 239
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 240
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 241
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 242
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 243
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 244
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 245
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 246
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 247
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 248
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 249
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 250
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 251
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 252
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 253
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 254
    {false, false, false, 0, 0x0ULL, false, {0x0ULL, 0x0ULL}, 0, 0, 0, 0, 0, 0},      // 255
}};

const std::array<std::uint32_t, 256> terrainFlags = {
    0x20004u,  0x20004u,  0x20004u,  0x20004u,  0x20004u,  0x20004u,  0xC0608u,  0xC0608u,
    0x20004u,  0x20004u,  0x8u,      0xC0008u,  0xC0008u,  0xC0008u,  0xC0008u,  0xC0008u,
    0xC0008u,  0xC0008u,  0xC0008u,  0xC0008u,  0xC0008u,  0xC0008u,  0xC0008u,  0xC0008u,
    0xC0008u,  0xC0008u,  0xC0008u,  0x0u,      0x0u,      0x0u,      0x0u,      0x0u,
    0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x104u,
    0x104u,    0x104u,    0x4u,      0x104u,    0x104u,    0x4u,      0x4u,      0x4u,
    0x4u,      0x0u,      0x0u,      0x0u,      0x0u,      0x1C04u,   0x1C04u,   0x1C04u,
    0x1C04u,   0x1C04u,   0x1C04u,   0x0u,      0x0u,      0x0u,      0x0u,      0x40044u,
    0x40004u,  0x40004u,  0x40004u,  0x40004u,  0x40004u,  0x40004u,  0x40004u,  0x40004u,
    0x40004u,  0x40004u,  0x40004u,  0x40004u,  0x40004u,  0x40004u,  0x40004u,  0xC0404u,
    0x0u,      0x804u,    0x804u,    0x804u,    0x804u,    0x804u,    0x804u,    0x804u,
    0x804u,    0x804u,    0x804u,    0x804u,    0x804u,    0x804u,    0x804u,    0x804u,
    0x804u,    0x0u,      0x2000u,   0x2000u,   0x2000u,   0x2000u,   0x2000u,   0x2000u,
    0x2000u,   0x2000u,   0x2000u,   0x2000u,   0x2000u,   0x2000u,   0x2000u,   0x2000u,
    0x2000u,   0x2000u,   0x0u,      0x8004u,   0x8004u,   0x8004u,   0x8004u,   0x8004u,
    0x8004u,   0x8004u,   0x8004u,   0x8004u,   0x8004u,   0x8004u,   0x8004u,   0x8004u,
    0x8004u,   0x8004u,   0x8004u,   0x18404u,  0x0u,      0x0u,      0x0u,      0x0u,
    0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,
    0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,
    0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,
    0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,
    0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,
    0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,
    0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,
    0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,
    0xC00400u, 0xC00400u, 0x400000u, 0x400000u, 0x400000u, 0x400000u, 0x400000u, 0x400000u,
    0x400000u, 0x400000u, 0x400000u, 0x400000u, 0x400000u, 0x400000u, 0x400000u, 0x400000u,
    0x400000u, 0x400000u, 0x0u,      0x0u,      0x0u,      0x0u,      0x4u,      0x4u,
    0x4u,      0x300400u, 0x300400u, 0x6400u,   0x6400u,   0x6400u,   0x6400u,   0x6400u,
    0x0u,      0x0u,      0x100000u, 0x100000u, 0x100000u, 0x100000u, 0x100000u, 0x100000u,
    0x100000u, 0x100000u, 0x100000u, 0x100000u, 0x100000u, 0x100000u, 0x100000u, 0x100000u,
    0x100000u, 0x100000u, 0x0u,      0x0u,      0x0u,      0x0u,      0x0u,      0x0u,
};
} // namespace bbmission
