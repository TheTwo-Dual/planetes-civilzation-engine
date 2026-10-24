#ifndef CIVILIZATION_WAR_CASUALTYCALC_H
#define CIVILIZATION_WAR_CASUALTYCALC_H

#include <random>

#include "war/CombatContext.h"

namespace war {

namespace detail {

// Engine-agnostic body of compute_casualties. See resolve_combat_impl for
// why the body is templated while the public entry point stays concrete.
template <typename Rng>
CasualtyResult compute_casualties_impl(const CasualtyInputs& in, Rng& rng) {
    CasualtyResult result;

    if (in.attacker_wins) {
        // Absolute losses plus a dynamic loss ratio.
        std::uniform_real_distribution<double> loss_def(80.0, 200.0);
        std::uniform_real_distribution<double> loss_atk(30.0, 100.0);
        // The larger the attack/defense ratio, the smaller the own losses.
        double ratio = in.attack_power / in.defense_power;
        double atk_loss_multiplier = 1.0 / (1.0 + ratio);
        double def_loss_multiplier = ratio;

        double loss_def_val = loss_def(rng) * def_loss_multiplier;
        double loss_atk_val = loss_atk(rng) * atk_loss_multiplier;

        result.defender_loss = loss_def_val;
        result.attacker_loss = loss_atk_val;

        // Percentage losses based on current army size.
        result.defender_percent_loss = in.defender_army * 0.02 * def_loss_multiplier;
        result.attacker_percent_loss = in.attacker_army * 0.02 * atk_loss_multiplier;

        // Population drain from conscription.
        result.defender_pop_loss = static_cast<int>(loss_def_val * 0.5 * def_loss_multiplier);
        result.attacker_pop_loss = static_cast<int>(loss_atk_val * 0.5 * atk_loss_multiplier);

        // Extra war gold cost.
        result.defender_gold_delta = -20.0 * def_loss_multiplier;
        result.attacker_gold_delta = -20.0 * atk_loss_multiplier;
    } else {
        // Attack failed.
        std::uniform_real_distribution<double> loss_atk_fail(1.0, 4.0);
        std::uniform_real_distribution<double> loss_def_fail(1.0, 3.0);

        result.attacker_loss = loss_atk_fail(rng);
        result.defender_loss = loss_def_fail(rng);

        result.defender_percent_loss = in.defender_army * 0.01;
        result.attacker_percent_loss = in.attacker_army * 0.01;

        result.attacker_gold_delta = -5.0;
        result.defender_gold_delta = -5.0;
    }
    return result;
}

} // namespace detail

// Computes casualty magnitudes for one combat round.
// Successful captures draw loss_def then loss_atk; failures draw
// loss_atk_fail then loss_def_fail. Successful non-capture rounds draw nothing
// and should not call this function.
CasualtyResult compute_casualties(const CasualtyInputs& in, std::mt19937& rng);

} // namespace war

#endif
