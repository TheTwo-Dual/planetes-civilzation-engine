// ============================================================
// AIDecision.cpp - 王国 AI 效用决策模型实现
// 文明模拟程序 v2.0.0（C++14）
// ============================================================
#include <algorithm>
#include <unordered_set>
#include <cmath>
#include <sstream>
#include <string>

#include "AIDecision.h"
#include "Common.h"
#include "contracts/ContractAdapters.h"

namespace AIDecision {

static double clamp01(double v) {
    if (v < 0.0) return 0.0;
    if (v > 1.0) return 1.0;
    return v;
}

// U1: king's accumulated memory emotion against a target kingdom
double king_memory_hatred(const Kingdom& king, int target_kingdom_id) {
    double total = 0.0;
    for (const auto& m : king.ruler.memories) {
        if (m.target_kingdom_id == target_kingdom_id) total += m.emotion;
    }
    return total;
}

// U1: causal narrative for a revenge-driven declaration
std::string revenge_war_narrative(const Kingdom& attacker, const Kingdom& defender) {
    std::ostringstream oss;
    oss << attacker.name << " 的国王 " << attacker.ruler.name
        << " 无法忘记 " << defender.name << " 带来的屈辱，集结大军向 "
        << defender.name << " 复仇！";
    return oss.str();
}

// U2: the active commander harboring the deepest hatred toward a target
std::string faction_war_hawk_leader(const Kingdom& k, int target_kingdom_id) {
    std::string leader;
    double deepest = 0.0;
    bool first = true;
    for (const auto& c : k.military.commanders) {
        if (!c.active) continue;
        double sum = 0.0;
        for (const auto& m : c.memories) {
            if (m.target_kingdom_id == target_kingdom_id) sum += m.emotion;
        }
        if (first || sum < deepest) { deepest = sum; leader = c.name; first = false; }
    }
    return leader;
}

// U2: causal narrative for a war instigated by a war-hawk faction
std::string faction_war_narrative(const Kingdom& attacker, const Kingdom& defender) {
    std::string leader = "主战派";
    if (attacker.has_flag("faction_war_hawks")) {
        std::string l = faction_war_hawk_leader(attacker, defender.id);
        if (!l.empty()) leader = l;
    }
    std::ostringstream oss;
    oss << "在 " << leader << " 的煽动下，" << attacker.name
        << " 向 " << defender.name << " 开战！";
    return oss.str();
}

Assessment assess(const GameContext& ctx, const Kingdom& k) {
    Assessment a;

    // ---------- 邻国与威胁 ----------
    WorldQueryAdapter world(ctx);
    WarQueryAdapter war(ctx);
    DiplomacyQueryAdapter diplo(ctx);
    const int self_id = k.id;

    std::unordered_set<int> neighbors;
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    for (int idx : k.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        for (int d = 0; d < 4; ++d) {
            int nx = x + dx[d];
            int ny = y + dy[d];
            if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
            int ow = world.owner_at(nx, ny);
            if (ow >= 0 && ow != self_id) neighbors.insert(ow);
        }
    }
    a.neighbor_count = static_cast<int>(neighbors.size());

    double hostility_sum = 0.0;
    for (int nid : neighbors) {
        double rel = diplo.relation(self_id, nid);
        hostility_sum += std::max(0.0, (Balance::DIPLOMACY_NEUTRAL_BASE - rel) /
                                       Balance::DIPLOMACY_NEUTRAL_BASE);
    }
    a.hostility = clamp01(hostility_sum / Balance::AI_HOSTILITY_NORMALIZER);

    a.war_count = war.war_count(self_id);
    a.at_war = a.war_count > 0;
    a.threat = clamp01(a.war_count * Balance::AI_WAR_THREAT +
                       a.hostility * Balance::AI_HOSTILITY_THREAT);

    // ---------- 资源与结构 ----------
    KingdomQueryAdapter self(k);
    int pop = self.total_population();
    a.food_per_pop = (pop > 0) ? (self.food() / pop) : Balance::DEFAULT_FOOD_PER_POP;
    a.gold_per_pop = (pop > 0) ? (self.gold() / pop) : Balance::DEFAULT_GOLD_PER_POP;
    a.army_per_pop = (pop > 0) ? (self.army() / pop) : 0.0;
    a.stability_norm = clamp01(self.stability() / MAX_STABILITY);

    // ---------- 需求评估 ----------
    double army_gap = std::max(0.0, (Balance::AI_ARMY_PER_POP_TARGET - a.army_per_pop) /
                                    Balance::AI_ARMY_PER_POP_TARGET);
    a.security_need = clamp01(std::max(a.threat, army_gap * Balance::AI_ARMY_GAP_WEIGHT));
    a.sustenance_need = clamp01((Balance::AI_FOOD_TARGET - a.food_per_pop) / Balance::AI_FOOD_TARGET);
    a.wealth_need = clamp01((Balance::AI_GOLD_TARGET - a.gold_per_pop) / Balance::AI_GOLD_TARGET);
    a.order_need = clamp01(1.0 - a.stability_norm);
    a.knowledge_need = clamp01(1.0 - self.tech_level() / MAX_TECH_LEVEL);

    double gold_surplus = std::max(0.0, a.gold_per_pop - Balance::AI_EXPANSION_GOLD_TARGET) /
                          Balance::AI_EXPANSION_GOLD_TARGET;
    double room = (self.settlements().size() < (size_t)MAX_SETTLEMENTS_PER_KINGDOM) ? 1.0 : 0.0;
    a.expansion_need = clamp01(gold_surplus) * (1.0 - a.threat) *
                       (0.5 + 0.5 * k.personality.industriousness) * room;
    return a;
}

double mobilization_ratio(const Assessment& a, const Kingdom& k) {
    double need = a.security_need;
    if (a.at_war) need = std::max(need, Balance::AI_WARTIME_MOBILIZE_FLOOR);
    double will = Balance::AI_WILL_BASE + Balance::AI_WILL_INDUSTRY_W * k.personality.industriousness;
    return clamp01((Balance::AI_MOBILIZE_FLOOR +
                    (1.0 - Balance::AI_MOBILIZE_FLOOR) * need) * will);
}

double supply_station_value(const Assessment& a, const Kingdom& k) {
    int pop = k.total_population();
    double army_norm = (pop > 0)
        ? clamp01((k.military.army() / pop) / Balance::AI_ARMY_PER_POP_TARGET) : 0.0;
    double value = Balance::AI_SUPPLY_SECURITY_W * a.security_need +
                   Balance::AI_SUPPLY_EXPANSION_W * a.expansion_need +
                   Balance::AI_SUPPLY_ARMY_W * army_norm;
    return clamp01(value);
}

double war_utility(const Assessment& attacker_ai, const Kingdom& attacker,
                   const Kingdom& defender) {
    double u = Balance::AI_WAR_BASE;
    u += Balance::AI_WAR_AGGRESSION_W * attacker.personality.aggression;
    double sim = cosine_similarity(attacker.culture.values, defender.culture.values);
    u += Balance::AI_WAR_CULTURE_W * (1.0 - sim);
    double ratio = (attacker.military.army() + 1.0) / (defender.military.army() + 1.0);
    u += Balance::AI_WAR_ADVANTAGE_W *
         clamp01((ratio - 1.0) / Balance::AI_WAR_ADVANTAGE_SPAN);
    u -= Balance::AI_WAR_CIV_W * (attacker.civilization.level + defender.civilization.level);
    u -= Balance::AI_WAR_EXPOSURE_W * attacker_ai.threat;
    // Q1: wonder temptation
    if (!defender.territory.wonders_built.empty()) {
        u += Balance::AI_WONDER_TEMPTATION;
    }
    // Q1: overwhelming force
    double attacker_army = attacker.military.army();
    double def_army = defender.military.army();
    if (attacker_army > def_army * Balance::AI_WAR_OVERWHELM_RATIO) {
        u += Balance::AI_WAR_OVERWHELM_BONUS;
    }
    else if (attacker_army < def_army * Balance::AI_WAR_UNDERDOG_RATIO) {
        u -= Balance::AI_WAR_UNDERDOG_PENALTY;
    }
    // Q1: prey on troubles
    if (defender.population.plague_timer > 0 || defender.economy.gold < 0.0) {
        u += Balance::AI_WAR_PREY_BONUS;
    }
    // U1: deep personal hatred against the defender greatly magnifies war intent
    if (king_memory_hatred(attacker, defender.id) < Balance::MEMORY_REVENGE_HATRED_THRESHOLD) {
        u += Balance::AI_WAR_REVENGE_BONUS;
    }
    // U2: faction politics
    if (attacker.has_flag("faction_war_hawks")) {
        u += Balance::AI_WAR_WARHAWK_BONUS;
    }
    if (attacker.has_flag("faction_doves")) {
        u -= Balance::AI_WAR_DOVE_PENALTY;
    }
    return clamp01(u);
}

double peace_willingness(const Kingdom& a_k, const Kingdom& b_k, double exhaustion_avg) {
    double ratio = (a_k.military.army() + 1.0) / (b_k.military.army() + 1.0);
    double stab = clamp01((a_k.politics.stability + b_k.politics.stability) / (2.0 * MAX_STABILITY));
    double exh = clamp01(exhaustion_avg / Balance::AI_PEACE_EXHAUSTION_NORM);
    double w = Balance::AI_PEACE_ARMY_W * clamp01(1.0 - ratio) +
               Balance::AI_PEACE_STABILITY_W * stab +
               Balance::AI_PEACE_EXHAUSTION_W * exh +
               Balance::AI_PEACE_DIPLO_W * (a_k.effective_diplomacy() + b_k.effective_diplomacy()) * 0.5 -
               Balance::AI_PEACE_AGGRESSION_W * (a_k.personality.aggression + b_k.personality.aggression) * 0.5;
    return clamp01(w);
}

} // namespace AIDecision
