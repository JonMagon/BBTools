#pragma once
#include <QMap>
#include <QString>

namespace bbmission
{
inline QString generatorFieldHint(const QString &key, bool tomb = false)
{
    if (tomb)
    {
        if (key == "period")
            return "Interval between attempts, counted in night-time slow updates. A tomb makes "
                   "at most one attempt per update, even with Period 0 or 1.";
        if (key == "populationLimit")
            return "Counts all existing zombies, regardless of owner. New zombies are neutral "
                   "and are created only at night. Zero prevents new zombies.";
        if (key == "timer")
            return "Progress towards the next creation attempt. Counts upward only during "
                   "night-time slow updates. Reaching Period resets it, even when Population "
                   "limit prevents a new zombie.";
    }
    static const QMap<QString, QString> descriptions{
        {"period",
         "Interval between creation attempts, measured in slow updates. Period 0 or 1 can fill "
         "the population limit in a single update; higher values space attempts apart."},
        {"populationLimit",
         "Cap on the existing population, including objects created elsewhere. Counts depend on "
         "the generated class, unit type and owner; cows include calves. Zero prevents creation."},
        {"emissionLimit",
         "Limit checked against Already emitted. Zero means unlimited; Population limit still "
         "applies."},
        {"emitted",
         "Saved count of previous emissions, used by Total emission limit. The counter wraps "
         "from 255 to 0. Editing it does not add or remove existing objects."},
        {"timer",
         "Progress towards the next creation attempt, counted upward in slow updates. Reaching "
         "Period resets it, even if the population limit prevents creation."},
        {"destinationX",
         "Initial destination tile for newly generated units. Both X and Y must be nonzero to "
         "issue a movement order. Zero in either coordinate disables this initial movement."},
        {"destinationY",
         "Initial destination tile for newly generated units. Both X and Y must be nonzero to "
         "issue a movement order. Zero in either coordinate disables this initial movement."}};
    return descriptions.value(key);
}
} // namespace bbmission
