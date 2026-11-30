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
#include "PopulationSystem.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "Common.h"
#include "DataRegistry.h"
#include "EventSystem.h"

void update_sanitation(Kingdom& k) {
    double score = 100.0;
    for (const auto& s : k.territory.settlements) {
        if (s.population > 500) {
            score -= (s.population - 500) / 20.0;
        }
        for (BuildingType bt : s.buildings) {
            if (bt == BuildingType::AQUEDUCT)   score += 20.0;
            if (bt == BuildingType::BATHHOUSE)  score += 15.0;
            if (bt == BuildingType::HOSPITAL)   score += 20.0;
        }
    }
    for (TechID tid : k.tech.owned) {
        if (tid == TechID::PUBLIC_SANITATION) score += 15.0;
        if (tid == TechID::EPIDEMIOLOGY)      score += 15.0;
    }
    // S1: 城市化惩罚 - 高等级聚落增加卫生挑战
    int max_tier = 1;
    for (const auto& s : k.territory.settlements) {
        max_tier = std::max(max_tier, s.tier);
    }
    if (max_tier > 1) {
        // 每高一个等级，卫生评分额外 -5
        score -= (max_tier - 1) * 5.0;
    }
    k.population.sanitation = std::max(0.0, std::min(100.0, score));
}

void update_literacy(GameContext& ctx, Kingdom& k) {
    // 计算平均识字率：基于所有定居点的加权平均（人口加权）
    double total_lit = 0.0;
    int total_pop = 0;
    for (const auto& s : k.territory.settlements) {
        // 基础识字率随定居点升级略有提升
        double base_lit = 0.05 + (s.tier - 1) * 0.02; // tier 1: 5%, tier 2: 7%, tier 3: 9%, tier 4: 11%
        // 教育建筑加成
        double edu_bonus = 0.0;
        for (BuildingType bt : s.buildings) {
            if (bt == BuildingType::ACADEMY)        edu_bonus += 0.05;
            if (bt == BuildingType::LIBRARY)        edu_bonus += 0.08;
            if (bt == BuildingType::UNIVERSITY)     edu_bonus += 0.12;
        }
        // 科技加成
        for (TechID tid : k.tech.owned) {
            if (tid == TechID::WRITING)             edu_bonus += 0.03;
            if (tid == TechID::PHILOSOPHY)          edu_bonus += 0.02;
            if (tid == TechID::LOGIC)               edu_bonus += 0.01;
            if (tid == TechID::EDUCATION)           edu_bonus += 0.03;
        }
        // 政体加成/压制
        if (k.politics.gov_type == GovernmentType::DEMOCRACY)     edu_bonus += 0.10;
        if (k.politics.gov_type == GovernmentType::REPUBLICAN)    edu_bonus += 0.08;
        if (k.politics.gov_type == GovernmentType::ABSOLUTISM)    edu_bonus -= 0.03;

        // 宗教加成/压制
        if (k.politics.religion_type == ReligionType::HUMANIST)   edu_bonus += 0.15;
        if (k.politics.religion_type == ReligionType::MONOTHEIST) edu_bonus -= 0.05;

        // 政策影响
        auto it = ctx.kingdom_policies.find(k.id);
        if (it != ctx.kingdom_policies.end()) {
            switch (it->second) {
                case Policy::ENLIGHTENED:
                    // 识字率增长翻倍（通过 delta）
                    break;
                case Policy::WAR_LORD:
                    // 识字率增长 -50%（通过 delta）
                    break;
                default:
                    break;
            }
        }

        double settlement_lit = base_lit + edu_bonus;
        settlement_lit = std::max(0.01, std::min(1.0, settlement_lit)); // clamp [1%, 100%]
        total_lit += settlement_lit * s.population;
        total_pop += s.population;
    }
    if (total_pop > 0) {
        total_lit /= total_pop;
        // 自然演化：每回合向 0.1 缓慢靠拢
        double delta = (0.1 - total_lit) * 0.05;
        // 政策对识字率增长的影响
        auto it = ctx.kingdom_policies.find(k.id);
        if (it != ctx.kingdom_policies.end()) {
            switch (it->second) {
                case Policy::ENLIGHTENED:
                    delta *= 2.0;
                    break;
                case Policy::WAR_LORD:
                    delta *= 0.5;
                    break;
                default:
                    break;
            }
        }
        total_lit += delta;
    }
    total_lit = std::max(0.01, std::min(0.95, total_lit));
    k.population.literacy = total_lit;
}

void update_settlement_tiers(Kingdom& k) {
    for (auto& s : k.territory.settlements) {
        if (s.population > 1500)      s.tier = 4;  // 巨型都市
        else if (s.population > 800)  s.tier = 3;  // 都市
        else if (s.population > 300)  s.tier = 2;  // 城镇
        else                          s.tier = 1;  // 村落
    }
}

void distribute_garrison(Kingdom& k) {
    if (k.territory.settlements.empty()) return;
    // �ҵ��׶�
    Position capital_pos(-1, -1);
    for (const auto& s : k.territory.settlements) {
        if (s.is_capital) { capital_pos = s.pos; break; }
    }
    if (capital_pos.x == -1) return; // û���׶����쳣��

    // ����ÿ�����ӵ�ľ����Ȩ��
    std::vector<double> distances;
    std::vector<double> weights;
    double total_weight = 0.0;
    for (const auto& s : k.territory.settlements) {
        double dist = std::sqrt((s.pos.x - capital_pos.x)*(s.pos.x - capital_pos.x) +
                                (s.pos.y - capital_pos.y)*(s.pos.y - capital_pos.y));
        distances.push_back(dist);
        // Ȩ�أ�����Խ��Ȩ��Խ�ߣ����׶�����ӳ�
        double weight = 1.0 - dist * kBalanceDefinitions.at(BalanceKey::GARRISON_DISTANCE_DECAY_RATE);
        if (s.is_capital) weight *= kBalanceDefinitions.at(BalanceKey::GARRISON_CAPITAL_BONUS);
        weight = std::max(0.1, weight); // ���Ȩ��
        weights.push_back(weight);
        total_weight += weight;
    }

    // �������
    double total_army = k.military.army();
    double remaining_army = total_army;
    // �ȼ���ÿ�����ӵ�ĳ������䣨��Ȩ�أ���Ȼ�����
    std::vector<double> assigned(k.territory.settlements.size(), 0.0);
    for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
        double max_garrison = k.territory.settlements[i].population * kBalanceDefinitions.at(BalanceKey::GARRISON_MAX_RATIO);
        double min_garrison = k.territory.settlements[i].population * kBalanceDefinitions.at(BalanceKey::GARRISON_MIN_RATIO);
        double raw = (weights[i] / total_weight) * total_army;
        // ��������
        assigned[i] = std::max(min_garrison, std::min(max_garrison, raw));
        remaining_army -= assigned[i];
    }

    // �������ʣ����ӣ�����������������ӵ㣨��������������ƣ�
    if (remaining_army > 0.001) {
        // ����ÿ�����ӵ㻹�����ɶ��٣����-��ǰ��
        double total_remaining_capacity = 0.0;
        std::vector<double> remaining_capacity(k.territory.settlements.size(), 0.0);
        for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
            double max_garrison = k.territory.settlements[i].population * kBalanceDefinitions.at(BalanceKey::GARRISON_MAX_RATIO);
            double cap = max_garrison - assigned[i];
            if (cap > 0) {
                remaining_capacity[i] = cap;
                total_remaining_capacity += cap;
            }
        }
        if (total_remaining_capacity > 0) {
            for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
                double extra = remaining_army * (remaining_capacity[i] / total_remaining_capacity);
                assigned[i] += extra;
                remaining_army -= extra;
                if (remaining_army < 0.001) break;
            }
        }
    }

    // �������ʣ����ӣ�������������ȫ�����׶�
    if (remaining_army > 0.001) {
        for (auto& s : k.territory.settlements) {
            if (s.is_capital) {
                s.garrison += remaining_army;
                remaining_army = 0;
                break;
            }
        }
    }

    // ����ÿ�����ӵ��פ��
    for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
        k.territory.settlements[i].garrison = assigned[i];
    }
}
void grow_population(GameContext& ctx, Kingdom& k, int turn) {
    // ---------- 1. ������������� ----------
    double base_rate = kBalanceDefinitions.at(BalanceKey::BASE_POP_GROWTH_RATE);
    double effective_growth_mod = std::max(0.6, k.mods.growth_mod);
    double total_rate_factor = k.personality.industriousness * effective_growth_mod;

    // ---------- 2. �����˿ڳ����� ----------
    // ������ = �������� * ÿ������� + �Ƽ��ȼ� * ÿ���Ƽ�������
    double carrying_capacity = static_cast<double>(k.territory.tiles.size()) * kBalanceDefinitions.at(BalanceKey::CARRYING_CAPACITY_PER_TILE)
                               + k.tech.level * kBalanceDefinitions.at(BalanceKey::CARRYING_CAPACITY_PER_TECH);
    // ȷ������������Ϊ 10�������ʼʱ��С��
    carrying_capacity = std::max(10.0, carrying_capacity);

    int total_pop = k.total_population();
    for (auto& s : k.territory.settlements) s.age_population();
    for (auto& s : k.territory.settlements) s.update_happiness(k, ctx);
    int total_pop_for_food = k.total_population();
    for (auto& s : k.territory.settlements) {
        int total_deaths = 0;
        double food_per_pop = (total_pop_for_food > 0) ? (k.population.food / total_pop_for_food) : 1.0;
        for (int g = 0; g < kBalanceCounts.at(BalanceCountKey::AGE_GROUP_COUNT); ++g) {
            double base = kAgeMortality.at(g);
            double stab_factor = 1.0 + std::max(0.0, (kBalanceDefinitions.at(BalanceKey::STABILITY_MORTALITY_THRESHOLD) - k.politics.stability) / kBalanceDefinitions.at(BalanceKey::STABILITY_MORTALITY_THRESHOLD)) * kBalanceDefinitions.at(BalanceKey::STABILITY_MORTALITY_FACTOR);
            double food_factor = 1.0 + std::max(0.0, (kBalanceDefinitions.at(BalanceKey::FOOD_MORTALITY_THRESHOLD) - food_per_pop) / kBalanceDefinitions.at(BalanceKey::FOOD_MORTALITY_THRESHOLD)) * kBalanceDefinitions.at(BalanceKey::FOOD_MORTALITY_FACTOR);
            double medical_mod = k.mods.mortality_mod;
            for (BuildingType bt : s.buildings)
                if (bt == BuildingType::HOSPITAL || bt == BuildingType::BATHHOUSE || bt == BuildingType::AQUEDUCT)
                    medical_mod *= kBalanceDefinitions.at(BalanceKey::MEDICAL_MOD_FACTOR);
            double war_factor = (k.war.timer > 0) ? kBalanceDefinitions.at(BalanceKey::WAR_MORTALITY_FACTOR) : 1.0;
            double mortality = std::min(kBalanceDefinitions.at(BalanceKey::MAX_MORTALITY), base * stab_factor * food_factor * medical_mod * war_factor);
            int deaths = static_cast<int>(s.age_groups[g] * mortality);
            if (deaths > 0) { s.age_groups[g] -= deaths; total_deaths += deaths; }
        }
        s.population = s.get_total_pop();
    }
    total_pop = k.total_population();
    double load_factor = static_cast<double>(total_pop) / carrying_capacity;

    // ---------- 3. ���������˥������ ----------
    // load_factor = 0.5 ʱ˥���� 0.67��=1.0 ʱ˥���� 0.33��>1.5 ʱ��Ϊ�������˿ڼ��٣�
    double carrying_factor = 1.0 / (1.0 + load_factor * kBalanceDefinitions.at(BalanceKey::CARRYING_FACTOR_SCALE));
    // ���Ʒ�Χ�����⼫�˸������������������أ�factor �ɵ��� 0.1 ���£�
    carrying_factor = std::max(0.1, std::min(1.0, carrying_factor));

    // ---------- 4. ���������ʣ����ٱ�֤ 0.1% ��΢�������������ͣ�ͣ� ----------
    double load = static_cast<double>(total_pop) / carrying_capacity;
    double logistic_factor = std::max(0.01, 1.0 - load);
    double growth_rate = base_rate * total_rate_factor * logistic_factor;
    growth_rate = std::max(kBalanceDefinitions.at(BalanceKey::MIN_GROWTH_RATE), growth_rate);

    // ---------- 5. ����ÿ�����ӵ��Ǳ������ ----------
    std::vector<int> potential_growth(k.territory.settlements.size(), 0);
    int total_potential_growth = 0;
    for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
        double growth = k.territory.settlements[i].population * growth_rate;
        int int_growth = static_cast<int>(std::llround(growth));
        if (int_growth < 0) int_growth = 0;
        potential_growth[i] = int_growth;
        total_potential_growth += int_growth;
    }

    // ---------- 6. ʳ������������ ----------
    double food_required = static_cast<double>(total_potential_growth);
    k.population.food -= food_required;

    if (k.population.food >= 0.0) {
        for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
            k.territory.settlements[i].population += potential_growth[i];
            k.territory.settlements[i].age_groups[0] += potential_growth[i];
        }
    } else {
        double deficit = -k.population.food;
        int total_pop_now = k.total_population();
        if (total_pop_now <= 0) return;
        double famine_ratio = std::min(0.15, deficit / static_cast<double>(total_pop_now));
        famine_ratio = std::min(famine_ratio, 0.05);
        for (auto& s : k.territory.settlements) {
            if (s.is_capital) {
                int reduction = static_cast<int>(s.population * std::min(famine_ratio, 0.05));
                s.population = std::max(20, s.population - reduction);
            } else {
                int reduction = static_cast<int>(s.population * famine_ratio);
                s.population = std::max(kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP), s.population - reduction);
            }
        }
        k.population.food = 0.0;
    }
    for (auto& s : k.territory.settlements) s.update_total_workers();
    for (auto& s : k.territory.settlements) s.advance_construction();

    // ---------- Plague dynamics ----------
    if (k.population.plague_timer == 0) {
        double plague_prob = 0.01;
        if (k.population.sanitation < 40.0) plague_prob = 0.03;
        std::uniform_real_distribution<double> plague_roll(0.0, 1.0);
        if (plague_roll(ctx.global_rng) < plague_prob) {
            k.population.plague_timer = 5;
            EventRecord ev(turn, format_time(turn), EventType::DISASTER, k.id,
                           k.name + "�����������ߣ�����ϵͳ������", false);
            ev.involved_kingdom_ids.push_back(k.id);
            ctx.globalEventLog.push_back(ev);
        }
    }
    if (k.population.plague_timer > 0) {
        int min_pop = kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP);
        for (auto& s : k.territory.settlements) {
            int loss = static_cast<int>(s.population * 0.02);
            int new_pop = std::max(min_pop, s.population - loss);
            int to_remove = s.population - new_pop;
            if (s.age_groups.size() < static_cast<size_t>(Balance::AGE_GROUP_COUNT))
                s.age_groups.resize(Balance::AGE_GROUP_COUNT, 0);
            for (int g = static_cast<int>(s.age_groups.size()) - 1; g >= 0 && to_remove > 0; --g) {
                int take = std::min(s.age_groups[g], to_remove);
                s.age_groups[g] -= take;
                to_remove -= take;
            }
            s.population = new_pop;
        }
        k.military.infantry *= 0.98;
        k.military.cavalry *= 0.98;
        k.military.archers *= 0.98;
        k.population.plague_timer--;
        if (k.population.plague_timer == 0) {
            EventRecord ev(turn, format_time(turn), EventType::DISASTER, k.id,
                           k.name + "����������ƽϢ���˿������", false);
            ev.involved_kingdom_ids.push_back(k.id);
            ctx.globalEventLog.push_back(ev);
        }
    }

    // ---------- 7. �Ƴ��������ӵ㣨�˿ڵ�����ֵ�� ----------
    remove_deserted_settlements(ctx, k);

    // ---------- 8. ���·�ֵ��¼ ----------
    int current_pop = k.total_population();
    if (current_pop > k.population.max_population) k.population.max_population = current_pop;
    if (static_cast<int>(k.territory.tiles.size()) > k.territory.max_territory_size)
        k.territory.max_territory_size = static_cast<int>(k.territory.tiles.size());
}
void remove_deserted_settlements(GameContext& ctx, Kingdom& k) {
    std::vector<Settlement> surviving;
    for (auto& s : k.territory.settlements) {
        if (!s.is_capital && s.population <= kBalanceCounts.at(BalanceCountKey::DESERTED_POP_THRESHOLD)) {
            int idx = linear_index(s.pos.x, s.pos.y, WORLD_WIDTH);
            if (idx >= 0 && idx < WORLD_WIDTH * WORLD_HEIGHT) {
                ctx.ownerMap[s.pos.y][s.pos.x] = -1;
                ctx.controlMap[s.pos.y][s.pos.x] = 0.0;
                k.territory.tiles.erase(idx);
            }
        } else {
            surviving.push_back(s);
        }
    }
    k.territory.settlements = surviving;
    for (auto& s : k.territory.settlements) s.update_total_workers();
}
void manage_settlements(GameContext& ctx, Kingdom& k, const std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    // ---------- 1. ǰ�ü��� ----------
    double food_ratio = (k.total_population() > 0) ? (k.population.food / k.total_population()) : 1.5;
    bool gold_shortage = (k.economy.gold < 50.0);
    bool food_shortage = (food_ratio < 1.0);
    bool army_shortage = (k.military.army() < 30.0 && k.total_population() > 100);
    bool stability_low = (k.politics.stability < 50.0);
    bool tech_low = (k.tech.level < 5.0);

// Q1: compute total wood/metal production
double total_wood = 0.0;
double total_metal = 0.0;
for (const auto& s : k.territory.settlements) {
    auto it = ctx.trade.records.find(s.id);
    if (it != ctx.trade.records.end()) {
        total_wood += it->second.production.wood;
        total_metal += it->second.production.metal;
    }
}

    // ---------- 2. ���ɺ�ѡ�����б� ----------
    struct BuildCandidate {
        double score;
        int settlement_index;
        BuildingType type;
    };
    std::vector<BuildCandidate> candidates;

    for (size_t si = 0; si < k.territory.settlements.size(); ++si) {
        Settlement& s = k.territory.settlements[si];

        // 建筑数量限制 - 根据聚落等级
        int max_buildings = 5;
        // 基础限制 + 等级加成
        max_buildings += (s.tier - 1) * 5;
        max_buildings = std::min(20, max_buildings);
        if (static_cast<int>(s.buildings.size()) >= max_buildings) {
            continue;
        }

        int x = s.pos.x;
        int y = s.pos.y;

        bool coastal = false;
        const int dx[8] = {1,1,0,-1,-1,-1,0,1};
        const int dy[8] = {0,1,1,1,0,-1,-1,-1};
        for (int d = 0; d < 8; ++d) {
            int nx = x + dx[d];
            int ny = y + dy[d];
            if (nx >= 0 && nx < WORLD_WIDTH && ny >= 0 && ny < WORLD_HEIGHT) {
                if (world.get(LAYER_ELEVATION, nx, ny) <= 0.0) {
                    coastal = true;
                    break;
                }
            }
        }

        for (const BuildingData& bd : globalBuildingData) {
            if (bd.is_wonder) continue;
            int existing_count = 0;
            for (BuildingType bt : s.buildings) {
                if (bt == bd.type) existing_count++;
            }
            if (bd.max_per_settlement > 0 && existing_count >= bd.max_per_settlement) continue;
            double cost = bd.cost * k.mods.building_cost_mod;
            if (k.economy.gold < cost) continue;
    // Q1: wood/metal building cost checks
    if (bd.category == "tech" || bd.category == "culture") {
        if (total_wood < Balance::WOOD_BUILDING_COST) continue;
    }
    if (bd.category == "military") {
        if (total_metal < Balance::METAL_BUILDING_COST) continue;
    }
                bool has_all_flags = true;
            for (const auto& flag : bd.required_flags) {
                if (!k.has_flag(flag)) {
                    has_all_flags = false;
                    break;
                }
            }
            if (!has_all_flags) continue;

            double desire = 0.0;
            if (bd.category == "agriculture" && food_shortage) desire += 3.0;
            if (bd.category == "economy" && gold_shortage) desire += 3.0;
            if (bd.category == "military" && army_shortage) desire += 3.0;
            if (bd.category == "defense" && k.war.timer > 0) desire += 2.0;
            if (bd.category == "tech" && tech_low) desire += 2.5;
            if (bd.category == "culture" && stability_low) desire += 2.5;
            if (bd.category == "welfare" && stability_low) desire += 2.0;
            if (bd.category == "naval" && coastal) desire += 2.5;
            desire += k.personality.industriousness * 1.0;
            if (bd.category == "tech") desire += k.personality.industriousness * 1.0;
            if (bd.category == "agriculture") desire += k.personality.industriousness * 1.0;
            if (bd.category == "military") desire -= k.personality.greed * 1.0;
            if (bd.category == "economy") desire += k.personality.greed * 1.0;
            for (const Effect& eff : bd.effects) {
                if (eff.stat == EffectStat::STABILITY && stability_low) desire += 0.5;
                if (eff.stat == EffectStat::FOOD && food_shortage) desire += 0.5;
                if (eff.stat == EffectStat::GOLD && gold_shortage) desire += 0.5;
                if (eff.stat == EffectStat::MILITARY_POWER_MOD && army_shortage) desire += 0.5;
            }
			// ȷ���Ա߼�������ͬ�ཨ���ظ���������ݼ�
			desire -= kBalanceDefinitions.at(BalanceKey::AI_BUILD_DUPLICATE_PENALTY) * existing_count;
            if (bd.type == BuildingType::FARM && ctx.trade.price_food > TradeBalance::kFoodPriceFarmBoost) desire *= 1.5;
            if (desire > 0.0) {
                candidates.push_back({desire, static_cast<int>(si), bd.type});
            }
        }
    }

    if (candidates.empty()) return;

    std::sort(candidates.begin(), candidates.end(),
              [&](const BuildCandidate& a, const BuildCandidate& b) {
                  return a.score > b.score;
              });

    // ---------- 3. �����˿ڼ�飨������ ----------
    // ͳ��ÿ�����ӵ㱾�غϼƻ�����Ľ����������˿�����
    std::unordered_map<int, int> pop_cost_per_settlement;
    // ����������ཨ�� MAX_BUILDINGS_PER_TURN��ͨ��Ϊ2���������Բ�����࣬��Ϊͨ���Ա�������
    // ��ͳ��ǰ MAX_BUILDINGS_PER_TURN ����ѡ����Ϊ������ཨ��ô�ࣩ
    int max_to_consider = std::min(MAX_BUILDINGS_PER_TURN, static_cast<int>(candidates.size()));
    for (int i = 0; i < max_to_consider; ++i) {
        int idx = candidates[i].settlement_index;
        pop_cost_per_settlement[idx] += 1;  // ÿ��������2�˿�
    }

    // ---------- 4. ִ�н��죨���˿ڼ�飩 ----------
    int buildings_built = 0;
    for (const BuildCandidate& cand : candidates) {
        if (buildings_built >= MAX_BUILDINGS_PER_TURN) break;

        int si = cand.settlement_index;
        Settlement& s = k.territory.settlements[si];

        // ���ö��ӵ㱾�غ����мƻ���������˿������Ƿ񳬳���ǰ�˿�
        int total_pop_cost = pop_cost_per_settlement[si];
        if (s.population - total_pop_cost < kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP)) {
            // �˿ڲ��㣬�����ö��ӵ�����н��죨���غϲ���Ϊ�佨�죩
            // ��Ϊ�˼򻯣�����ֱ��������ǰ��������ҽ��ö��ӵ��ʣ��ƻ�����������㣬�����ظ����
            pop_cost_per_settlement[si] = 0;
            continue;
        }

        const BuildingData* bd_ptr = nullptr;
        for (const auto& bd : globalBuildingData) {
            if (bd.type == cand.type) {
                bd_ptr = &bd;
                break;
            }
        }
        if (!bd_ptr) continue;

        double gold_cost = bd_ptr->cost * k.mods.building_cost_mod;
        double food_cost = gold_cost * 0.8;          // ʳ������Ϊ��ҳɱ���80%
        if (k.economy.gold < gold_cost || k.population.food < food_cost) continue;

        // �۳���Դ
        k.economy.gold -= gold_cost;
        k.population.food -= food_cost;
        s.population -= 1;      // �۳��˿ڣ���ͨ���������ȷ����ȫ��
        s.construction_queue.push_back(cand.type);
        s.construction_progress.push_back(0);
        // ע�⣺ԭ���� s.assign_worker_to_building ���ڽ������ʱ�� advance_construction ���ã��������ﲻ�ظ�����
        buildings_built++;
        // ���ٸö��ӵ�ʣ��ƻ��������
        pop_cost_per_settlement[si] -= 1;
    }

    // ---------- 5. ��۽��죨ȫ��Ψһ�� ----------
    for (const BuildingData& bd : globalBuildingData) {
        if (!bd.is_wonder) continue;
        bool taken = false;
        for (const Kingdom& other : kingdoms) {
            for (BuildingType wt : other.territory.wonders_built) {
                if (wt == bd.type) { taken = true; break; }
            }
            if (taken) break;
        }
        if (taken) continue;
        if (k.economy.gold <= 15000.0) continue;
        bool has_all_flags = true;
        for (const auto& flag : bd.required_flags) {
            if (!k.has_flag(flag)) { has_all_flags = false; break; }
        }
        if (!has_all_flags) continue;
        if (k.territory.settlements.empty()) continue;
        int wonder_site = 0;
        for (size_t si = 0; si < k.territory.settlements.size(); ++si) {
            if (k.territory.settlements[si].is_capital) { wonder_site = static_cast<int>(si); break; }
        }
        Settlement& s = k.territory.settlements[wonder_site];
        double cost = bd.cost * k.mods.building_cost_mod;
        if (k.economy.gold < cost) continue;
        double desire = 0.0;
        if (k.personality.industriousness > 0.5) desire += 10.0;
        if (k.personality.greed > 0.75 && k.war.timer > 0) desire -= 5.0;
        if (desire <= 0.0) continue;
        double food_cost = cost * 0.8;
        if (k.population.food < food_cost) continue;
        if (s.population <= 1) continue;
        k.economy.gold -= cost;
        k.population.food -= food_cost;
        s.population -= 1;
        s.construction_queue.push_back(bd.type);
        s.construction_progress.push_back(0);
        k.territory.wonders_built.push_back(bd.type);
        EventRecord event(turn, format_time(turn), EventType::CULTURAL, k.id,
                          k.name + " �㾡���������ڽ����˺�ΰ�� " + building_name(bd.type) + "��", false);
        event.involved_kingdom_ids.push_back(k.id);
        ctx.globalEventLog.push_back(event);
    }

    // ���ո��»���
    k.update_cached_effects(ctx);

    // S1: 更新识字率和聚落等级
    update_literacy(ctx, k);
    update_settlement_tiers(k);

    // S1: 城市化增加食物消耗
    double avg_tier = 0.0;
    int settlement_count = 0;
    for (const auto& s : k.territory.settlements) {
        avg_tier += s.tier;
        settlement_count++;
    }
    if (settlement_count > 0) {
        avg_tier /= settlement_count;
        // 平均等级每高 1 级，食物消耗 +10%，上限 30%
        double tier_food_penalty = std::min(0.3, (avg_tier - 1) * 0.1);
        k.population.food -= k.total_population() * 0.15 * tier_food_penalty;
    }
}
