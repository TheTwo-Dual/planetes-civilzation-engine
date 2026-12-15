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
#include "PopulationSystem.h"

namespace {

constexpr double kLocalOutputPerPop = 1.0;

double preference_value(const Person& person, NeedType type) {
    const auto it = person.preference.find(type);
    return it == person.preference.end() ? 1.0 : it->second;
}

Settlement* find_settlement(Kingdom& kingdom, int settlement_id) {
    if (settlement_id < 0) return nullptr;
    for (Settlement& settlement : kingdom.territory.settlements) {
        if (settlement.id == settlement_id) return &settlement;
    }
    return nullptr;
}

void resolve_local_crises(GameContext& ctx, Kingdom& k, int turn) {
    for (Settlement& s : k.territory.settlements) {
        if (s.local_issues.size() < 3) continue;
        std::ostringstream oss;
        oss << "【抗税暴动】" << s.name
            << " 因逃税、贪污等隐性怨气积累，市民冲击税署，地方秩序失控。";
        EventRecord event(turn, format_time(turn), EventType::POLITICAL, k.id,
                          oss.str(), false, s.pos.x, s.pos.y);
        event.name = s.name + "抗税暴动";
        event.involved_kingdom_ids = {k.id};
        ctx.register_global_event(event);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << event.description << std::endl;
        for (Person& person : ctx.persons) {
            if (!person.is_alive || person.kingdom_id != k.id ||
                person.settlement_id != s.id) continue;
            person.pressure = std::min(100.0, person.pressure + 15.0);
            person.life_events.push_back("第 " + std::to_string(turn) + " 年，" +
                                         s.name + " 爆发抗税暴动。");
        }
        k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 2.0);
        s.local_issues.erase(s.local_issues.begin(), s.local_issues.begin() + 2);
    }
}

void pay_army(GameContext& ctx, Kingdom& k, double payroll, int turn) {
    if (payroll <= 0.0) return;
    std::vector<Commander*> active;
    for (Commander& commander : k.military.commanders) {
        if (commander.active) active.push_back(&commander);
    }
    double available = std::max(0.0, k.economy.treasury - Balance::GOLD_DEBT_FLOOR);
    if (active.empty()) {
        if (available + 1e-9 < payroll) {
            k.military.unpaid_turns++;
        } else {
            k.military.unpaid_turns = std::max(0, k.military.unpaid_turns - 1);
        }
        return;
    }
    double paid = std::min(payroll, available);
    if (paid + 1e-9 < payroll) {
        k.military.unpaid_turns++;
    } else {
        k.military.unpaid_turns = std::max(0, k.military.unpaid_turns - 1);
    }
    if (paid <= 0.0) return;
    k.economy.treasury -= paid;
    double share = paid / static_cast<double>(active.size());
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    for (Commander* commander : active) {
        Person* person = ctx.find_person(commander->person_id);
        if (person == nullptr || !person->is_alive) continue;
        person->private_wealth += share;
        double greed = preference_value(*person, NeedType::WEALTH);
        double corruption_chance =
            std::min(0.45, std::max(0.0, 0.02 + std::max(0.0, greed - 1.0) * 0.12));
        if (roll(ctx.global_rng) >= corruption_chance) continue;
        person->hidden_secrets.push_back(
            "第 " + std::to_string(turn) + " 年，克扣了 30% 的军饷。");
        Settlement* settlement = find_settlement(k, person->settlement_id);
        if (settlement != nullptr) {
            settlement->local_issues.push_back("军饷贪污：" + person->name);
        }
        k.military.corruption_penalty =
            std::min(0.25, k.military.corruption_penalty + 0.06);
        for (Person& soldier : ctx.persons) {
            if (!soldier.is_alive || soldier.kingdom_id != k.id ||
                !soldier.is_commoner || soldier.martial < 50.0) continue;
            soldier.pressure = std::min(100.0, soldier.pressure + 5.0);
        }
    }
}

}  // namespace

void collect_resources(GameContext& ctx, Kingdom& k, WorldData& world, int turn) {
    k.military.corruption_penalty =
        std::max(0.0, k.military.corruption_penalty * 0.7 - 0.002);
    // OS1: 上一回合的地方税款已汇入国库；本回合重新暂存，便于属性反射读取。
    for (Settlement& settlement : k.territory.settlements) {
        settlement.local_treasury = 0.0;
    }
    // 经济系统主入口：先更新缓存加成，再结算收入与支出。
    // 收入侧：
    // - 逐领土格读取 NPP 折算粮食，叠加气候纪元、灾害和领土控制度修正；
    // - 矿产与野生动物提供金币；
    // - 建筑按工人到位比例为食物/金币加成；
    // - OS1: 地方产出进入 NPC 私产，地方税吏再从私产抽取税金；
    // - 城市 local_treasury 汇总后才进入国家 treasury。
    // 支出侧：
    // - 建筑维护由城市产出承担，道路/行政/军饷从国库支出；
    // - 国库允许为负，但不得低于 GOLD_DEBT_FLOOR。
    k.update_cached_effects(ctx);

    WorldQueryAdapter world_q(ctx);

    double base_food = 0.0;
    double base_gold = 0.0;

    for (int idx : k.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        if (x < 0 || x >= WORLD_WIDTH || y < 0 || y >= WORLD_HEIGHT) continue;
        double control = world_q.control_at(x, y);
        if (control <= 0.0) continue;

        double npp = world.get(LAYER_NPP, x, y);
        double climate_mod = 1.0;
        if (ctx.climate_epoch == ClimateEpoch::LITTLE_ICE_AGE) {
            climate_mod *= kBalanceDefinitions.at(BalanceKey::ICE_AGE_NPP_PENALTY);
        } else if (ctx.climate_epoch == ClimateEpoch::GLOBAL_WARMING) {
            double lat = std::abs(static_cast<double>(y) - WORLD_HEIGHT / 2.0) / (WORLD_HEIGHT / 2.0);
            climate_mod *= 1.15 - 0.35 * lat;
        }
        double penalty = 0.0;
        auto it_npp = k.disaster.npp_penalty.find(idx);
        if (it_npp != k.disaster.npp_penalty.end()) {
            penalty += it_npp->second;
        }
        auto it_soil = k.disaster.soil_penalty.find(idx);
        if (it_soil != k.disaster.soil_penalty.end()) {
            penalty += it_soil->second * 0.1;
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

    double building_food = 0.0;
    std::vector<double> settlement_building_food(k.territory.settlements.size(), 0.0);
    std::vector<double> settlement_building_gold(k.territory.settlements.size(), 0.0);
    std::vector<double> settlement_building_maintenance(k.territory.settlements.size(), 0.0);
    auto occupation_factor = [turn](const Settlement& s) {
        if (!s.is_occupied(turn)) return 1.0;
        const double resistance = std::max(0.0, std::min(100.0, s.occupation_resistance));
        return 1.0 - Balance::OCCUPATION_OUTPUT_PENALTY * resistance / 100.0;
    };
    for (size_t si = 0; si < k.territory.settlements.size(); ++si) {
        const Settlement& s = k.territory.settlements[si];
        double required = kBalanceCounts.at(BalanceCountKey::WORKERS_PER_BUILDING);
        for (BuildingType bt : s.buildings) {
            int assigned = s.get_assigned_workers(bt);
            double ratio = std::min(1.0, static_cast<double>(assigned) / required);
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt) {
                    for (const Effect& eff : bd.effects) {
                        if (eff.stat == EffectStat::FOOD) {
                            settlement_building_food[si] += eff.value * ratio;
                        } else if (eff.stat == EffectStat::GOLD) {
                            settlement_building_gold[si] += eff.value * ratio;
                        }
                    }
                    settlement_building_maintenance[si] += bd.maintenance;
                    break;
                }
            }
        }
    }
    for (size_t si = 0; si < k.territory.settlements.size(); ++si) {
        building_food += settlement_building_food[si] *
                         occupation_factor(k.territory.settlements[si]);
    }

    double corruption_factor = 1.0 / (1.0 + static_cast<double>(k.territory.tiles.size()) / 1000.0);
    double stability_tax_factor = 0.5 + (k.politics.stability / 200.0);
    double tax_efficiency = k.mods.tax_mod * corruption_factor * stability_tax_factor;

    if (k.population.literacy > 0.5) {
        double literacy_tax_bonus = std::min(0.3, (k.population.literacy - 0.5) * 0.4);
        tax_efficiency *= (1.0 + literacy_tax_bonus);
    }
    if (k.politics.merchant_power > 60.0) {
        tax_efficiency *= 0.8;
        std::ostringstream oss;
        oss << k.name << " 商人阶级议会拒绝缴纳重税，国库收入锐减。";
        EventRecord event(turn, format_time(turn), EventType::ECONOMIC, k.id, oss.str(), false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }
    if (k.politics.merchant_power > 60.0 && k.politics.tax_rate > 0.35) {
        tax_efficiency *= 0.5;
        std::ostringstream oss;
        oss << k.name << " 商业资本因高税率而外流。";
        EventRecord event(turn, format_time(turn), EventType::ECONOMIC, k.id, oss.str(), false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }

    double occupied_resistance_weight = 0.0;
    double settlement_population_weight = 0.0;
    for (const Settlement& s : k.territory.settlements) {
        const double pop = static_cast<double>(std::max(0, s.population));
        settlement_population_weight += pop;
        if (s.is_occupied(turn)) {
            occupied_resistance_weight +=
                pop * std::max(0.0, std::min(100.0, s.occupation_resistance)) / 100.0;
        }
    }
    if (settlement_population_weight > 1e-9) {
        base_food *= 1.0 - Balance::OCCUPATION_OUTPUT_PENALTY *
                             occupied_resistance_weight / settlement_population_weight;
    }

    double industriousness_factor = 0.8 + k.personality.industriousness * 0.4;
    double total_food = base_food * k.mods.food_mod * industriousness_factor + building_food;
    // CR-8: 春夏青黄不接，秋收暴增，冬季土地封冻。
    total_food *= season_food_multiplier(ctx.current_season);

    double avg_tier = 0.0;
    int settlement_count = 0;
    for (const auto& s : k.territory.settlements) {
        avg_tier += s.tier;
        settlement_count++;
    }
    if (settlement_count > 0) {
        avg_tier /= settlement_count;
        double tier_tax_bonus = std::min(0.2, (avg_tier - 1) * 0.05);
        tax_efficiency *= (1.0 + tier_tax_bonus);
    }
    const double active_tax_rate = k.politics.pending_tax_rate >= 0.0
        ? k.politics.pending_tax_rate : k.politics.tax_rate;
    const double effective_tax_rate =
        std::max(0.0, std::min(0.8, active_tax_rate * tax_efficiency));

    double road_maintenance = 0.0;
    if (FeatureToggle::ROADS) {
        road_maintenance = k.road_tiles.size() * kBalanceDefinitions.at(BalanceKey::ROAD_MAINTENANCE);
    }

    double army_food_cost = k.military.army() * kBalanceDefinitions.at(BalanceKey::ARMY_FOOD_PER_UNIT);
    double army_gold_cost = k.military.army() * kBalanceDefinitions.at(BalanceKey::ARMY_GOLD_PER_UNIT);
    if (k.war.timer > 0) {
        army_food_cost *= kBalanceDefinitions.at(BalanceKey::WAR_ARMY_COST_MULTIPLIER);
        army_gold_cost *= kBalanceDefinitions.at(BalanceKey::WAR_ARMY_COST_MULTIPLIER);
        if (ctx.current_season == Season::WINTER) {
            army_food_cost *= Balance::WINTER_WAR_FOOD_MULT;
        }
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

    const int total_pop = k.total_population();
    const double base_gold_pool = base_gold * k.mods.gold_mod * industriousness_factor;
    std::uniform_real_distribution<double> evasion_roll(0.0, 1.0);
    for (size_t si = 0; si < k.territory.settlements.size(); ++si) {
        Settlement& s = k.territory.settlements[si];
        double local_output = settlement_building_gold[si];
        if (total_pop > 0) {
            local_output += base_gold_pool * static_cast<double>(s.population) / total_pop;
        }
        local_output += static_cast<double>(s.population) * kLocalOutputPerPop;
        double local_maintenance = settlement_building_maintenance[si] * k.mods.maintenance_mod;
        double net_output = std::max(0.0, local_output - local_maintenance);
        net_output *= occupation_factor(s);

        std::vector<Person*> residents;
        double total_weight = 0.0;
        for (Person& p : ctx.persons) {
            if (!p.is_alive || p.kingdom_id != k.id || p.settlement_id != s.id) continue;
            double wealth_pref = preference_value(p, NeedType::WEALTH);
            double weight = 1.0 + std::max(0.0, wealth_pref - 1.0) * 1.5;
            if (!p.is_commoner) weight += 0.5;
            residents.push_back(&p);
            total_weight += weight;
        }

        if (residents.empty()) {
            s.local_treasury += net_output;
        } else if (total_weight > 0.0) {
            for (Person* p : residents) {
                double wealth_pref = preference_value(*p, NeedType::WEALTH);
                double weight = 1.0 + std::max(0.0, wealth_pref - 1.0) * 1.5;
                if (!p->is_commoner) weight += 0.5;
                double share = net_output * weight / total_weight;
                p->private_wealth += share;
                double tax = share * effective_tax_rate;
                if (tax <= 1e-9) continue;
                double evasion_chance = std::min(
                    0.35, std::max(0.0, 0.01 + std::max(0.0, wealth_pref - 1.0) * 0.08 +
                                             (p->is_commoner ? 0.02 : 0.0)));
                if (evasion_roll(ctx.global_rng) < evasion_chance) {
                    p->hidden_secrets.push_back(
                        "第 " + std::to_string(turn) +
                        " 年，向王室隐瞒了十车货物的税款。");
                    s.local_issues.push_back("逃税：" + p->name + " 隐瞒税款");
                } else {
                    double paid_tax = std::min(tax, p->private_wealth);
                    p->private_wealth -= paid_tax;
                    s.local_treasury += paid_tax;
                }
            }
        }
    }

    resolve_local_crises(ctx, k, turn);

    double local_tax_total = 0.0;
    for (Settlement& s : k.territory.settlements) {
        if (s.warlord_controlled) {
            // 军阀截留地方税款，只把一小部分用于本城驻军。
            s.garrison += s.local_treasury * 0.01;
            continue;
        }
        local_tax_total += s.local_treasury;
    }
    k.economy.treasury += local_tax_total;
    pay_army(ctx, k, army_gold_cost, turn);
    resolve_local_crises(ctx, k, turn);

    double admin_cost = static_cast<double>(k.territory.tiles.size()) * kBalanceDefinitions.at(BalanceKey::ADMIN_COST_PER_TILE);
    k.economy.treasury -= admin_cost;

    double avg_dist = 0.0;
    double total_dist = 0.0;
    int tile_count = 0;
    for (int idx : k.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        double dist_to_supply = get_nearest_supply_station_distance(k, x, y);
        double dist;
        if (dist_to_supply >= 0) {
            dist = dist_to_supply;
        } else {
            Position capital_pos = k.get_capital_position();
            if (capital_pos.x == -1) continue;
            dist = std::sqrt((x - capital_pos.x)*(x - capital_pos.x) + (y - capital_pos.y)*(y - capital_pos.y));
        }
        total_dist += dist;
        tile_count++;
    }
    if (tile_count > 0) avg_dist = total_dist / tile_count;

    double extra_food_cost = 0.0;
    double extra_gold_cost = 0.0;
    if (avg_dist > 0) {
        extra_food_cost = k.military.army() * kBalanceDefinitions.at(BalanceKey::ARMY_EXTRA_FOOD_COST_PER_DIST) * avg_dist;
        extra_gold_cost = k.military.army() * kBalanceDefinitions.at(BalanceKey::ARMY_EXTRA_GOLD_COST_PER_DIST) * avg_dist;
        if (ctx.current_season == Season::WINTER &&
            k.war.timer > 0) {
            extra_food_cost *= Balance::WINTER_WAR_FOOD_MULT;
        }
    }

    double population_food_consumption = total_pop * 0.15;
    double king_squander = k.personality.greed * 0.1 * total_pop;
    king_squander = std::min(king_squander, k.economy.treasury * 0.1);
    double corruption_cost = static_cast<double>(k.territory.tiles.size()) * 0.05;
    corruption_cost = std::min(corruption_cost, k.economy.treasury * 0.15);

    constexpr double FOOD_SPOILAGE_THRESHOLD = 5000.0;
    constexpr double FOOD_SPOILAGE_RATE = 0.05;
    double food_spoilage = 0.0;
    if (k.population.food > FOOD_SPOILAGE_THRESHOLD) {
        double excess = k.population.food - FOOD_SPOILAGE_THRESHOLD;
        food_spoilage = excess * FOOD_SPOILAGE_RATE;
    }

    if (k.politics.stability < 30.0 && k.politics.tax_rate > 0.15) {
        double tax_reduction = std::min(0.02, (30.0 - k.politics.stability) / 100.0 * 0.05);
        k.politics.tax_rate = std::max(0.05, k.politics.tax_rate - tax_reduction);
        k.politics.stability = std::min(MAX_STABILITY, k.politics.stability + 8.0);
        k.population.food += 80.0;
        if (tax_reduction > 0.005) {
            std::ostringstream oss;
            oss << k.name << " 因稳定度过低自动减税至 " << std::fixed << std::setprecision(2) << k.politics.tax_rate
                << "，并发放赈灾粮。";
            EventRecord event(turn, format_time(turn), EventType::ECONOMIC, k.id, oss.str(), false);
            ctx.globalEventLog.push_back(event);
            std::cout << "[" << turn << "] " << oss.str() << std::endl;
        }
    }

    k.population.food += total_food - extra_food_cost - population_food_consumption - food_spoilage;
    k.economy.treasury -= extra_gold_cost + road_maintenance + king_squander + corruption_cost;

    if (k.population.food > MAX_FOOD) k.population.food = MAX_FOOD;
    if (k.population.food < 0.0) k.population.food = 0.0;
    if (k.economy.treasury > MAX_GOLD) k.economy.treasury = MAX_GOLD;
    if (k.economy.treasury < Balance::GOLD_DEBT_FLOOR) k.economy.treasury = Balance::GOLD_DEBT_FLOOR;

    constexpr double SURPLUS_THRESHOLD = 90000.0;
    constexpr double DECAY_RATE = 0.05;
    if (k.population.food > SURPLUS_THRESHOLD) {
        double excess = k.population.food - SURPLUS_THRESHOLD;
        k.population.food -= excess * DECAY_RATE;
    }
    if (k.economy.treasury > SURPLUS_THRESHOLD) {
        double excess = k.economy.treasury - SURPLUS_THRESHOLD;
        k.economy.treasury -= excess * DECAY_RATE;
    }

    if (k.population.food > MAX_FOOD) k.population.food = MAX_FOOD;
    if (k.population.food < 0.0) k.population.food = 0.0;
    if (k.economy.treasury > MAX_GOLD) k.economy.treasury = MAX_GOLD;
    if (k.economy.treasury < Balance::GOLD_DEBT_FLOOR) k.economy.treasury = Balance::GOLD_DEBT_FLOOR;

    if (k.economy.treasury < 0.0) {
        k.military.infantry *= Balance::DESERTION_RATE;
        k.military.cavalry *= Balance::DESERTION_RATE;
        k.military.archers *= Balance::DESERTION_RATE;
        k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 2.0);
        std::ostringstream oss;
        oss << k.name << " 因拖欠军饷，前线士兵大量逃亡，国内暗流涌动！";
        EventRecord event(turn, format_time(turn), EventType::ECONOMIC, k.id, oss.str(), false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }

    if (k.economy.treasury <= -2000.0) {
        GameContext::InternalEvent ev;
        ev.type = InternalEventType::REBELLION;
        ev.kingdom_id = k.id;
        ev.target_id = -1;
        ev.value = 0.0;
        ev.turn = turn;
        ev.sub_type = 0;
        ctx.eventQueue.push(ev);
    }

    if (k.economy.treasury > Balance::FESTIVAL_GOLD_TRIGGER && k.politics.stability < 70.0) {
        k.economy.treasury -= Balance::FESTIVAL_GOLD_COST;
        k.politics.stability = std::min(MAX_STABILITY, k.politics.stability + 15.0);
        std::ostringstream oss;
        oss << k.name << " 国王下令举办盛大庆典，普天同庆，民心大悦。";
        EventRecord event(turn, format_time(turn), EventType::SOCIAL, k.id, oss.str(), false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }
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

        if (has_mine && world.get(LAYER_MINERAL, x, y) > 0.0) {
            if (prob(ctx.global_rng) < kBalanceDefinitions.at(BalanceKey::MINERAL_DEPLETE_PROB)) {
                world.set(LAYER_MINERAL, x, y, 0.0);
            }
        }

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
    if (k.territory.settlements.empty()) return;
    double pop = static_cast<double>(k.total_population());
    double max_army = pop * ARMY_POP_RATIO_LIMIT + ARMY_BASE_LIMIT;
    if (k.military.army() >= max_army) return;

    double shortage = (max_army - k.military.army()) / max_army;
    AIDecision::Assessment ai = AIDecision::assess(ctx, k);
    double willingness = AIDecision::mobilization_ratio(ai, k) * shortage;
    if (willingness <= 0.0) return;

    // OS3: 征兵必须落到具体城市；优先人口多、驻军压力小的城市。
    Settlement* recruit_city = nullptr;
    double best_score = -1.0;
    for (Settlement& settlement : k.territory.settlements) {
        if (settlement.population <= kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP)) continue;
        double score = static_cast<double>(settlement.population);
        if (settlement.is_capital) score *= 1.1;
        score -= settlement.garrison * 0.25;
        if (score > best_score) {
            best_score = score;
            recruit_city = &settlement;
        }
    }
    if (recruit_city == nullptr) return;

    double base_recruit = std::max(1.0, pop * 0.02);
    double max_recruitable = std::min(max_army - k.military.army(), base_recruit);
    const int min_pop = kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP);
    double city_capacity = std::max(1.0, (recruit_city->population - min_pop) * 0.15);
    double garrison_capacity = std::max(
        1.0, recruit_city->population * kBalanceDefinitions.at(BalanceKey::GARRISON_MAX_RATIO) -
                 recruit_city->garrison);
    max_recruitable = std::min(max_recruitable, std::min(city_capacity, garrison_capacity));

    double gold_cost_multiplier = 1.0 - (k.personality.greed * 0.5);
    double gold_limit = (k.economy.treasury * gold_cost_multiplier) / 2.0;
    double possible = std::min(max_recruitable, std::max(1.0, gold_limit));
    if (possible < 1.0) return;

    double recruited = possible * willingness;
    recruited = std::max(1.0, std::min(recruited, possible));
    int count = static_cast<int>(std::floor(recruited));
    if (count <= 0) count = 1;

    bool want_cav = (k.personality.aggression > 0.6) || (k.economy.treasury > 2000.0);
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
    while ((cav > 0 || arc > 0) && gold_needed(inf, cav, arc) > k.economy.treasury) {
        if (cav > 0) {
            --cav;
            ++inf;
        } else if (arc > 0) {
            --arc;
            ++inf;
        }
    }
    while (inf > 0 && gold_needed(inf, cav, arc) > k.economy.treasury) {
        --inf;
    }
    int total = inf + cav + arc;
    if (total <= 0) return;
    double gold_cost = gold_needed(inf, cav, arc);
    k.economy.treasury -= gold_cost;

    const int old_city_pop = recruit_city->population;
    recruit_city->population = std::max(min_pop, recruit_city->population - total);
    recruit_city->garrison += total;
    recruit_city->update_total_workers();
    const int drained = old_city_pop - recruit_city->population;
    if (drained > 0 && (drained * 5 >= old_city_pop || recruit_city->population <= min_pop + 5)) {
        if (recruit_city->local_issues.size() < 8) {
            recruit_city->local_issues.push_back(
                "反战情绪：" + recruit_city->name + " 被抽丁 " + std::to_string(drained) + " 人");
        }
        recruit_city->happiness = std::max(0.0, recruit_city->happiness - 8.0);
        for (Person& person : ctx.persons) {
            if (!person.is_alive || person.kingdom_id != k.id ||
                person.settlement_id != recruit_city->id) continue;
            person.pressure = std::min(100.0, person.pressure + 6.0);
        }
    }

    k.military.infantry += inf;
    k.military.cavalry += cav;
    k.military.archers += arc;
    sync_military_from_garrisons(ctx, k);

    k.military.infantry = std::max(0.0, k.military.infantry);
    k.military.cavalry = std::max(0.0, k.military.cavalry);
    k.military.archers = std::max(0.0, k.military.archers);
    k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - kBalanceDefinitions.at(BalanceKey::RECRUIT_STABILITY_PENALTY));
}

void update_cooldowns(Kingdom& k) {
    if (k.war.peace_timer > 0) k.war.peace_timer--;
}
