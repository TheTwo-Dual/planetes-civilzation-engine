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
#include "WarSystem.h"
#include "DiplomacySystem.h"
#include "EspionageSystem.h"
#include "RoadSystem.h"
#include "CultureSystem.h"
#include "OutputSystem.h"
#include "Simulation.h"
#include "Logger.h"
#include "TradeSystem.h"


std::vector<int> shuffle_kingdoms(GameContext& ctx, const std::vector<Kingdom>& kingdoms) {
    std::vector<int> indices;
    for (size_t i = 0; i < kingdoms.size(); ++i) if (kingdoms[i].alive) indices.push_back(static_cast<int>(i));
    std::shuffle(indices.begin(), indices.end(), ctx.global_rng);
    return indices;
}

// 气候饥荒难民潮：气候异常年代，粮食枯竭的王国将部分城市人口迁往接壤邻国。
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
void run_simulation(GameContext& ctx, const std::string& world_file, const std::string& output_dir, int max_turns) {
    std::vector<std::string> csv_lines;
    csv_lines.push_back("turn,kingdom_id,name,pop,gold,army,stability,tech_level");
    // ---------- 1. 初始化世界与全局数据 ----------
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

    // ---------- 2. 时间与事件控制变量 ----------
    std::uniform_real_distribution<double> prob(0.0, 1.0);

    // 事件间隔（以月为单位），每次触发后重新随机生成
    int months_until_next_event = 0;
    bool event_this_cycle = false;
    std::unordered_map<int, int> climate_refugee_cooldown;
    int global_events_this_year = 0;   // 当年已触发事件数（用于“平安无事”判定）

    // 季节判定（0=冬,1=春,2=夏,3=秋）
    auto get_season = [&](int month) -> int {
        if (month >= 11 || month <= 1) return 0; // 冬季（12,1,2）
        if (month >= 2 && month <= 4) return 1;  // 春季（3,4,5）
        if (month >= 5 && month <= 7) return 2;  // 夏季（6,7,8）
        return 3; // 秋季（9,10,11）
    };

    // ---------- 3. 主循环：按回合推进 ----------
    for (int turn = 0; turn < max_turns; ++turn) {
        // ---------- 气候纪元：每 100 回合随机切换 ----------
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
        // 计算当前月份（0~11）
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
        int total_months = turn * 3;
        int current_month = total_months % 12;

        // ---------- 3.1 王国行动（每回合必执行） ----------
        // 冷却更新
        for (auto& k : kingdoms) if (k.alive) update_cooldowns(k);

        // 打乱行动顺序
        std::vector<int> order = shuffle_kingdoms(ctx, kingdoms);

        // 每个王国行动（使用 turn 作为当前回合）
        for (int kid : order) {
            Kingdom& k = kingdoms[kid];
            if (!k.alive) continue;

			k.ruler.age++;

            update_government(ctx, k, turn);
            update_religion(ctx, k, turn);
            update_classes(ctx, k, turn);
            k.update_cached_effects(ctx);
            adjust_tax_rate(ctx, k);
            distribute_garrison(k);   // 新增
            process_support_arrivals(ctx, k, turn);
            collect_resources(ctx, k, world, turn);
            recover_disaster_environment(k, world, turn);   // 新增
            update_sanitation(k);
            grow_population(ctx, k, turn);
            manage_settlements(ctx, k, kingdoms, world, turn);
            expand_territory(ctx, k, world, turn);
            build_new_settlement(ctx, k, world, turn);
            recruit_army(ctx, k, turn);
            update_technology(ctx, k, turn);
            update_stability(ctx, k, world, turn);
            update_cohesion(ctx, k, kingdoms);
            if (turn > 20) {
                handle_rebellion(ctx, k, kingdoms, world, turn);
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
            check_extinction(ctx, k, turn);
        }

        // ---------- 3.2 全局处理（每回合必执行） ----------
        if (turn % CULTURE_SPREAD_INTERVAL == 0) {
            spread_culture(ctx, kingdoms, world, turn);
        }
        recover_control(ctx, kingdoms, turn);
        update_alliances(ctx, kingdoms, world, turn);
        process_international_events(ctx, kingdoms, turn);
        // ===== [新增] 强国援助处理 =====
        process_strong_aid(ctx, kingdoms, world, turn);
        propagate_tech_globally(ctx, kingdoms, turn);
        ally_join_wars(ctx, kingdoms, turn);
        process_wars(ctx, kingdoms, world, turn);
        update_diplomacy(ctx, kingdoms, world, turn);
        update_espionage(ctx, kingdoms, turn);
        update_diplomacy_values(ctx, kingdoms);
        check_world_war(ctx, kingdoms, turn);
        check_for_new_kingdoms(ctx, turn, world, kingdoms);
        update_trade(ctx, kingdoms, world, turn);
        process_climate_refugees(ctx, kingdoms, turn, climate_refugee_cooldown);

        // ---------- 3.3 年度隐性调整（每年1月，即 current_month == 0） ----------
        if (current_month == 0) {
            for (auto& k : kingdoms) {
                if (!k.alive) continue;
                // 文化缓慢自然演化（受建筑/科技的文化变迁修正影响）
                double culture_change_mod = 1.0 + k.mods.culture_change_mod;
                for (int c = 0; c < CULTURE_DIM; ++c) {
                    k.culture.values[c] += (0.5 - k.culture.values[c]) * 0.01 * culture_change_mod;
                }
                // 人口自然微调
                double pop_adjust = 0.005 * (k.politics.stability / 100.0 - 0.5);
                for (auto& s : k.territory.settlements) {
                    s.population += static_cast<int>(s.population * pop_adjust);
                    s.population = std::max(Balance::MIN_SETTLEMENT_POP, s.population);
                }
                // 稳定度缓慢向60靠拢
                k.politics.stability += (60.0 - k.politics.stability) * 0.005;
            }
            // 重置年度事件计数器（仅在1月重置，避免跨年累积）
            global_events_this_year = 0;
            // ===== [新增] 检查全球事件（条件触发） =====
    		check_global_events(ctx, kingdoms, world, turn);
        }

        // ---------- 3.4 事件触发（独立于王国行动，基于随机间隔） ----------
        // 每回合递减事件间隔（每回合=3个月）
        if (months_until_next_event <= 0) {
            // 生成新的间隔（1~12个月）
            months_until_next_event = std::uniform_int_distribution<int>(1, 12)(ctx.global_rng);
            event_this_cycle = false;
        }
        months_until_next_event -= 3;  // 每回合减少3个月

        // 当间隔归零且本周期尚未触发事件时，触发事件
        if (months_until_next_event <= 0 && !event_this_cycle) {
            event_this_cycle = true;
            global_events_this_year++;

            // 全年无事件判定（15%概率，且本年度事件数不超过2）
            bool year_has_events = true;
            if (global_events_this_year <= 2 && prob(ctx.global_rng) < 0.15) {
                year_has_events = false;
                std::cout << "[" << format_time(turn) << "] 这一年平安无事，风调雨顺。" << std::endl;
            }

            if (year_has_events) {
                // 生成随机月日（用于精确日期的事件）
                std::string event_date = format_time(turn);

                // 季节修正（用于事件概率调整）
                int season = get_season(current_month);
                double season_mod = 1.0;
                switch (season) {
                    case 0: season_mod = 1.2; break;  // 冬
                    case 1: season_mod = 1.5; break;  // 春
                    case 2: season_mod = 1.3; break;  // 夏
                    case 3: season_mod = 1.1; break;  // 秋
                }

                // ---------- 遍历所有王国生成“额外事件”（原 run_simulation 中的事件） ----------
                for (auto& k : kingdoms) {
                    if (!k.alive) continue;
                    if (prob(ctx.global_rng) > 0.3) continue;   // 每王国约30%概率触发

                    double roll = prob(ctx.global_rng) * season_mod;

                    // 不稳定 -> 叛乱/内战（冬季更易）
                    if (k.politics.stability < 30.0 && roll < 0.4) {
                        if (season == 0) roll *= 1.3;
                        handle_rebellion(ctx, k, kingdoms, world, turn);  // 该函数内会记录事件
                    }
                    // 军力强+好战 -> 扩张/战争（夏季更易）
                    else if (k.military.army() > 200 && k.personality.aggression > 0.7 && roll < 0.6) {
                        if (season == 2) roll *= 1.2;
                        // 战争由外交系统自动处理，这里仅记录提示（可选）
                        // std::cout << "[" << event_date << "] " << k.name << " 积极备战。" << std::endl;
                    }
                    // 富裕 -> 经济繁荣（春季更易）
                    else if (k.economy.gold > 1000 && roll < 0.5) {
                        if (season == 1) roll *= 1.3;
                        k.economy.gold += 50 * (1.0 + 0.2 * (season == 1 ? 1 : 0));
                        std::cout << "[" << event_date << "] " << k.name << " 贸易繁荣，国库增加。" << std::endl;
                    }
                    // 其他事件（秋季丰收等）
                    else if (roll < 0.3) {
                        if (season == 3) {
                            k.population.food += 100;
                            std::cout << "[" << event_date << "] " << k.name << " 秋收大丰收，粮仓充实！" << std::endl;
                        } else {
                            for (int c = 0; c < CULTURE_DIM; ++c) {
                                k.culture.values[c] += (0.5 - k.culture.values[c]) * 0.05;
                            }
                            std::cout << "[" << event_date << "] " << k.name << " 文化繁荣，艺术兴盛。" << std::endl;
                        }
                    }
                }

                /*// ---------- 全球性事件（每年5%概率） ----------
                if (prob(ctx.global_rng) < 0.05) {
                    std::ostringstream oss;
                    oss << "[" << event_date << "] 全球性事件爆发！";
                    if (prob(ctx.global_rng) < 0.3) {
                        // 全球瘟疫
                        for (auto& k : kingdoms) {
                            if (!k.alive) continue;
                            for (auto& s : k.territory.settlements) {
                                int reduction = static_cast<int>(s.population * 0.1);
                                s.population = std::max(Balance::MIN_SETTLEMENT_POP, s.population - reduction);
                            }
                            k.politics.stability -= 15.0;
                            if (k.politics.stability < 0) k.politics.stability = 0;
                            k.population.food -= k.population.food * 0.2;
                            if (k.population.food < 0) k.population.food = 0;
                            k.military.infantry -= k.military.infantry * 0.05;
                            if (k.military.infantry < 0) k.military.infantry = 0;
                        }
                        oss << "全球瘟疫肆虐，人口锐减！";
                    } else if (prob(ctx.global_rng) < 0.6) {
                        for (auto& k : kingdoms) {
                            if (!k.alive) continue;
                            k.economy.gold *= 1.1;
                        }
                        oss << "全球贸易路线打通，各国财富增长！";
                    } else {
                        oss << "世界局势紧张，大战一触即发！";
                        for (auto& k : kingdoms) {
                            if (!k.alive) continue;
                            k.personality.aggression = std::min(1.0, k.personality.aggression + 0.1);
                        }
                    }
                    EventRecord event(turn, event_date, EventType::INTERNATIONAL, -1, oss.str(), true);
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << event_date << "] " << oss.str() << std::endl;
                }*/

                // ---------- 邻国波及事件（每年20%概率） ----------
                if (prob(ctx.global_rng) < 0.2 && kingdoms.size() > 1) {
                    std::uniform_int_distribution<size_t> kdist(0, kingdoms.size() - 1);
                    size_t src_idx = kdist(ctx.global_rng);
                    if (kingdoms[src_idx].alive) {
                        Kingdom& src = kingdoms[src_idx];
                        for (auto& dst : kingdoms) {
                            if (!dst.alive || dst.id == src.id) continue;
                            if (SystemCalc::kingdoms_share_border(ctx, src, dst)) {
                                if (prob(ctx.global_rng) < 0.5) {
                                    for (int c = 0; c < CULTURE_DIM; ++c) {
                                        dst.culture.values[c] += (src.culture.values[c] - dst.culture.values[c]) * 0.05;
                                    }
                                    std::cout << "[" << event_date << "] " << src.name
                                              << " 的文化影响了邻国 " << dst.name << std::endl;
                                } else {
                                    dst.military.infantry = std::max(0.0, dst.military.infantry - 5.0);
                                    src.military.infantry = std::max(0.0, src.military.infantry - 5.0);
                                    std::cout << "[" << event_date << "] " << src.name
                                              << " 与 " << dst.name << " 发生边境摩擦。" << std::endl;
                                }
                                break;
                            }
                        }
                    }
                }
            } // end if (year_has_events)
        } // end if (months_until_next_event <= 0 && !event_this_cycle)

        while (!ctx.eventQueue.empty()) {
            GameContext::InternalEvent ev = ctx.eventQueue.front();
            ctx.eventQueue.pop();
            switch (ev.type) {
                case InternalEventType::REBELLION:
                    for (auto& k : kingdoms) {
                        if (k.id == ev.kingdom_id && k.alive) {
                            handle_rebellion(ctx, k, kingdoms, world, turn);
                            break;
                        }
                    }
                    break;
                case InternalEventType::REVOLUTION:
                    for (auto& k : kingdoms) {
                        if (k.id == ev.kingdom_id && k.alive) {
                            check_revolution(ctx, k, turn, true);
                            break;
                        }
                    }
                    break;
                case InternalEventType::KING_DEATH:
                    for (auto& k : kingdoms) {
                        if (k.id == ev.kingdom_id && k.alive) {
                            check_king_death(ctx, k, turn);
                            break;
                        }
                    }
                    break;
                case InternalEventType::CIVILIZATION_UPGRADE:
                    for (auto& k : kingdoms) {
                        if (k.id == ev.kingdom_id && k.alive) {
                            apply_civilization_upgrade(ctx, k, turn);
                            break;
                        }
                    }
                    break;
                case InternalEventType::CIVILIZATION_DOWNGRADE:
                    for (auto& k : kingdoms) {
                        if (k.id == ev.kingdom_id && k.alive) {
                            apply_civilization_downgrade(ctx, k, turn);
                            break;
                        }
                    }
                    break;
                default:
                    break;
            }
        }

        // ---------- 3.5 每20回合输出快照 ----------
        if (turn % OUTPUT_CHECKPOINT_INTERVAL == 0) {
            int alive = 0;
            for (const auto& k : kingdoms) if (k.alive) alive++;
            std::cout << "===== 回合 " << turn << " (" << format_time(turn) << ") | 存活王国: "
                      << alive << "/" << kingdoms.size() << " =====" << std::endl;
        }
        if (turn % 5 == 0) {
            std::cout << "\n--- 回合 " << turn << " 王国状态摘要 ---\n";
            for (const auto& k : kingdoms) {
                if (!k.alive) continue;
                std::cout << k.name << " | 人口:" << k.total_population() 
                          << " 领土:" << k.territory.tiles.size()
                          << " 金币:" << (int)k.economy.gold
                          << " 食物:" << (int)k.population.food
                          << " 军队:" << (int)k.military.army()
                          << " 稳定:" << (int)k.politics.stability
                          << " 税:" << std::fixed << std::setprecision(2) << k.politics.tax_rate << "\n";
            }
            {
                const char* cl = "正常";
                if (ctx.climate_epoch == ClimateEpoch::LITTLE_ICE_AGE) cl = "小冰期 (粮食产出锐减)";
                else if (ctx.climate_epoch == ClimateEpoch::GLOBAL_WARMING) cl = "全球变暖 (极端天气频发)";
                std::cout << "  当前气候: " << cl << "\n";
            }
            std::cout << "---\n";
        }

    } // end for turn

    // ---------- 4. 模拟结束，输出文件 ----------
    std::cout << "\n模拟结束，开始输出文件...\n";
    for (const auto& k : kingdoms) if (k.alive) write_kingdom_file(ctx, k, output_dir);
    write_fallen_kingdoms_file(kingdoms, output_dir);
    write_international_events_file(ctx.globalEventLog, output_dir);
    append_world_stability_assessment(ctx, kingdoms, output_dir);
    write_roads_file(ctx, kingdoms, output_dir);
    write_territory_file(kingdoms, output_dir);
    write_history_file(ctx.globalEventLog, output_dir);
    write_trade_file(ctx, output_dir);
    write_chronicle_file(ctx.globalEventLog, output_dir);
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
    // 调试模式：将控制台 stdout 内容另存为 output/console.txt
    if (FeatureToggle::DEBUG_MODE == 2) {
        init_console_capture(output_dir + "/console.txt");
    }

    GameContext ctx;
    unsigned int sim_seed = SIMULATION_RANDOM_SEED;
    if (positional.size() > 0) sim_seed = static_cast<unsigned int>(std::stoul(positional[0]));
    ctx.global_rng.seed(sim_seed);
    // 新版 Weather-Terrain 默认输出为二进制 worldmap.bin，默认使用该文件名
    std::string world_file = "worldmap.bin";
    int max_turns = MAX_TURNS;
    if (positional.size() > 1) max_turns = std::max(1, std::stoi(positional[1]));
    run_simulation(ctx, world_file, output_dir, max_turns);
    return 0;
}
