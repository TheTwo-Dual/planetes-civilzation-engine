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
#include "PoliticsSystem.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "RoadSystem.h"
#include "EventSystem.h"
#include "Common.h"
#include "KingdomFactory.h"
#include "DataRegistry.h"
#include "contracts/ContractAdapters.h"

void update_government(GameContext& ctx, Kingdom& k, int turn) {
    bool has_feudal = false;
    bool has_absolutism = false;
    bool has_republican = false;
    bool has_democracy = false;
    for (TechID tid : k.tech.owned) {
        if (tid == TechID::FEUDALISM) has_feudal = true;
        else if (tid == TechID::ABSOLUTISM) has_absolutism = true;
        else if (tid == TechID::REPUBLICANISM) has_republican = true;
        else if (tid == TechID::DEMOCRACY) has_democracy = true;
    }
    GovernmentType next = GovernmentType::TRIBAL;
    if (has_feudal) next = GovernmentType::FEUDAL;
    if (has_absolutism) next = GovernmentType::ABSOLUTISM;
    if (has_republican) next = GovernmentType::REPUBLICAN;
    if (has_democracy) next = GovernmentType::DEMOCRACY;
    if (next == k.politics.gov_type) return;
    if (k.economy.gold < 500.0) return;
    if (k.politics.stability >= 60.0) {
        k.economy.gold -= 500.0;
        k.politics.gov_type = next;
        return;
    }
    std::uniform_real_distribution<double> prob(0.0, 1.0);
    if (prob(ctx.global_rng) >= 0.30) return;
    k.economy.gold -= 500.0;
    k.politics.gov_type = next;
    k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 20.0);
    GameContext::InternalEvent ev;
    ev.type = InternalEventType::REVOLUTION;
    ev.kingdom_id = k.id;
    ev.target_id = -1;
    ev.value = 0.0;
    ev.turn = turn;
    ev.sub_type = 1;
    ctx.eventQueue.push(ev);
}

void update_religion(GameContext& ctx, Kingdom& k, int turn) {
    bool has_poly = false;
    bool has_mono = false;
    bool has_humanist = false;
    for (TechID tid : k.tech.owned) {
        if (tid == TechID::POLYTHEISM) has_poly = true;
        else if (tid == TechID::MONOTHEISM) has_mono = true;
        else if (tid == TechID::RENAISSANCE_HUMANISM) has_humanist = true;
    }
    ReligionType next = ReligionType::PAGAN;
    if (has_poly) next = ReligionType::POLYTHEIST;
    if (has_mono) next = ReligionType::MONOTHEIST;
    if (has_humanist) {
        if (k.politics.gov_type == GovernmentType::DEMOCRACY ||
            k.politics.gov_type == GovernmentType::REPUBLICAN) {
            next = ReligionType::HUMANIST;
        } else if (k.politics.gov_type == GovernmentType::ABSOLUTISM ||
                   k.politics.gov_type == GovernmentType::FEUDAL) {
            next = ReligionType::MONOTHEIST;
        }
    }
    k.politics.religion_type = next;
    if (next == ReligionType::HUMANIST) {
        k.politics.has_heresy = false;
        return;
    }
    if (k.politics.religion_type == ReligionType::MONOTHEIST && !k.politics.has_heresy) {
        std::uniform_real_distribution<double> prob(0.0, 1.0);
        if (prob(ctx.global_rng) < 0.05) {
            k.politics.has_heresy = true;
            k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 10.0);
            std::ostringstream oss;
            oss << k.name << " 内部爆发宗教异端运动，社会陷入动荡！";
            EventRecord event(turn, format_time(turn), EventType::RELIGIOUS, k.id, oss.str(), false);
            ctx.globalEventLog.push_back(event);
        }
    }
}

void update_classes(GameContext& ctx, Kingdom& k, int turn) {
    auto drift = [](double& p) {
        p += (33.3 - p) * 0.01;
    };
    drift(k.politics.noble_power);
    drift(k.politics.merchant_power);
    drift(k.politics.clergy_power);

    switch (k.politics.gov_type) {
    case GovernmentType::FEUDAL:
    case GovernmentType::ABSOLUTISM:
        k.politics.noble_power += 0.5;
        break;
    case GovernmentType::REPUBLICAN:
        k.politics.merchant_power += 0.5;
        break;
    case GovernmentType::DEMOCRACY:
        k.politics.merchant_power += 0.3;
        k.politics.noble_power -= 0.3;
        break;
    default:
        break;
    }

    switch (k.politics.religion_type) {
    case ReligionType::MONOTHEIST:
        k.politics.clergy_power += 0.5;
        break;
    case ReligionType::HUMANIST:
        k.politics.clergy_power -= 0.5;
        break;
    default:
        break;
    }

    auto clamp_power = [](double& p) {
        if (p < 0.0) p = 0.0;
        if (p > 100.0) p = 100.0;
    };
    clamp_power(k.politics.noble_power);
    clamp_power(k.politics.merchant_power);
    clamp_power(k.politics.clergy_power);

    auto preferred = [](SocialClass c, GovernmentType g) -> bool {
        switch (c) {
        case SocialClass::NOBLES:
            return g == GovernmentType::FEUDAL || g == GovernmentType::ABSOLUTISM;
        case SocialClass::MERCHANTS:
            return g == GovernmentType::REPUBLICAN || g == GovernmentType::DEMOCRACY;
        default:
            return false;
        }
    };

    struct Cand { SocialClass cls; double* power; const char* name; };
    Cand cands[3] = {
        {SocialClass::NOBLES, &k.politics.noble_power, "贵族"},
        {SocialClass::MERCHANTS, &k.politics.merchant_power, "商人"},
        {SocialClass::CLERGY, &k.politics.clergy_power, "教士"},
    };
    for (int i = 0; i < 3; ++i) {
        if (*cands[i].power <= 80.0) continue;
        if (preferred(cands[i].cls, k.politics.gov_type)) continue;

        std::uniform_real_distribution<double> pen(5.0, 10.0);
        double penalty = pen(ctx.global_rng);
        k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - penalty);

        GameContext::InternalEvent ev;
        ev.type = InternalEventType::REBELLION;
        ev.kingdom_id = k.id;
        ev.target_id = -1;
        ev.value = penalty;
        ev.turn = turn;
        ev.sub_type = static_cast<int>(cands[i].cls);
        ctx.eventQueue.push(ev);

        std::ostringstream oss;
        oss << k.name << " 发生阶级冲突，" << cands[i].name << "势力过大，引发社会动荡！";
        EventRecord event(turn, format_time(turn), EventType::POLITICAL, k.id, oss.str(), false);
        ctx.globalEventLog.push_back(event);

        *cands[i].power = 50.0;
        break;
    }
}

void update_stability(GameContext& ctx, Kingdom& k, const WorldData& world, int turn) {
    double adjustment = 0.0;
    WarQueryAdapter war(ctx);
    if (k.personality.greed > 0.7 && k.personality.diplomacy < 0.3) {
        k.politics.tax_rate += 0.05;
    }

    // 1. 食物/人口比
    int total_pop = k.total_population();
    if (total_pop > 0) {
        double food_per_pop = k.population.food / total_pop;
        if (food_per_pop > kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_GOOD)) {
            adjustment += 10.0;
        } else if (food_per_pop < kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_BAD)) {
            adjustment -= 20.0;
        } else {
            adjustment += (food_per_pop - kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_BAD)) /
                          (kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_GOOD) - kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_BAD)) * 30.0 - 20.0;
        }
    }

    // 2. 战争数量惩罚（原）
    int active_wars = 0;
    for (size_t i = 0; i < static_cast<size_t>(war.kingdom_count()); ++i) {
        if (i == static_cast<size_t>(k.id)) continue;
        if (war.is_at_war(k.id, static_cast<int>(i))) {
            active_wars++;
        }
    }
    double war_pen_scale = (k.politics.gov_type == GovernmentType::DEMOCRACY) ? 2.0 : 1.0;
    adjustment -= active_wars * kBalanceDefinitions.at(BalanceKey::STABILITY_WAR_PENALTY) * war_pen_scale;

    // ===== 新增：战争持续时间疲劳 =====
    if (k.war.timer > 0) {
        double war_exhaustion = std::min(20.0, k.war.timer * kBalanceDefinitions.at(BalanceKey::WAR_STABILITY_DECAY));
        adjustment -= war_exhaustion * war_pen_scale;
    }

    // 3. 税率惩罚
    if (k.politics.tax_rate > kBalanceDefinitions.at(BalanceKey::STABILITY_TAX_THRESHOLD)) {
        double excess = k.politics.tax_rate - kBalanceDefinitions.at(BalanceKey::STABILITY_TAX_THRESHOLD);
        adjustment -= excess * kBalanceDefinitions.at(BalanceKey::STABILITY_TAX_PENALTY);
    }

    // 4. 人口规模压力
    if (total_pop > 500) {
        adjustment -= 5.0;
    }

    // 5. 文明等级加成
    adjustment += k.civilization.level * 2.0;

    // 6. 道路连通加成（若启用道路）
    if (FeatureToggle::ROADS) {
        int connected = 0;
        for (const auto& s : k.territory.settlements) {
            if (s.is_capital) continue;
            if (is_settlement_connected_to_capital(ctx, k, s)) {
                connected++;
            }
        }
        adjustment += std::min(5.0, static_cast<double>(connected));
    }

    // 7. 建筑和科技直接稳定性效果
    for (const auto& s : k.territory.settlements) {
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt) {
                    for (const Effect& eff : bd.effects) {
                        if (eff.stat == EffectStat::STABILITY) {
                            adjustment += eff.value;
                        }
                    }
                    break;
                }
            }
        }
    }
    for (TechID tech_id : k.tech.owned) {
        for (const auto& tech : globalTechPool) {
            if (tech.id == tech_id) {
                for (const Effect& eff : tech.effects) {
                    if (eff.stat == EffectStat::STABILITY) {
                        adjustment += eff.value;
                    }
                }
                break;
            }
        }
    }

    // 8. 叛乱风险修正
    adjustment += (1.0 - k.mods.rebellion_risk_mod) * 10.0;

    // ===== 厌战值对稳定度的反馈 =====
    // 计算该王国当前参与的所有战争的厌战值总和
    double total_exhaustion = 0.0;
    int war_count = 0;
    for (size_t j = 0; j < static_cast<size_t>(war.kingdom_count()); ++j) {
        if (j == static_cast<size_t>(k.id)) continue;
        if (war.is_at_war(k.id, static_cast<int>(j))) {
            total_exhaustion += war.war_state(k.id, static_cast<int>(j)).exhaustion;
            war_count++;
        }
    }
    if (war_count > 0) {
        double avg_exhaustion = total_exhaustion / war_count;
        // 厌战值每点扣除0.01稳定度，最高每回合扣除2点
        double stab_penalty = std::min(2.0, avg_exhaustion * 0.01);
        adjustment -= stab_penalty;
    }

    if (adjustment > 0) adjustment *= kBalanceDefinitions.at(BalanceKey::STABILITY_RECOVERY_HALF);
    if (adjustment > 0) adjustment *= (1.0 + (k.politics.cohesion - 50.0) * kBalanceDefinitions.at(BalanceKey::COHESION_STABILITY_RECOVERY_MOD));
    if (adjustment < 0) adjustment *= (1.0 + (50.0 - k.politics.cohesion) * kBalanceDefinitions.at(BalanceKey::COHESION_STABILITY_RECOVERY_MOD));

    // 应用调整量
    k.politics.stability = std::max(MIN_STABILITY, std::min(MAX_STABILITY, k.politics.stability + adjustment));
    if (k.politics.has_heresy) {
        k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 2.0);
    }
    

}
void handle_rebellion(GameContext& ctx, Kingdom& k, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    if (k.politics.stability >= kBalanceDefinitions.at(BalanceKey::REBELLION_STABILITY_THRESHOLD)) return;

    if (k.territory.settlements.empty()) return;

    std::uniform_real_distribution<double> prob(0.0, 1.0);
    double base_prob = kBalanceDefinitions.at(BalanceKey::REBELLION_PROB);
    double avg_happy = 0.0;
    for (const auto& s : k.territory.settlements) avg_happy += s.happiness;
    avg_happy /= k.territory.settlements.size();
    if (avg_happy < kBalanceDefinitions.at(BalanceKey::HAPPINESS_REBELLION_TRIGGER)) {
        base_prob *= kBalanceDefinitions.at(BalanceKey::HAPPINESS_REBELLION_PROB_MULTIPLIER);
    }
    if (k.politics.stability < kBalanceDefinitions.at(BalanceKey::REBELLION_STABILITY_THRESHOLD)) {
        base_prob *= 1.5; // 可再定义常量，但此处保留
    }
    base_prob = std::min(1.0, base_prob);
    if (k.politics.cohesion < 50.0) base_prob += (50.0 - k.politics.cohesion) * kBalanceDefinitions.at(BalanceKey::COHESION_REBELLION_PROB_MOD);
    if (k.politics.cohesion > 70.0) base_prob *= 0.5;
    base_prob = std::min(0.5, std::max(0.01, base_prob));
    if (prob(ctx.global_rng) >= base_prob) return;

    // 收集非首都居住区
    std::vector<int> non_capital_indices;
    for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
        if (!k.territory.settlements[i].is_capital) {
            non_capital_indices.push_back(static_cast<int>(i));
        }
    }
    if (non_capital_indices.empty()) return;

    std::uniform_int_distribution<size_t> dist(0, non_capital_indices.size() - 1);
    int idx = non_capital_indices[dist(ctx.global_rng)];
    Settlement& rebel_sett = k.territory.settlements[idx];
    Position rebel_pos = rebel_sett.pos;
    std::string rebel_name = rebel_sett.name;
    int rebel_pop = rebel_sett.population;
    int old_kingdom_id = k.id;

    // 叛军建国：以叛军城为首都创建新国家，并扩容矩阵
    if (static_cast<int>(kingdoms.size()) >= MAX_KINGDOM_COUNT) return;
    int new_id = create_kingdom(ctx, kingdoms, world, rebel_pos.x, rebel_pos.y, turn);
    ctx.resize_matrices(kingdoms.size());

    // 扩容后重新定位母国与新国
    Kingdom& mother = kingdoms[old_kingdom_id];
    Kingdom& rebel_kingdom = kingdoms[new_id];

    // 转移叛军城：人口保留 80%，稳定度设为 50
    int transferred_pop = std::max(Balance::MIN_SETTLEMENT_POP, rebel_pop * 80 / 100);
    rebel_kingdom.territory.settlements[0].population = transferred_pop;
    rebel_kingdom.territory.settlements[0].init_age_groups(transferred_pop, ctx);
    rebel_kingdom.politics.stability = 50.0;

    // 从母国移除叛军城定居点及中心格
    int center_idx = linear_index(rebel_pos.x, rebel_pos.y, WORLD_WIDTH);
    mother.territory.tiles.erase(center_idx);
    mother.territory.settlements.erase(mother.territory.settlements.begin() + idx);

    // 母国军队损失、稳定度回升
    mother.military.infantry = std::max(0.0, mother.military.infantry - 10.0);
    mother.politics.stability = std::min(MAX_STABILITY, mother.politics.stability + 15.0);
    mother.politics.cohesion = std::max(kBalanceDefinitions.at(BalanceKey::COHESION_MIN),
                                        mother.politics.cohesion - kBalanceDefinitions.at(BalanceKey::COHESION_REBELLION_PENALTY));

    // 记录事件
    std::ostringstream oss;
    oss << mother.name << " 的 " << rebel_name << " 宣布独立，军阀建立了 " << rebel_kingdom.name << "！";
    EventRecord event(turn, format_time(turn),
                      EventType::POLITICAL, mother.id, oss.str(), false,
                      rebel_pos.x, rebel_pos.y);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << oss.str() << std::endl;
}
void check_revolution(GameContext& ctx, Kingdom& k, int turn, bool forced) {
    if (!forced) {
        if (k.politics.stability >= kBalanceDefinitions.at(BalanceKey::REVOLUTION_STABILITY_THRESHOLD)) return;

        std::uniform_real_distribution<double> prob(0.0, 1.0);
        if (prob(ctx.global_rng) >= kBalanceDefinitions.at(BalanceKey::REVOLUTION_PROB)) return;
    }

    // ===== 方案一：生成全新的国名（重置） =====
    k.name = generate_settlement_name(ctx, true) + "共和国";

    // 旧国王退位
    if (!k.ruler.history.empty()) {
        k.ruler.history.back().reign_end_turn = turn;
    }

    // 生成新国王
    std::array<double,5> old_personality = {{
            k.personality.aggression, k.personality.greed, k.personality.caution,
            k.personality.industriousness, k.personality.diplomacy
        }
    };
    generate_new_king(ctx, k, old_personality, false);
    KingRecord new_record(k.ruler.name, turn);
    k.ruler.history.push_back(new_record);

    // 稳定度重置、军队损失
    k.politics.stability = 60.0;
    k.military.infantry *= 0.8;

    // 记录事件
    std::ostringstream oss;
    oss << k.name << " 爆发革命！旧王被推翻，新王 " << k.ruler.name << " 即位。";
    EventRecord event(turn, format_time(turn),
                      EventType::POLITICAL, k.id, oss.str(), false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << oss.str() << std::endl;
}
void check_king_death(GameContext& ctx, Kingdom& k, int turn) {
    // ===== [修改] 死亡概率计算：更敏感，且增加年龄上限 =====
    double death_prob = 0.0;
    
    // 基础死亡概率随年龄增长（超过 50 岁后加速）
    if (k.ruler.age > kBalanceDefinitions.at(BalanceKey::KING_DEATH_AGE_BASE)) {
        int age_over = k.ruler.age - kBalanceDefinitions.at(BalanceKey::KING_DEATH_AGE_BASE);
        death_prob += age_over * kBalanceDefinitions.at(BalanceKey::KING_DEATH_AGE_PER_YEAR);
    }
    
    // 年迈加成：80 岁后额外增加死亡概率
    if (k.ruler.age > 80) {
        death_prob += (k.ruler.age - 80) * 0.01; // 每超 80 岁 +1%
    }
    
    // 战争加成：战争期间死亡概率增加
    if (k.war.timer > 0) {
        death_prob += kBalanceDefinitions.at(BalanceKey::KING_DEATH_WAR_BONUS);
    }
    
    // 稳定度影响：稳定度低于 30 时，国王死亡风险增加（被暗杀/政变）
    if (k.politics.stability < 30.0) {
        death_prob += (30.0 - k.politics.stability) / 100.0 * 0.1;
    }
    
    // 限制最大死亡概率为 95%（避免必死）
    death_prob = std::min(0.95, death_prob);
    
    std::uniform_real_distribution<double> prob(0.0, 1.0);
    if (prob(ctx.global_rng) >= death_prob) return;

    int old_age = k.ruler.age;
    std::string old_name = k.ruler.name;

    // 旧王退位
    if (!k.ruler.history.empty()) {
        k.ruler.history.back().reign_end_turn = turn;
    }

    // 生成新王（年龄重置为 18-40 岁，比原来稍大，更真实）
    std::array<double,5> old_personality = {{
        k.personality.aggression, k.personality.greed, k.personality.caution,
        k.personality.industriousness, k.personality.diplomacy
    }};
    generate_new_king(ctx, k, old_personality, false);
    
    // 新王年龄设置在 18-40 岁之间
    std::uniform_int_distribution<int> age_dist(18, 40);
    k.ruler.age = age_dist(ctx.global_rng);
    
    KingRecord new_record(k.ruler.name, turn);
    k.ruler.history.push_back(new_record);

    // 可能产生新指挥官（30% 概率，与原来一致）
    std::uniform_real_distribution<double> cmd_prob(0.0, 1.0);
    if (cmd_prob(ctx.global_rng) < 0.3) {
        Commander new_cmd(generate_commander_name(ctx), 0.5, 0.5);
        k.military.commanders.push_back(new_cmd);
    }

    // 记录事件
    std::ostringstream oss;
    oss << k.name << " 国王 " << old_name << "（" << old_age << "岁）驾崩，"
        << k.ruler.name << " 继位。";
    EventRecord event(turn, format_time(turn),
                      EventType::POLITICAL, k.id, oss.str(), false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << oss.str() << std::endl;
}
void update_civilization_level(GameContext& ctx, Kingdom& k, int turn) {
    // ---------- 1. 计算文化健康度 ----------
    // 改用更稳定的指标：文化建筑数量、科技水平、稳定度、人口规模等
    int cultural_buildings = 0;
    for (const auto& s : k.territory.settlements) {
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt && bd.category == "culture") {
                    cultural_buildings++;
                    break;
                }
            }
        }
    }
    // 文化健康度 = 文化建筑数 / (定居点数+1) 的贡献 + 稳定度贡献 + 科技贡献
    double building_factor = std::min(1.0, cultural_buildings / (k.territory.settlements.size() * 2.0 + 1.0));
    double stability_factor = k.politics.stability / 100.0;  // 0~1
    double tech_factor = k.tech.level / MAX_TECH_LEVEL; // 0~1
    // 文化健康度在 0.2 ~ 1.8 之间
    double target_culture_health = 0.2 + 0.6 * building_factor + 0.4 * stability_factor + 0.3 * tech_factor;
    target_culture_health = std::max(0.2, std::min(1.8, target_culture_health));
    
    // 平滑变化（但仍然会变化，不会恒为0.5）
    k.civilization.health += (target_culture_health - k.civilization.health) * 0.05;
    k.civilization.health = std::max(0.1, std::min(2.0, k.civilization.health));

    // ---------- 2. 计算文明等级的基础分数 ----------
    double base_score = 0.0;
    base_score += k.civilization.health * 2.0;          // 文化贡献
    base_score += k.tech.level * 0.3;              // 科技贡献
    base_score += (k.politics.stability / 100.0) * 1.5;      // 稳定度贡献
    int pop = k.total_population();
    base_score += std::min(1.0, pop / 200.0) * 0.8; // 人口贡献
    base_score += std::min(1.0, k.territory.tiles.size() / 100.0) * 0.3; // 领土贡献

    // ---------- 3. 计算升级/降级阈值 ----------
    double upgrade_threshold = kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_BASE_UPGRADE_COST) + 
                                k.civilization.level * kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_PER_LEVEL_INCREMENT);
    double downgrade_threshold = upgrade_threshold; // 降级阈值与升级阈值相同，但比较方式不同

    // ---------- 4. 处理升级 ----------
    if (k.civilization.level < MAX_CIVILIZATION_LEVEL) {
        // 只有稳固期结束且超出阈值足够多才升级
        if (k.civilization.downgrade_timer == 0 && base_score > upgrade_threshold + kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_UPGRADE_THRESHOLD_OFFSET)) {
            k.civilization.level++;
            k.civilization.decline_timer = 0;
            k.civilization.upgrade_timer = kBalanceCounts.at(BalanceCountKey::CIV_LEVEL_STABILIZE_TURNS); // 进入升级稳固期
            k.civilization.downgrade_timer = 0; // 清除降级稳固期
            GameContext::InternalEvent ev;
            ev.type = InternalEventType::CIVILIZATION_UPGRADE;
            ev.kingdom_id = k.id;
            ev.target_id = -1;
            ev.value = k.civilization.level;
            ev.turn = turn;
            ev.sub_type = 0;
            ev.extra_data = std::to_string(k.civilization.level);
            ctx.eventQueue.push(ev);
        }
    }

    // ---------- 5. 处理降级 ----------
    if (k.civilization.level > 0) {
        // 只有稳固期结束且低于阈值足够多才降级（需要连续低于阈值）
        if (k.civilization.upgrade_timer == 0 && base_score < downgrade_threshold - kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_DOWNGRADE_THRESHOLD_OFFSET)) {
            k.civilization.decline_timer++;
            if (k.civilization.decline_timer > 5) { // 连续5回合低于阈值才降级
                k.civilization.level--;
                k.civilization.decline_timer = 0;
                k.civilization.downgrade_timer = kBalanceCounts.at(BalanceCountKey::CIV_LEVEL_STABILIZE_TURNS); // 进入降级稳固期
                k.civilization.upgrade_timer = 0; // 清除升级稳固期
                GameContext::InternalEvent ev2;
                ev2.type = InternalEventType::CIVILIZATION_DOWNGRADE;
                ev2.kingdom_id = k.id;
                ev2.target_id = -1;
                ev2.value = k.civilization.level;
                ev2.turn = turn;
                ev2.sub_type = 0;
                ev2.extra_data = std::to_string(k.civilization.level);
                ctx.eventQueue.push(ev2);
            }
        } else {
            // 不满足降级条件时重置衰退计时器
            k.civilization.decline_timer = std::max(0, k.civilization.decline_timer - 1);
        }
    } else {
        // 等级为0时不需要降级
        k.civilization.decline_timer = 0;
    }

    // ---------- 6. 更新稳固计时器 ----------
    if (k.civilization.upgrade_timer > 0) k.civilization.upgrade_timer--;
    if (k.civilization.downgrade_timer > 0) k.civilization.downgrade_timer--;

    // ---------- 7. 根据文明等级计算 civilization.effect_mod ----------
    double min_mod = 0.7;
    double max_mod = 1.5;
    double ratio = static_cast<double>(k.civilization.level) / MAX_CIVILIZATION_LEVEL;
    k.civilization.effect_mod = min_mod + (max_mod - min_mod) * ratio;
    k.civilization.effect_mod = std::max(0.3, std::min(2.0, k.civilization.effect_mod));
}
void check_extinction(GameContext& ctx, Kingdom& k, int turn) {
    if (!k.alive) return;
    bool extinct = k.territory.tiles.empty() || k.total_population() <= 0 ||
                   (k.politics.stability <= 0.0 && k.military.army() <= 0.0);
    if (!extinct) return;
    if (k.territory.tiles.empty()) {
        k.death_reason = "领土丧失殆尽";
    } else if (k.total_population() <= 0) {
        k.death_reason = "人口灭绝";
    } else if (k.politics.stability <= 0.0 && k.military.army() <= 0.0) {
        k.death_reason = "稳定度与军队归零";
    } else {
        k.death_reason = "未知原因";
    }
    k.alive = false;
    k.death_turn = turn;
    std::ostringstream oss;
    oss << k.name << " 灭亡！(" << k.death_reason << ")";
    EventRecord event(turn, format_time(turn), EventType::EXTINCTION, k.id, oss.str(), false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << oss.str() << std::endl;
    for (int idx : k.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        ctx.ownerMap[y][x] = -1;
        ctx.controlMap[y][x] = 0.0;
    }
    k.territory.tiles.clear();
    k.territory.settlements.clear();
}
#include <cmath>

void update_cohesion(GameContext& ctx, Kingdom& k, const std::vector<Kingdom>& kingdoms) {
    WorldQueryAdapter world(ctx);
    double target = kBalanceDefinitions.at(BalanceKey::INITIAL_COHESION);
    target += (k.politics.stability - 50.0) * kBalanceDefinitions.at(BalanceKey::COHESION_STABILITY_FACTOR);
    double avg_happiness = 0.0;
    for (const auto& s : k.territory.settlements) avg_happiness += s.happiness;
    if (!k.territory.settlements.empty()) {
        avg_happiness /= k.territory.settlements.size();
        target += (avg_happiness - 50.0) * kBalanceDefinitions.at(BalanceKey::COHESION_HAPPINESS_FACTOR);
    }
    if (k.territory.settlements.size() > 1 && k.territory.tiles.size() > 10) {
        std::vector<std::array<double, CULTURE_DIM>> samples;
        int count = 0;
        for (int idx : k.territory.tiles) {
            if (++count % 10 != 0) continue;
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            samples.push_back(world.culture_at(x, y));
        }
        if (samples.size() > 1) {
            double total_var = 0.0;
            for (int d = 0; d < CULTURE_DIM; ++d) {
                double mean = 0.0;
                for (const auto& s : samples) mean += s[d];
                mean /= samples.size();
                double var = 0.0;
                for (const auto& s : samples) var += (s[d] - mean) * (s[d] - mean);
                var /= samples.size();
                total_var += var;
            }
            double avg_var = total_var / CULTURE_DIM;
            double penalty = kBalanceDefinitions.at(BalanceKey::COHESION_CULTURE_VARIANCE_PENALTY) * (1.0 - std::exp(-avg_var * 2.0));
            target -= penalty;
        }
    }
    target += k.civilization.level * kBalanceDefinitions.at(BalanceKey::COHESION_CIV_LEVEL_BONUS);
    target += (k.personality.diplomacy - 0.5) * kBalanceDefinitions.at(BalanceKey::COHESION_DIPLOMACY_BONUS);
    if (k.war.timer > 0) {
        target -= kBalanceDefinitions.at(BalanceKey::COHESION_WAR_PENALTY_PER_TURN) * (k.war.timer / 10.0 + 1.0);
    }
    target = std::max(kBalanceDefinitions.at(BalanceKey::COHESION_MIN), std::min(kBalanceDefinitions.at(BalanceKey::COHESION_MAX), target));
    double diff = target - k.politics.cohesion;
    if (diff > kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN)) diff = kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN);
    if (diff < -kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN)) diff = -kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN);
    k.politics.cohesion += diff;
    k.politics.cohesion = std::max(kBalanceDefinitions.at(BalanceKey::COHESION_MIN), std::min(kBalanceDefinitions.at(BalanceKey::COHESION_MAX), k.politics.cohesion));
}
void apply_civilization_upgrade(GameContext& ctx, Kingdom& k, int turn) {
    std::ostringstream oss;
    oss << k.name << " 的文明进入新时代！文明等级提升至 " << k.civilization.level
        << "（文化健康度：" << std::fixed << std::setprecision(2) << k.civilization.health << "）";
    EventRecord event(turn, format_time(turn), EventType::CULTURAL, k.id, oss.str(), false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << oss.str() << std::endl;
}
void apply_civilization_downgrade(GameContext& ctx, Kingdom& k, int turn) {
    std::ostringstream oss;
    oss << k.name << " 的文明陷入衰退！文明等级下降至 " << k.civilization.level
        << "（文化健康度：" << std::fixed << std::setprecision(2) << k.civilization.health << "）";
    EventRecord event(turn, format_time(turn), EventType::POLITICAL, k.id, oss.str(), false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << oss.str() << std::endl;
}
