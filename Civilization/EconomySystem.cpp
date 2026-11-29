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
#include "contracts/BalanceTable.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "EconomySystem.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "Common.h"
#include "AIDecision.h"
#include "RoadSystem.h"
#include "DataRegistry.h"
#include "contracts/ContractAdapters.h"

void collect_resources(GameContext& ctx, Kingdom& k, WorldData& world, int turn) {
    k.update_cached_effects(ctx);

    WorldQueryAdapter world_q(ctx);

    double base_food = 0.0;
    double base_gold = 0.0;

    // �������������
    for (int idx : k.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        if (x < 0 || x >= WORLD_WIDTH || y < 0 || y >= WORLD_HEIGHT) continue;
        double control = world_q.control_at(x, y);
        if (control <= 0.0) continue;

        double npp = world.get(LAYER_NPP, x, y);
        // �����Ԫ����ʳ������������С����ȫ�����������ЧӦ��γ����������γ�ȼ���
        double climate_mod = 1.0;
        if (ctx.climate_epoch == ClimateEpoch::LITTLE_ICE_AGE) {
            climate_mod *= kBalanceDefinitions.at(BalanceKey::ICE_AGE_NPP_PENALTY);
        } else if (ctx.climate_epoch == ClimateEpoch::GLOBAL_WARMING) {
            double lat = std::abs(static_cast<double>(y) - WORLD_HEIGHT / 2.0) / (WORLD_HEIGHT / 2.0);
            climate_mod *= 1.15 - 0.35 * lat;
        }
        // Ӧ���ֺ��ͷ�
        double penalty = 0.0;
        auto it_npp = k.disaster.npp_penalty.find(idx);
        if (it_npp != k.disaster.npp_penalty.end()) {
            penalty += it_npp->second;
        }
        auto it_soil = k.disaster.soil_penalty.find(idx);
        if (it_soil != k.disaster.soil_penalty.end()) {
            // ������������Ҳ��Ӱ��NPP����������򵥽������ͷ��۰�ӵ�npp�ͷ���
            penalty += it_soil->second * 0.1; // 0.1Ϊת��ϵ��
        }
        penalty = std::min(1.0, penalty);
        double effective_npp = npp * (1.0 - penalty) * climate_mod;
        base_food += effective_npp * kBalanceDefinitions.at(BalanceKey::NPP_TO_FOOD_FACTOR) * control;

        int mineral = static_cast<int>(world.get(LAYER_MINERAL, x, y));
        if (mineral > 0) {
            switch (mineral) {
            case 1:
                base_gold += 3.0 * control;
                break;
            case 2:
                base_gold += 8.0 * control;
                break;
            case 3:
                base_gold += 5.0 * control;
                break;
            case 4:
                base_gold += 4.0 * control;
                break;
            default:
                base_gold += 2.0 * control;
            }
        }

        int wildlife = static_cast<int>(world.get(LAYER_WILDLIFE, x, y));
        base_gold += wildlife * kBalanceDefinitions.at(BalanceKey::HUNTING_GOLD_FACTOR) * control;
    }

    // ����ֱ�Ӳ������ܹ��˷���Ӱ�죩
    double building_food = 0.0;
    double building_gold = 0.0;
    for (const auto& s : k.territory.settlements) {
        double required = kBalanceCounts.at(BalanceCountKey::WORKERS_PER_BUILDING);
        for (BuildingType bt : s.buildings) {
            int assigned = s.get_assigned_workers(bt);
            double ratio = std::min(1.0, static_cast<double>(assigned) / required);
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt) {
                    for (const Effect& eff : bd.effects) {
                        if (eff.stat == EffectStat::FOOD) building_food += eff.value * ratio;
                        else if (eff.stat == EffectStat::GOLD) building_gold += eff.value * ratio;
                    }
                    break;
                }
            }
        }
    }

    // ˰�գ������������Ӻ��ȶ������ӣ�
    double corruption_factor = 1.0 / (1.0 + static_cast<double>(k.territory.tiles.size()) / 1000.0);
    double stability_tax_factor = 0.5 + (k.politics.stability / 200.0);
    double tax_income = k.total_population() * k.politics.tax_rate * k.mods.tax_mod 
                        * corruption_factor * stability_tax_factor;

    // S1: 识字率反哺经济 - 提高商人阶级的税收管理效率
    if (k.population.literacy > 0.5) {
        double literacy_tax_bonus = std::min(0.3, (k.population.literacy - 0.5) * 0.4);
        tax_income *= (1.0 + literacy_tax_bonus);
    }
    if (k.politics.merchant_power > 60.0) {
        tax_income *= (1.0 - 0.2);
        std::ostringstream oss;
        oss << k.name << " ���˽׼����ܾ�������˰���������������";
        EventRecord event(turn, format_time(turn), EventType::ECONOMIC, k.id, oss.str(), false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }
    // Q1: merchant strike
    if (k.politics.merchant_power > 60.0 && k.politics.tax_rate > 0.35) {
        tax_income *= 0.5;
        std::ostringstream oss;
        oss << k.name << " 商业资本因高税率而外流。";
        EventRecord event(turn, format_time(turn), EventType::ECONOMIC, k.id, oss.str(), false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }

    // ����Դ��Ӧ��������
    double industriousness_factor = 0.8 + k.personality.industriousness * 0.4;
    double total_food = base_food * k.mods.food_mod * industriousness_factor + building_food;
    double total_gold = base_gold * k.mods.gold_mod * industriousness_factor + building_gold + tax_income;

    // S1: 城市化奖励 - 高等级聚落提升商业税收效率
    double avg_tier = 0.0;
    int settlement_count = 0;
    for (const auto& s : k.territory.settlements) {
        avg_tier += s.tier;
        settlement_count++;
    }
    if (settlement_count > 0) {
        avg_tier /= settlement_count;
        // 等级加成：平均等级每高1级，税收+5%，上限20%
        double tier_tax_bonus = std::min(0.2, (avg_tier - 1) * 0.05);
        total_gold *= (1.0 + tier_tax_bonus);
    }

    // ---------- ά���� ----------
    double building_maintenance = 0.0;
    for (const auto& s : k.territory.settlements) {
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt) {
                    building_maintenance += bd.maintenance;
                    break;
                }
            }
        }
    }
    building_maintenance *= k.mods.maintenance_mod;
    
    double road_maintenance = 0.0;
    if (FeatureToggle::ROADS) {
        road_maintenance = k.road_tiles.size() * kBalanceDefinitions.at(BalanceKey::ROAD_MAINTENANCE);
    }
    
    double army_food_cost = k.military.army() * kBalanceDefinitions.at(BalanceKey::ARMY_FOOD_PER_UNIT);
    double army_gold_cost = k.military.army() * kBalanceDefinitions.at(BalanceKey::ARMY_GOLD_PER_UNIT);
    if (k.war.timer > 0) {
        army_food_cost *= kBalanceDefinitions.at(BalanceKey::WAR_ARMY_COST_MULTIPLIER);
        army_gold_cost *= kBalanceDefinitions.at(BalanceKey::WAR_ARMY_COST_MULTIPLIER);
        // Q1: noble inefficiency
        if (k.politics.noble_power > 60.0) {
            army_food_cost *= 1.2;
            army_gold_cost *= 1.2;
            std::ostringstream oss;
            oss << k.name << " 行政效率下降，军队维护成本上升。";
            EventRecord event(turn, format_time(turn), EventType::ECONOMIC, k.id, oss.str(), false);
            ctx.globalEventLog.push_back(event);
            std::cout << "[" << turn << "] " << oss.str() << std::endl;
        }
    }
    k.population.food -= army_food_cost;
    k.economy.gold -= army_gold_cost;
    double admin_cost = static_cast<double>(k.territory.tiles.size()) * kBalanceDefinitions.at(BalanceKey::ADMIN_COST_PER_TILE);
    k.economy.gold -= admin_cost;
    if (k.economy.gold < Balance::GOLD_DEBT_FLOOR) k.economy.gold = Balance::GOLD_DEBT_FLOOR;

    // ===== Զ�����ģ���������Ĳ���վ���׶��� =====
    // ����ƽ���������������վ/�׶��ľ���
    double avg_dist = 0.0;
    double total_dist = 0.0;
    int tile_count = 0;
    for (int idx : k.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        // ��ȡ���������վ�ľ��룬���޲���վ�򷵻� -1
        double dist_to_supply = get_nearest_supply_station_distance(k, x, y);
        double dist;
        if (dist_to_supply >= 0) {
            dist = dist_to_supply;  // ʹ�ò���վ����
        } else {
            // �˻ص��׶�����
            Position capital_pos = k.get_capital_position();
            if (capital_pos.x == -1) continue;
            dist = std::sqrt((x - capital_pos.x)*(x - capital_pos.x) + (y - capital_pos.y)*(y - capital_pos.y));
        }
        total_dist += dist;
        tile_count++;
    }
    if (tile_count > 0) {
        avg_dist = total_dist / tile_count;
    }

    // �������ά���Ѻ�Զ������
    double extra_food_cost = 0.0;
    double extra_gold_cost = 0.0;
    if (avg_dist > 0) {
        extra_food_cost = k.military.army() * kBalanceDefinitions.at(BalanceKey::ARMY_EXTRA_FOOD_COST_PER_DIST) * avg_dist;
        extra_gold_cost = k.military.army() * kBalanceDefinitions.at(BalanceKey::ARMY_EXTRA_GOLD_COST_PER_DIST) * avg_dist;
    }

    // ===== [����] �˿ڻ���ʳ������ =====
    // ÿ������ÿ�غ����� 0.3 ʳ�ά�ֻ������棩
    int total_pop = k.total_population();
    double population_food_consumption = total_pop * 0.15;

    // ===== [����] �����ӻ�������̰���ȣ� =====
    // ̰����Խ�ߣ����Ľ��Խ��
    double king_squander = k.personality.greed * 0.1 * total_pop;
    // ���ǲ��ܳ����ܽ�ҵ� 10%
    king_squander = std::min(king_squander, k.economy.gold * 0.1);

    // ===== [����] ���Ÿ��ܣ�����������С�� =====
    // ����Խ�󣬹�����ϵԽӷ�ף�����Խ����
    double corruption_cost = static_cast<double>(k.territory.tiles.size()) * 0.05;
    // �����ܳ����ܽ�ҵ� 15%
    corruption_cost = std::min(corruption_cost, k.economy.gold * 0.15);

    // ===== [����] ʳ�︯����� =====
    // ʳ�ﳬ�� 5000 �󣬳�������ÿ�غ�˥�� 5%
    constexpr double FOOD_SPOILAGE_THRESHOLD = 5000.0;
    constexpr double FOOD_SPOILAGE_RATE = 0.05;
    double food_spoilage = 0.0;
    if (k.population.food > FOOD_SPOILAGE_THRESHOLD) {
        double excess = k.population.food - FOOD_SPOILAGE_THRESHOLD;
        food_spoilage = excess * FOOD_SPOILAGE_RATE;
    }

    // ===== [����] ��˰�¼�������ȶ��ȹ��ͻ������ң� =====
    // ���ȶ��� < 30 ��˰�� > 0.15 ʱ���Զ���˰��ģ��ũ�񷴿���
    if (k.politics.stability < 30.0 && k.politics.tax_rate > 0.15) {
        double tax_reduction = std::min(0.02, (30.0 - k.politics.stability) / 100.0 * 0.05);
        k.politics.tax_rate = std::max(0.05, k.politics.tax_rate - tax_reduction);
        k.politics.stability = std::min(MAX_STABILITY, k.politics.stability + 8.0);
        k.population.food += 80.0;
        if (tax_reduction > 0.005) {
            std::ostringstream oss;
            oss << k.name << " ���ȶ��ȹ����Զ���˰�� " << std::fixed << std::setprecision(2) << k.politics.tax_rate
                << "����������������";
            EventRecord event(turn, format_time(turn), EventType::ECONOMIC, k.id, oss.str(), false);
            ctx.globalEventLog.push_back(event);
            std::cout << "[" << turn << "] " << oss.str() << std::endl;
        }
    }

    // ---------- Ӧ��������������� ----------
    k.population.food += total_food - extra_food_cost - population_food_consumption - food_spoilage;
    k.economy.gold += total_gold - extra_gold_cost - building_maintenance - road_maintenance - king_squander - corruption_cost;

    // ---------- ��Դ���޽ض� ----------
    if (k.population.food > MAX_FOOD) k.population.food = MAX_FOOD;
    if (k.population.food < 0.0) k.population.food = 0.0;
    if (k.economy.gold > MAX_GOLD) k.economy.gold = MAX_GOLD;
    if (k.economy.gold < Balance::GOLD_DEBT_FLOOR) k.economy.gold = Balance::GOLD_DEBT_FLOOR;

    // ---------- ��Դ�����ģ�����ԭ�е����˥���� ----------
    constexpr double SURPLUS_THRESHOLD = 90000.0;
    constexpr double DECAY_RATE = 0.05;
    if (k.population.food > SURPLUS_THRESHOLD) {
        double excess = k.population.food - SURPLUS_THRESHOLD;
        k.population.food -= excess * DECAY_RATE;
    }
    if (k.economy.gold > SURPLUS_THRESHOLD) {
        double excess = k.economy.gold - SURPLUS_THRESHOLD;
        k.economy.gold -= excess * DECAY_RATE;
    }

    // �ٴνض�
    if (k.population.food > MAX_FOOD) k.population.food = MAX_FOOD;
    if (k.population.food < 0.0) k.population.food = 0.0;
    if (k.economy.gold > MAX_GOLD) k.economy.gold = MAX_GOLD;
    if (k.economy.gold < Balance::GOLD_DEBT_FLOOR) k.economy.gold = Balance::GOLD_DEBT_FLOOR;

    if (k.economy.gold < 0.0) {
        k.military.infantry *= Balance::DESERTION_RATE;
        k.military.cavalry *= Balance::DESERTION_RATE;
        k.military.archers *= Balance::DESERTION_RATE;
        k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 2.0);
        std::ostringstream oss;
        oss << k.name << " ����Ƿ���ã�ǰ��ʿ���������������ڰ���ӿ����";
        EventRecord event(turn, format_time(turn), EventType::ECONOMIC, k.id, oss.str(), false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }

    if (k.economy.gold <= -2000.0) {
        GameContext::InternalEvent ev;
        ev.type = InternalEventType::REBELLION;
        ev.kingdom_id = k.id;
        ev.target_id = -1;
        ev.value = 0.0;
        ev.turn = turn;
        ev.sub_type = 0;
        ctx.eventQueue.push(ev);
    }

    if (k.economy.gold > Balance::FESTIVAL_GOLD_TRIGGER && k.politics.stability < 70.0) {
        k.economy.gold -= Balance::FESTIVAL_GOLD_COST;
        k.politics.stability = std::min(MAX_STABILITY, k.politics.stability + 15.0);
        std::ostringstream oss;
        oss << k.name << " ��������ٰ�ʢ����䣬����ͬ�죬���Ĵ��á�";
        EventRecord event(turn, format_time(turn), EventType::SOCIAL, k.id, oss.str(), false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }
    // ��Դ�˻�
    if (FeatureToggle::RESOURCE_DEGRADATION) {
        apply_resource_degradation(ctx, k, world, turn);
    }
}
void apply_resource_degradation(GameContext& ctx, Kingdom& k, WorldData& world, int turn) {
    std::uniform_real_distribution<double> prob(0.0, 1.0);

    for (auto& s : k.territory.settlements) {
        int x = s.pos.x;
        int y = s.pos.y;
        if (x < 0 || x >= WORLD_WIDTH || y < 0 || y >= WORLD_HEIGHT) continue;

        int farm_count = 0;
        bool has_mine = false;
        bool has_shipyard = false;
        bool has_fortress = false;
        for (BuildingType bt : s.buildings) {
            if (bt == BuildingType::FARM) farm_count++;
            if (bt == BuildingType::MINE) has_mine = true;
            if (bt == BuildingType::SHIPYARD) has_shipyard = true;
            if (bt == BuildingType::FORTRESS) has_fortress = true;
        }

        // �����˻�/�ָ�
        if (farm_count > 3 && world.get(LAYER_SOIL_FERT, x, y) > 0.0) {
            double degrade_prob = kBalanceDefinitions.at(BalanceKey::SOIL_DEGRADE_PROB) + k.mods.soil_degrade_mod;
            degrade_prob = std::max(0.0, std::min(1.0, degrade_prob));
            if (prob(ctx.global_rng) < degrade_prob) {
                double fert = world.get(LAYER_SOIL_FERT, x, y);
                fert = std::max(0.0, fert - 1.0);
                world.set(LAYER_SOIL_FERT, x, y, fert);
            }
        } else if (farm_count == 0 && world.get(LAYER_SOIL_FERT, x, y) < 5.0) {
            if ((turn % kBalanceCounts.at(BalanceCountKey::SOIL_RECOVER_INTERVAL)) == 0) {
                double fert = world.get(LAYER_SOIL_FERT, x, y);
                fert = std::min(5.0, fert + 1.0);
                world.set(LAYER_SOIL_FERT, x, y, fert);
            }
        }

        // ����ݽ�
        if (has_mine && world.get(LAYER_MINERAL, x, y) > 0.0) {
            if (prob(ctx.global_rng) < kBalanceDefinitions.at(BalanceKey::MINERAL_DEPLETE_PROB)) {
                world.set(LAYER_MINERAL, x, y, 0.0);
            }
        }

        // ɭ�ֿ���
        if (has_shipyard || has_fortress) {
            const int dx[4] = {1, -1, 0, 0};
            const int dy[4] = {0, 0, 1, -1};
            for (int d = 0; d < 4; ++d) {
                int nx = x + dx[d];
                int ny = y + dy[d];
                if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
                int veg = static_cast<int>(world.get(LAYER_VEGETATION, nx, ny));
                if (veg == static_cast<int>(VegetationClass::FOREST) ||
                        veg == static_cast<int>(VegetationClass::RAINFOREST) ||
                        veg == static_cast<int>(VegetationClass::BOREAL)) {
                    if (prob(ctx.global_rng) < kBalanceDefinitions.at(BalanceKey::FOREST_DEGRADE_PROB)) {
                        if (veg == static_cast<int>(VegetationClass::RAINFOREST)) {
                            world.set(LAYER_VEGETATION, nx, ny, static_cast<double>(VegetationClass::FOREST));
                        } else {
                            world.set(LAYER_VEGETATION, nx, ny, static_cast<double>(VegetationClass::GRASS));
                        }
                    }
                }
            }
        }
    }
}
void recruit_army(GameContext& ctx, Kingdom& k, int turn) {
    double pop = static_cast<double>(k.total_population());
    double max_army = pop * ARMY_POP_RATIO_LIMIT + ARMY_BASE_LIMIT;
    if (k.military.army() >= max_army) return;

    double shortage = (max_army - k.military.army()) / max_army;
    AIDecision::Assessment ai = AIDecision::assess(ctx, k);
    double willingness = AIDecision::mobilization_ratio(ai, k) * shortage;
    if (willingness <= 0.0) return;

    double base_recruit = std::max(1.0, pop * 0.02);
    double max_recruitable = std::min(max_army - k.military.army(), base_recruit);

    double gold_cost_multiplier = 1.0 - (k.personality.greed * 0.5);
    double gold_limit = (k.economy.gold * gold_cost_multiplier) / 2.0;
    double possible = std::min(max_recruitable, std::max(1.0, gold_limit));
    if (possible < 1.0) return;

    double recruited = possible * willingness;
    recruited = std::max(1.0, std::min(recruited, possible));
    int count = static_cast<int>(std::floor(recruited));
    if (count <= 0) count = 1;

    bool want_cav = (k.personality.aggression > 0.6) || (k.economy.gold > 2000.0);
    bool want_arc = ai.at_war || (ai.threat > 0.5);
    int w_inf = 6;
    int w_cav = 2;
    int w_arc = 2;
    if (want_cav && want_arc) {
        w_inf = 4; w_cav = 4; w_arc = 2;
    } else if (want_cav) {
        w_inf = 4; w_cav = 4; w_arc = 2;
    } else if (want_arc) {
        w_inf = 5; w_cav = 1; w_arc = 4;
    } else {
        w_inf = 8; w_cav = 1; w_arc = 1;
    }
    int w_sum = w_inf + w_cav + w_arc;
    int inf = (count * w_inf) / w_sum;
    int cav = (count * w_cav) / w_sum;
    int arc = count - inf - cav;
    if (arc < 0) arc = 0;

    double cost_inf = kBalanceDefinitions.at(BalanceKey::COST_INFANTRY);
    double cost_cav = kBalanceDefinitions.at(BalanceKey::COST_CAVALRY);
    double cost_arc = kBalanceDefinitions.at(BalanceKey::COST_ARCHERS);
    auto gold_needed = [&](int i, int c, int a) {
        return i * cost_inf + c * cost_cav + a * cost_arc;
    };
    while ((cav > 0 || arc > 0) && gold_needed(inf, cav, arc) > k.economy.gold) {
        if (cav > 0) {
            --cav;
            ++inf;
        } else if (arc > 0) {
            --arc;
            ++inf;
        }
    }
    while (inf > 0 && gold_needed(inf, cav, arc) > k.economy.gold) {
        --inf;
    }
    int total = inf + cav + arc;
    if (total <= 0) return;
    double gold_cost = gold_needed(inf, cav, arc);
    k.economy.gold -= gold_cost;
    k.military.infantry += inf;
    k.military.cavalry += cav;
    k.military.archers += arc;

    int total_pop = k.total_population();
    if (total_pop > 0 && !k.territory.settlements.empty()) {
        double ratio = std::min(0.1, static_cast<double>(total) / total_pop);
        for (auto& s : k.territory.settlements) {
            int loss = static_cast<int>(std::llround(s.population * ratio));
            s.population = std::max(kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP), s.population - loss);
        }
    }

    k.military.infantry = std::max(0.0, k.military.infantry);
    k.military.cavalry = std::max(0.0, k.military.cavalry);
    k.military.archers = std::max(0.0, k.military.archers);
    k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - kBalanceDefinitions.at(BalanceKey::RECRUIT_STABILITY_PENALTY));
}

void update_cooldowns(Kingdom& k) {
    if (k.war.peace_timer > 0) k.war.peace_timer--;
    // ս��������ս��ϵͳ���ӣ��˴����ظ�
}
