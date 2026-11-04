#include "native_map.h"
#include "wheat_stage.h"
#include <stdexcept>

namespace bbmission
{
void NativeMap::changeObjectActivity(int slot, quint8 activity)
{
    auto &disk = objects.at(size_t(slot)).disk;
    if (disk.objectClass == 78)
    {
        changeWheatStage(disk, WheatStage(activity));
        return;
    }
    if (activity == disk.activity)
    {
        return;
    }
    const bool generator = disk.objectClass == 171 || disk.objectClass == 226;
    const bool gate = disk.objectClass == 199;
    const bool lever = disk.objectClass == 210;
    const bool potion = disk.objectClass == 160;
    if ((!generator && !gate && !lever && !potion) || (generator && activity > 1) ||
        (gate && activity != 0 && activity != 106 && activity != 108 && activity != 109) ||
        (lever && activity != 0 && activity != 110 && activity != 111 && activity != 112) ||
        (potion && (activity < 84 || activity > 86)))
    {
        throw std::runtime_error("Activity edits currently support generator enable/disable (0/1), "
                                 "magic gate poses/transitions (0/106/108/109), levers "
                                 "(0/110/111/112), and potions (84–86)");
    }
    if (lever && disk.state >= 32)
    {
        throw std::runtime_error("Lever state must select a script flag from 0 to 31");
    }
    // SetActivity (0x454ed0) calls CleanupActivity (0x454de0) first.
    // Most old activities have no cleanup; 7 snaps movement, and 6/9/10/11
    // can release a work target. Those transitions need a compound edit.
    if (disk.activity == 7 ||
        ((disk.activity == 6 || disk.activity == 9 || disk.activity == 10 || disk.activity == 11) &&
         disk.workObjectPointer))
    {
        throw std::runtime_error("Changing this activity requires movement/work-target cleanup and "
                                 "is not supported yet");
    }
    disk.activity = activity;
    if (generator)
    {
        // SetStat property 21 schedules a slow update for these two classes.
        disk.slowTick = 1;
    }
    // Lever flag writes in SetActivity are runtime-only: MissionScript::Save
    // does not persist global_flags. Animations 111/112 write the selected
    // flag when they finish during native Update, after this MIS is loaded.
    // Stable poses 0/110 preserve original Save/Load behavior without injecting
    // new script commands or inventing a persistent flag field.
    // Gate collision changes occur in native Update during the opening/closing
    // animation. Poses 0 and 106 change appearance only, as in the original.
}
} // namespace bbmission
