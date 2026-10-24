#include "war/DefenseCalc.h"

#include <algorithm>
#include <cmath>

#include "Constants.h"
#include "contracts/BalanceTable.h"
#include "Enums.h"

namespace war {

double compute_defense_power(const CombatInputs& in) {
    double def_power;
    if (in.on_settlement) {
        // 定居点位置：使用驻军，并获得防御工事加成
        def_power = in.defender_garrison;
        def_power *= (1.0 + kBalanceDefinitions.at(BalanceKey::GARRISON_DEFENSE_BONUS));
    } else {
        // 非定居点位置：使用全国军队的巡逻力量
        def_power = in.defender_army * kBalanceDefinitions.at(BalanceKey::NON_SETTLEMENT_DEFENSE_RATIO);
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

    // 建筑防御加成
    def_power *= (1.0 + in.defender_defense_bonus);

    def_power = std::max(1.0, def_power);
    return def_power;
}

} // namespace war
