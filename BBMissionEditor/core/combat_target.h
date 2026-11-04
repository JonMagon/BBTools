#pragma once
#include "native_map.h"

namespace bbmission
{
// Editor-side SetTarget(..., explicit=true, alert=false) for exterior units and legacy fireball
// launchers. No animation, job or work-order transitions are synthesized.
void changeCombatTarget(NativeMap &map, int sourceSlot, int targetSlot);
// Native SetDestTile for a turret, including clearing a physical target/counter.
// An absent tile clears the saved aim; no movement or firing is simulated.
void changeTurretAim(NativeMap &map, int sourceSlot, std::optional<QPoint> tile);
// UpdateDestFromTarget without replacing targets, counters or speech state.
void updateCombatDestination(bb::MapObjectDisk &source, const bb::MapObjectDisk &target);
} // namespace bbmission
