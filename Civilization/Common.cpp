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
#include <cstdlib>
#include <unistd.h>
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
#include "Common.h"
#include "CultureWeight.h"
#include "TechData.h"
#include "BuildingData.h"
#include "GlobalState.h"
#include "DataRegistry.h"
#include "SystemCalc.h"

int linear_index(int x, int y, int width) {
    return y * width + x;
}

std::string executable_directory() {
    char buffer[4096];
    const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (length <= 0) return "";
    buffer[length] = '\0';
    const std::string path(buffer);
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}
std::pair<int, int> unlinear_index(int idx, int width) {
    return {idx % width, idx / width};
}
double cosine_similarity(const std::array<double, CULTURE_DIM>& a,
                         const std::array<double, CULTURE_DIM>& b) {
    double dot = 0.0, norm_a = 0.0, norm_b = 0.0;
    for (int i = 0; i < CULTURE_DIM; ++i) {
        dot += a[i] * b[i];
        norm_a += a[i] * a[i];
        norm_b += b[i] * b[i];
    }
    if (norm_a < 1e-12 || norm_b < 1e-12) return 0.0;
    return dot / (std::sqrt(norm_a) * std::sqrt(norm_b));
}
bool apply_one_effect(Kingdom& k, const Effect& eff) {
    switch (eff.stat) {
    case EffectStat::FOOD_MOD: k.mods.food_mod += eff.value; return true;
    case EffectStat::GOLD_MOD: k.mods.gold_mod += eff.value; return true;
    case EffectStat::TRADE_MOD: k.mods.gold_mod += eff.value; return true;
    case EffectStat::MILITARY_POWER_MOD: k.mods.military_mod += eff.value; return true;
    case EffectStat::WAR_LOOT_MOD: k.mods.military_mod += eff.value * 0.5; return true;
    case EffectStat::DEFENSE_BONUS: k.mods.defense_bonus += eff.value; return true;
    case EffectStat::ATTACK_BONUS: k.mods.attack_bonus += eff.value; return true;
    case EffectStat::TECH_MOD: k.mods.research_mod += eff.value; return true;
    case EffectStat::RESEARCH_RATE_MOD: k.mods.research_mod += eff.value; return true;
    case EffectStat::GROWTH_MOD: k.mods.growth_mod += eff.value; return true;
    case EffectStat::TAX_MOD: k.mods.tax_mod += eff.value; return true;
    case EffectStat::BUILDING_COST_MOD: k.mods.building_cost_mod += eff.value; return true;
    case EffectStat::ROAD_SPEED_MOD: k.mods.road_speed_mod += eff.value; return true;
    case EffectStat::REBELLION_RISK_MOD: k.mods.rebellion_risk_mod += eff.value; return true;
    case EffectStat::MAINTENANCE_MOD: k.mods.maintenance_mod += eff.value; return true;
    case EffectStat::ARMY_MAINTENANCE_MOD: k.mods.maintenance_mod += eff.value; return true;
    case EffectStat::WAR_EXHAUSTION_MOD: k.mods.war_exhaustion_mod += eff.value; return true;
    case EffectStat::POPULATION_CAP_MOD: k.mods.population_cap_mod += eff.value; return true;
    case EffectStat::STABILITY_REGEN_MOD: k.mods.stability_regen_mod += eff.value; return true;
    case EffectStat::EXPANSION_COST_MOD: k.mods.expansion_cost_mod += eff.value; return true;
    case EffectStat::SETTLEMENT_COST_MOD: k.mods.settlement_cost_mod += eff.value; return true;
    case EffectStat::MORTALITY_MOD: k.mods.mortality_mod += eff.value; return true;
    case EffectStat::DIPLOMACY: k.mods.diplomacy_mod += eff.value; return true;
    case EffectStat::SOIL_DEGRADE_PROB: k.mods.soil_degrade_mod += eff.value; return true;
    default: return false;
    }
}
void apply_effects(GameContext& ctx, Kingdom& k, const std::vector<Effect>& effects,
                   const std::string& target_override) {
    for (const Effect& eff : effects) {
        if (eff.chance < 1.0) {
            std::uniform_real_distribution<double> prob(0.0, 1.0);
            if (prob(ctx.global_rng) > eff.chance) continue;
        }
        if (!target_override.empty() && target_override != "self" && target_override != eff.target) continue;
        if (!target_override.empty() && target_override == "self" && eff.target != "self" && eff.target != "all") continue;

        // 缓存修正类效果统一走 apply_one_effect，避免与缓存重算逻辑重复
        if (apply_one_effect(k, eff)) continue;

        switch (eff.stat) {
        case EffectStat::FOOD:
            k.population.food += eff.value;
            break;
        case EffectStat::GOLD:
            k.economy.treasury += eff.value;
            break;
        case EffectStat::STABILITY:
            k.politics.stability = std::max(MIN_STABILITY, std::min(MAX_STABILITY, k.politics.stability + eff.value));
            break;
        case EffectStat::POPULATION: {
            if (std::abs(eff.value) <= 1.0) {
                for (auto& s : k.territory.settlements) {
                    int change = static_cast<int>(std::llround(s.population * eff.value));
                    s.population = std::max(Balance::MIN_SETTLEMENT_POP, s.population + change);
                }
            } else {
                int delta = static_cast<int>(eff.value);
                if (!k.territory.settlements.empty()) {
                    int per = delta / static_cast<int>(k.territory.settlements.size());
                    int rem = delta % static_cast<int>(k.territory.settlements.size());
                    for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
                        k.territory.settlements[i].population += per + (i == 0 ? rem : 0);
                        k.territory.settlements[i].population = std::max(Balance::MIN_SETTLEMENT_POP, k.territory.settlements[i].population);
                    }
                }
            }
            break;
        }
        case EffectStat::ARMY:
            k.military.infantry += eff.value;
            k.military.infantry = std::max(0.0, k.military.infantry);
            break;
        case EffectStat::RESEARCH_POINTS:
            k.tech.level += eff.value;
            k.tech.level = std::max(0.0, std::min(MAX_TECH_LEVEL, k.tech.level));
            break;
        case EffectStat::CULTURE_CHANGE_MOD:
            if (k.territory.settlements.empty()) {
                for (int i = 0; i < CULTURE_DIM; ++i) {
                    k.culture.values[i] = std::max(
                        0.0, std::min(1.0, k.culture.values[i] + eff.value * 0.1));
                }
            } else {
                for (Settlement& settlement : k.territory.settlements) {
                    for (int i = 0; i < CULTURE_DIM; ++i) {
                        settlement.local_culture[i] = std::max(
                            0.0, std::min(1.0,
                                settlement.local_culture[i] + eff.value * 0.1));
                    }
                }
                CultureWeightSystem::recompute_official(k);
            }
            break;
        case EffectStat::UNLOCK_FLAG:
            if (!eff.tag.empty()) {
                k.unlocked_flags.insert(eff.tag);
            }
            break;
        case EffectStat::TRIGGER_EVENT:
            if (eff.tag == "REVOLUTION") {
                GameContext::InternalEvent ev;
                ev.type = InternalEventType::REVOLUTION;
                ev.kingdom_id = k.id;
                ev.target_id = -1;
                ev.value = 0.0;
                ev.turn = 0; // 由调用者填充
                ev.sub_type = 0;
                ev.extra_data = "triggered_by_tech";
                ctx.eventQueue.push(ev);
            } else if (eff.tag == "REFORM") {
                k.politics.stability = std::min(MAX_STABILITY, k.politics.stability + eff.value);
            } else if (eff.tag == "TECH_REVOLUTION") {
                k.mods.research_mod *= (1.0 + eff.value);
            }
            break;
        default:
            break;
        }
    }
}
bool evaluate_condition(const Kingdom& k, const Condition& cond, int turn,
                        const GameContext* ctx) {
    double actual_value = 0.0;
    bool actual_bool = false;
    std::string actual_str = "";
    switch (cond.stat) {
    case ConditionStat::FOOD:
        actual_value = k.population.food;
        break;
    case ConditionStat::GOLD:
        actual_value = k.economy.treasury;
        break;
    case ConditionStat::POPULATION:
        actual_value = static_cast<double>(k.total_population());
        break;
    case ConditionStat::ARMY:
        actual_value = k.military.army();
        break;
    case ConditionStat::STABILITY:
        actual_value = k.politics.stability;
        break;
    case ConditionStat::TECH_LEVEL:
        actual_value = k.tech.level;
        break;
    case ConditionStat::FOOD_PER_POP: {
        int pop = k.total_population();
        actual_value = pop > 0 ? (k.population.food / pop) : 0.0;
        break;
    }
    case ConditionStat::AT_PEACE:
        actual_bool = ctx != nullptr
                          ? !SystemCalc::kingdom_at_war(*ctx, k)
                          : (k.war.timer == 0);
        break;
    case ConditionStat::AT_WAR:
        actual_bool = ctx != nullptr
                          ? SystemCalc::kingdom_at_war(*ctx, k)
                          : (k.war.timer > 0);
        break;
    case ConditionStat::HAS_BUILDING: {
        int wanted = cond.has_value_num ? static_cast<int>(std::llround(cond.value_num)) : -1;
        for (const auto& s : k.territory.settlements) {
            for (BuildingType bt : s.buildings) {
                int bt_id = static_cast<int>(bt);
                if (cond.has_value_num ? (bt_id == wanted)
                                       : (std::to_string(bt_id) == cond.value_str)) {
                    actual_bool = true;
                    break;
                }
            }
            if (actual_bool) break;
        }
        break;
    }
    case ConditionStat::HAS_TECH: {
        int wanted = cond.has_value_num ? static_cast<int>(std::llround(cond.value_num)) : -1;
        for (TechID tech : k.tech.owned) {
            int tech_id = static_cast<int>(tech);
            if (cond.has_value_num ? (tech_id == wanted)
                                   : (std::to_string(tech_id) == cond.value_str)) {
                actual_bool = true;
                break;
            }
        }
        break;
    }
    case ConditionStat::CULTURE_SIMILARITY:
        return false; // 需要上下文
    case ConditionStat::CIVILIZATION_LEVEL:
        actual_value = static_cast<double>(k.civilization.level);
        break;
    case ConditionStat::TAX_RATE:
        actual_value = k.politics.tax_rate;
        break;
    case ConditionStat::TURN:
        actual_value = static_cast<double>(turn);
        break;
    case ConditionStat::HAS_FLAG: {
        // 检查王国是否有该标签
        if (!cond.value_str.empty()) {
            actual_bool = (k.unlocked_flags.find(cond.value_str) != k.unlocked_flags.end());
        } else {
            actual_bool = false;
        }
        break;
    }
    default:
        return false;
    }
    if (cond.has_value_num) {
        if (cond.op == ">")  return actual_value > cond.value_num;
        if (cond.op == "<")  return actual_value < cond.value_num;
        if (cond.op == ">=") return actual_value >= cond.value_num;
        if (cond.op == "<=") return actual_value <= cond.value_num;
        if (cond.op == "==") return std::abs(actual_value - cond.value_num) < 1e-9;
        if (cond.op == "!=") return std::abs(actual_value - cond.value_num) >= 1e-9;
    }
    if (cond.has_value_bool) {
        if (cond.op == "==") return actual_bool == cond.value_bool;
        if (cond.op == "!=") return actual_bool != cond.value_bool;
    }
    if (!cond.value_str.empty()) {
        if (cond.op == "==") return actual_str == cond.value_str;
        if (cond.op == "!=") return actual_str != cond.value_str;
    }
    return false;
}
std::string format_time(int turn) {
    int total_months = turn * 3;
    int year = total_months / 12 + 1;
    int month = total_months % 12 + 1;
    int day = (turn * 3) % 3 * 10 + 1;
    std::ostringstream oss;
    oss << "第" << year << "年" << month << "月" << day << "日";
    return oss.str();
}
std::string building_name(BuildingType type) {
    for (const auto& bd : globalBuildingData) {
        if (bd.type == type) return bd.name;
    }
    return "未知建筑";
}
bool optional_feature_enabled(const char* name) {
    const char* value = std::getenv(name);
    return value != nullptr && value[0] != '\0' && std::string(value) != "0";
}
