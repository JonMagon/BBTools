#include "gate_state.h"
#include <stdexcept>

namespace bbmission
{
QString NativeMap::ordinaryGateStateError(int slot) const
{
    if (const auto error = detail::gatePlacementError(*this, slot, 169); !error.isEmpty())
        return error;
    const auto activity = objects[slot].disk.activity;
    if (activity != 0 && activity != 95 && activity != 97)
        return "This saved activity needs separate cleanup before changing gate state";
    return {};
}
std::optional<OrdinaryGateState> NativeMap::ordinaryGateState(int slot) const
{
    if (!ordinaryGateStateError(slot).isEmpty())
        return {};
    const auto &gate = objects[slot].disk;
    const auto blocked = rows[gate.tileY].tiles[gate.tileX].blockers;
    if (!gate.activity && !blocked)
        return OrdinaryGateState::AlwaysOpen;
    if (gate.state <= 2 && (!blocked || gate.timer))
    {
        if (gate.activity == 95)
            return OrdinaryGateState::AutomaticClosed;
        if (gate.activity == 97)
            return OrdinaryGateState::AutomaticOpen;
    }
    return {};
}
void NativeMap::setOrdinaryGateState(int slot, OrdinaryGateState state)
{
    if (int(state) < 0 || int(state) > int(OrdinaryGateState::AutomaticOpen))
        throw std::runtime_error("Choose a supported ordinary gate state");
    if (const auto error = ordinaryGateStateError(slot); !error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (ordinaryGateState(slot) == state)
        return;
    auto &gate = objects[slot].disk;
    gate.activity = state == OrdinaryGateState::AlwaysOpen        ? 0
                    : state == OrdinaryGateState::AutomaticClosed ? 95
                                                                  : 97;
    gate.state = state == OrdinaryGateState::AutomaticClosed ? 0 : 2;
    gate.timer = state == OrdinaryGateState::AutomaticOpen ? 24 : 0;
    rows[gate.tileY].tiles[gate.tileX].blockers = 0;
}
void NativeMap::setOrdinaryGateDelay(int slot, int ticks)
{
    if (ticks < 0 || ticks > 255)
        throw std::runtime_error("Gate delay must be 0–255 ticks");
    if (const auto error = ordinaryGateStateError(slot); !error.isEmpty())
        throw std::runtime_error(error.toStdString());
    auto &gate = objects[slot].disk;
    if (gate.activity != 95 && gate.activity != 97)
        throw std::runtime_error("Only automatic gates use a delay");
    if (gate.timer == ticks)
        return;
    gate.timer = quint8(ticks);
    // Closing's timer owns a temporary blocker. Once open, the delay controls
    // automatic closing instead; it does not mark a new collider.
    if (gate.activity == 95)
        rows[gate.tileY].tiles[gate.tileX].blockers = ticks ? 1 : 0;
}
} // namespace bbmission
