#ifndef CIVILIZATION_WAR_COMBATRESOLVER_H
#define CIVILIZATION_WAR_COMBATRESOLVER_H

#include <algorithm>
#include <random>

#include "Constants.h"
#include "war/CombatContext.h"

namespace war {

namespace detail {

// Engine-agnostic body of resolve_combat. The public entry point below pins
// std::mt19937 so the signature stays stable, while tests pass a
// draw-counting engine wrapper to assert the RNG contract directly.
template <typename Rng>
CombatResult resolve_combat_impl(double attack_power,
                                 double defense_power,
                                 bool road,
                                 Rng& rng) {
    CombatResult result;

    std::uniform_real_distribution<double> rand_factor(0.9, 1.1);
    result.effective_attack = attack_power * rand_factor(rng);
    result.effective_defense = defense_power * rand_factor(rng);

    // Road bonus reduces control loss.
    double control_loss_modifier = 1.0;
    if (FeatureToggle::ROADS && road) {
        control_loss_modifier = 1.2;
    }

    result.attacker_wins = result.effective_attack > result.effective_defense;
    if (result.attacker_wins) {
        double control_change = (result.effective_attack - result.effective_defense) /
                                std::max(1.0, result.effective_defense);
        control_change = std::min(0.3, control_change);
        control_change *= control_loss_modifier;
        result.control_change = control_change;
    }
    return result;
}

} // namespace detail

// Resolves one combat round. Consumes exactly two draws from rng
// (attacker factor, then defender factor), matching the legacy sequence.
CombatResult resolve_combat(double attack_power,
                            double defense_power,
                            bool road,
                            std::mt19937& rng);

} // namespace war

#endif
