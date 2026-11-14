#ifndef CIVILIZATION_WAR_EXHAUSTIONUPDATER_H
#define CIVILIZATION_WAR_EXHAUSTIONUPDATER_H

#include <algorithm>
#include <cmath>
#include <random>

#include "war/CombatContext.h"

namespace war {

namespace detail {

// Engine-agnostic body of compute_exhaustion_delta. See
// resolve_combat_impl for why the body is templated while the public entry
// point stays concrete.
template <typename Rng>
double compute_exhaustion_delta_impl(const ExhaustionInputs& in, Rng& rng) {
    // 1. War duration in turns.
    int war_duration = in.turn - in.war_start_turn;
    if (war_duration < 1) war_duration = 1;

    // 2. This turn's loss ratio for both sides.
    double atk_loss_ratio = (in.attacker_army_before > 0)
                                ? (1.0 - in.attacker_army_after / in.attacker_army_before)
                                : 0.0;
    double def_loss_ratio = (in.defender_army_before > 0)
                                ? (1.0 - in.defender_army_after / in.defender_army_before)
                                : 0.0;
    double avg_loss_ratio = (atk_loss_ratio + def_loss_ratio) * 0.5;

    // 3. Base exhaustion growth (logarithmic).
    double duration_base = std::log(1.0 + war_duration) * 1.5;

    // 4. Loss penalty.
    double loss_penalty = avg_loss_ratio * 15.0;
    loss_penalty = std::min(10.0, loss_penalty);

    // 5. Stability modifier (lower stability grows exhaustion faster).
    double avg_stability = (in.attacker_stability + in.defender_stability) * 0.5;
    double stability_modifier = (100.0 - avg_stability) / 100.0 * 3.0;
    stability_modifier = std::max(0.0, stability_modifier);

    // 6. King personality modifier (higher aggression slows growth).
    double avg_aggression = (in.attacker_aggression + in.defender_aggression) * 0.5;
    double personality_modifier = (0.5 - avg_aggression) * 4.0;
    personality_modifier = std::max(-2.0, std::min(2.0, personality_modifier));

    // 7. Small random perturbation (+/-5%).
    std::uniform_real_distribution<double> noise(-0.05, 0.05);
    double noise_factor = 1.0 + noise(rng);

    // 8. This turn's exhaustion delta, clamped to [0.5, 10].
    double delta_exhaustion =
        (duration_base + loss_penalty + stability_modifier + personality_modifier) * noise_factor;
    delta_exhaustion = std::max(0.5, std::min(10.0, delta_exhaustion));
    return delta_exhaustion;
}

} // namespace detail

// Computes the war-exhaustion delta for one war pair in one turn.
// Consumes exactly one draw from rng (the +/-5% noise factor).
double compute_exhaustion_delta(const ExhaustionInputs& in, std::mt19937& rng);

} // namespace war

#endif
