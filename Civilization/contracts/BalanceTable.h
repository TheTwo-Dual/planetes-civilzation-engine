// ============================================================
// BalanceTable.h - compile-time balance definitions
//
// Phase 5 moves the high-frequency balance knobs of the four main
// lines (combat / economy / politics / population) behind a
// compile-time DefinitionTable. Logic code queries the table by
// BalanceKey instead of naming a Balance constant, so tuning is a
// data-layer edit and every key is covered by the completeness test.
//
// Integer-valued knobs live in a second, type-safe table so callers
// keep integer semantics (loop bounds, modulo) without casts. The
// age-group mortality curve is exposed as its own indexed table.
// ============================================================
#ifndef CIVILIZATION_BALANCE_TABLE_H
#define CIVILIZATION_BALANCE_TABLE_H

#include <utility>

#include "Constants.h"
#include "contracts/DefinitionTable.h"

// Scalar balance knobs (double valued).
enum class BalanceKey {
    ADMIN_COST_PER_TILE,
    AI_BUILD_DUPLICATE_PENALTY,
    ALLY_JOIN_WAR_PROB,
    ARMY_EXTRA_FOOD_COST_PER_DIST,
    ARMY_EXTRA_GOLD_COST_PER_DIST,
    ARMY_FOOD_PER_UNIT,
    ARMY_GOLD_PER_UNIT,
    ATTACK_DEPLOYMENT_RATIO,
    BASE_POP_GROWTH_RATE,
    CARRYING_CAPACITY_PER_TECH,
    CARRYING_CAPACITY_PER_TILE,
    CARRYING_FACTOR_SCALE,
    CIV_LEVEL_BASE_UPGRADE_COST,
    CIV_LEVEL_DOWNGRADE_THRESHOLD_OFFSET,
    CIV_LEVEL_PER_LEVEL_INCREMENT,
    CIV_LEVEL_UPGRADE_THRESHOLD_OFFSET,
    COHESION_CHANGE_MAX_PER_TURN,
    COHESION_CIV_LEVEL_BONUS,
    COHESION_CULTURE_VARIANCE_PENALTY,
    COHESION_DIPLOMACY_BONUS,
    COHESION_HAPPINESS_FACTOR,
    COHESION_MAX,
    COHESION_MIN,
    COHESION_REBELLION_PENALTY,
    COHESION_REBELLION_PROB_MOD,
    COHESION_STABILITY_FACTOR,
    COHESION_STABILITY_RECOVERY_MOD,
    COHESION_WAR_PENALTY_PER_TURN,
    COST_ARCHERS,
    COST_CAVALRY,
    COST_INFANTRY,
    DIPLOMACY_MAX,
    DIPLOMACY_MIN,
    DISTANCE_PENALTY_FACTOR,
    FOOD_MORTALITY_FACTOR,
    FOOD_MORTALITY_THRESHOLD,
    FOREST_DEGRADE_PROB,
    GARRISON_CAPITAL_BONUS,
    GARRISON_DEFENSE_BONUS,
    GARRISON_DISTANCE_DECAY_RATE,
    GARRISON_MAX_RATIO,
    GARRISON_MIN_RATIO,
    GARRISON_SOURCE_MIN,
    GARRISON_SUPPORT_THRESHOLD,
    HAPPINESS_REBELLION_PROB_MULTIPLIER,
    HAPPINESS_REBELLION_TRIGGER,
    HUNTING_GOLD_FACTOR,
    ICE_AGE_NPP_PENALTY,
    INITIAL_COHESION,
    KING_DEATH_AGE_BASE,
    KING_DEATH_AGE_PER_YEAR,
    KING_DEATH_WAR_BONUS,
    MAX_MORTALITY,
    MEDICAL_MOD_FACTOR,
    MINERAL_DEPLETE_PROB,
    MIN_GROWTH_RATE,
    NON_SETTLEMENT_DEFENSE_RATIO,
    NPP_TO_FOOD_FACTOR,
    REBELLION_PROB,
    REBELLION_STABILITY_THRESHOLD,
    RECRUIT_STABILITY_PENALTY,
    REVOLUTION_PROB,
    REVOLUTION_STABILITY_THRESHOLD,
    ROAD_MAINTENANCE,
    SOIL_DEGRADE_PROB,
    STABILITY_FOOD_BAD,
    STABILITY_FOOD_GOOD,
    STABILITY_MORTALITY_FACTOR,
    STABILITY_MORTALITY_THRESHOLD,
    STABILITY_RECOVERY_HALF,
    STABILITY_TAX_PENALTY,
    STABILITY_TAX_THRESHOLD,
    STABILITY_WAR_PENALTY,
    SUPPORT_TRANSFER_RATIO,
    SUPPORT_TRAVEL_SPEED,
    TROOP_COUNTER_ARC_VS_CAV,
    TROOP_COUNTER_CAV_VS_INF,
    TROOP_COUNTER_INF_VS_ARC,
    WAR_ARMY_COST_MULTIPLIER,
    WAR_MORTALITY_FACTOR,
    WAR_STABILITY_DECAY,
    COUNT
};

constexpr std::pair<BalanceKey, double> kBalanceEntries[] = {
    {BalanceKey::ADMIN_COST_PER_TILE, Balance::ADMIN_COST_PER_TILE},
    {BalanceKey::AI_BUILD_DUPLICATE_PENALTY, Balance::AI_BUILD_DUPLICATE_PENALTY},
    {BalanceKey::ALLY_JOIN_WAR_PROB, Balance::ALLY_JOIN_WAR_PROB},
    {BalanceKey::ARMY_EXTRA_FOOD_COST_PER_DIST, Balance::ARMY_EXTRA_FOOD_COST_PER_DIST},
    {BalanceKey::ARMY_EXTRA_GOLD_COST_PER_DIST, Balance::ARMY_EXTRA_GOLD_COST_PER_DIST},
    {BalanceKey::ARMY_FOOD_PER_UNIT, Balance::ARMY_FOOD_PER_UNIT},
    {BalanceKey::ARMY_GOLD_PER_UNIT, Balance::ARMY_GOLD_PER_UNIT},
    {BalanceKey::ATTACK_DEPLOYMENT_RATIO, Balance::ATTACK_DEPLOYMENT_RATIO},
    {BalanceKey::BASE_POP_GROWTH_RATE, Balance::BASE_POP_GROWTH_RATE},
    {BalanceKey::CARRYING_CAPACITY_PER_TECH, Balance::CARRYING_CAPACITY_PER_TECH},
    {BalanceKey::CARRYING_CAPACITY_PER_TILE, Balance::CARRYING_CAPACITY_PER_TILE},
    {BalanceKey::CARRYING_FACTOR_SCALE, Balance::CARRYING_FACTOR_SCALE},
    {BalanceKey::CIV_LEVEL_BASE_UPGRADE_COST, Balance::CIV_LEVEL_BASE_UPGRADE_COST},
    {BalanceKey::CIV_LEVEL_DOWNGRADE_THRESHOLD_OFFSET, Balance::CIV_LEVEL_DOWNGRADE_THRESHOLD_OFFSET},
    {BalanceKey::CIV_LEVEL_PER_LEVEL_INCREMENT, Balance::CIV_LEVEL_PER_LEVEL_INCREMENT},
    {BalanceKey::CIV_LEVEL_UPGRADE_THRESHOLD_OFFSET, Balance::CIV_LEVEL_UPGRADE_THRESHOLD_OFFSET},
    {BalanceKey::COHESION_CHANGE_MAX_PER_TURN, Balance::COHESION_CHANGE_MAX_PER_TURN},
    {BalanceKey::COHESION_CIV_LEVEL_BONUS, Balance::COHESION_CIV_LEVEL_BONUS},
    {BalanceKey::COHESION_CULTURE_VARIANCE_PENALTY, Balance::COHESION_CULTURE_VARIANCE_PENALTY},
    {BalanceKey::COHESION_DIPLOMACY_BONUS, Balance::COHESION_DIPLOMACY_BONUS},
    {BalanceKey::COHESION_HAPPINESS_FACTOR, Balance::COHESION_HAPPINESS_FACTOR},
    {BalanceKey::COHESION_MAX, Balance::COHESION_MAX},
    {BalanceKey::COHESION_MIN, Balance::COHESION_MIN},
    {BalanceKey::COHESION_REBELLION_PENALTY, Balance::COHESION_REBELLION_PENALTY},
    {BalanceKey::COHESION_REBELLION_PROB_MOD, Balance::COHESION_REBELLION_PROB_MOD},
    {BalanceKey::COHESION_STABILITY_FACTOR, Balance::COHESION_STABILITY_FACTOR},
    {BalanceKey::COHESION_STABILITY_RECOVERY_MOD, Balance::COHESION_STABILITY_RECOVERY_MOD},
    {BalanceKey::COHESION_WAR_PENALTY_PER_TURN, Balance::COHESION_WAR_PENALTY_PER_TURN},
    {BalanceKey::COST_ARCHERS, Balance::COST_ARCHERS},
    {BalanceKey::COST_CAVALRY, Balance::COST_CAVALRY},
    {BalanceKey::COST_INFANTRY, Balance::COST_INFANTRY},
    {BalanceKey::DIPLOMACY_MAX, Balance::DIPLOMACY_MAX},
    {BalanceKey::DIPLOMACY_MIN, Balance::DIPLOMACY_MIN},
    {BalanceKey::DISTANCE_PENALTY_FACTOR, Balance::DISTANCE_PENALTY_FACTOR},
    {BalanceKey::FOOD_MORTALITY_FACTOR, Balance::FOOD_MORTALITY_FACTOR},
    {BalanceKey::FOOD_MORTALITY_THRESHOLD, Balance::FOOD_MORTALITY_THRESHOLD},
    {BalanceKey::FOREST_DEGRADE_PROB, Balance::FOREST_DEGRADE_PROB},
    {BalanceKey::GARRISON_CAPITAL_BONUS, Balance::GARRISON_CAPITAL_BONUS},
    {BalanceKey::GARRISON_DEFENSE_BONUS, Balance::GARRISON_DEFENSE_BONUS},
    {BalanceKey::GARRISON_DISTANCE_DECAY_RATE, Balance::GARRISON_DISTANCE_DECAY_RATE},
    {BalanceKey::GARRISON_MAX_RATIO, Balance::GARRISON_MAX_RATIO},
    {BalanceKey::GARRISON_MIN_RATIO, Balance::GARRISON_MIN_RATIO},
    {BalanceKey::GARRISON_SOURCE_MIN, Balance::GARRISON_SOURCE_MIN},
    {BalanceKey::GARRISON_SUPPORT_THRESHOLD, Balance::GARRISON_SUPPORT_THRESHOLD},
    {BalanceKey::HAPPINESS_REBELLION_PROB_MULTIPLIER, Balance::HAPPINESS_REBELLION_PROB_MULTIPLIER},
    {BalanceKey::HAPPINESS_REBELLION_TRIGGER, Balance::HAPPINESS_REBELLION_TRIGGER},
    {BalanceKey::HUNTING_GOLD_FACTOR, Balance::HUNTING_GOLD_FACTOR},
    {BalanceKey::ICE_AGE_NPP_PENALTY, Balance::ICE_AGE_NPP_PENALTY},
    {BalanceKey::INITIAL_COHESION, Balance::INITIAL_COHESION},
    {BalanceKey::KING_DEATH_AGE_BASE, Balance::KING_DEATH_AGE_BASE},
    {BalanceKey::KING_DEATH_AGE_PER_YEAR, Balance::KING_DEATH_AGE_PER_YEAR},
    {BalanceKey::KING_DEATH_WAR_BONUS, Balance::KING_DEATH_WAR_BONUS},
    {BalanceKey::MAX_MORTALITY, Balance::MAX_MORTALITY},
    {BalanceKey::MEDICAL_MOD_FACTOR, Balance::MEDICAL_MOD_FACTOR},
    {BalanceKey::MINERAL_DEPLETE_PROB, Balance::MINERAL_DEPLETE_PROB},
    {BalanceKey::MIN_GROWTH_RATE, Balance::MIN_GROWTH_RATE},
    {BalanceKey::NON_SETTLEMENT_DEFENSE_RATIO, Balance::NON_SETTLEMENT_DEFENSE_RATIO},
    {BalanceKey::NPP_TO_FOOD_FACTOR, Balance::NPP_TO_FOOD_FACTOR},
    {BalanceKey::REBELLION_PROB, Balance::REBELLION_PROB},
    {BalanceKey::REBELLION_STABILITY_THRESHOLD, Balance::REBELLION_STABILITY_THRESHOLD},
    {BalanceKey::RECRUIT_STABILITY_PENALTY, Balance::RECRUIT_STABILITY_PENALTY},
    {BalanceKey::REVOLUTION_PROB, Balance::REVOLUTION_PROB},
    {BalanceKey::REVOLUTION_STABILITY_THRESHOLD, Balance::REVOLUTION_STABILITY_THRESHOLD},
    {BalanceKey::ROAD_MAINTENANCE, Balance::ROAD_MAINTENANCE},
    {BalanceKey::SOIL_DEGRADE_PROB, Balance::SOIL_DEGRADE_PROB},
    {BalanceKey::STABILITY_FOOD_BAD, Balance::STABILITY_FOOD_BAD},
    {BalanceKey::STABILITY_FOOD_GOOD, Balance::STABILITY_FOOD_GOOD},
    {BalanceKey::STABILITY_MORTALITY_FACTOR, Balance::STABILITY_MORTALITY_FACTOR},
    {BalanceKey::STABILITY_MORTALITY_THRESHOLD, Balance::STABILITY_MORTALITY_THRESHOLD},
    {BalanceKey::STABILITY_RECOVERY_HALF, Balance::STABILITY_RECOVERY_HALF},
    {BalanceKey::STABILITY_TAX_PENALTY, Balance::STABILITY_TAX_PENALTY},
    {BalanceKey::STABILITY_TAX_THRESHOLD, Balance::STABILITY_TAX_THRESHOLD},
    {BalanceKey::STABILITY_WAR_PENALTY, Balance::STABILITY_WAR_PENALTY},
    {BalanceKey::SUPPORT_TRANSFER_RATIO, Balance::SUPPORT_TRANSFER_RATIO},
    {BalanceKey::SUPPORT_TRAVEL_SPEED, Balance::SUPPORT_TRAVEL_SPEED},
    {BalanceKey::TROOP_COUNTER_ARC_VS_CAV, Balance::TROOP_COUNTER_ARC_VS_CAV},
    {BalanceKey::TROOP_COUNTER_CAV_VS_INF, Balance::TROOP_COUNTER_CAV_VS_INF},
    {BalanceKey::TROOP_COUNTER_INF_VS_ARC, Balance::TROOP_COUNTER_INF_VS_ARC},
    {BalanceKey::WAR_ARMY_COST_MULTIPLIER, Balance::WAR_ARMY_COST_MULTIPLIER},
    {BalanceKey::WAR_MORTALITY_FACTOR, Balance::WAR_MORTALITY_FACTOR},
    {BalanceKey::WAR_STABILITY_DECAY, Balance::WAR_STABILITY_DECAY},
};

constexpr auto kBalanceDefinitions = make_definition_table(kBalanceEntries);

// O(1) lookup in DefinitionTable requires BalanceKey enumerators to be dense
// and kBalanceEntries to be ordered by enumerator. A mis-ordered/renumbered
// enum fails the build instead of silently returning wrong values.
static_assert(entries_are_dense(kBalanceEntries),
              "BalanceKey must be dense and kBalanceEntries ordered by key");

// Integer balance knobs (counts / intervals).
enum class BalanceCountKey {
    AGE_GROUP_COUNT,
    CIV_LEVEL_STABILIZE_TURNS,
    DESERTED_POP_THRESHOLD,
    MIN_SETTLEMENT_POP,
    SOIL_RECOVER_INTERVAL,
    SUPPORT_MAX_SEARCH_RADIUS,
    WORKERS_PER_BUILDING,
    COUNT
};

constexpr std::pair<BalanceCountKey, int> kBalanceCountEntries[] = {
    {BalanceCountKey::AGE_GROUP_COUNT, Balance::AGE_GROUP_COUNT},
    {BalanceCountKey::CIV_LEVEL_STABILIZE_TURNS, Balance::CIV_LEVEL_STABILIZE_TURNS},
    {BalanceCountKey::DESERTED_POP_THRESHOLD, Balance::DESERTED_POP_THRESHOLD},
    {BalanceCountKey::MIN_SETTLEMENT_POP, Balance::MIN_SETTLEMENT_POP},
    {BalanceCountKey::SOIL_RECOVER_INTERVAL, Balance::SOIL_RECOVER_INTERVAL},
    {BalanceCountKey::SUPPORT_MAX_SEARCH_RADIUS, Balance::SUPPORT_MAX_SEARCH_RADIUS},
    {BalanceCountKey::WORKERS_PER_BUILDING, Balance::WORKERS_PER_BUILDING},
};

constexpr auto kBalanceCounts = make_definition_table(kBalanceCountEntries);

static_assert(entries_are_dense(kBalanceCountEntries),
              "BalanceCountKey must be dense and kBalanceCountEntries ordered by key");

// Age-group mortality curve (index -> per-turn base mortality).
constexpr std::pair<int, double> kAgeMortalityEntries[] = {
    {0, Balance::BASE_MORTALITY[0]},
    {1, Balance::BASE_MORTALITY[1]},
    {2, Balance::BASE_MORTALITY[2]},
    {3, Balance::BASE_MORTALITY[3]},
    {4, Balance::BASE_MORTALITY[4]},
    {5, Balance::BASE_MORTALITY[5]},
    {6, Balance::BASE_MORTALITY[6]},
    {7, Balance::BASE_MORTALITY[7]},
    {8, Balance::BASE_MORTALITY[8]},
};

constexpr auto kAgeMortality = make_definition_table(kAgeMortalityEntries);

static_assert(entries_are_dense(kAgeMortalityEntries),
              "age-mortality table keys must be dense (0..AGE_GROUP_COUNT-1)");

#endif // CIVILIZATION_BALANCE_TABLE_H
