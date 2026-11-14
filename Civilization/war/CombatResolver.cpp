#include "war/CombatResolver.h"

namespace war {

CombatResult resolve_combat(double attack_power,
                            double defense_power,
                            bool road,
                            std::mt19937& rng) {
    return detail::resolve_combat_impl(attack_power, defense_power, road, rng);
}

} // namespace war
