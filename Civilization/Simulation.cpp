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

// ���򼢻����񳱣������쳣�������ʳ�ݽߵ����������ֳ����˿�Ǩ�������ڹ���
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
        ross << src.name << " �����򼢻ı������񳱣�����ӿ�� " << dst_k->name << "��";
        EventRecord rev(turn, format_time(turn), EventType::MIGRATION, dst_k->id, ross.str(), true);
        rev.involved_kingdom_ids = {src.id, dst_k->id};
        ctx.globalEventLog.push_back(rev);
        std::cout << "[" << format_time(turn) << "] " << ross.str() << std::endl;
    }
}
void run_simulation(GameContext& ctx, const std::string& world_file, const std::string& output_dir, int max_turns) {
    std::vector<std::string> csv_lines;
    csv_lines.push_back("turn,kingdom_id,name,pop,gold,army,stability,tech_level");
    // ---------- 1. ��ʼ��������ȫ������ ----------
    WorldData world;
    if (!load_world(world_file, world)) {
        std::cerr << "�������ʧ�ܣ�ģ����ֹ��" << std::endl;
        return;
    }
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    init_data_registry();
    init_global_events(ctx);

    std::vector<Kingdom> kingdoms;
    kingdoms.reserve(MAX_KINGDOM_COUNT);
    initialize_first_kingdom(ctx, world, kingdoms);
    generate_ruins(ctx, world, 20);

    // ---------- 2. ʱ�����¼����Ʊ��� ----------
    std::uniform_real_distribution<double> prob(0.0, 1.0);

    // �¼����������Ϊ��λ����ÿ�δ����������������
    int months_until_next_event = 0;
    bool event_this_cycle = false;
    std::unordered_map<int, int> climate_refugee_cooldown;
    int global_events_this_year = 0;   // �����Ѵ����¼��������ڡ�ƽ�����¡��ж���

    // �����ж���0=��,1=��,2=��,3=�
    auto get_season = [&](int month) -> int {
        if (month >= 11 || month <= 1) return 0; // ������12,1,2��
        if (month >= 2 && month <= 4) return 1;  // ������3,4,5��
        if (month >= 5 && month <= 7) return 2;  // �ļ���6,7,8��
        return 3; // �＾��9,10,11��
    };

    // ---------- 3. ��ѭ�������غ��ƽ� ----------
    for (int turn = 0; turn < max_turns; ++turn) {
        // ---------- �����Ԫ��ÿ 100 �غ�����л� ----------
        if (turn > 0 && turn % Balance::CLIMATE_EPOCH_TURNS == 0) {
            int roll = std::uniform_int_distribution<int>(0, 2)(ctx.global_rng);
            ctx.climate_epoch = static_cast<ClimateEpoch>(roll);
            std::ostringstream coss;
            switch (ctx.climate_epoch) {
                case ClimateEpoch::LITTLE_ICE_AGE: coss << "����񻯣�С���ڽ��٣�ȫ����ʳ������"; break;
                case ClimateEpoch::GLOBAL_WARMING: coss << "ȫ���ů�������������ֺ�Ƶ����"; break;
                default: coss << "�����ů���ĺ���ƽ��ȫ��ũ�¸��ա�"; break;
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
            std::cout << "����������������ģ����ǰ��ֹ�ڻغ� " << turn << std::endl;
            break;
        }
        // ���㵱ǰ�·ݣ�0~11��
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

        // ---------- 3.1 �����ж���ÿ�غϱ�ִ�У� ----------
        // ��ȴ����
        for (auto& k : kingdoms) if (k.alive) update_cooldowns(k);

        // �����ж�˳��
        std::vector<int> order = shuffle_kingdoms(ctx, kingdoms);

        // ÿ�������ж���ʹ�� turn ��Ϊ��ǰ�غϣ�
        for (int kid : order) {
            Kingdom& k = kingdoms[kid];
            if (!k.alive) continue;

			k.ruler.age++;

            update_government(ctx, k, turn);
            update_religion(ctx, k, turn);
            update_classes(ctx, k, turn);
            k.update_cached_effects(ctx);
            adjust_tax_rate(ctx, k);
            distribute_garrison(k);   // ����
            process_support_arrivals(ctx, k, turn);
            collect_resources(ctx, k, world, turn);
            recover_disaster_environment(k, world, turn);   // ����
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

        // ---------- 3.2 ȫ�ִ�����ÿ�غϱ�ִ�У� ----------
        if (turn % CULTURE_SPREAD_INTERVAL == 0) {
            spread_culture(ctx, kingdoms, world, turn);
        }
        recover_control(ctx, kingdoms, turn);
        update_alliances(ctx, kingdoms, world, turn);
        process_international_events(ctx, kingdoms, turn);
        // ===== [����] ǿ��Ԯ������ =====
        process_strong_aid(ctx, kingdoms, world, turn);
        propagate_tech_globally(ctx, kingdoms, turn);
        ally_join_wars(ctx, kingdoms, turn);
        process_wars(ctx, kingdoms, world, turn);
        update_diplomacy(ctx, kingdoms, world, turn);
        update_espionage(ctx, kingdoms, turn);
        update_diplomacy_values(ctx, kingdoms, turn);
        check_world_war(ctx, kingdoms, turn);
        check_for_new_kingdoms(ctx, turn, world, kingdoms);
        update_trade(ctx, kingdoms, world, turn);
        process_climate_refugees(ctx, kingdoms, turn, climate_refugee_cooldown);

        // ---------- 3.3 ������Ե�����ÿ��1�£��� current_month == 0�� ----------
        if (current_month == 0) {
            for (auto& k : kingdoms) {
                if (!k.alive) continue;
                // �Ļ�������Ȼ�ݻ����ܽ���/�Ƽ����Ļ���Ǩ����Ӱ�죩
                double culture_change_mod = 1.0 + k.mods.culture_change_mod;
                for (int c = 0; c < CULTURE_DIM; ++c) {
                    k.culture.values[c] += (0.5 - k.culture.values[c]) * 0.01 * culture_change_mod;
                }
                // �˿���Ȼ΢��
                double pop_adjust = 0.005 * (k.politics.stability / 100.0 - 0.5);
                for (auto& s : k.territory.settlements) {
                    s.population += static_cast<int>(s.population * pop_adjust);
                    s.population = std::max(Balance::MIN_SETTLEMENT_POP, s.population);
                }
                // �ȶ��Ȼ�����60��£
                k.politics.stability += (60.0 - k.politics.stability) * 0.005;
            }
            // ��������¼�������������1�����ã���������ۻ���
            global_events_this_year = 0;
            // ===== [����] ���ȫ���¼������������� =====
    		check_global_events(ctx, kingdoms, world, turn);
        }

        // ---------- 3.4 �¼������������������ж��������������� ----------
        // ÿ�غϵݼ��¼������ÿ�غ�=3���£�
        if (months_until_next_event <= 0) {
            // �����µļ����1~12���£�
            months_until_next_event = std::uniform_int_distribution<int>(1, 12)(ctx.global_rng);
            event_this_cycle = false;
        }
        months_until_next_event -= 3;  // ÿ�غϼ���3����

        // ����������ұ�������δ�����¼�ʱ�������¼�
        if (months_until_next_event <= 0 && !event_this_cycle) {
            event_this_cycle = true;
            global_events_this_year++;

            // ȫ�����¼��ж���15%���ʣ��ұ�����¼���������2��
            bool year_has_events = true;
            if (global_events_this_year <= 2 && prob(ctx.global_rng) < 0.15) {
                year_has_events = false;
                std::cout << "[" << format_time(turn) << "] ��һ��ƽ�����£������˳��" << std::endl;
            }

            if (year_has_events) {
                // ����������գ����ھ�ȷ���ڵ��¼���
                std::string event_date = format_time(turn);

                // ���������������¼����ʵ�����
                int season = get_season(current_month);
                double season_mod = 1.0;
                switch (season) {
                    case 0: season_mod = 1.2; break;  // ��
                    case 1: season_mod = 1.5; break;  // ��
                    case 2: season_mod = 1.3; break;  // ��
                    case 3: season_mod = 1.1; break;  // ��
                }

                // ---------- ���������������ɡ������¼�����ԭ run_simulation �е��¼��� ----------
                for (auto& k : kingdoms) {
                    if (!k.alive) continue;
                    if (prob(ctx.global_rng) > 0.3) continue;   // ÿ����Լ30%���ʴ���

                    double roll = prob(ctx.global_rng) * season_mod;

                    // ���ȶ� -> ����/��ս���������ף�
                    if (k.politics.stability < 30.0 && roll < 0.4) {
                        if (season == 0) roll *= 1.3;
                        handle_rebellion(ctx, k, kingdoms, world, turn);  // �ú����ڻ��¼�¼�
                    }
                    // ����ǿ+��ս -> ����/ս�����ļ����ף�
                    else if (k.military.army() > 200 && k.personality.aggression > 0.7 && roll < 0.6) {
                        if (season == 2) roll *= 1.2;
                        // ս�����⽻ϵͳ�Զ��������������¼��ʾ����ѡ��
                        // std::cout << "[" << event_date << "] " << k.name << " ������ս��" << std::endl;
                    }
                    // ��ԣ -> ���÷��٣��������ף�
                    else if (k.economy.gold > 1000 && roll < 0.5) {
                        if (season == 1) roll *= 1.3;
                        k.economy.gold += 50 * (1.0 + 0.2 * (season == 1 ? 1 : 0));
                        std::cout << "[" << event_date << "] " << k.name << " ó�׷��٣��������ӡ�" << std::endl;
                    }
                    // �����¼����＾���յȣ�
                    else if (roll < 0.3) {
                        if (season == 3) {
                            k.population.food += 100;
                            std::cout << "[" << event_date << "] " << k.name << " ���մ���գ����ֳ�ʵ��" << std::endl;
                        } else {
                            for (int c = 0; c < CULTURE_DIM; ++c) {
                                k.culture.values[c] += (0.5 - k.culture.values[c]) * 0.05;
                            }
                            std::cout << "[" << event_date << "] " << k.name << " �Ļ����٣�������ʢ��" << std::endl;
                        }
                    }
                }

                /*// ---------- ȫ�����¼���ÿ��5%���ʣ� ----------
                if (prob(ctx.global_rng) < 0.05) {
                    std::ostringstream oss;
                    oss << "[" << event_date << "] ȫ�����¼�������";
                    if (prob(ctx.global_rng) < 0.3) {
                        // ȫ������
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
                        oss << "ȫ��������Ű���˿������";
                    } else if (prob(ctx.global_rng) < 0.6) {
                        for (auto& k : kingdoms) {
                            if (!k.alive) continue;
                            k.economy.gold *= 1.1;
                        }
                        oss << "ȫ��ó��·�ߴ�ͨ�������Ƹ�������";
                    } else {
                        oss << "������ƽ��ţ���սһ��������";
                        for (auto& k : kingdoms) {
                            if (!k.alive) continue;
                            k.personality.aggression = std::min(1.0, k.personality.aggression + 0.1);
                        }
                    }
                    EventRecord event(turn, event_date, EventType::INTERNATIONAL, -1, oss.str(), true);
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << event_date << "] " << oss.str() << std::endl;
                }*/

                // ---------- �ڹ������¼���ÿ��20%���ʣ� ----------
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
                                              << " ���Ļ�Ӱ�����ڹ� " << dst.name << std::endl;
                                } else {
                                    dst.military.infantry = std::max(0.0, dst.military.infantry - 5.0);
                                    src.military.infantry = std::max(0.0, src.military.infantry - 5.0);
                                    std::cout << "[" << event_date << "] " << src.name
                                              << " �� " << dst.name << " �����߾�Ħ����" << std::endl;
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

        // ---------- 3.5 ÿ20�غ�������� ----------
        if (turn % OUTPUT_CHECKPOINT_INTERVAL == 0) {
            int alive = 0;
            for (const auto& k : kingdoms) if (k.alive) alive++;
            std::cout << "===== �غ� " << turn << " (" << format_time(turn) << ") | �������: "
                      << alive << "/" << kingdoms.size() << " =====" << std::endl;
        }
        if (turn % 5 == 0) {
            std::cout << "\n--- �غ� " << turn << " ����״̬ժҪ ---\n";
            for (const auto& k : kingdoms) {
                if (!k.alive) continue;
                std::cout << k.name << " | �˿�:" << k.total_population() 
                          << " ����:" << k.territory.tiles.size()
                          << " ���:" << (int)k.economy.gold
                          << " ʳ��:" << (int)k.population.food
                          << " ����:" << (int)k.military.army()
                          << " �ȶ�:" << (int)k.politics.stability
                          << " ˰:" << std::fixed << std::setprecision(2) << k.politics.tax_rate << "\n";
            }
            {
                const char* cl = "����";
                if (ctx.climate_epoch == ClimateEpoch::LITTLE_ICE_AGE) cl = "С���� (��ʳ�������)";
                else if (ctx.climate_epoch == ClimateEpoch::GLOBAL_WARMING) cl = "ȫ���ů (��������Ƶ��)";
                std::cout << "  ��ǰ����: " << cl << "\n";
            }
            std::cout << "---\n";
        }

    } // end for turn

    // ---------- 4. ģ�����������ļ� ----------
    std::cout << "\nģ���������ʼ����ļ�...\n";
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
    std::cout << "��������ļ������ɡ�" << std::endl;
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
    // ����ģʽ��������̨ stdout ��������Ϊ output/console.txt
    if (FeatureToggle::DEBUG_MODE == 2) {
        init_console_capture(output_dir + "/console.txt");
    }

    GameContext ctx;
    unsigned int sim_seed = SIMULATION_RANDOM_SEED;
    if (positional.size() > 0) sim_seed = static_cast<unsigned int>(std::stoul(positional[0]));
    ctx.global_rng.seed(sim_seed);
    // �°� Weather-Terrain Ĭ�����Ϊ������ worldmap.bin��Ĭ��ʹ�ø��ļ���
    std::string world_file = "worldmap.bin";
    int max_turns = MAX_TURNS;
    if (positional.size() > 1) max_turns = std::max(1, std::stoi(positional[1]));
    run_simulation(ctx, world_file, output_dir, max_turns);
    return 0;
}
