#include "gate_state.h"
#include "native_map.h"
#include "spatial_rules.h"
#include <stdexcept>

namespace bbmission
{
QString NativeMap::magicGateStateError(int slot) const
{
    if (const auto error = detail::gatePlacementError(*this, slot, 199); !error.isEmpty())
        return error;
    const auto activity = objects[slot].disk.activity;
    if (activity != 0 && activity != 106 && activity != 108 && activity != 109)
        return "This saved activity needs separate cleanup before changing gate state";
    return {};
}
std::optional<MagicGateState> NativeMap::magicGateState(int slot) const
{
    if (!magicGateStateError(slot).isEmpty())
        return {};
    const auto &gate = objects[slot].disk;
    const bool blocked = rows[gate.tileY].tiles[gate.tileX].blockers != 0;
    if (gate.activity == 0 && blocked)
        return MagicGateState::Closed;
    if (gate.activity == 106 && !blocked)
        return MagicGateState::Open;
    if (gate.activity == 108 && gate.frame < 5 && gate.state < 4 && blocked)
        return MagicGateState::Opening;
    if (gate.activity == 109 && gate.frame <= 5 && gate.state < 4 && blocked == (gate.frame < 5))
        return MagicGateState::Closing;
    return {};
}
void NativeMap::setMagicGateState(int slot, MagicGateState state)
{
    if (int(state) < int(MagicGateState::Closed) || int(state) > int(MagicGateState::Closing))
        throw std::runtime_error("Choose a supported magic gate state");
    if (const auto error = magicGateStateError(slot); !error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (magicGateState(slot) == state)
        return; // Inspecting/reselecting a running animation preserves its saved phase.
    auto &gate = objects[slot].disk;
    const bool startsOpen = state == MagicGateState::Open || state == MagicGateState::Closing;
    const quint8 activity = state == MagicGateState::Closed    ? 0
                            : state == MagicGateState::Open    ? 106
                            : state == MagicGateState::Opening ? 108
                                                               : 109;
    // Stable poses alone do not update collision in native SetActivity. Author
    // the matching Mark/UnmarkFootprint result as part of this compound edit.
    // Pending transitions start at the same endpoint as native animation.
    changeObjectActivity(slot, activity);
    gate.frame = startsOpen ? 5 : 0;
    gate.state = 0;
    rows[gate.tileY].tiles[gate.tileX].blockers = startsOpen ? 0 : 1;
}
} // namespace bbmission
