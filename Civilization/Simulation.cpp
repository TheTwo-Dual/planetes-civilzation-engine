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
#include "HistoryExporter.h"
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
#include "NetworkSystem.h"
#include "WarSystem.h"
#include "DiplomacySystem.h"
#include "EspionageSystem.h"
#include "RoadSystem.h"
#include "CultureSystem.h"
#include "CultureData.h"
#include "CultureWeight.h"
#include "CulturalWorkSystem.h"
#include "OutputSystem.h"
#include "ReligionSystem.h"
#include "ReligionTrace.h"
#include "FactionSystem.h"
#include "ActionSystem.h"
#include "Simulation.h"
#include "Logger.h"
#include "TradeSystem.h"
#include "CaravanSystem.h"
#include "contracts/ContractAdapters.h"


// 政策由国王个人诉求与现有政体决定。
static Policy government_policy(GovernmentType government) {
    switch (government) {
        case GovernmentType::DEMOCRACY:
            return Policy::ENLIGHTENED;
        case GovernmentType::REPUBLICAN:
            return Policy::MERCHANT;
        case GovernmentType::TRIBAL:
        case GovernmentType::FEUDAL:
        case GovernmentType::ABSOLUTISM:
            return Policy::WAR_LORD;
    }
    return Policy::MERCHANT;
}

static Policy policy_for_ruler(const Person& ruler, const Kingdom& k) {
    const double wealth_pref = PersonDecision::preference_value(ruler, NeedType::WEALTH);
    const double war_weight = ruler.martial > 60.0
        ? 1.0 + (ruler.martial - 60.0) / 40.0 : 0.0;
    const double merchant_weight = wealth_pref > 1.5 ? wealth_pref * 1.25 : 0.0;
    const double enlightened_weight = ruler.education > 0.6
        ? 1.0 + (ruler.education - 0.6) * 2.0 : 0.0;

    if (war_weight > 0.0 && war_weight >= merchant_weight &&
        war_weight >= enlightened_weight) return Policy::WAR_LORD;
    if (merchant_weight > 0.0 && merchant_weight >= enlightened_weight)
        return Policy::MERCHANT;
    if (enlightened_weight > 0.0) return Policy::ENLIGHTENED;
    return government_policy(k.politics.gov_type);
}

static const char* policy_display_name(Policy policy) {
    switch (policy) {
        case Policy::MERCHANT: return "重商主义";
        case Policy::WAR_LORD: return "耕战体制";
        case Policy::ENLIGHTENED: return "启蒙法令";
    }
    return "新法令";
}

static void evaluate_kingdom_policies(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    for (Kingdom& k : kingdoms) {
        if (!k.alive) continue;

        auto old_it = ctx.kingdom_policies.find(k.id);
        const bool had_old_policy = old_it != ctx.kingdom_policies.end();
        const Policy old_policy = had_old_policy ? old_it->second : Policy::MERCHANT;

        const Person* ruler = ctx.find_person(k.ruler.person_id);
        const Policy new_policy = ruler != nullptr && ruler->is_alive
            ? policy_for_ruler(*ruler, k)
            : government_policy(k.politics.gov_type);
        if (!had_old_policy) {
            ctx.kingdom_policies[k.id] = new_policy;
            continue;
        }
        if (new_policy == old_policy || k.politics.pending_policy >= 0) continue;
        if (k.politics.stability < 30.0 || k.politics.cohesion < 30.0) continue;

        // 政策立即执行；进度条记录新政在官僚体系中的落实过程。
        ctx.kingdom_policies[k.id] = new_policy;
        k.politics.pending_policy = static_cast<int>(new_policy);
        k.politics.pending_policy_old = static_cast<int>(old_policy);
        k.politics.pending_policy_required =
            Balance::DECREE_MIN_TURNS +
            ((turn + k.id) % (Balance::DECREE_MAX_TURNS - Balance::DECREE_MIN_TURNS + 1));
        k.politics.pending_policy_turns = k.politics.pending_policy_required;

        std::ostringstream oss;
        oss << "【政令起草】" << k.name << " 开始推行"
            << policy_display_name(new_policy) << "，预计 "
            << k.politics.pending_policy_required << " 回合完成推行。";
        EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                          k.id, oss.str(), false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
        if (ruler != nullptr && ruler->is_alive) {
            PersonSystem::append_life_event(ctx, ruler->id, oss.str());
        }
    }
}

static void advance_pending_reforms(GameContext& ctx,
                                    std::vector<Kingdom>& kingdoms, int turn) {
    for (Kingdom& k : kingdoms) {
        if (!k.alive) continue;
        PoliticsState& p = k.politics;
        const bool civil_war = p.stability < 30.0 || p.cohesion < 30.0;
        if (p.pending_tax_required > 0) {
            if (civil_war) {
                p.pending_tax_rate = -1.0;
                p.pending_tax_old_rate = -1.0;
                p.pending_tax_turns = 0;
                p.pending_tax_required = 0;
                if (turn % 20 == 0) {
                    std::ostringstream oss;
                    oss << "【税制改革】" << k.name << " 陷入内乱，新税制落实中断。";
                    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                                      k.id, oss.str(), false);
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
            } else if (--p.pending_tax_turns <= 0) {
                const double target = p.pending_tax_rate;
                const int start_turn = turn - p.pending_tax_required;
                p.tax_rate = target;
                p.pending_tax_rate = -1.0;
                p.pending_tax_old_rate = -1.0;
                p.pending_tax_turns = 0;
                p.pending_tax_required = 0;
                if ((target >= Balance::TAX_MAX_RATE - 1e-9 ||
                     target <= Balance::TAX_MIN_RATE + 1e-9) &&
                    start_turn % 20 == 0) {
                    std::ostringstream oss;
                    oss << "【税制改革】" << k.name << " 的新税制完成地方落实："
                        << std::fixed << std::setprecision(2) << p.tax_rate << "。";
                    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                                      k.id, oss.str(), false);
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
            }
        }
        if (p.pending_policy >= 0) {
            if (civil_war) {
                if (p.pending_policy_old >= 0) {
                    ctx.kingdom_policies[k.id] =
                        static_cast<Policy>(p.pending_policy_old);
                }
                p.pending_policy = -1;
                p.pending_policy_old = -1;
                p.pending_policy_turns = 0;
                p.pending_policy_required = 0;
                if (turn % 20 == 0) {
                    std::ostringstream oss;
                    oss << "【政令作废】" << k.name << " 陷入内乱，新政令未能推行。";
                    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                                      k.id, oss.str(), false);
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
            } else if (--p.pending_policy_turns <= 0) {
                const Policy policy = static_cast<Policy>(p.pending_policy);
                ctx.kingdom_policies[k.id] = policy;
                p.pending_policy = -1;
                p.pending_policy_old = -1;
                p.pending_policy_turns = 0;
                p.pending_policy_required = 0;
                std::ostringstream oss;
                oss << "【政令生效】" << k.name << " 的"
                    << policy_display_name(policy) << "已完成推行。";
                EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                                  k.id, oss.str(), false);
                ctx.globalEventLog.push_back(event);
                std::cout << "[" << turn << "] " << oss.str() << std::endl;
            }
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
        record_world_refugees(ctx, refugees);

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
    ctx.push_global_event(event);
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
        const int old_causal_parent = ctx.current_causal_parent_event_id;
        ctx.current_causal_parent_event_id = ev.parent_event_id;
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
                    apply_king_death(ctx, k, kingdoms, world, turn);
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
        ctx.current_causal_parent_event_id = old_causal_parent;
    }
}
void run_simulation(GameContext& ctx, const std::string& world_file, const std::string& output_dir, int max_turns) {
    std::vector<std::string> csv_lines;
    csv_lines.push_back("turn,kingdom_id,name,pop,treasury,army,stability,tech_level");
    WorldData world;
    if (!load_world(world_file, world)) {
        std::cerr << "世界加载失败，模拟终止。" << std::endl;
        return;
    }
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    init_data_registry();
    CultureData::load();
    init_global_events(ctx);
    HistoryExporter::reset();

    std::vector<Kingdom> kingdoms;
    kingdoms.reserve(MAX_KINGDOM_COUNT);
    initialize_first_kingdom(ctx, world, kingdoms);
    generate_ruins(ctx, world, 20);
    ReligionSystem::initialize(ctx, kingdoms, 0);
    // FR-6A0 A1/A2: trace header and deterministic faction politics.
    ctx.faction_trace_dir = output_dir;
    FactionSystem::write_trace_header(output_dir);

    std::uniform_real_distribution<double> prob(0.0, 1.0);

    int months_until_next_event = 0;
    bool event_this_cycle = false;
    std::unordered_map<int, int> climate_refugee_cooldown;
    int global_events_this_year = 0;
    int last_turn_executed = -1;

    auto get_season = [&](int month) -> int {
        if (month >= 11 || month <= 1) return 0;
        if (month >= 2 && month <= 4) return 1;
        if (month >= 5 && month <= 7) return 2;
        return 3;
    };

    for (int turn = 0; turn < max_turns; ++turn) {
        ctx.current_turn = turn;
        last_turn_executed = turn;
        ctx.current_season = static_cast<Season>(turn % 4);
        // A1/A3: pure read-only trace; disabled by default and never touches RNG/state.
        if (turn % 10 == 0) {
            ReligionTrace::write_sample(ctx, kingdoms, output_dir, turn);
        }
        advance_pending_reforms(ctx, kingdoms, turn);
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
                        << k.total_population() << "," << k.economy.treasury << ","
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
                        const double amount = war.is_at_war(k.id, m.target_kingdom_id)
                            ? Balance::MEMORY_DECAY_AMOUNT * 0.5
                            : Balance::MEMORY_DECAY_AMOUNT;
                        if (m.emotion > 0.0) m.emotion = std::max(0.0, m.emotion - amount);
                        else if (m.emotion < 0.0) m.emotion = std::min(0.0, m.emotion + amount);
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
                        const double amount = war.is_at_war(k.id, m.target_kingdom_id)
                            ? Balance::MEMORY_DECAY_AMOUNT * 0.5
                            : Balance::MEMORY_DECAY_AMOUNT;
                        if (m.emotion > 0.0) m.emotion = std::max(0.0, m.emotion - amount);
                        else if (m.emotion < 0.0) m.emotion = std::min(0.0, m.emotion + amount);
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
            distribute_garrison(ctx, k);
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
                process_garrison_mutiny(ctx, k, turn);
                PersonSystem::handle_defection(ctx, k, kingdoms, turn);
                check_king_death(ctx, k, kingdoms, world, turn);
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
            process_story_events(ctx, k, turn);
            if (turn > 20) apply_disasters(ctx, k, world, turn);
            check_extinction(ctx, k, kingdoms, world, turn);
        }

        // 每回合检查 16 岁成年继承；生育仍按每年一月触发。
        PersonSystem::process_adulthood(ctx, kingdoms, turn);
        if (current_month == 0) {
            for (auto& k : kingdoms) {
                if (k.alive) PersonSystem::annual_reproduction(ctx, k, turn);
            }
            for (auto& k : kingdoms) {
                if (k.alive) PersonSystem::spawn_scholars(ctx, k, turn);
            }
            PersonSystem::process_scholar_exile(ctx, kingdoms, turn);
            for (auto& k : kingdoms) {
                if (k.alive) PersonSystem::process_scholar_persecution(ctx, k, turn);
            }
            if (FeatureToggle::ENABLE_ACTION_SYSTEM) {
                ActionSystem::process_vassal_tribute(ctx, kingdoms, turn);
            }
        }

        // CR-1: 每回合更新城市平民代表压力，并在人口 > 500 的城市提拔代表。
        for (auto& k : kingdoms) {
            if (k.alive) PersonSystem::promote_commoners(ctx, k, turn);
        }

        if (turn % CULTURE_SPREAD_INTERVAL == 0) {
            spread_culture(ctx, kingdoms, world, turn);
        }
        CulturalWorkSystem::process_turn(ctx, kingdoms, turn);
        recover_control(ctx, kingdoms, turn);
        update_alliances(ctx, kingdoms, world, turn);
        FactionSystem::process_politics(ctx, kingdoms, turn);
        process_international_events(ctx, kingdoms, turn);
        process_strong_aid(ctx, kingdoms, world, turn);
        propagate_tech_globally(ctx, kingdoms, turn);
        ally_join_wars(ctx, kingdoms, turn);
        FactionSystem::process_common_defense(ctx, kingdoms, turn);
        process_wars(ctx, kingdoms, world, turn);
        process_sieges(ctx, kingdoms, world, turn);
        process_occupations(ctx, kingdoms, turn);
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
                        ctx.warStateMatrix[k.id][deepest_target].campaign_progress = 0.0;
                        ctx.warStateMatrix[deepest_target][k.id].campaign_progress = 0.0;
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
                        record_war_declaration(ctx, k.id, k.name, enemy.name, rev_oss.str(), turn);
                    }
                }
            }
        }
        // 战争结算后统一演化人物性格：税收、战败、胜利与闲置。
        for (auto& k : kingdoms) {
            if (k.alive) update_personality_dynamics(ctx, k);
        }

        // CR-1: 旧人格系统会重算所有人物的 P；平民代表的 P 必须由城市
        // 饥荒/税负/商路中断重新覆盖，保证动作总线读取的是底层压力。
        for (auto& k : kingdoms) {
            if (k.alive) PersonSystem::update_commoner_pressure(ctx, k, turn);
        }

        // CR-2: 情绪由需求满足度、战争、饥荒、税负与国库状态驱动；
        // 发疯判定也在这里写入世界史（仅限国王/将领等著名人物）。
        for (auto& k : kingdoms) {
            if (k.alive) PersonSystem::update_psychology(ctx, k, turn);
        }

        // Z7: 多维距离 -> 压力共振 -> 网络化集体叛乱。
        NetworkSystem::process_resonance(ctx, kingdoms, world, turn);
        for (Person& person : ctx.persons) {
            if (person.is_commoner_representative) {
                person.pressure = std::max(0.0, std::min(100.0, person.pressure));
            }
        }

        if (ReligionSystem::enabled()) {
            ReligionSystem::sync_identity(ctx, kingdoms, turn);
        }
        update_diplomacy(ctx, kingdoms, world, turn);
        update_espionage(ctx, kingdoms, turn);
        update_diplomacy_values(ctx, kingdoms, turn);
        // MA1: 独立动作总线。默认关闭，打开后只产生叙事，不改底层状态。
        if (FeatureToggle::ENABLE_ACTION_SYSTEM) {
            ActionSystem::run_action_tick(ctx, kingdoms, turn);
            ActionSystem::process_vassal_obedience(ctx, kingdoms, turn);
            ActionSystem::process_ruined_settlements(ctx, kingdoms, turn);
        }
        flush_war_declarations(ctx, turn);
        check_world_war(ctx, kingdoms, turn);
        check_for_new_kingdoms(ctx, turn, world, kingdoms);
        update_trade(ctx, kingdoms, world, turn);
        CaravanSystem::update_caravans(ctx, kingdoms, world, turn);
        process_climate_refugees(ctx, kingdoms, turn, climate_refugee_cooldown);
        drain_internal_event_queue(ctx, kingdoms, world, turn);

        if (current_month == 0) {
            for (auto& k : kingdoms) {
                if (!k.alive) continue;
                double culture_change_mod = 1.0 + k.mods.culture_change_mod;
                if (k.territory.settlements.empty()) {
                    for (int c = 0; c < CULTURE_DIM; ++c) {
                        k.culture.values[c] += (0.5 - k.culture.values[c]) * 0.01 * culture_change_mod;
                    }
                } else {
                    for (Settlement& settlement : k.territory.settlements) {
                        for (int c = 0; c < CULTURE_DIM; ++c) {
                            settlement.local_culture[c] +=
                                (0.5 - settlement.local_culture[c]) * 0.001 * culture_change_mod;
                        }
                    }
                    CultureWeightSystem::recompute_official(k);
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
            // Z21: 大瘟疫每年全图只掷一次骰子，命中后挑选卫生度最低的少数城市。
            apply_settlement_plague_wave(ctx, kingdoms, turn);
            check_world_milestones(ctx, kingdoms, turn);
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
        ReligionSystem::process_turn(ctx, kingdoms, turn);
        HistoryExporter::capture_turn(ctx, kingdoms, turn);
    } // end for turn

    // A1: capture the boundary after a complete run, so max_turns=20 yields
    // turn 0 / 10 / 20 samples. This is output-only and does not touch state.
    if (last_turn_executed == max_turns - 1 && max_turns > 0 && max_turns % 10 == 0) {
        ReligionTrace::write_sample(ctx, kingdoms, output_dir, max_turns);
    }

    ctx.ensure_event_ids();
    std::cout << "\n模拟结束，开始输出文件...\n";
    for (const auto& k : kingdoms) if (k.alive) write_kingdom_file(ctx, k, output_dir);
    write_fallen_kingdoms_file(kingdoms, output_dir);
    write_international_events_file(ctx, ctx.globalEventLog, output_dir);
    append_world_stability_assessment(ctx, kingdoms, output_dir);
    write_roads_file(ctx, kingdoms, output_dir);
    write_territory_file(kingdoms, output_dir);
    write_history_file(ctx.globalEventLog, output_dir);
    write_trade_file(ctx, output_dir);
    CaravanSystem::write_caravan_file(ctx, output_dir);
    write_chronicle_file(ctx.globalEventLog, output_dir);
    write_legends_file(ctx, kingdoms, output_dir);
    HistoryExporter::write_world_history_file(ctx, kingdoms, output_dir);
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
    ctx.simulation_seed = sim_seed;
    std::string world_file = "worldmap.bin";
    int max_turns = MAX_TURNS;
    if (positional.size() > 1) max_turns = std::max(1, std::stoi(positional[1]));
    run_simulation(ctx, world_file, output_dir, max_turns);
    return 0;
}
