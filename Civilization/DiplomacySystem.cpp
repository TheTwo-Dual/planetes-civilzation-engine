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
#include "DiplomacySystem.h"
#include "SystemCalc.h"
#include "GlobalState.h"
#include "WarSystem.h"
#include "TechSystem.h"
#include "EventSystem.h"
#include "Common.h"
#include "AIDecision.h"
#include "CultureSystem.h"
#include "contracts/ContractAdapters.h"
#include "EspionageSystem.h"

static int global_international_event_counter = 0;
constexpr int MAX_INTERNATIONAL_EVENTS_PER_TURN = 2;

void update_diplomacy(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    size_t n = kingdoms.size();
    if (n < 2) return;

    WarQueryAdapter war(ctx);

    std::uniform_real_distribution<double> prob(0.0, 1.0);

	// 预先评估各国处境，供宣战/和平决策复用（纯函数，确定性）
	std::vector<AIDecision::Assessment> ai(n);
	for (size_t i = 0; i < n; ++i) if (kingdoms[i].alive) ai[i] = AIDecision::assess(ctx, kingdoms[i]);

    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            Kingdom& a = kingdoms[i];
            Kingdom& b = kingdoms[j];
            if (!a.alive || !b.alive) continue;
            if (!SystemCalc::kingdoms_share_border(ctx, a, b)) continue;

            bool in_war = SystemCalc::at_war(ctx, a, b);

            if (!in_war) {
                if (a.war.peace_timer > 0 || b.war.peace_timer > 0) continue;
                if (FeatureToggle::ALLIANCES && ctx.allianceMatrix[i][j]) continue;

				// 效用模型：由更想开战的一方主导，取双方意愿较大值
				double ua = AIDecision::war_utility(ai[i], a, b);
				double ub = AIDecision::war_utility(ai[j], b, a);
				const Kingdom& eager = (ua >= ub) ? a : b;
				double personality_factor = (eager.personality.aggression * Balance::WAR_AGGRESSION_MULTIPLIER) / (eager.personality.caution + Balance::WAR_AGGRESSION_CAUTION_OFFSET);
				if (eager.personality.aggression > 0.75) {
					personality_factor = std::max(personality_factor, 1.0);
				}
				double u = std::max(ua, ub);
				double p = std::max(0.0, std::min(0.9, u * Balance::AI_WAR_HAZARD_SCALE * personality_factor));

				if (prob(ctx.global_rng) < p) {
                    ctx.warMatrix[i][j] = 1;
                    ctx.warMatrix[j][i] = 1;
                    ctx.warStateMatrix[i][j].start_turn = turn;
    				ctx.warStateMatrix[j][i].start_turn = turn;
    				ctx.warStateMatrix[i][j].exhaustion = 0.0;
    				ctx.warStateMatrix[j][i].exhaustion = 0.0;
    				ctx.warStateMatrix[i][j].offered_peace = false;
    				ctx.warStateMatrix[j][i].offered_peace = false;
                    
                    a.war.timer = 0;
                    b.war.timer = 0;
                    a.war.peace_timer = 0;
                    b.war.peace_timer = 0;
                    a.war.total_wars++;
                    b.war.total_wars++;

                    // ===== 新增：宣战初期资源损耗 =====
                    a.economy.gold = std::max(0.0, a.economy.gold - 50.0);
                    b.economy.gold = std::max(0.0, b.economy.gold - 50.0);
                    a.population.food = std::max(0.0, a.population.food - 30.0);
                    b.population.food = std::max(0.0, b.population.food - 30.0);

                    // U2: 被宣战方对侵略方产生 -10 的仇恨（无缘无故被侵犯）
                    {
                        Kingdom& victim = (ua >= ub) ? b : a;
                        const Kingdom& aggr = (ua >= ub) ? a : b;
                        MemoryEvent decl_mem(turn, aggr.id, aggr.name + " 无缘无故侵犯了我们", Balance::MEMORY_HATRED_DECLARED);
                        decl_mem.target_name = aggr.name;
                        victim.ruler.memories.push_back(decl_mem);
                        for (auto& vc : victim.military.commanders) {
                            if (vc.active) vc.memories.push_back(decl_mem);
                        }
                    }

                    std::ostringstream oss;
                    oss << a.name << " 向 " << b.name << " 宣战！";
                    EventRecord event(turn, format_time(turn),
                                      EventType::WAR, a.id, oss.str(), true);
                    event.involved_kingdom_ids = {a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                    // U1: revenge-driven war declaration causal narrative
                    {
                        double hatred_ab = AIDecision::king_memory_hatred(a, b.id);
                        double hatred_ba = AIDecision::king_memory_hatred(b, a.id);
                        const Kingdom* rev_atk = nullptr;
                        const Kingdom* rev_def = nullptr;
                        if (hatred_ab < Balance::MEMORY_REVENGE_HATRED_THRESHOLD) {
                            rev_atk = &a;
                            rev_def = &b;
                        } else if (hatred_ba < Balance::MEMORY_REVENGE_HATRED_THRESHOLD) {
                            rev_atk = &b;
                            rev_def = &a;
                        }
                        if (rev_atk != nullptr) {
                            std::string narr = AIDecision::revenge_war_narrative(*rev_atk, *rev_def);
                            EventRecord rev_event(turn, format_time(turn), EventType::WAR,
                                                  rev_atk->id, narr, true);
                            rev_event.involved_kingdom_ids = { static_cast<int>(i), static_cast<int>(j) };
                            ctx.globalEventLog.push_back(rev_event);
                            std::cout << "[" << turn << "] " << narr << std::endl;
                        }
                    }
                    // U2: war instigated by the war-hawk faction
                    if (a.has_flag("faction_war_hawks")) {
                        std::string hawk_narr_a = AIDecision::faction_war_narrative(a, b);
                        EventRecord hawk_event_a(turn, format_time(turn), EventType::WAR,
                                                a.id, hawk_narr_a, true);
                        hawk_event_a.involved_kingdom_ids = { static_cast<int>(i), static_cast<int>(j) };
                        ctx.globalEventLog.push_back(hawk_event_a);
                        std::cout << "[" << turn << "] " << hawk_narr_a << std::endl;
                    }
                    if (b.has_flag("faction_war_hawks")) {
                        std::string hawk_narr_b = AIDecision::faction_war_narrative(b, a);
                        EventRecord hawk_event_b(turn, format_time(turn), EventType::WAR,
                                                b.id, hawk_narr_b, true);
                        hawk_event_b.involved_kingdom_ids = { static_cast<int>(i), static_cast<int>(j) };
                        ctx.globalEventLog.push_back(hawk_event_b);
                        std::cout << "[" << turn << "] " << hawk_narr_b << std::endl;
                    }
                    // U2: the dove faction protests reckless war, sapping stability
                    if (a.has_flag("faction_doves")) {
                        a.politics.stability = std::max(0.0, a.politics.stability - Balance::FACTION_DOVE_STABILITY_PENALTY);
                    }
                    if (b.has_flag("faction_doves")) {
                        b.politics.stability = std::max(0.0, b.politics.stability - Balance::FACTION_DOVE_STABILITY_PENALTY);
                    }
                    // U1: revenge-driven war declaration causal narrative
                    {
                        double hatred_ab = AIDecision::king_memory_hatred(a, b.id);
                        double hatred_ba = AIDecision::king_memory_hatred(b, a.id);
                        const Kingdom* rev_atk = nullptr;
                        const Kingdom* rev_def = nullptr;
                        if (hatred_ab < Balance::MEMORY_REVENGE_HATRED_THRESHOLD) {
                            rev_atk = &a;
                            rev_def = &b;
                        } else if (hatred_ba < Balance::MEMORY_REVENGE_HATRED_THRESHOLD) {
                            rev_atk = &b;
                            rev_def = &a;
                        }
                        if (rev_atk != nullptr) {
                            std::string narr = AIDecision::revenge_war_narrative(*rev_atk, *rev_def);
                            EventRecord rev_event(turn, format_time(turn), EventType::WAR,
                                                  rev_atk->id, narr, true);
                            rev_event.involved_kingdom_ids = { static_cast<int>(i), static_cast<int>(j) };
                            ctx.globalEventLog.push_back(rev_event);
                            std::cout << "[" << turn << "] " << narr << std::endl;
                        }
                    }
                }
            } else {
                // 和平判定
                /*double p_peace = Balance::PEACE_BASE_PROB;
                p_peace += (a.personality.diplomacy + b.personality.diplomacy) * 0.2;
                int max_war_timer = std::max(a.war.timer, b.war.timer);
                p_peace += std::min(0.5, max_war_timer * Balance::WAR_EXHAUSTION_FACTOR);
                p_peace = std::max(0.0, std::min(0.9, p_peace));*/

                // ===== 只有战争持续至少 5 回合才能考虑和平 =====
				if (turn - war.war_state(i, j).start_turn >= 5) {
    				// 计算双方厌战值、军力比、稳定度等
			    	double exhaustion_avg = (war.war_state(i, j).exhaustion + war.war_state(j, i).exhaustion) / 2.0;
			    	// 由效用模型确定性计算和平意愿（军力劣势/稳定度/厌战/性格）
			    	double peace_willingness = AIDecision::peace_willingness(a, b, exhaustion_avg);
	    			// ===== 检查并重置过期的和谈标记（超过5回合自动失效） =====
	    			if (war.war_state(i, j).offered_peace && (turn - war.war_state(i, j).peace_offer_turn > 5)) {
	    			    ctx.warStateMatrix[i][j].offered_peace = false;
	    			    ctx.warStateMatrix[i][j].peace_offer_turn = -1;
	    			}
	    			if (war.war_state(j, i).offered_peace && (turn - war.war_state(j, i).peace_offer_turn > 5)) {
	    			    ctx.warStateMatrix[j][i].offered_peace = false;
	    			    ctx.warStateMatrix[j][i].peace_offer_turn = -1;
	    			}

			    	// 若一方已提出和谈，增加另一方接受概率
			    	if (war.war_state(i, j).offered_peace) peace_willingness += 0.2;
			    	if (war.war_state(j, i).offered_peace) peace_willingness += 0.2;

				    // 和平意愿完全由效用模型决定，无随机抖动
	
	    			if (prob(ctx.global_rng) < peace_willingness) {
	    			    // 达成和平
	   				    ctx.warMatrix[i][j] = 0;
	    			    ctx.warMatrix[j][i] = 0;
	    			    a.war.timer = 0;
	    			    b.war.timer = 0;
	    			    a.war.peace_timer = 40;
	    			    b.war.peace_timer = 40;
	    			    // 清除战争状态
	    			    ctx.warStateMatrix[i][j] = WarState();
	    			    ctx.warStateMatrix[j][i] = WarState();
	    			    // 原稳定度惩罚等保留
	    			    // ...
	    			} else {
	    			    // 未达成和平，处理“提出和谈”逻辑：若意愿较高但未达成，标记提出和谈（下次对方更容易接受）
	    			    if (peace_willingness > 0.6 && !war.war_state(i, j).offered_peace) {
    			        	ctx.warStateMatrix[i][j].offered_peace = true;
    			        	ctx.warStateMatrix[i][j].peace_offer_turn = turn;
    			    	}
    			    	if (peace_willingness > 0.6 && !war.war_state(j, i).offered_peace) {
    			    	    ctx.warStateMatrix[j][i].offered_peace = true;
    			    	    ctx.warStateMatrix[j][i].peace_offer_turn = turn;
    			    	}
    				}
				}
            }
        }
    }
    // ===== [新增] 检查投降条件 =====
	for (size_t i = 0; i < n; ++i) {
	    for (size_t j = i + 1; j < n; ++j) {
	        if (war.is_at_war(static_cast<int>(i), static_cast<int>(j))) {
	            check_surrender(ctx, kingdoms[i], kingdoms[j], turn);
	        }
	    }
	}
}
bool has_common_enemy(GameContext& ctx, const Kingdom& a, const Kingdom& b) {
    WarQueryAdapter war(ctx);
    size_t n = static_cast<size_t>(war.kingdom_count());
    for (size_t i = 0; i < n; ++i) {
        if (i == static_cast<size_t>(a.id) || i == static_cast<size_t>(b.id)) continue;
        if (war.is_at_war(a.id, static_cast<int>(i)) && war.is_at_war(b.id, static_cast<int>(i))) {
            return true;
        }
    }
    return false;
}
void update_alliances(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    if (!FeatureToggle::ALLIANCES) return;
    size_t n = kingdoms.size();
    if (n < 2) return;

    WarQueryAdapter war(ctx);

    std::uniform_real_distribution<double> prob(0.0, 1.0);

    // 先根据 ctx.allianceMatrix 同步盟友列表
    for (auto& k : kingdoms) {
        k.diplomacy.allies.clear();
        for (size_t j = 0; j < n; ++j) {
            if (j == static_cast<size_t>(k.id)) continue;
            if (ctx.allianceMatrix[k.id][j]) {
                k.diplomacy.allies.push_back(static_cast<int>(j));
            }
        }
    }

    // 遍历所有王国对
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            Kingdom& a = kingdoms[i];
            Kingdom& b = kingdoms[j];
            if (!a.alive || !b.alive) continue;

            bool currently_allied = ctx.allianceMatrix[i][j];

            // 若处于战争状态，强制解除联盟
            if (war.is_at_war(static_cast<int>(i), static_cast<int>(j))) {
                if (currently_allied) {
                    ctx.allianceMatrix[i][j] = false;
                    ctx.allianceMatrix[j][i] = false;
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 因战争联盟破裂。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = {a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                continue;
            }

            if (currently_allied) {
                // 联盟破裂判定
                double break_prob = Balance::ALLIANCE_BREAK_PROB;
                if (!has_common_enemy(ctx, a, b)) {
                    break_prob += 0.01;
                }
                double sim = cosine_similarity(a.culture.values, b.culture.values);
                if (sim < 0.5) break_prob += 0.01;

                if (prob(ctx.global_rng) < break_prob) {
                    ctx.allianceMatrix[i][j] = false;
                    ctx.allianceMatrix[j][i] = false;
                    a.diplomacy.allies.erase(std::remove(a.diplomacy.allies.begin(), a.diplomacy.allies.end(), static_cast<int>(j)), a.diplomacy.allies.end());
                    b.diplomacy.allies.erase(std::remove(b.diplomacy.allies.begin(), b.diplomacy.allies.end(), static_cast<int>(i)), b.diplomacy.allies.end());
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 的联盟破裂。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = {a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
            } else {
                    // 检查意识形态和地缘关系
                    bool same_ideology = (a.politics.religion_type == b.politics.religion_type &&
                                          (a.politics.religion_type == ReligionType::MONOTHEIST ||
                                           a.politics.religion_type == ReligionType::HUMANIST));
                    // 不接壤且不同意识形态，跳过
                    if (!SystemCalc::kingdoms_share_border(ctx, a, b) && !same_ideology) {
                        continue;
                    }
                    // 意识形态一致且外交值达标，直接结盟
                    if (same_ideology && ctx.diplomacyMatrix[i][j] > Balance::IDEOLOGICAL_ALLIANCE_DIPLO_THRESHOLD) {
                        ctx.allianceMatrix[i][j] = true;
                        ctx.allianceMatrix[j][i] = true;
                        a.diplomacy.allies.push_back(static_cast<int>(j));
                        b.diplomacy.allies.push_back(static_cast<int>(i));
                        std::ostringstream oss;
                        oss << a.name << " 与 " << b.name << " 缔结意识形态同盟。";
                        EventRecord event(turn, format_time(turn),
                                          EventType::INTERNATIONAL, a.id, oss.str(), true);
                        event.involved_kingdom_ids = {a.id, b.id};
                        ctx.globalEventLog.push_back(event);
                        std::cout << "[" << turn << "] " << oss.str() << std::endl;
                        continue;
                    }
                    // 普通结盟逻辑（接壤或意识形态但外交值不足）
                    double sim = cosine_similarity(a.culture.values, b.culture.values);
                    double culture_score = sim * 0.6;
                    double enemy_score = has_common_enemy(ctx, a, b) ? 0.3 : 0.0;
                    double total_score = culture_score + enemy_score;

                    if (a.politics.has_heresy || b.politics.has_heresy) {
                        total_score *= 0.5;
                    }
                    if (total_score > Balance::ALLIANCE_SCORE_THRESH) {
                        double alliance_prob = std::min(1.0, total_score);
                        if (prob(ctx.global_rng) < alliance_prob) {
                            ctx.allianceMatrix[i][j] = true;
                            ctx.allianceMatrix[j][i] = true;
                            a.diplomacy.allies.push_back(static_cast<int>(j));
                            b.diplomacy.allies.push_back(static_cast<int>(i));
                            std::ostringstream oss;
                            oss << a.name << " 与 " << b.name << " 缔结同盟。";
                            EventRecord event(turn, format_time(turn),
                                              EventType::INTERNATIONAL, a.id, oss.str(), true);
                            event.involved_kingdom_ids = {a.id, b.id};
                            ctx.globalEventLog.push_back(event);
                            std::cout << "[" << turn << "] " << oss.str() << std::endl;
                        }
                    }
                }

        }
    }
}
static bool either_has_flag(const Kingdom& a, const Kingdom& b,
                            const std::string& f1, const std::string& f2) {
    return a.has_flag(f1) || a.has_flag(f2) || b.has_flag(f1) || b.has_flag(f2);
}

static bool both_have_flag(const Kingdom& a, const Kingdom& b,
                           const std::string& f1, const std::string& f2) {
    auto one = [&](const Kingdom& k) { return k.has_flag(f1) || k.has_flag(f2); };
    return one(a) && one(b);
}

std::vector<EventWeight> build_event_pool(const Kingdom& a, const Kingdom& b, bool at_war) {
    std::vector<EventWeight> pool;
    if (!at_war) {
        pool = {
            {"heqin", 0.15},
            {"huimeng", 0.10},
            {"trade_agreement", 0.30},
            {"cultural_exchange", 0.25},
            {"spy", 0.10},
            {"border_friction", 0.10},
            {"religious_revival", 0.06},
            {"great_plague", 0.05},
            {"golden_age", 0.05},
            {"migration_wave", 0.04},
            {"alliance_formation", 0.04},
            {"diplomatic_marriage", 0.02}
        };
    } else {
        pool = {
            {"spy", 0.30},
            {"border_friction", 0.70},
            {"religious_revival", 0.10},
            {"great_plague", 0.15},
            {"migration_wave", 0.10},
            {"alliance_formation", 0.15}
        };
    }
    std::vector<EventWeight> filtered;
    filtered.reserve(pool.size());
    for (const auto& ew : pool) {
        bool keep = true;
        if (ew.type == "cultural_exchange") {
            keep = either_has_flag(a, b, "printing", "literate");
        } else if (ew.type == "trade_agreement") {
            keep = either_has_flag(a, b, "banking", "coinage");
        } else if (ew.type == "alliance_formation") {
            keep = either_has_flag(a, b, "organized_religion", "humanism");
        } else if (ew.type == "diplomatic_marriage") {
            keep = both_have_flag(a, b, "scripture", "nationalism");
        }
        if (keep) filtered.push_back(ew);
    }
    return filtered;
}

void process_international_events(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    size_t n = kingdoms.size();
    if (n < 2) return;

    std::uniform_real_distribution<double> prob(0.0, 1.0);
    global_international_event_counter = 0; // 每回合重置

    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            if (global_international_event_counter >= MAX_INTERNATIONAL_EVENTS_PER_TURN * static_cast<int>(n)) {
                return;
            }
            Kingdom& a = kingdoms[i];
            Kingdom& b = kingdoms[j];
            if (!a.alive || !b.alive) continue;

            bool at_war_pair = SystemCalc::at_war(ctx, a, b);

            double base_prob = Balance::INTERNATIONAL_EVENT_BASE;
            if (ctx.allianceMatrix[i][j]) base_prob *= 1.5;
            if (at_war_pair) base_prob *= 0.5;

            if (prob(ctx.global_rng) < base_prob) {
                std::vector<EventWeight> pool = build_event_pool(a, b, at_war_pair);

                double total_weight = 0.0;
                for (const auto& ew : pool) total_weight += ew.weight;
                std::uniform_real_distribution<double> weight_dist(0.0, total_weight);
                double r = weight_dist(ctx.global_rng);
                double cumulative = 0.0;
                std::string chosen;
                for (const auto& ew : pool) {
                    cumulative += ew.weight;
                    if (r <= cumulative) {
                        chosen = ew.type;
                        break;
                    }
                }

                // ---------- 执行事件 ----------
                if (chosen == "heqin") {
                    a.politics.stability = std::min(MAX_STABILITY, a.politics.stability + 10.0);
                    b.politics.stability = std::min(MAX_STABILITY, b.politics.stability + 10.0);
                    if (at_war_pair) {
                        ctx.warMatrix[i][j] = 0;
                        ctx.warMatrix[j][i] = 0;
                    }
                    a.war.peace_timer = 20;
                    b.war.peace_timer = 20;
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 通过和亲达成和平。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "huimeng") {
                    if (at_war_pair) {
                        ctx.warMatrix[i][j] = 0;
                        ctx.warMatrix[j][i] = 0;
                    }
                    a.war.peace_timer = 20;
                    b.war.peace_timer = 20;
                    a.politics.stability += 5.0;
                    b.politics.stability += 5.0;
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 会盟，互不侵犯。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "trade_agreement") {
                    a.economy.gold += 20.0;
                    b.economy.gold += 20.0;
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 签订贸易协定。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "cultural_exchange") {
                    a.tech.level = std::min(MAX_TECH_LEVEL, a.tech.level + 0.05);
                    b.tech.level = std::min(MAX_TECH_LEVEL, b.tech.level + 0.05);
                    for (int c = 0; c < CULTURE_DIM; ++c) {
                        double avg = (a.culture.values[c] + b.culture.values[c]) / 2.0;
                        a.culture.values[c] = a.culture.values[c] * 0.95 + avg * 0.05;
                        b.culture.values[c] = b.culture.values[c] * 0.95 + avg * 0.05;
                    }
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 进行文化交流。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "spy") {
                    bool target_a = (prob(ctx.global_rng) < 0.5);
                    Kingdom& target = target_a ? a : b;
                    Kingdom& source = target_a ? b : a;
                    attempt_espionage_mission(ctx, source, target, turn, -1, false);
                }
                else if (chosen == "border_friction") {
                    std::uniform_real_distribution<double> loss(2.0, 8.0);
                    a.military.infantry = std::max(0.0, a.military.infantry - loss(ctx.global_rng));
                    b.military.infantry = std::max(0.0, b.military.infantry - loss(ctx.global_rng));
                    if (!at_war_pair && prob(ctx.global_rng) < 0.3) {
                        ctx.warMatrix[i][j] = 1;
                        ctx.warMatrix[j][i] = 1;
                        a.war.timer = 0;
                        b.war.timer = 0;
                        std::ostringstream oss;
                        oss << a.name << " 与 " << b.name << " 边境摩擦升级为战争！";
                        EventRecord event(turn, format_time(turn),
                                          EventType::WAR, a.id, oss.str(), true);
                        event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                        ctx.globalEventLog.push_back(event);
                        std::cout << "[" << turn << "] " << oss.str() << std::endl;
                    } else {
                        std::ostringstream oss;
                        oss << a.name << " 与 " << b.name << " 发生边境摩擦。";
                        EventRecord event(turn, format_time(turn),
                                          EventType::INTERNATIONAL, a.id, oss.str(), true);
                        event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                        ctx.globalEventLog.push_back(event);
                        std::cout << "[" << turn << "] " << oss.str() << std::endl;
                    }
                }
                // ===== 新增事件 =====
                else if (chosen == "religious_revival") {
                    a.politics.stability = std::min(MAX_STABILITY, a.politics.stability + 15.0);
                    b.politics.stability = std::min(MAX_STABILITY, b.politics.stability + 15.0);
                    for (int c = 0; c < CULTURE_DIM; ++c) {
                        double avg = (a.culture.values[c] + b.culture.values[c]) / 2.0;
                        a.culture.values[c] = a.culture.values[c] * 0.8 + avg * 0.2;
                        b.culture.values[c] = b.culture.values[c] * 0.8 + avg * 0.2;
                    }
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 地区宗教复兴，民心凝聚。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::RELIGIOUS, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "great_plague") {
                    for (auto& s : a.territory.settlements) {
                        s.population = std::max(Balance::MIN_SETTLEMENT_POP,
                                                static_cast<int>(s.population * 0.85));
                    }
                    for (auto& s : b.territory.settlements) {
                        s.population = std::max(Balance::MIN_SETTLEMENT_POP,
                                                static_cast<int>(s.population * 0.85));
                    }
                    a.politics.stability = std::max(MIN_STABILITY, a.politics.stability - 10.0);
                    b.politics.stability = std::max(MIN_STABILITY, b.politics.stability - 10.0);
                    a.economy.gold = std::max(0.0, a.economy.gold - 50.0);
                    b.economy.gold = std::max(0.0, b.economy.gold - 50.0);
                    std::ostringstream oss;
                    oss << "大瘟疫席卷 " << a.name << " 与 " << b.name << "，人口锐减。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::DISASTER, -1, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "golden_age") {
                    a.tech.level = std::min(MAX_TECH_LEVEL, a.tech.level + 0.2);
                    b.tech.level = std::min(MAX_TECH_LEVEL, b.tech.level + 0.2);
                    a.economy.gold += 100.0;
                    b.economy.gold += 100.0;
                    a.politics.stability = std::min(MAX_STABILITY, a.politics.stability + 10.0);
                    b.politics.stability = std::min(MAX_STABILITY, b.politics.stability + 10.0);
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 迎来黄金时代，繁荣昌盛。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::ECONOMIC, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "migration_wave") {
                    int migrants_a = 20 + std::uniform_int_distribution<int>(0, 30)(ctx.global_rng);
                    int migrants_b = 20 + std::uniform_int_distribution<int>(0, 30)(ctx.global_rng);
                    if (!a.territory.settlements.empty()) {
                        int per = migrants_a / a.territory.settlements.size();
                        for (auto& s : a.territory.settlements) s.population += per;
                    }
                    if (!b.territory.settlements.empty()) {
                        int per = migrants_b / b.territory.settlements.size();
                        for (auto& s : b.territory.settlements) s.population += per;
                    }
                    a.politics.stability = std::max(MIN_STABILITY, a.politics.stability - 5.0);
                    b.politics.stability = std::max(MIN_STABILITY, b.politics.stability - 5.0);
                    std::ostringstream oss;
                    oss << "移民潮涌入 " << a.name << " 与 " << b.name << "，人口增加但社会动荡。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::MIGRATION, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "alliance_formation") {
                    if (!ctx.allianceMatrix[a.id][b.id]) {
                        ctx.allianceMatrix[a.id][b.id] = true;
                        ctx.allianceMatrix[b.id][a.id] = true;
                        a.diplomacy.allies.push_back(b.id);
                        b.diplomacy.allies.push_back(a.id);
                        std::ostringstream oss;
                        oss << a.name << " 与 " << b.name << " 响应国际倡议，缔结同盟。";
                        EventRecord event(turn, format_time(turn),
                                          EventType::INTERNATIONAL, a.id, oss.str(), true);
                        event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                        ctx.globalEventLog.push_back(event);
                        std::cout << "[" << turn << "] " << oss.str() << std::endl;
                    }
                }
                else if (chosen == "diplomatic_marriage") {
                    a.politics.stability = std::min(MAX_STABILITY, a.politics.stability + 15.0);
                    b.politics.stability = std::min(MAX_STABILITY, b.politics.stability + 15.0);
                    if (at_war_pair) {
                        ctx.warMatrix[i][j] = 0;
                        ctx.warMatrix[j][i] = 0;
                        a.war.peace_timer = 30;
                        b.war.peace_timer = 30;
                    }
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 通过政治联姻巩固关系。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::POLITICAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }

                global_international_event_counter++;
            }
        }
    }
}
void process_strong_aid(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    const size_t n = kingdoms.size();
    if (n < 2) return;

    // 每王国每回合最多援助一次
    std::unordered_set<int> aided_this_turn;

    // 随机打乱顺序，让不同的王国有机会先行动
    std::vector<int> indices;
    for (size_t i = 0; i < n; ++i) {
        if (kingdoms[i].alive) indices.push_back(static_cast<int>(i));
    }
    std::shuffle(indices.begin(), indices.end(), ctx.global_rng);

    for (int aid_id : indices) {
        Kingdom& donor = kingdoms[aid_id];
        if (!donor.alive) continue;
        // 条件：有效外交属性 > 0.7，且资源充足
        if (donor.effective_diplomacy() <= 0.7) continue;
        if (donor.economy.gold < 2000.0 || donor.population.food < 2000.0) continue;
        // 本回合已援助过？跳过
        if (aided_this_turn.count(donor.id)) continue;

        // 寻找合适的受援国：稳定度 < 40 或处于战争状态，且与捐助国接壤或文化相似
        std::vector<int> candidates;
        for (size_t j = 0; j < n; ++j) {
            if (j == static_cast<size_t>(donor.id)) continue;
            Kingdom& recipient = kingdoms[j];
            if (!recipient.alive) continue;
            // 受援国必须满足条件：稳定度低或正在战争
            if (recipient.politics.stability >= 40.0 && recipient.war.timer == 0) continue;
            // 检查是否接壤（简单边界检查）
            if (!SystemCalc::kingdoms_share_border(ctx, donor, recipient)) continue;
            // 文化相似度（可放宽）
            double sim = cosine_similarity(donor.culture.values, recipient.culture.values);
            if (sim < 0.3) continue; // 文化差异太大，不援助
            candidates.push_back(static_cast<int>(j));
        }

        if (candidates.empty()) continue;

        // 随机选择一个受援国
        std::uniform_int_distribution<size_t> dist(0, candidates.size() - 1);
        int rec_id = candidates[dist(ctx.global_rng)];
        Kingdom& recipient = kingdoms[rec_id];

        // 执行援助：捐助方支付，受援方获得
        double gold_give = 200.0;
        double food_give = 100.0;
        // 检查捐助方是否能支付（可能有其他消耗，再检查一次）
        if (donor.economy.gold < gold_give || donor.population.food < food_give) continue;

        donor.economy.gold -= gold_give;
        donor.population.food -= food_give;
        recipient.economy.gold += 100.0;
        recipient.population.food += 50.0;
        recipient.politics.stability = std::min(MAX_STABILITY, recipient.politics.stability + 10.0);
        // U1: aid recipient remembers gratitude toward the donor
        {
            MemoryEvent aid_mem(turn, donor.id, "", 10.0);
            aid_mem.target_name = donor.name;
            recipient.ruler.memories.push_back(aid_mem);
        }

        // 记录事件
        std::ostringstream oss;
        oss << donor.name << " 向 " << recipient.name << " 提供援助（金币" << gold_give
            << "，食物" << food_give << "），" << recipient.name << " 稳定度提升。";
        EventRecord event(turn, format_time(turn), EventType::INTERNATIONAL,
                          donor.id, oss.str(), true);
        event.involved_kingdom_ids = {donor.id, rec_id};
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;

        // 标记本回合已援助
        aided_this_turn.insert(donor.id);
    }
}

void update_diplomacy_values(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    size_t n = kingdoms.size();
    for (size_t i = 0; i < n; ++i) {
        if (!kingdoms[i].alive) continue;
        for (size_t j = i + 1; j < n; ++j) {
            if (!kingdoms[j].alive) continue;
            if (!SystemCalc::kingdoms_share_border(ctx, kingdoms[i], kingdoms[j])) continue;
            double delta = 0.0;
            if (SystemCalc::at_war(ctx, kingdoms[i], kingdoms[j]))
                delta = Balance::DIPLOMACY_WAR_PENALTY;
            else if (ctx.allianceMatrix[i][j])
                delta = Balance::DIPLOMACY_ALLIANCE_BONUS;
            else
                delta = Balance::DIPLOMACY_NEUTRAL_CHANGE;
            ReligionType ra = kingdoms[i].politics.religion_type;
            ReligionType rb = kingdoms[j].politics.religion_type;
            if (ra == rb) delta += 0.5;
            bool a_mono = (ra == ReligionType::MONOTHEIST);
            bool b_mono = (rb == ReligionType::MONOTHEIST);                    bool a_human = (ra == ReligionType::HUMANIST);
                    bool b_human = (rb == ReligionType::HUMANIST);
                    if ((a_mono && b_human) || (b_mono && a_human)) delta -= 1.0;

            bool a_pagan_poly = (ra == ReligionType::PAGAN || ra == ReligionType::POLYTHEIST);
            bool b_pagan_poly = (rb == ReligionType::PAGAN || rb == ReligionType::POLYTHEIST);
            if ((a_mono && b_pagan_poly) || (b_mono && a_pagan_poly)) delta -= 0.5;
            if (ra == ReligionType::HUMANIST && rb == ReligionType::HUMANIST) delta += 0.5;
            bool a_orthodox = (ra == ReligionType::MONOTHEIST && !kingdoms[i].politics.has_heresy);
            bool b_orthodox = (rb == ReligionType::MONOTHEIST && !kingdoms[j].politics.has_heresy);
            bool a_heretic = (ra == ReligionType::MONOTHEIST && kingdoms[i].politics.has_heresy);
            bool b_heretic = (rb == ReligionType::MONOTHEIST && kingdoms[j].politics.has_heresy);
            if ((a_orthodox && b_heretic) || (b_orthodox && a_heretic)) delta -= 2.0;
            double new_val = ctx.diplomacyMatrix[i][j] + delta;
            new_val = std::max(Balance::DIPLOMACY_MIN, std::min(Balance::DIPLOMACY_MAX, new_val));
            ctx.diplomacyMatrix[i][j] = new_val;
            ctx.diplomacyMatrix[j][i] = new_val;                    // 意识形态冲突处理
                    bool mono_humanist = (ra == ReligionType::MONOTHEIST && rb == ReligionType::HUMANIST) ||
                                         (ra == ReligionType::HUMANIST && rb == ReligionType::MONOTHEIST);
                    if (mono_humanist && new_val < Balance::IDEOLOGY_WAR_DECL_THRESHOLD && !ctx.warMatrix[i][j]) {
                        ctx.warMatrix[i][j] = 1;
                        ctx.warMatrix[j][i] = 1;
                        kingdoms[i].war.timer = 0;
                        kingdoms[j].war.timer = 0;
                        std::ostringstream oss;
                        oss << kingdoms[i].name << " 以捍卫传统秩序为由，对 " << kingdoms[j].name << " 发起了地缘制裁。";
                        EventRecord event(turn, format_time(turn),
                                          EventType::WAR, i, oss.str(), true);
                        event.involved_kingdom_ids.clear();
                        event.involved_kingdom_ids.push_back(i);
                        event.involved_kingdom_ids.push_back(j);
                        ctx.globalEventLog.push_back(event);
                        std::cout << "[" << turn << "] " << oss.str() << std::endl;
                    }

        }
    }
}
void adjust_tax_rate(GameContext& ctx, Kingdom& k) {
    if (k.economy.gold < Balance::TAX_LOW_GOLD_THRESHOLD && k.politics.tax_rate < Balance::TAX_MAX_RATE) {
        k.politics.tax_rate += Balance::TAX_INCREASE_STEP;
        k.politics.tax_rate = std::min(Balance::TAX_MAX_RATE, k.politics.tax_rate);
    } else if (k.economy.gold > Balance::TAX_HIGH_GOLD_THRESHOLD && k.politics.tax_rate > Balance::TAX_MIN_RATE) {
        k.politics.tax_rate -= Balance::TAX_DECREASE_STEP;
        k.politics.tax_rate = std::max(Balance::TAX_MIN_RATE, k.politics.tax_rate);
    }
}
