// ============================================================
// SystemCalc.cpp - 核心系统纯函数接口实现
// 文明模拟程序 v1.0.0.0（C++14）
// ============================================================
#include <algorithm>
#include <set>

#include "SystemCalc.h"
#include "contracts/ContractAdapters.h"

namespace SystemCalc {

bool at_war(const GameContext& ctx, const Kingdom& a, const Kingdom& b) {
    WarQueryAdapter war(ctx);
    return war.is_at_war(a.id, b.id);
}

bool kingdom_at_war(const GameContext& ctx, const Kingdom& k) {
    WarQueryAdapter war(ctx);
    if (war.war_count(k.id) > 0) return true;
    // warMatrix is symmetric by construction, but tolerate a one-sided entry so
    // a query never depends on which kingdom happened to be written first.
    for (int other = 0; other < war.kingdom_count(); ++other) {
        if (other != k.id && war.is_at_war(k.id, other)) return true;
    }
    return false;
}

bool kingdoms_share_border(const GameContext& ctx, const Kingdom& a, const Kingdom& b) {
    // 战争是对称关系，只需从一个方向判断即与另一向一致。
    // 固定从领土更小的一方出发，在不改变复杂度的前提下尽量减少格点考察。
    const Kingdom* from = &a;
    const Kingdom* to = &b;
    if (b.territory.tiles.size() < a.territory.tiles.size()) {
        from = &b;
        to = &a;
    }
    WorldQueryAdapter world(ctx);
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    for (int idx_a : from->territory.tiles) {
        int x = idx_a % WORLD_WIDTH;
        int y = idx_a / WORLD_WIDTH;
        for (int d = 0; d < 4; ++d) {
            int nx = x + dx[d];
            int ny = y + dy[d];
            if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
            if (world.owner_at(nx, ny) == to->id) return true;
        }
    }
    return false;
}

double tech_research_points(const Kingdom& k, bool at_war) {
    double research_points = Balance::RESEARCH_BASE_POINTS * k.personality.industriousness;
    research_points *= k.mods.research_mod;

    // S1: 识字率反哺科技
    double literacy_bonus = 1.0;
    if (k.population.literacy > 0.5) {
        // 线性插值：0.5->0.2, 0.9->0.5
        double t = (k.population.literacy - 0.5) / 0.4;
        if (t < 0.0) t = 0.0;
        if (t > 1.0) t = 1.0;
        literacy_bonus = 1.0 + 0.2 + t * 0.3;
    }
    research_points *= literacy_bonus;

    if (at_war) research_points *= Balance::TECH_WAR_RESEARCH_PENALTY;

    // 科技瓶颈衰减
    if (k.tech.level > Balance::TECH_BOTTLENECK_START_LEVEL) {
        double penalty = 1.0 - (k.tech.level - Balance::TECH_BOTTLENECK_START_LEVEL) * Balance::TECH_BOTTLENECK_PER_LEVEL;
        penalty = std::max(Balance::TECH_BOTTLENECK_MIN_PENALTY, penalty);
        research_points *= penalty;
    }
    // 建筑/科技提供的直接研究点（学院、图书馆），不受瓶颈衰减影响
    research_points += k.mods.research_points_flat;
    return research_points;
}

bool tech_is_expanding(const Kingdom& k, int turn) {
    return (turn - k.last_auto_settlement_turn) <= Balance::EXPANSION_URGENCY_WINDOW;
}

double tech_threat(const GameContext& ctx, const Kingdom& k) {
    WarQueryAdapter war(ctx);
    WorldQueryAdapter world(ctx);
    DiplomacyQueryAdapter diplo(ctx);

    double threat = Balance::THREAT_PER_WAR * war.war_count(k.id);
    std::set<int> neighbors;
    const int nb_dx[4] = {1, -1, 0, 0};
    const int nb_dy[4] = {0, 0, 1, -1};
    for (int idx : k.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        for (int di = 0; di < 4; ++di) {
            int nx = x + nb_dx[di];
            int ny = y + nb_dy[di];
            if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
            int ow = world.owner_at(nx, ny);
            if (ow >= 0 && ow != k.id) neighbors.insert(ow);
        }
    }
    double hostility = 0.0;
    for (int nid : neighbors) {
        double rel = diplo.relation(k.id, nid);
        hostility += std::max(0.0, (Balance::DIPLOMACY_NEUTRAL_BASE - rel) / Balance::DIPLOMACY_NEUTRAL_BASE);
    }
    threat += std::min(Balance::HOSTILITY_MAX, hostility * Balance::HOSTILITY_SCALE);
    threat = std::min(Balance::THREAT_MAX, threat);
    return threat;
}

std::map<std::string, double> tech_domain_urgency(
        const Kingdom& k, double threat, bool at_war, bool expanding, const WorldData& world) {
    int total_pop = k.total_population();
    double food_per_pop = (total_pop > 0) ? (k.population.food / total_pop) : Balance::DEFAULT_FOOD_PER_POP;
    double gold_per_pop = (total_pop > 0) ? (k.economy.treasury / total_pop) : Balance::DEFAULT_GOLD_PER_POP;
    double mortality = k.get_mortality_rate();

    std::map<std::string, double> U;
    U["General"]     = Balance::URGENCY_BASE + std::max(0.0, Balance::URGENCY_LOW_TECH_LEVEL - k.tech.level) * Balance::URGENCY_LOW_TECH_SCALE;
    U["Agriculture"] = Balance::URGENCY_BASE + std::max(0.0, Balance::URGENCY_FOOD_TARGET - food_per_pop) * Balance::URGENCY_FOOD_SCALE;
    U["Industry"]    = Balance::URGENCY_INDUSTRY_BASE + (k.economy.treasury > Balance::URGENCY_GOLD_RICH_THRESHOLD ? Balance::URGENCY_GOLD_RICH_BONUS : 0.0) + (expanding ? Balance::URGENCY_EXPANDING_BONUS : 0.0);
    U["Military"]    = Balance::URGENCY_BASE + threat * Balance::URGENCY_THREAT_SCALE + (at_war ? Balance::URGENCY_WAR_BONUS : 0.0);
    U["Naval"]       = k.has_coastal_settlement(world) ? (Balance::URGENCY_NAVAL_BASE + std::max(0.0, Balance::URGENCY_NAVAL_GOLD_TARGET - gold_per_pop) * Balance::URGENCY_NAVAL_SCALE) : Balance::URGENCY_NAVAL_LAND;
    U["Economy"]     = Balance::URGENCY_BASE + std::max(0.0, Balance::URGENCY_ECONOMY_GOLD_TARGET - gold_per_pop) * Balance::URGENCY_ECONOMY_SCALE;
    U["Culture"]     = Balance::URGENCY_BASE + std::max(0.0, Balance::URGENCY_CULTURE_TARGET - k.politics.cohesion) * Balance::URGENCY_CULTURE_SCALE;
    U["Politics"]    = Balance::URGENCY_BASE + std::max(0.0, Balance::URGENCY_POLITICS_TARGET - k.politics.stability) * Balance::URGENCY_POLITICS_SCALE + threat * Balance::URGENCY_POLITICS_THREAT;
    U["Medicine"]    = Balance::URGENCY_BASE + std::max(0.0, mortality - Balance::URGENCY_MEDICINE_TARGET) * Balance::URGENCY_MEDICINE_SCALE;
    if (at_war) {
        U["Agriculture"] *= Balance::URGENCY_WAR_AGRI_MULT;
        U["Culture"] *= Balance::URGENCY_WAR_CULTURE_MULT;
        U["Naval"] *= Balance::URGENCY_WAR_NAVAL_MULT;
    }
    for (auto& kv : U) kv.second = std::max(Balance::URGENCY_MIN, kv.second);
    return U;
}

double tech_era_factor(double tech_level, int tech_era) {
    double era_target = 0.0;
    if (tech_level >= Balance::ERA_LEVEL_RENAISSANCE) era_target = Balance::ERA_TARGET_RENAISSANCE;
    else if (tech_level >= Balance::ERA_LEVEL_MEDIEVAL) era_target = Balance::ERA_TARGET_MEDIEVAL;
    else if (tech_level >= Balance::ERA_LEVEL_CLASSICAL) era_target = Balance::ERA_TARGET_CLASSICAL;
    return (tech_era > era_target + Balance::ERA_AHEAD_TOLERANCE) ? Balance::ERA_AHEAD_FACTOR : Balance::ERA_NORMAL_FACTOR;
}

double tech_candidate_score(double weight, double urgency, double era_factor) {
    return weight * (1.0 + urgency * Balance::URGENCY_WEIGHT) * era_factor;
}

double tech_discovery_probability(const TechNode& tech, double industriousness) {
    double discovery_prob = tech.weight * Balance::TECH_DISCOVERY_BASE * industriousness;
    if (tech.globally_discovered) discovery_prob *= Balance::TECH_GLOBAL_DISCOVERY_MULT;
    discovery_prob = std::min(Balance::TECH_DISCOVERY_MAX_PROB, discovery_prob);
    return discovery_prob;
}

double tech_spread_probability(const Kingdom& from, double raw_diplomacy) {
    double spread_dipl = std::min(1.0, std::max(0.0, raw_diplomacy));
    double base_prob = Balance::TECH_SPREAD_PROB * (Balance::TECH_SPREAD_DIPLO_BASE + spread_dipl * Balance::TECH_SPREAD_DIPLO_SCALE) * (1.0 + from.civilization.level * Balance::TECH_SPREAD_CIV_LEVEL_SCALE);
    base_prob = std::min(Balance::TECH_SPREAD_MAX_PROB, base_prob);
    return base_prob;
}

} // namespace SystemCalc
