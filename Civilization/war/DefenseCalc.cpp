#include "war/DefenseCalc.h"

#include <algorithm>
#include <cmath>

#include "Constants.h"
#include "contracts/BalanceTable.h"
#include "Enums.h"

namespace war {

double compute_defense_power(const CombatInputs& in) {
    double def_power;
    double my_sum = in.defender_infantry + in.defender_cavalry + in.defender_archers;
    double counter_ratio = 1.0;
    if (my_sum > 0.0) {
        double effective = compute_effective_army(
            in.defender_infantry, in.defender_cavalry, in.defender_archers,
            in.attacker_infantry, in.attacker_cavalry, in.attacker_archers);
        counter_ratio = effective / my_sum;
    }
    if (in.on_settlement) {
        def_power = in.defender_garrison;
        def_power *= (1.0 + kBalanceDefinitions.at(BalanceKey::GARRISON_DEFENSE_BONUS));
        def_power *= counter_ratio;
    } else {
        double def_force = in.defender_army;
        if (my_sum > 0.0) {
            def_force = compute_effective_army(
                in.defender_infantry, in.defender_cavalry, in.defender_archers,
                in.attacker_infantry, in.attacker_cavalry, in.attacker_archers);
        }
        def_power = def_force * kBalanceDefinitions.at(BalanceKey::NON_SETTLEMENT_DEFENSE_RATIO);
    }

    // 指挥官谨慎影响
    double def_factor = 1.0 + in.defender_caution * 0.4;
    def_power *= def_factor * in.defender_military_mod;

    // 防守方距离首都越近，防御加成越高（模拟补给便利）
    double dist_def = std::sqrt((in.tile_x - in.defender_capital_x) * (in.tile_x - in.defender_capital_x) +
                                (in.tile_y - in.defender_capital_y) * (in.tile_y - in.defender_capital_y));
    double def_bonus = 1.0 + 0.5 / (1.0 + dist_def / 50.0);
    def_power *= def_bonus;

    // 地形防御修正
    double terrain_def_mod = 0.0;
    switch (in.terrain) {
        case static_cast<int>(TerrainClass::MOUNTAIN):
        case static_cast<int>(TerrainClass::HIGH_MOUNTAIN):
            terrain_def_mod += 0.6;
            break;
        case static_cast<int>(TerrainClass::HILL):
            terrain_def_mod += 0.3;
            break;
        default: break;
    }
    if (in.coast == static_cast<int>(CoastType::CLIFF) || in.coast == static_cast<int>(CoastType::FJORD)) {
        terrain_def_mod += 0.3;
    }
    def_power *= (1.0 + terrain_def_mod);

    // 城防与将领防御加成
    def_power *= (1.0 + in.defender_defense_bonus);
    const double morale = std::max(0.0, std::min(100.0, in.defender_morale));
    def_power *= 0.5 + morale / 200.0;

    def_power = std::max(1.0, def_power);
    return def_power;
}

} // namespace war
