#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <array>
#include <random>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cfloat>
#include <climits>
#include <limits>
#include <queue>
#include <unordered_set>
#include <unordered_map>
#include <memory>
#include <functional>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <map>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "TechSystem.h"
#include "SystemCalc.h"
#include "TechData.h"
#include "GlobalState.h"
#include "Common.h"
#include "DataRegistry.h"
#include "contracts/ContractAdapters.h"
#include "PersonSystem.h"

namespace {

const Settlement* find_city(const Kingdom& k, int settlement_id) {
    for (const Settlement& settlement : k.territory.settlements) {
        if (settlement.id == settlement_id) return &settlement;
    }
    return nullptr;
}

int count_scholars(const GameContext& ctx, const Kingdom& k) {
    int count = 0;
    for (const Person& person : ctx.persons) {
        if (person.is_alive && person.is_scholar && person.kingdom_id == k.id) ++count;
    }
    return count;
}

int required_scholars_for_era(TechEra era) {
    if (era == TechEra::CLASSICAL) return 1;
    if (era == TechEra::MEDIEVAL) return 2;
    if (era == TechEra::RENAISSANCE) return 4;
    return 0;
}

}  // namespace

double scholar_research_points(const GameContext& ctx, const Kingdom& k, int turn) {
    double total = 0.0;
    for (const Person& person : ctx.persons) {
        if (!person.is_alive || !person.is_scholar || person.kingdom_id != k.id) continue;
        const Settlement* city = find_city(k, person.settlement_id);
        double education_bonus = 1.0 + k.population.literacy * 0.25;
        double suppression = 1.0;
        if (city != nullptr) {
            education_bonus += PersonSystem::settlement_education_score(*city) * 0.35;
            if (city->is_besieged || city->famine_cooldown_until > turn ||
                city->plague_timer > 0) {
                suppression *= 0.5;
            }
        }
        if (person.pressure >= 65.0) suppression *= 0.5;
        if (k.population.food <= 0.0) suppression *= 0.5;
        education_bonus = std::min(3.0, education_bonus);
        total += person.research_skill * Balance::SCHOLAR_RESEARCH_PER_SKILL *
                 education_bonus * suppression;
    }
    total *= k.mods.research_mod;
    if (SystemCalc::kingdom_at_war(ctx, k)) {
        total *= Balance::TECH_WAR_RESEARCH_PENALTY;
    }
    if (k.economy.treasury < 0.0) total *= 0.5;
    if (k.politics.tax_rate > 0.35) total *= 0.7;
    if (k.tech.level > Balance::TECH_BOTTLENECK_START_LEVEL) {
        double penalty = 1.0 - (k.tech.level - Balance::TECH_BOTTLENECK_START_LEVEL) *
                                   Balance::TECH_BOTTLENECK_PER_LEVEL;
        penalty = std::max(Balance::TECH_BOTTLENECK_MIN_PENALTY, penalty);
        total *= penalty;
    }
    return std::max(0.0, total);
}

void update_technology(GameContext& ctx, Kingdom& k, const WorldData& world, int turn) {
    // ---------- 1. 研究点来自具体学者，而非国家公式 ----------
    const int scholar_count = count_scholars(ctx, k);
    const double research_points = scholar_research_points(ctx, k, turn);
    k.tech.level += research_points;
    k.tech.level = std::max(0.0, std::min(MAX_TECH_LEVEL, k.tech.level));
    if (research_points <= 0.0) return;

    // ---------- 2. 需求推导：由当前处境计算各领域紧迫度 ----------
    bool at_war = SystemCalc::kingdom_at_war(ctx, k);
    bool expanding = SystemCalc::tech_is_expanding(k, turn);
    double threat = SystemCalc::tech_threat(ctx, k);
    std::map<std::string, double> U =
        SystemCalc::tech_domain_urgency(k, threat, at_war, expanding, world);
    k.domain_urgency = U;
    k.domain_progress.clear();

    // ---------- 3. 构建候选科技（前置 + 关键标签 + 互斥过滤，取消时代硬门槛） ----------
    struct CandidateTech { const TechNode* node; double score; };
    std::map<std::string, std::vector<CandidateTech>> by_domain;

    for (const TechNode& tech : globalTechPool) {
        bool owned = false;
        for (TechID owned_id : k.tech.owned) { if (owned_id == tech.id) { owned = true; break; } }
        if (owned) continue;

        bool pre_ok = true;
        for (TechID pre : tech.prerequisites) {
            bool has_pre = false;
            for (TechID owned_id : k.tech.owned) { if (owned_id == pre) { has_pre = true; break; } }
            if (!has_pre) { pre_ok = false; break; }
        }
        if (!pre_ok) continue;

        // 关键科技标签门槛：取代“时代等级不到不准研究”
        bool flag_ok = true;
        for (const std::string& f : tech.required_flags) {
            if (!k.has_flag(f)) { flag_ok = false; break; }
        }
        if (!flag_ok) continue;

        // 互斥过滤
        bool conflict = false;
        for (TechID owned_id : k.tech.owned) {
            for (TechID conf : tech.conflicts) { if (owned_id == conf) { conflict = true; break; } }
            if (conflict) break;
        }
        if (conflict) continue;
        // OS4: 高级知识需要活着的学者承载；学者凋零会锁住上层科技。
        if (scholar_count < required_scholars_for_era(tech.era)) continue;

        // 时代仅作软偏好：消化当代与旧时代更易，跨越时代更难但不禁
        double era_factor = SystemCalc::tech_era_factor(k.tech.level, static_cast<int>(tech.era));

        double urgency = Balance::URGENCY_BASE;
        auto uit = U.find(tech.domain);
        if (uit != U.end()) urgency = uit->second;
        double score = SystemCalc::tech_candidate_score(tech.weight, urgency, era_factor);
        by_domain[tech.domain].push_back({&tech, score});
    }

    if (by_domain.empty()) return;

    // ---------- 4. 先按紧迫度加权选领域，领域内按分数排序 ----------
    std::vector<std::string> domains;
    std::vector<double> domain_weights;
    for (auto& kv : by_domain) {
        std::sort(kv.second.begin(), kv.second.end(),
                  [](const CandidateTech& a, const CandidateTech& b) { return a.score > b.score; });
        domains.push_back(kv.first);
        double w = U.count(kv.first) ? U[kv.first] : Balance::URGENCY_BASE;
        domain_weights.push_back(w);
    }
	// 确定性选择：取紧迫度最高的领域内评分最高的候选（无加权随机/无抖动）
	size_t best_domain = 0;
	for (size_t i = 1; i < domains.size(); ++i) {
		if (domain_weights[i] > domain_weights[best_domain] ||
		    (domain_weights[i] == domain_weights[best_domain] && domains[i] < domains[best_domain])) {
			best_domain = i;
		}
	}
	const std::vector<CandidateTech>* pool = &by_domain[domains[best_domain]];
	const TechNode* selected = pool->front().node;

    // ---------- 6. 研究判定 ----------
    double discovery_prob = SystemCalc::tech_discovery_probability(*selected, k.personality.industriousness);

    std::uniform_real_distribution<double> prob(0.0, 1.0);
    if (prob(ctx.global_rng) < discovery_prob) {
        k.tech.owned.push_back(selected->id);
        apply_effects(ctx, k, selected->effects);
        for (TechNode& t : globalTechPool) {
            if (t.id == selected->id) {
                if (!t.globally_discovered) {
                    t.globally_discovered = true;
                    t.first_discovered_kingdom = k.id;
                }
                break;
            }
        }
        std::ostringstream oss;
        oss << k.name << " 发现了新科技：「" << selected->name << "」 (领域:" << selected->domain << ")";
        EventRecord event(turn, format_time(turn), EventType::TECHNOLOGICAL, k.id, oss.str(), false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;

        k.update_cached_effects(ctx);
    }
    k.domain_progress[selected->domain] += research_points;
}
void transfer_tech(GameContext& ctx, Kingdom& from, Kingdom& to, int turn) {
    WarQueryAdapter war(ctx);
    if (war.is_at_war(from.id, to.id)) return;
    if (!SystemCalc::kingdoms_share_border(ctx, from, to)) return;
    std::vector<TechID> transferable;
    for (TechID tech_id : from.tech.owned) {
        bool to_has = false;
        for (TechID to_id : to.tech.owned) if (to_id == tech_id) { to_has = true; break; }
        if (!to_has) transferable.push_back(tech_id);
    }
    if (transferable.empty()) return;
    std::shuffle(transferable.begin(), transferable.end(), ctx.global_rng);
    int max_transfer = std::min(Balance::TECH_TRANSFER_MAX_PER_CALL, (int)transferable.size());
    double base_prob = SystemCalc::tech_spread_probability(from, from.effective_diplomacy());
    std::uniform_real_distribution<double> prob(0.0, 1.0);
    int transferred = 0;
    for (int i = 0; i < max_transfer; ++i) {
        TechID selected = transferable[i];
        if (prob(ctx.global_rng) < base_prob) {
            to.tech.owned.push_back(selected);
            for (TechNode& t : globalTechPool) {
                if (t.id == selected && !t.globally_discovered) {
                    t.globally_discovered = true;
                    t.first_discovered_kingdom = from.id;
                    break;
                }
            }
            transferred++;
        }
    }
    if (transferred > 0) {
        to.update_cached_effects(ctx);
        std::ostringstream oss;
        oss << from.name << " 的科技传播至 " << to.name << "，共 " << transferred << " 项。";
        EventRecord event(turn, format_time(turn), EventType::TECHNOLOGICAL, from.id, oss.str(), true);
        event.involved_kingdom_ids = {from.id, to.id};
        ctx.globalEventLog.push_back(event);
    }
}
void propagate_tech_globally(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    for (size_t i = 0; i < kingdoms.size(); ++i) {
        for (size_t j = i + 1; j < kingdoms.size(); ++j) {
            if (kingdoms[i].alive && kingdoms[j].alive) {
                transfer_tech(ctx, kingdoms[i], kingdoms[j], turn);
                transfer_tech(ctx, kingdoms[j], kingdoms[i], turn);
            }
        }
    }
}
