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
#include <sys/stat.h>
#include <sys/types.h>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "WorldData.h"
#include "Kingdom.h"
#include "EventSystem.h"
#include "Common.h"
#include "KingdomFactory.h"
#include "DataRegistry.h"
#include "EconomySystem.h"
#include "PopulationSystem.h"
#include "TerritorySystem.h"
#include "TechSystem.h"
#include "SystemCalc.h"
#include "PoliticsSystem.h"
#include "PersonSystem.h"
#include "PersonDecisionSystem.h"
#include "NarrativeSystem.h"
#include "FactionSystem.h"
#include "WarSystem.h"
#include "DiplomacySystem.h"
#include "EspionageSystem.h"
#include "RoadSystem.h"
#include "CultureSystem.h"
#include "OutputSystem.h"
#include "Simulation.h"
#include "Logger.h"
#include "TradeSystem.h"
#include "contracts/ContractAdapters.h"


// 政策由国内高层人物的利益投票产生，而不是由上帝视角直接赋值。
struct PolicyLobby {
    double votes = 0.0;
    std::vector<std::pair<double, int>> supporters;
};

static void evaluate_kingdom_policies(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn) {
    for (const Kingdom& k : kingdoms) {
        if (!k.alive) continue;

        auto old_it = ctx.kingdom_policies.find(k.id);
        const bool had_old_policy = old_it != ctx.kingdom_policies.end();
        const Policy old_policy = had_old_policy ? old_it->second : Policy::MERCHANT;

        PolicyLobby lobbies[3];
        for (const Person& p : ctx.persons) {
            if (p.kingdom_id != k.id || !p.is_alive) continue;

            const double wealth_pref = PersonDecision::preference_value(p, NeedType::WEALTH);
            const double war_weight = p.martial > 60.0
                ? 1.0 + (p.martial - 60.0) / 40.0 : 0.0;
            const double merchant_weight = wealth_pref > 1.5 ? wealth_pref * 1.25 : 0.0;
            const double enlightened_weight = p.education > 0.6
                ? 1.0 + (p.education - 0.6) * 2.0 : 0.0;

            Policy chosen = Policy::MERCHANT;
            double weight = 0.0;
            if (war_weight > 0.0 &&
                war_weight >= merchant_weight && war_weight >= enlightened_weight) {
                chosen = Policy::WAR_LORD;
                weight = war_weight;
            } else if (merchant_weight > 0.0 &&
                       merchant_weight >= enlightened_weight) {
                chosen = Policy::MERCHANT;
                weight = merchant_weight;
            } else if (enlightened_weight > 0.0) {
                chosen = Policy::ENLIGHTENED;
                weight = enlightened_weight;
            } else {
                continue;
            }

            PolicyLobby& lobby = lobbies[static_cast<int>(chosen)];
            lobby.votes += weight;
            lobby.supporters.push_back(std::make_pair(weight, p.id));
        }

        int best = 0;
        int second = 1;
        if (lobbies[second].votes > lobbies[best].votes) std::swap(best, second);
        for (int i = 2; i < 3; ++i) {
            if (lobbies[i].votes > lobbies[best].votes) {
                second = best;
                best = i;
            } else if (lobbies[i].votes > lobbies[second].votes) {
                second = i;
            }
        }

        Policy new_policy = old_policy;
        const bool no_votes = lobbies[best].votes <= 1e-9;
        const bool tie = !no_votes &&
            lobbies[best].votes <= lobbies[second].votes + 1e-9;
        if (!no_votes && !tie) {
            new_policy = static_cast<Policy>(best);
        }

        int faction_id = -1;
        int faction_policy = -1;
        std::vector<int> faction_members;
        std::string faction_type;
        const bool faction_rule = FactionSystem::dominant_faction(
            ctx, k, faction_id, faction_policy, faction_members, faction_type);
        if (faction_rule) {
            new_policy = static_cast<Policy>(faction_policy);
        }
        (void)faction_type;
        ctx.kingdom_policies[k.id] = new_policy;

        if (!had_old_policy || new_policy == old_policy) continue;

        PolicyLobby& winning_lobby = lobbies[static_cast<int>(new_policy)];
        std::vector<std::pair<double, int>> narrative_supporters;
        if (faction_rule) {
            for (int id : faction_members) {
                const Person* p = ctx.find_person(id);
                if (p != nullptr) narrative_supporters.push_back(std::make_pair(p->martial, id));
            }
        } else {
            narrative_supporters = winning_lobby.supporters;
        }
        std::sort(narrative_supporters.begin(), narrative_supporters.end(),
                  [](const std::pair<double, int>& a, const std::pair<double, int>& b) {
                      if (std::abs(a.first - b.first) > 1e-9) return a.first > b.first;
                      return a.second < b.second;
                  });

        std::vector<std::string> names;
        for (const auto& supporter : narrative_supporters) {
            const Person* p = ctx.find_person(supporter.second);
            if (p == nullptr) continue;
            names.push_back(p->name);
            if (names.size() >= 2) break;
        }

        std::string names_text;
        if (names.size() >= 2) {
            names_text = names[0] + " 和 " + names[1];
        } else if (!names.empty()) {
            names_text = names[0];
        }

        std::string narrative;
        if (new_policy == Policy::WAR_LORD) {
            narrative = names.empty()
                ? NarrativeTranslator::get_narrative("policy.war_lord_none")
                : NarrativeTranslator::get_narrative(
                      "policy.war_lord", {{"names", names_text}});
        } else if (new_policy == Policy::MERCHANT) {
            narrative = names.empty()
                ? NarrativeTranslator::get_narrative("policy.merchant_none")
                : NarrativeTranslator::get_narrative(
                      "policy.merchant", {{"name", names[0]}});
        } else {
            narrative = names.empty()
                ? NarrativeTranslator::get_narrative("policy.enlightened_none")
                : NarrativeTranslator::get_narrative(
                      "policy.enlightened", {{"names", names_text}});
        }

        EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                          k.id, narrative, false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << narrative << std::endl;

        if (!narrative_supporters.empty()) {
            PersonSystem::append_life_event(ctx, narrative_supporters.front().second,
                                            narrative);
        }
    }
}

std::vector<int> shuffle_kingdoms(GameContext& ctx, const std::vector<Kingdom>& kingdoms) {
    std::vector<int> indices;
    for (size_t i = 0; i < kingdoms.size(); ++i) if (kingdoms[i].alive) indices.push_back(static_cast<int>(i));
    std::shuffle(indices.begin(), indices.end(), ctx.global_rng);
    return indices;
}

static void process_climate_refugees(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn,
                                     std::unordered_map<int, int>& last_refugee_turn) {
    if (ctx.climate_epoch == ClimateEpoch::NORMAL) return;
    for (auto& src : kingdoms) {
        if (!src.alive) continue;
        if (src.population.food > 0.0) continue;
        if (src.territory.settlements.empty()) continue;
        if (src.territory.settlements[0].population <= Balance::CLIMATE_REFUGEE_MIN_CITY_POP) continue;
        auto it_cd = last_refugee_turn.find(src.id);
        if (it_cd != last_refugee_turn.end() && turn - it_cd->second < Balance::CLIMATE_REFUGEE_COOLDOWN) continue;

        Kingdom* dst_k = nullptr;
        for (auto& nk : kingdoms) {
            if (!nk.alive || nk.id == src.id) continue;
            if (nk.territory.settlements.empty()) continue;
            if (SystemCalc::kingdoms_share_border(ctx, src, nk)) { dst_k = &nk; break; }
        }
        if (dst_k == nullptr) continue;
        last_refugee_turn[src.id] = turn;

        Settlement& scity = src.territory.settlements[0];
        int refugees = static_cast<int>(scity.population * Balance::CLIMATE_REFUGEE_RATIO);
        if (refugees <= 0) continue;
        refugees = std::min(refugees, scity.population - Balance::MIN_SETTLEMENT_POP);
        if (refugees <= 0) continue;

        if (scity.age_groups.empty()) {
            scity.population -= refugees;
        } else {
            scity.age_groups[0] = std::max(0, scity.age_groups[0] - refugees);
            scity.population = scity.get_total_pop();
        }

        std::uniform_int_distribution<size_t> city_dist(0, dst_k->territory.settlements.size() - 1);
        Settlement& dest = dst_k->territory.settlements[city_dist(ctx.global_rng)];
        if (dest.age_groups.empty()) {
            dest.population += refugees;
        } else {
            dest.age_groups[0] += refugees;
            dest.population = dest.get_total_pop();
        }
        dst_k->politics.stability = std::max(MIN_STABILITY, dst_k->politics.stability - 2.0);

        std::ostringstream ross;
        ross << src.name << " 因气候饥荒爆发难民潮，灾民涌入 " << dst_k->name << "。";
        EventRecord rev(turn, format_time(turn), EventType::MIGRATION, dst_k->id, ross.str(), true);
        rev.involved_kingdom_ids = {src.id, dst_k->id};
        ctx.globalEventLog.push_back(rev);
        std::cout << "[" << format_time(turn) << "] " << ross.str() << std::endl;
    }
}
// 消费王国/系统产生的内部事件队列。历史上这些事件只被 push 而从未被处理，
// 导致 REBELLION / REVOLUTION / 文明升降级等延迟事件不产生任何效果。
static void log_internal_event(GameContext& ctx, int turn, EventType type, int primary_id,
                               const std::string& text, bool international = false,
                               int other_id = -1) {
    EventRecord event(turn, format_time(turn), type, primary_id, text, international);
    if (other_id >= 0) event.involved_kingdom_ids = {primary_id, other_id};
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << text << std::endl;
}

static std::vector<std::string> split_event_payload(const std::string& payload) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (true) {
        size_t pos = payload.find('\x1f', start);
        if (pos == std::string::npos) {
            lines.push_back(payload.substr(start));
            break;
        }
        lines.push_back(payload.substr(start, pos - start));
        start = pos + 1;
    }
    return lines;
}

static void drain_internal_event_queue(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                                       const WorldData& world, int turn) {
    while (!ctx.eventQueue.empty()) {
        GameContext::InternalEvent ev = ctx.eventQueue.front();
        ctx.eventQueue.pop();
        if (ev.kingdom_id < 0 || ev.kingdom_id >= static_cast<int>(kingdoms.size())) continue;
        Kingdom& k = kingdoms[ev.kingdom_id];
        switch (ev.type) {
            case InternalEventType::REBELLION:
                // create_kingdom 会扩容 kingdoms；reserve + 上限守卫保证引用不失效。
                if (k.alive && static_cast<int>(kingdoms.size()) < MAX_KINGDOM_COUNT) {
                    handle_rebellion(ctx, k, kingdoms, world, turn);
                }
                break;
            case InternalEventType::REVOLUTION:
                if (k.alive) check_revolution(ctx, k, turn, true);
                break;
            case InternalEventType::CIVILIZATION_UPGRADE:
                if (k.alive) apply_civilization_upgrade(ctx, k, turn);
                break;
            case InternalEventType::CIVILIZATION_DOWNGRADE:
                if (k.alive) apply_civilization_downgrade(ctx, k, turn);
                break;
            case InternalEventType::KING_DEATH:
                if (ev.sub_type == 1) {
                    // 状态（新王登基）已在判定当场完成，这里只补日志。
                    for (const auto& line : split_event_payload(ev.extra_data)) {
                        if (!line.empty()) {
                            log_internal_event(ctx, turn, EventType::POLITICAL, ev.kingdom_id, line);
                        }
                    }
                } else if (k.alive && (ev.extra_data.empty() || k.ruler.name == ev.extra_data)) {
                    // 兼容旧的延迟事件：立即执行，随后会入队日志事件。
                    apply_king_death(ctx, k, turn);
                }
                break;
            case InternalEventType::SURRENDER:
                if (ev.sub_type == 2) {
                    // 割地与赔款已在判定当场完成，这里只补两条日志：投降 + 外交恶化。
                    std::vector<std::string> lines = split_event_payload(ev.extra_data);
                    if (!lines.empty() && !lines[0].empty()) {
                        log_internal_event(ctx, turn, EventType::WAR, ev.kingdom_id,
                                           lines[0], true, ev.target_id);
                    }
                    if (lines.size() > 1 && !lines[1].empty()) {
                        log_internal_event(ctx, turn, EventType::INTERNATIONAL, ev.kingdom_id,
                                           lines[1], true, ev.target_id);
                    }
                } else if (ev.target_id >= 0 && ev.target_id < static_cast<int>(kingdoms.size()) &&
                           ev.target_id != ev.kingdom_id) {
                    Kingdom& winner = kingdoms[ev.target_id];
                    if (k.alive && winner.alive && ctx.warMatrix[ev.kingdom_id][ev.target_id] != 0) {
                        // 兼容旧的延迟事件：立即执行，随后会入队日志事件。
                        apply_surrender(ctx, k, winner, turn);
                    }
                }
                break;
            default:
                break;
        }
    }
}
void run_simulation(GameContext& ctx, const std::string& world_file, const std::string& output_dir, int max_turns) {
    std::vector<std::string> csv_lines;
    csv_lines.push_back("turn,kingdom_id,name,pop,gold,army,stability,tech_level");
    WorldData world;
    if (!load_world(world_file, world)) {
        std::cerr << "世界加载失败，模拟终止。" << std::endl;
        return;
    }
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    init_data_registry();
    init_global_events(ctx);

    std::vector<Kingdom> kingdoms;
    kingdoms.reserve(MAX_KINGDOM_COUNT);
    initialize_first_kingdom(ctx, world, kingdoms);
    generate_ruins(ctx, world, 20);

    std::uniform_real_distribution<double> prob(0.0, 1.0);

    int months_until_next_event = 0;
    bool event_this_cycle = false;
    std::unordered_map<int, int> climate_refugee_cooldown;
    int global_events_this_year = 0;

    auto get_season = [&](int month) -> int {
        if (month >= 11 || month <= 1) return 0;
        if (month >= 2 && month <= 4) return 1;
        if (month >= 5 && month <= 7) return 2;
        return 3;
    };

    for (int turn = 0; turn < max_turns; ++turn) {
        ctx.current_turn = turn;
        // 每 20 回合评估政策法规
        if (turn % 20 == 0) {
            evaluate_kingdom_policies(ctx, kingdoms, turn);
        }
        if (turn > 0 && turn % Balance::CLIMATE_EPOCH_TURNS == 0) {
            int roll = std::uniform_int_distribution<int>(0, 2)(ctx.global_rng);
            ctx.climate_epoch = static_cast<ClimateEpoch>(roll);
            std::ostringstream coss;
            switch (ctx.climate_epoch) {
                case ClimateEpoch::LITTLE_ICE_AGE: coss << "气候恶化，小冰期降临，全球粮食减产！"; break;
                case ClimateEpoch::GLOBAL_WARMING: coss << "全球变暖，极端天气与灾害频发！"; break;
                default: coss << "气候回暖，四海升平，全球农事复苏。"; break;
            }
            EventRecord cev(turn, format_time(turn), EventType::DISASTER, -1, coss.str(), true);
            ctx.globalEventLog.push_back(cev);
            std::cout << "[" << format_time(turn) << "] " << coss.str() << std::endl;
        }
        bool any_alive = false;
        for (const auto& k : kingdoms) {
            if (k.alive) { any_alive = true; break; }
        }
        if (!any_alive) {
            std::cout << "所有王国已灭亡，模拟提前终止于回合 " << turn << std::endl;
            break;
        }
        if (turn % 10 == 0) {
            for (const auto& k : kingdoms) {
                if (!k.alive) continue;
                std::ostringstream csv_row;
                csv_row << turn << "," << k.id << "," << k.name << ","
                        << k.total_population() << "," << k.economy.gold << ","
                        << k.military.army() << "," << k.politics.stability << ","
                        << k.tech.level;
                csv_lines.push_back(csv_row.str());
            }
        }
        // U1/U2: individual memory decay (blood feud: -5 magnitude per interval, no decay while at war)
        if (turn > 0 && turn % Balance::MEMORY_DECAY_INTERVAL == 0) {
            WarQueryAdapter war(ctx);
            for (auto& k : kingdoms) {
                if (!k.alive) continue;
                auto decay = [&](std::vector<MemoryEvent>& mems) {
                    for (auto& m : mems) {
                        if (war.is_at_war(k.id, m.target_kingdom_id)) continue;
                        if (m.emotion > 0.0) m.emotion = std::max(0.0, m.emotion - Balance::MEMORY_DECAY_AMOUNT);
                        else if (m.emotion < 0.0) m.emotion = std::min(0.0, m.emotion + Balance::MEMORY_DECAY_AMOUNT);
                    }
                    mems.erase(std::remove_if(mems.begin(), mems.end(),
                        [](const MemoryEvent& m) { return std::abs(m.emotion) < 0.25; }),
                        mems.end());
                };
                decay(k.ruler.memories);
                for (auto& c : k.military.commanders) decay(c.memories);
            }
        }
        // U2: commander memory decay - every 50 turns (slower than king, commanders hold grudges longer)
        if (turn > 0 && turn % Balance::COMMANDER_MEMORY_DECAY_INTERVAL == 0) {
            WarQueryAdapter war(ctx);
            for (auto& k : kingdoms) {
                if (!k.alive) continue;
                for (auto& c : k.military.commanders) {
                    for (auto& m : c.memories) {
                        if (war.is_at_war(k.id, m.target_kingdom_id)) continue;
                        if (m.emotion > 0.0) m.emotion = std::max(0.0, m.emotion - Balance::MEMORY_DECAY_AMOUNT);
                        else if (m.emotion < 0.0) m.emotion = std::min(0.0, m.emotion + Balance::MEMORY_DECAY_AMOUNT);
                    }
                    c.memories.erase(std::remove_if(c.memories.begin(), c.memories.end(),
                        [](const MemoryEvent& m) { return std::abs(m.emotion) < 0.25; }),
                        c.memories.end());
                }
            }
        }

        int total_months = turn * 3;
        int current_month = total_months % 12;

        // 每回合重置战争结算缓存；性格演化在回合末读取。
        for (auto& k : kingdoms) {
            if (!k.alive) continue;
            k.turn_start_tiles = static_cast<int>(k.territory.tiles.size());
            k.turn_start_settlements = static_cast<int>(k.territory.settlements.size());
            k.won_battle_this_turn = false;
            k.lost_battle_this_turn = false;
            k.last_battle_commander_person_id = -1;
        }

        for (auto& k : kingdoms) if (k.alive) update_cooldowns(k);

        std::vector<int> order = shuffle_kingdoms(ctx, kingdoms);

        for (int kid : order) {
            Kingdom& k = kingdoms[kid];
            if (!k.alive) continue;

            PersonSystem::advance_kingdom_age(ctx, k, turn);

            update_government(ctx, k, turn);
            update_religion(ctx, k, turn);
            update_classes(ctx, k, turn);
            k.update_cached_effects(ctx);
            adjust_tax_rate(ctx, k);
            distribute_garrison(k);
            process_support_arrivals(ctx, k, turn);
            collect_resources(ctx, k, world, turn);
            recover_disaster_environment(k, world, turn);
            update_sanitation(k);
            grow_population(ctx, k, turn);
            manage_settlements(ctx, k, kingdoms, world, turn);
            expand_territory(ctx, k, world, turn);
            build_new_settlement(ctx, k, world, turn);
            recruit_army(ctx, k, turn);
            update_technology(ctx, k, world, turn);
            update_stability(ctx, k, world, turn);
            update_cohesion(ctx, k, kingdoms);
            if (turn > 20) {
                handle_rebellion(ctx, k, kingdoms, world, turn);
                PersonSystem::handle_defection(ctx, k, kingdoms, turn);
                check_king_death(ctx, k, turn);
                check_revolution(ctx, k, turn);
            }
            update_civilization_level(ctx, k, turn);
            build_roads(ctx, k, world, turn);
            maintain_roads(ctx, k, turn);
            maintain_supply_stations(ctx, k, turn);
            ai_build_supply_stations(ctx, k, world, turn);
            explore_ruins(ctx, k, turn);
            process_domestic_events(ctx, k, turn);
            process_hidden_events(ctx, k, turn);
            if (turn > 20) apply_disasters(ctx, k, world, turn);
            check_extinction(ctx, k, kingdoms, world, turn);
        }

        // 每回合检查 16 岁成年继承；生育仍按每年一月触发。
        PersonSystem::process_adulthood(ctx, kingdoms, turn);
        if (current_month == 0) {
            for (auto& k : kingdoms) {
                if (k.alive) PersonSystem::annual_reproduction(ctx, k, turn);
            }
        }

        if (turn % CULTURE_SPREAD_INTERVAL == 0) {
            spread_culture(ctx, kingdoms, world, turn);
        }
        recover_control(ctx, kingdoms, turn);
        update_alliances(ctx, kingdoms, world, turn);
        process_international_events(ctx, kingdoms, turn);
        process_strong_aid(ctx, kingdoms, world, turn);
        propagate_tech_globally(ctx, kingdoms, turn);
        ally_join_wars(ctx, kingdoms, turn);
        process_wars(ctx, kingdoms, world, turn);
        // U2: 复仇之战逼宫（不依赖主战派标签，直接检查将领仇恨极深时强制宣战）
        for (auto& k : kingdoms) {
            if (!k.alive) continue;
            WarQueryAdapter war(ctx);
            // prepare_war 可能为最高武勇人物补一个 Commander；用快照避免迭代器失效。
            const std::vector<Commander> revenge_commanders = k.military.commanders;
            for (const Commander& c : revenge_commanders) {
                if (!c.active) continue;
                // 累加该将领对每个目标的总仇恨
                std::map<int, double> per_target;
                for (const auto& mem : c.memories) {
                    per_target[mem.target_kingdom_id] += mem.emotion;
                }
                int deepest_target = -1;
                double deepest_val = 0.0;
                for (const auto& kv : per_target) {
                    if (kv.second < deepest_val) {
                        deepest_val = kv.second;
                        deepest_target = kv.first;
                    }
                }
                if (deepest_target < 0 || deepest_target >= static_cast<int>(kingdoms.size())) continue;
                Kingdom& enemy = kingdoms[deepest_target];
                // 仇恨极深 (<-15) 且未交战：逼宫强行宣战
                if (deepest_val < -15.0 && !war.is_at_war(k.id, deepest_target)) {
                    if (!ctx.warMatrix[k.id][deepest_target]) {
                        ctx.warMatrix[k.id][deepest_target] = 1;
                        ctx.warMatrix[deepest_target][k.id] = 1;
                        ctx.warStateMatrix[k.id][deepest_target].start_turn = turn;
                        ctx.warStateMatrix[deepest_target][k.id].start_turn = turn;
                        ctx.warStateMatrix[k.id][deepest_target].exhaustion = 0.0;
                        ctx.warStateMatrix[deepest_target][k.id].exhaustion = 0.0;
                        ctx.warStateMatrix[k.id][deepest_target].offered_peace = false;
                        ctx.warStateMatrix[deepest_target][k.id].offered_peace = false;
                        k.war.timer = 0;
                        enemy.war.timer = 0;
                        k.war.total_wars++;
                        enemy.war.total_wars++;
                        PersonSystem::WarLeader war_leader =
                            PersonSystem::prepare_war(ctx, k, enemy, turn, c.person_id);
                        std::ostringstream rev_oss;
                        rev_oss << PersonSystem::war_declaration_text(k, enemy, war_leader);
                        EventRecord rev_ev(turn, format_time(turn), EventType::WAR, k.id, rev_oss.str(), true);
                        rev_ev.involved_kingdom_ids = { k.id, deepest_target };
                        ctx.globalEventLog.push_back(rev_ev);
                        std::cout << "[" << turn << "] " << rev_oss.str() << std::endl;
                    }
                }
            }
        }
        // U2: 军阀干政 - 主战派截留国库扩充军备（需要主战派标签）
        for (auto& k : kingdoms) {
            if (!k.alive) continue;
            if (!k.has_flag("faction_war_hawks")) continue;
            std::cout << "[" << turn << "] DEBUG: 军阀干政触发 for " << k.name << " (主战派执政)" << std::endl;
            WarQueryAdapter war(ctx);
            for (auto& c : k.military.commanders) {
                if (!c.active) continue;
                int deepest_target = -1;
                double deepest_val = 0.0;
                for (const auto& mem : c.memories) {
                    if (mem.emotion < deepest_val) {
                        deepest_val = mem.emotion;
                        deepest_target = mem.target_kingdom_id;
                    }
                }
                if (deepest_target < 0 || deepest_target >= static_cast<int>(kingdoms.size())) continue;
                // 国库截留：每回合扣5% gold扩充私兵（仅当未与宿敌交战时）
                if (!war.is_at_war(k.id, deepest_target)) {
                    double stolen = k.economy.gold * 0.05;
                    k.economy.gold = std::max(0.0, k.economy.gold - stolen);
                    k.military.infantry += stolen * 0.1;
                    if (stolen > 0.1) {
                        const std::string text = NarrativeTranslator::get_narrative(
                            "war.warlord_embezzle", {{"name", c.name}});
                        EventRecord ev(turn, format_time(turn), EventType::POLITICAL, k.id, text, true);
                        ev.involved_kingdom_ids = { k.id, deepest_target };
                        ctx.globalEventLog.push_back(ev);
                        std::cout << "[" << turn << "] " << text << std::endl;
                    }
                }
            }
        }
        // 战争结算后统一演化人物性格：税收、战败、胜利与闲置。
        for (auto& k : kingdoms) {
            if (k.alive) update_personality_dynamics(ctx, k);
        }

        // Z6: 接触频率 -> 社交距离 -> 自然派系；再处理集体逼宫。
        FactionSystem::update_social_network(ctx, kingdoms, turn);
        FactionSystem::process_faction_actions(ctx, kingdoms, turn);

        // U2: recompute domestic factions before war decisions
        if (turn % Balance::FACTION_CHECK_INTERVAL == 0) {
            for (auto& k : kingdoms) if (k.alive) update_factions(k);
        }
        update_diplomacy(ctx, kingdoms, world, turn);
        update_espionage(ctx, kingdoms, turn);
        update_diplomacy_values(ctx, kingdoms, turn);
        check_world_war(ctx, kingdoms, turn);
        check_for_new_kingdoms(ctx, turn, world, kingdoms);
        update_trade(ctx, kingdoms, world, turn);
        process_climate_refugees(ctx, kingdoms, turn, climate_refugee_cooldown);
        drain_internal_event_queue(ctx, kingdoms, world, turn);

        if (current_month == 0) {
            for (auto& k : kingdoms) {
                if (!k.alive) continue;
                double culture_change_mod = 1.0 + k.mods.culture_change_mod;
                for (int c = 0; c < CULTURE_DIM; ++c) {
                    k.culture.values[c] += (0.5 - k.culture.values[c]) * 0.01 * culture_change_mod;
                }
                double pop_adjust = 0.005 * (k.politics.stability / 100.0 - 0.5);
                for (auto& s : k.territory.settlements) {
                    s.population += static_cast<int>(s.population * pop_adjust);
                    s.population = std::max(Balance::MIN_SETTLEMENT_POP, s.population);
                }
                k.politics.stability += (60.0 - k.politics.stability) * 0.005;
            }
            global_events_this_year = 0;
            check_global_events(ctx, kingdoms, world, turn);
        }

        if (months_until_next_event <= 0) {
            months_until_next_event = std::uniform_int_distribution<int>(1, 12)(ctx.global_rng);
            event_this_cycle = false;
        }
        months_until_next_event -= 3;

        // 间歇事件调度：当前没有需要延迟结算的逐国事件，仅保留节奏提示。
        if (months_until_next_event <= 0 && !event_this_cycle) {
            event_this_cycle = true;
            global_events_this_year++;
            if (global_events_this_year <= 2 && prob(ctx.global_rng) < 0.15) {
                std::cout << "[" << format_time(turn) << "] 和平的年代……" << std::endl;
            }
        }
    } // end for turn

    std::cout << "\n模拟结束，开始输出文件...\n";
    for (const auto& k : kingdoms) if (k.alive) write_kingdom_file(ctx, k, output_dir);
    write_fallen_kingdoms_file(kingdoms, output_dir);
    write_international_events_file(ctx, ctx.globalEventLog, output_dir);
    append_world_stability_assessment(ctx, kingdoms, output_dir);
    write_roads_file(ctx, kingdoms, output_dir);
    write_territory_file(kingdoms, output_dir);
    write_history_file(ctx.globalEventLog, output_dir);
    write_trade_file(ctx, output_dir);
    write_chronicle_file(ctx.globalEventLog, output_dir);
    write_legends_file(ctx, kingdoms, output_dir);
    {
        std::ofstream csv_out(output_dir + "/timeline.csv");
        for (const auto& line : csv_lines) csv_out << line << "\n";
    }
    std::cout << "所有输出文件已生成。" << std::endl;
}
int main(int argc, char** argv) {
    bool console_log = FeatureToggle::ENABLE_CONSOLE_LOG;
    std::vector<std::string> positional;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--no-log" || arg == "--quiet") {
            console_log = false;
        } else if (arg == "--log") {
            console_log = true;
        } else {
            positional.push_back(arg);
        }
    }
    init_console_log(console_log);

    std::string output_dir = "output";
    struct stat st;
    if (stat(output_dir.c_str(), &st) == -1) {
        mkdir(output_dir.c_str(), 0777);
    }
    if (FeatureToggle::DEBUG_MODE == 2) {
        init_console_capture(output_dir + "/console.txt");
    }

    GameContext ctx;
    unsigned int sim_seed = SIMULATION_RANDOM_SEED;
    if (positional.size() > 0) sim_seed = static_cast<unsigned int>(std::stoul(positional[0]));
    ctx.global_rng.seed(sim_seed);
    std::string world_file = "worldmap.bin";
    int max_turns = MAX_TURNS;
    if (positional.size() > 1) max_turns = std::max(1, std::stoi(positional[1]));
    run_simulation(ctx, world_file, output_dir, max_turns);
    return 0;
}
