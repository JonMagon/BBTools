#pragma once
#include "format.h"
#include <array>
#include <stdexcept>

namespace bbmission
{
enum class WheatStage : quint8
{
    Sown,
    Growing,
    Ripe,
    Withering
};
struct WheatStageSpec
{
    WheatStage stage;
    const char *label;
};
inline constexpr std::array<WheatStageSpec, 4> wheatStages{
    {{WheatStage::Sown, "Freshly sown"},
     {WheatStage::Growing, "Growing"},
     {WheatStage::Ripe, "Ripe / ready to harvest"},
     {WheatStage::Withering, "Withering (winter)"}}};
inline constexpr int wheatPlacementFrame(WheatStage stage)
{
    // A new withering field enters winter from the native sown/frame0 pose.
    return stage == WheatStage::Withering ? 0 : int(stage);
}
inline constexpr int wheatWitheringEnd = 108;
inline void changeWheatWitheringProgress(bb::MapObjectDisk &object, int progress)
{
    if (object.objectClass != 78 || !qFromLittleEndian(object.inUse) || object.activity != 3 ||
        (qFromLittleEndian(object.flags) & 0x1001000))
        throw std::runtime_error("Choose a living, withering wheat field");
    if (progress == object.state)
        return; // Preserve unusual loaded counters and poses on unchanged input.
    if (progress < 0 || progress >= wheatWitheringEnd)
        throw std::runtime_error("Withering progress must be between 0 and 107");
    // Update increments state, then derives frame5-state/36. Frame2 queues
    // deletion at state108. Keep authored live progress and its pose together.
    object.state = quint8(progress);
    object.frame = quint8(5 - progress / 36);
}
inline QString wheatStageError(const bb::MapObjectDisk &object, int stage)
{
    if (object.objectClass != 78 || !qFromLittleEndian(object.inUse))
        return "Choose an existing wheat field";
    if (stage < 0 || stage > 3)
        return "Choose sown, growing, ripe or withering wheat";
    if (object.activity > 3 || object.reachedObjectPointer ||
        (qFromLittleEndian(object.flags) & 0x1001000))
        return "Crop stage cannot change while harvesting or awaiting deletion";
    return {};
}
inline void changeWheatStage(bb::MapObjectDisk &object, WheatStage stage)
{
    const auto error = wheatStageError(object, int(stage));
    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    if (object.activity == quint8(stage))
        return; // Reselecting a stage must not reset saved progress or pose.
    if (stage == WheatStage::Withering)
    {
        // Winter SlowTick seeds the counter from the previous growth stage,
        // retaining its old frame until the next Update derives the decay pose.
        object.state = quint8(72 - int(object.activity) * 36);
        object.activity = quint8(stage);
        return;
    }
    // Init supplies frame0; SlowTick442f40 pairs activity1/frame1 in spring
    // and activity2/frame2 in summer. Other saved fields are retained.
    object.activity = object.frame = quint8(stage);
}
} // namespace bbmission
