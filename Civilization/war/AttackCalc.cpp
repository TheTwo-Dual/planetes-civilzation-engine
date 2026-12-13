#include "war/AttackCalc.h"

#include <algorithm>
#include <cmath>

#include "Constants.h"
#include "contracts/BalanceTable.h"
#include "Enums.h"

namespace war {

double compute_attack_power(const CombatInputs& in) {
    double atk_force = in.attacker_army;
    double my_sum = in.attacker_infantry + in.attacker_cavalry + in.attacker_archers;
    if (my_sum > 0.0) {
        atk_force = compute_effective_army(
            in.attacker_infantry, in.attacker_cavalry, in.attacker_archers,
            in.defender_infantry, in.defender_cavalry, in.defender_archers);
    }
    // CR-5: 骑兵在平原获得冲锋加成，在山地/丘陵无法展开，只能减半。
    const double unit_total =
        in.attacker_infantry + in.attacker_cavalry + in.attacker_archers;
    const double cavalry_share = unit_total > 0.0
        ? in.attacker_cavalry / unit_total : 0.0;
    const bool mountain_terrain =
        in.terrain == static_cast<int>(TerrainClass::MOUNTAIN) ||
        in.terrain == static_cast<int>(TerrainClass::HIGH_MOUNTAIN) ||
        in.terrain == static_cast<int>(TerrainClass::HILL);
    const bool plain_terrain =
        in.terrain == static_cast<int>(TerrainClass::LOW_PLAIN) ||
        in.terrain == static_cast<int>(TerrainClass::COASTAL_PLAIN);
    if (cavalry_share > 0.0) {
        if (mountain_terrain) {
            atk_force *= (1.0 - cavalry_share *
                (1.0 - Balance::CAVALRY_MOUNTAIN_ATTACK_MULT));
        } else if (plain_terrain) {
            atk_force *= (1.0 + cavalry_share *
                Balance::CAVALRY_PLAIN_ATTACK_BONUS);
        }
    }
    double atk_base = atk_force * kBalanceDefinitions.at(BalanceKey::ATTACK_DEPLOYMENT_RATIO);
    double atk_factor = 0.8 + in.attacker_aggression * 0.4;
    double atk_power = atk_base * atk_factor * in.attacker_military_mod;

    // 距离衰减：距离首都越远，攻击力越低
    double dist_atk = std::sqrt((in.tile_x - in.attacker_capital_x) * (in.tile_x - in.attacker_capital_x) +
                                (in.tile_y - in.attacker_capital_y) * (in.tile_y - in.attacker_capital_y));
    // S2: Roads reduce distance penalty by halving effective distance
    if (in.road) {
        dist_atk *= 0.5;
    }
    double dist_penalty = 1.0 / (1.0 + dist_atk / kBalanceDefinitions.at(BalanceKey::DISTANCE_PENALTY_FACTOR));
    atk_power *= dist_penalty;

    // 攻击方训练、补给与将领加成
    atk_power *= (1.0 + in.attacker_attack_bonus);

    // 地形攻击修正（基于目标格地形）
    double terrain_atk_mod = 0.0;
    switch (in.terrain) {
        case static_cast<int>(TerrainClass::MOUNTAIN):
        case static_cast<int>(TerrainClass::HIGH_MOUNTAIN):
            terrain_atk_mod -= 0.4;
            break;
        case static_cast<int>(TerrainClass::HILL):
            terrain_atk_mod -= 0.2;
            break;
        case static_cast<int>(TerrainClass::LOW_PLAIN):
        case static_cast<int>(TerrainClass::COASTAL_PLAIN):
            terrain_atk_mod += 0.2;
            break;
        default: break;
    }
    atk_power *= (1.0 + terrain_atk_mod);
    // CR-5: 强渡河流/湿地时阵型散乱，攻击骤降。
    if (in.moisture >= 0.70) atk_power *= Balance::WETLAND_ATTACK_MULT;
    const double morale = std::max(0.0, std::min(100.0, in.attacker_morale));
    atk_power *= 0.5 + morale / 200.0;
    atk_power = std::max(1.0, atk_power);
    return atk_power;
}

} // namespace war
