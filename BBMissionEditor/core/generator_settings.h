#pragma once
#include <optional>

namespace bbmission
{
enum class GeneratorPreset
{
    NativeDefaults = 0,
    WaspHive = 1
};

struct GeneratorOrders
{
    int targetSlot = 0; // -1 represents an unresolved existing reference.
    bool combatTarget = false;
    int playerFilter = 0; // 0: native default; 1–5: player 0–4.
    int classFilter = 0;  // 0: native default prey classes.
    int unitFilter = 0;   // 0: any unit subtype.
};
struct GeneratorSettings
{
    int period = 0;
    int populationLimit = 0;
    int objectClass = 0;
    int subtype = 0;
    int emissionLimit = 0; // 0 means unlimited; ignored by zombie tombs.
    int emitted = 0;       // Byte counter, ignored by zombie tombs.
    int timer = 0;
    int destinationX = 0;
    int destinationY = 0; // Native GoToTile requires both coordinates nonzero.
};
} // namespace bbmission
