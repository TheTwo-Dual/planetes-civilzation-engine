#ifndef CIVILIZATION_WAR_COMBATCONTEXT_H
#define CIVILIZATION_WAR_COMBATCONTEXT_H

#include "contracts/BalanceTable.h"

namespace war {

inline double compute_effective_army(double my_inf, double my_cav, double my_arc,
                                     double enemy_inf, double enemy_cav, double enemy_arc) {
    double my_total = my_inf + my_cav + my_arc;
    double enemy_total = enemy_inf + enemy_cav + enemy_arc;
    if (my_total <= 0.0) return 0.0;
    if (enemy_total <= 0.0) return my_total;

    double e_inf_ratio = enemy_inf / enemy_total;
    double e_cav_ratio = enemy_cav / enemy_total;
    double e_arc_ratio = enemy_arc / enemy_total;

    double inf_bonus = 1.0 + e_arc_ratio * kBalanceDefinitions.at(BalanceKey::TROOP_COUNTER_INF_VS_ARC);
    double cav_bonus = 1.0 + e_inf_ratio * kBalanceDefinitions.at(BalanceKey::TROOP_COUNTER_CAV_VS_INF);
    double arc_bonus = 1.0 + e_cav_ratio * kBalanceDefinitions.at(BalanceKey::TROOP_COUNTER_ARC_VS_CAV);

    return my_inf * inf_bonus + my_cav * cav_bonus + my_arc * arc_bonus;
}

// Pure-data input carrier for one attack/defense power computation.
// Units read this struct only; they never mutate game state.
struct CombatInputs {
    double attacker_army = 0.0;
    double attacker_infantry = 0.0;
    double attacker_cavalry = 0.0;
    double attacker_archers = 0.0;
    double attacker_aggression = 0.5;
    double attacker_military_mod = 1.0;
    double attacker_attack_bonus = 0.0;
    double attacker_morale = 100.0;
    int attacker_capital_x = -1;
    int attacker_capital_y = -1;

    double defender_army = 0.0;
    double defender_infantry = 0.0;
    double defender_cavalry = 0.0;
    double defender_archers = 0.0;
    double defender_garrison = 0.0;
    bool on_settlement = false;
    double defender_caution = 0.5;
    double defender_military_mod = 1.0;
    double defender_defense_bonus = 0.0;
    double defender_morale = 100.0;
    int defender_capital_x = -1;
    int defender_capital_y = -1;

    int tile_x = 0;
    int tile_y = 0;
    int terrain = 0;
    int coast = 0;
    double moisture = 0.0;  // CR-5: 0~1，强渡河流/湿地时攻击与伤亡恶化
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
    // CR-5: 地形/死战造成的额外伤亡倍率；默认 1.0 不改变旧公式。
    double attacker_loss_multiplier = 1.0;
    double defender_loss_multiplier = 1.0;
    // CR-5: 士气越低，溃散时自方伤亡越高；默认 100 不改变旧公式。
    double attacker_morale = 100.0;
    double defender_morale = 100.0;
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
