#include "test_framework.h"

#include <cmath>
#include <string>

#include "Constants.h"
#include "Common.h"
#include "Types.h"
#include "Kingdom.h"
#include "GameContext.h"
#include "SystemCalc.h"
#include "WorldData.h"
#include "PoliticsSystem.h"

TEST_CASE(systemcalc_era_factor_is_pure) {
    // 远古阶段：目标时代 0，容忍 0.5
    CHECK_EQ(SystemCalc::tech_era_factor(0.0, 0), Balance::ERA_NORMAL_FACTOR);
    CHECK_EQ(SystemCalc::tech_era_factor(0.0, 1), Balance::ERA_AHEAD_FACTOR);

    // 古典阶段：目标 1.0
    CHECK_EQ(SystemCalc::tech_era_factor(Balance::ERA_LEVEL_CLASSICAL, 1), Balance::ERA_NORMAL_FACTOR);
    CHECK_EQ(SystemCalc::tech_era_factor(Balance::ERA_LEVEL_CLASSICAL, 2), Balance::ERA_AHEAD_FACTOR);

    // 中世纪阶段：目标 2.0
    CHECK_EQ(SystemCalc::tech_era_factor(Balance::ERA_LEVEL_MEDIEVAL, 2), Balance::ERA_NORMAL_FACTOR);
    CHECK_EQ(SystemCalc::tech_era_factor(Balance::ERA_LEVEL_MEDIEVAL, 3), Balance::ERA_AHEAD_FACTOR);

    // 文艺复兴阶段：目标 3.0
    CHECK_EQ(SystemCalc::tech_era_factor(Balance::ERA_LEVEL_RENAISSANCE, 3), Balance::ERA_NORMAL_FACTOR);
}

TEST_CASE(systemcalc_research_points_pure) {
    Kingdom k;
    k.personality.industriousness = 1.0;
    k.mods.research_mod = 1.0;
    k.war.timer = 0;
    k.tech.level = 0.0;
    CHECK(std::abs(SystemCalc::tech_research_points(k) - Balance::RESEARCH_BASE_POINTS) < 1e-12);

    // 战时折损
    k.war.timer = 1;
    CHECK(std::abs(SystemCalc::tech_research_points(k)
                   - Balance::RESEARCH_BASE_POINTS * Balance::TECH_WAR_RESEARCH_PENALTY) < 1e-12);
    k.war.timer = 0;

    // 瓶颈衰减：tech_level=6 -> penalty = 1 - 1*0.15 = 0.85
    k.tech.level = Balance::TECH_BOTTLENECK_START_LEVEL + 1.0;
    double penalty = 1.0 - Balance::TECH_BOTTLENECK_PER_LEVEL;
    CHECK(std::abs(SystemCalc::tech_research_points(k)
                   - Balance::RESEARCH_BASE_POINTS * penalty) < 1e-12);
}

TEST_CASE(systemcalc_candidate_and_discovery) {
    double score = SystemCalc::tech_candidate_score(2.0, 50.0, Balance::ERA_NORMAL_FACTOR);
    CHECK(std::abs(score - 2.0 * (1.0 + 50.0 * Balance::URGENCY_WEIGHT) * Balance::ERA_NORMAL_FACTOR) < 1e-12);

    TechNode tech;
    tech.weight = 1.0;
    tech.globally_discovered = false;
    CHECK(std::abs(SystemCalc::tech_discovery_probability(tech, 1.0) - Balance::TECH_DISCOVERY_BASE) < 1e-12);

    tech.globally_discovered = true;
    CHECK(std::abs(SystemCalc::tech_discovery_probability(tech, 1.0)
                   - Balance::TECH_DISCOVERY_BASE * Balance::TECH_GLOBAL_DISCOVERY_MULT) < 1e-12);

    // 上限截断
    TechNode heavy;
    heavy.weight = 1000.0;
    CHECK(std::abs(SystemCalc::tech_discovery_probability(heavy, 1.0) - Balance::TECH_DISCOVERY_MAX_PROB) < 1e-12);

    Kingdom from;
    from.civilization.level = 0;
    double p = SystemCalc::tech_spread_probability(from, 0.0);
    CHECK(std::abs(p - Balance::TECH_SPREAD_PROB * Balance::TECH_SPREAD_DIPLO_BASE) < 1e-12);
}

TEST_CASE(systemcalc_at_war_query) {
    GameContext ctx;
    ctx.resize_matrices(3);
    Kingdom a; a.id = 0;
    Kingdom b; b.id = 1;
    CHECK(!SystemCalc::at_war(ctx, a, b));
    ctx.warMatrix[0][1] = 1;
    CHECK(SystemCalc::at_war(ctx, a, b));
    ctx.warMatrix[0][1] = 0;
    ctx.warMatrix[1][0] = 1;
    CHECK(SystemCalc::at_war(ctx, a, b));
}

TEST_CASE(systemcalc_share_border_query) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(3);

    Kingdom a; a.id = 0;
    Kingdom b; b.id = 1;
    a.territory.tiles.insert(linear_index(5, 5, WORLD_WIDTH));
    b.territory.tiles.insert(linear_index(6, 5, WORLD_WIDTH));
    ctx.ownerMap[5][6] = b.id;
    CHECK(SystemCalc::kingdoms_share_border(ctx, a, b));

    Kingdom far; far.id = 2;
    far.territory.tiles.insert(linear_index(500, 500, WORLD_WIDTH));
    CHECK(!SystemCalc::kingdoms_share_border(ctx, a, far));
}

TEST_CASE(systemcalc_stability_war_timer_penalty_single) {
    // A kingdom with only k.war.timer set must lose exactly one
    // min(20, timer * WAR_STABILITY_DECAY) of stability per turn;
    // the war-timer penalty must not be applied twice.
    GameContext ctx;
    ctx.resize_matrices(1);
    WorldData world;
    Kingdom k;
    k.id = 0;
    k.politics.cohesion = 50.0;

    k.war.timer = 0;
    update_stability(ctx, k, world, 0);
    double base = k.politics.stability;

    k.war.timer = 1;
    update_stability(ctx, k, world, 1);
    double penalty = base - k.politics.stability;

    CHECK(std::abs(penalty - Balance::WAR_STABILITY_DECAY) < 1e-9);
}
