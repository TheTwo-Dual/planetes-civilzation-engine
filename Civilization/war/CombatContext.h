#ifndef CIVILIZATION_WAR_COMBATCONTEXT_H
#define CIVILIZATION_WAR_COMBATCONTEXT_H

namespace war {

// Pure-data input carrier for one attack/defense power computation.
// Units read this struct only; they never mutate game state.
struct CombatInputs {
    double attacker_army = 0.0;
    double attacker_aggression = 0.5;
    double attacker_military_mod = 1.0;
    double attacker_attack_bonus = 0.0;
    int attacker_capital_x = -1;
    int attacker_capital_y = -1;

    double defender_army = 0.0;
    double defender_garrison = 0.0;
    bool on_settlement = false;
    double defender_caution = 0.5;
    double defender_military_mod = 1.0;
    double defender_defense_bonus = 0.0;
    int defender_capital_x = -1;
    int defender_capital_y = -1;

    int tile_x = 0;
    int tile_y = 0;
    int terrain = 0;
    int coast = 0;
    bool road = false;
};

// Result of a single combat resolution.
struct CombatResult {
    bool attacker_wins = false;
    double effective_attack = 0.0;
    double effective_defense = 0.0;
    double control_change = 0.0;
};

// Input carrier for casualty computation.
struct CasualtyInputs {
    bool attacker_wins = false;
    double attack_power = 0.0;
    double defense_power = 0.0;
    double attacker_army = 0.0;
    double defender_army = 0.0;
};

// Casualty magnitudes. Percent losses are absolute values already scaled by
// the armies supplied in CasualtyInputs.
struct CasualtyResult {
    double attacker_loss = 0.0;
    double attacker_percent_loss = 0.0;
    double defender_loss = 0.0;
    double defender_percent_loss = 0.0;
    int attacker_pop_loss = 0;
    int defender_pop_loss = 0;
    double attacker_gold_delta = 0.0;
    double defender_gold_delta = 0.0;
};

// Input carrier for war-exhaustion delta computation.
struct ExhaustionInputs {
    int turn = 0;
    int war_start_turn = -1;
    double attacker_army_before = 0.0;
    double attacker_army_after = 0.0;
    double defender_army_before = 0.0;
    double defender_army_after = 0.0;
    double attacker_stability = 100.0;
    double defender_stability = 100.0;
    double attacker_aggression = 0.5;
    double defender_aggression = 0.5;
};

} // namespace war

#endif
