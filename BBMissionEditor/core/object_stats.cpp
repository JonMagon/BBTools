#include "object_stats.h"
#include "native_map.h"
#include <stdexcept>

namespace bbmission
{
namespace
{
// Original InitGameTables marks exactly these three classes is_mobile.
// Verified against all256 runtime ObjectTypes entries (stride914, UDT member).
bool mobileClass(quint8 cls)
{
    return cls == 103 || cls == 104 || cls == 110;
}
template <auto Member>
ObjectStatSpec stat(ObjectStat id, const char *label, const char *widgetName, qint64 minimum,
                    qint64 maximum, StatScope scope, StatGroup group, const char *description)
{
    return {id,
            label,
            widgetName,
            description,
            minimum,
            maximum,
            scope,
            group,
            [](const bb::MapObjectDisk &object) -> qint64
            {
                if constexpr (sizeof(object.*Member) == 1)
                    return object.*Member;
                else
                    return qFromLittleEndian(object.*Member);
            },
            [](bb::MapObjectDisk &object, qint64 value)
            {
                using Value = decltype(bb::MapObjectDisk{}.*Member);
                if constexpr (sizeof(Value) == 1)
                    object.*Member = Value(value);
                else
                    object.*Member = qToLittleEndian(Value(value));
            }};
}
} // namespace
const std::array<ObjectStatSpec, 19> &objectStatSpecs()
{
    using D = bb::MapObjectDisk;
    using S = ObjectStat;
    using C = StatScope;
    using G = StatGroup;
    static const std::array<ObjectStatSpec, 19> specs{{
        stat<&D::health>(S::Health, "Health", "objectHealth", 0, 32767, C::Health, G::Vitals,
                         "Current health points. Cannot exceed maximum health. Changes the saved "
                         "value; it does not run a damage or death action."),
        stat<&D::maximumHealth>(S::MaximumHealth, "Maximum health", "objectMaximumHealth", 1, 32767,
                                C::Health, G::Vitals,
                                "Maximum health points. Must be at least the current health."),
        stat<&D::age>(S::Age, "Age", "objectAge", 0, 255, C::AgingUnit, G::Vitals,
                      "Saved age counter. Editing it does not automatically change the unit type "
                      "or its appearance."),
        stat<&D::food>(S::Food, "Food", "objectFood", 0, 255, C::Villager, G::Needs,
                       "Food reserve on the native 0–255 scale. Higher means more food; this is "
                       "not a percentage."),
        stat<&D::water>(S::Water, "Water", "objectWater", 0, 255, C::Villager, G::Needs,
                        "Water reserve on the native 0–255 scale. Higher means more water; this is "
                        "not a percentage."),
        stat<&D::intelligence>(S::Intelligence, "Intelligence", "objectIntelligence", 0, 255,
                               C::Villager, G::Attributes,
                               "Wizards and priests use this as spell energy (0–255). Casting "
                               "spends it, and it recovers automatically up to Maximum "
                               "intelligence. Available spells are set per player."),
        stat<&D::maximumIntelligence>(S::MaximumIntelligence, "Maximum intelligence",
                                      "objectMaximumIntelligence", 0, 255, C::Villager,
                                      G::Attributes,
                                      "Upper limit for recovered spell energy (0–255). Changing "
                                      "this limit does not immediately refill or reduce the "
                                      "current Intelligence value."),
        stat<&D::wealth>(S::Wealth, "Wealth", "objectWealth", INT32_MIN, INT32_MAX, C::Villager,
                         G::Attributes,
                         "The resident's personal money, separate from the player's treasury. "
                         "Changing this value affects only this resident's saved wealth."),
        stat<&D::law>(S::Law, "Lawfulness", "objectLaw", 0, 255, C::Villager, G::Attributes,
                      "Willingness to obey the law (0–255). Low values increase the chance of "
                      "theft and violence. Below 32, idle residents may seek a church; other "
                      "needs still compete for their attention."),
        stat<&D::maximumLaw>(S::MaximumLaw, "Maximum lawfulness", "objectMaximumLaw", 0, 255,
                             C::Villager, G::Attributes,
                             "Upper limit used when the game changes Lawfulness (0–255). "
                             "Lowering it does not immediately reduce current Lawfulness."),
        stat<&D::faith>(S::Faith, "Faith", "objectFaith", 0, 255, C::Villager, G::Attributes,
                        "Religious devotion (0–255). Falls when Happiness is below 64 and rises "
                        "when it is above 192, up to Maximum faith."),
        stat<&D::maximumFaith>(S::MaximumFaith, "Maximum faith", "objectMaximumFaith", 0, 255,
                               C::Villager, G::Attributes,
                               "Upper limit used when the game changes Faith (0–255). Lowering "
                               "it does not immediately reduce current Faith."),
        stat<&D::happiness>(S::Happiness, "Happiness", "objectHappiness", 0, 255, C::Villager,
                            G::Attributes,
                            "Mood (0–255). Food and Water above 64 improve it; below 32 they "
                            "worsen it. Low happiness can reduce Lawfulness and Faith, while "
                            "happiness above 192 helps both recover."),
        stat<&D::maximumHappiness>(S::MaximumHappiness, "Maximum happiness",
                                   "objectMaximumHappiness", 0, 255, C::Villager, G::Attributes,
                                   "Upper limit used when the game changes Happiness (0–255). "
                                   "Lowering it does not immediately reduce current Happiness."),
        stat<&D::speed>(S::Speed, "Movement speed", "objectSpeed", 0, 255, C::Mobile, G::Vitals,
                        "Current movement speed on the native 0–255 scale. Recalculates the "
                        "movement factor, including the road bonus on the current tile."),
        stat<&D::maximumSpeed>(S::MaximumSpeed, "Base movement speed", "objectMaximumSpeed", 0, 255,
                               C::Unit, G::Vitals,
                               "The unit's stored base speed (0–255). Actual movement uses "
                               "Movement speed. Editing the base leaves the current speed "
                               "unchanged; changing unit type resets both values."),
        stat<&D::fitness>(S::Fitness, "Fitness / resistance", "objectFitness", 0, 255, C::Health,
                          G::Vitals,
                          "Resistance rating (0–255). Values 96–132 preserve normal damage; "
                          "lower values increase damage and higher values reduce it. Residents "
                          "also use this rating for disease recovery and aging."),
        stat<&D::fertility>(S::CowBreedingReserve, "Breeding reserve", "cowBreedingReserve", 0, 100,
                            C::Cow, G::Attributes,
                            "Reserve used to produce calves (0–100). At night in spring or "
                            "autumn, two nearby cows with the same non-neutral owner need at least "
                            "one point each and a "
                            "free nearby tile. A birth consumes one point from both cows."),
        stat<&D::fertility>(S::Fertility, "Fertility", "objectFertility", 0, 100, C::Villager,
                            G::Attributes,
                            "Fertility (0–100), matching the original AddFertility limit. Editing "
                            "it does not create a child or "
                            "reset reproduction timers."),
    }};
    return specs;
}
bool objectStatApplies(const bb::MapObjectDisk &object, const ObjectStatSpec &spec)
{
    switch (spec.scope)
    {
    case StatScope::Health:
        return qFromLittleEndian(object.maximumHealth) > 0;
    case StatScope::Unit:
        return object.objectClass == 103 || object.objectClass == 104;
    case StatScope::Villager:
        return object.objectClass == 103;
    case StatScope::AgingUnit:
        return object.objectClass == 103 || object.objectClass == 104 || object.objectClass == 110;
    case StatScope::Cow:
        return object.objectClass == 110;
    case StatScope::Mobile:
        return mobileClass(object.objectClass);
    }
    return false;
}
void changeObjectStat(bb::MapObjectDisk &object, ObjectStat stat, qint64 value)
{
    for (const auto &spec : objectStatSpecs())
    {
        if (spec.id != stat)
            continue;
        if (!objectStatApplies(object, spec))
            throw std::runtime_error("This parameter is not applicable to the selected object");
        if (value == spec.read(object))
            return; // Preserve existing nonstandard values until the user edits them.
        if (value < spec.minimum || value > spec.maximum)
            throw std::runtime_error("Object parameter is outside its saved range");
        if (stat == ObjectStat::Health && value > qFromLittleEndian(object.maximumHealth))
            throw std::runtime_error("Health cannot exceed maximum health");
        if (stat == ObjectStat::MaximumHealth && value < qFromLittleEndian(object.health))
            throw std::runtime_error("Maximum health cannot be lower than current health");
        if (stat == ObjectStat::Speed)
            throw std::runtime_error("Movement speed requires map terrain context");
        spec.write(object, value);
        return;
    }
    throw std::runtime_error("Unknown object parameter");
}
void changeObjectStat(NativeMap &map, int slot, ObjectStat stat, qint64 value)
{
    auto &object = map.objects.at(size_t(slot)).disk;
    if (stat != ObjectStat::Speed)
    {
        changeObjectStat(object, stat, value);
        return;
    }
    if (!mobileClass(object.objectClass))
        throw std::runtime_error("Movement speed applies only to villagers, creatures and cows");
    if (value == object.speed)
        return;
    if (value < 0 || value > 255)
        throw std::runtime_error("Movement speed must be between 0 and 255");
    if (object.tileY >= map.rows.size() || object.tileX >= 192)
        throw std::runtime_error("Object is outside the map");
    // Native SetStat25 -> UpdateSpeedFactor. Do not clamp to speed_max: the
    // original setter allows current speed to exceed that saved base value.
    qint32 factor = qint32(((value * 65536 / 48) * 98304 + 0x8000) >> 16);
    if (map.rows[size_t(object.tileY)].tiles[size_t(object.tileX)].road)
        factor = qint32((qint64(factor) * 80000 + 0x8000) >> 16);
    object.speed = quint8(value);
    object.speedFactor = qToLittleEndian(factor);
}
} // namespace bbmission
