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
#include "Common.h"
#include "TechData.h"
#include "BuildingData.h"
#include "GlobalState.h"
#include "ReligionSystem.h"
#include "CultureData.h"
#include "DataRegistry.h"

void Kingdom::update_cached_effects(GameContext& ctx) {
    // ---------- 1. 重置所有缓存为基准值 ----------
    mods.food_mod = 1.0;
    mods.gold_mod = 1.0;
    mods.military_mod = 1.0;
    mods.research_mod = 1.0;
    mods.growth_mod = 1.0;
    mods.defense_bonus = 0.0;
    mods.attack_bonus = 0.0;
    mods.tax_mod = 1.0;
    mods.building_cost_mod = 1.0;
    mods.road_speed_mod = 1.0;
    mods.rebellion_risk_mod = 1.0;
    mods.maintenance_mod = 1.0;
    mods.stability_regen_mod = 1.0;
    mods.expansion_cost_mod = 1.0;
    mods.settlement_cost_mod = 1.0;
    mods.population_cap_mod = 1.0;
    mods.war_exhaustion_mod = 1.0;
    mods.mortality_mod = 1.0;
    mods.diplomacy_mod = 0.0;
    mods.soil_degrade_mod = 0.0;
    mods.research_points_flat = 0.0;
    mods.culture_change_mod = 0.0;

    // 命名文化传统提供长期、可叠加的初始倾向；未启用命名文化时 key 为空。
    if (!culture.key.empty()) {
        const CultureDefinition* def = CultureData::find(culture.key);
        if (def != nullptr) {
            mods.food_mod *= def->food_mod;
            mods.gold_mod *= def->gold_mod;
            mods.military_mod *= def->military_mod;
            mods.research_mod *= def->research_mod;
            mods.growth_mod *= def->growth_mod;
            mods.diplomacy_mod += def->diplomacy_mod;
            mods.culture_change_mod += def->culture_change_mod;
        }
    }

    // 建筑/科技中的持续型效果统一在此累加：
    // - apply_one_effect 能处理的（缓存修正类）由其直接写入 mods 并返回 true；
    // - 返回 false 的效果若是持续型的（研究点、文化变迁），计入对应的缓存字段，
    //   由科技/文化系统按回合消费，避免建筑效果"定义了却不生效"。
    auto accumulate_effect = [this](const Effect& eff) {
        if (apply_one_effect(*this, eff)) return;
        switch (eff.stat) {
        case EffectStat::RESEARCH_POINTS:
            mods.research_points_flat += eff.value;
            break;
        case EffectStat::CULTURE_CHANGE_MOD:
            mods.culture_change_mod += eff.value;
            break;
        default:
            // 其余为一次性效果（STABILITY/FOOD/GOLD/POPULATION/ARMY 等），
            // 由对应系统按需扫描处理，这里不重复累加。
            break;
        }
    };

    // ---------- 2. 累加建筑效果 ----------
    for (const auto& s : territory.settlements) {
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt) {
                    for (const Effect& eff : bd.effects) {
                        accumulate_effect(eff);
                    }
                    break;
                }
            }
        }
    }

    // ---------- 3. 累加科技效果 ----------
    for (TechID tech_id : tech.owned) {
        for (const TechNode& tech : globalTechPool) {
            if (tech.id == tech_id) {
                for (const Effect& eff : tech.effects) {
                    accumulate_effect(eff);
                }
                break;
            }
        }
    }

    // ---------- 3.5 关键标签驱动的规则修正（每次重算，避免重复累加） ----------
    if (has_flag("banking")) mods.gold_mod += 0.05;
    if (has_flag("coinage")) mods.tax_mod += 0.03;
    if (has_flag("bureaucracy")) mods.tax_mod += 0.04;
    if (has_flag("harbor_tech")) mods.gold_mod += 0.03;
    if (has_flag("caravel")) mods.gold_mod += 0.05;
    if (has_flag("crop_rotation")) mods.soil_degrade_mod -= 0.30;
    if (has_flag("terrace_farming")) mods.soil_degrade_mod -= 0.10;
    if (has_flag("heavy_plow")) mods.food_mod += 0.05;
    if (has_flag("agrarian")) mods.population_cap_mod += 0.05;
    if (has_flag("sanitation")) mods.mortality_mod -= 0.15;
    if (has_flag("anatomy")) mods.mortality_mod -= 0.10;
    if (has_flag("surgery")) mods.mortality_mod -= 0.10;
    if (has_flag("epidemiology")) mods.mortality_mod -= 0.15;
    if (has_flag("alchemy")) mods.research_mod += 0.03;
    if (has_flag("printing")) mods.research_mod += 0.10;
    if (has_flag("humanism")) mods.research_mod += 0.05;
    if (has_flag("drilled")) mods.military_mod += 0.05;
    if (has_flag("siege_engineering")) mods.attack_bonus += 0.05;
    if (has_flag("fortified")) mods.defense_bonus += 0.05;
    if (has_flag("naval_warfare")) mods.attack_bonus += 0.03;
    if (has_flag("gunpowder")) mods.attack_bonus += 0.10;
    if (has_flag("professional_army")) mods.maintenance_mod -= 0.10;
    if (has_flag("feudal")) mods.maintenance_mod -= 0.05;
    if (has_flag("centralized")) mods.rebellion_risk_mod -= 0.05;
    if (has_flag("constitutional")) mods.rebellion_risk_mod -= 0.05;
    if (has_flag("democracy")) mods.stability_regen_mod += 0.10;
    if (has_flag("organized_religion")) mods.stability_regen_mod += 0.05;
    if (has_flag("compass")) mods.road_speed_mod += 0.03;

    switch (politics.gov_type) {
    case GovernmentType::FEUDAL:
        mods.maintenance_mod -= 0.15;
        mods.tax_mod -= 0.1;
        break;
    case GovernmentType::ABSOLUTISM:
        mods.rebellion_risk_mod -= 0.2;
        mods.research_mod -= 0.1;
        break;
    case GovernmentType::REPUBLICAN:
        mods.gold_mod += 0.15;
        mods.military_mod -= 0.1;
        break;
    case GovernmentType::DEMOCRACY:
        mods.growth_mod += 0.1;
        mods.research_mod += 0.15;
        break;
    default:
        break;
    }

    switch (politics.religion_type) {
    case ReligionType::POLYTHEIST:
        mods.stability_regen_mod += 0.05;
        mods.culture_change_mod += 0.1;
        break;
    case ReligionType::MONOTHEIST:
        mods.military_mod += 0.1;
        mods.research_mod -= 0.05;
        break;
    case ReligionType::HUMANIST:
        mods.research_mod += 0.1;
        mods.rebellion_risk_mod -= 0.05;
        break;
    default:
        break;
    }

    if (politics.noble_power > 60.0) {
        mods.military_mod += 0.1;
        mods.tax_mod -= 0.1;
    }
    if (politics.merchant_power > 60.0) {
        mods.gold_mod += 0.15;
        mods.mortality_mod += 0.1;
    }
    if (politics.clergy_power > 60.0) {
        mods.stability_regen_mod += 0.1;
        mods.research_mod -= 0.15;
    }
    if (mods.mortality_mod < 0.2) mods.mortality_mod = 0.2;
    if (mods.mortality_mod > 2.0) mods.mortality_mod = 2.0;

    // ---------- 4. 应用文明等级持久修正系数 ----------
    // civilization.effect_mod 由 update_civilization_level(ctx) 维护，范围 0.3 ~ 2.0
    // 低文明惩罚（系数小于1），高文明加成（系数大于1）
    mods.growth_mod = std::max(0.6, mods.growth_mod);
    
    mods.food_mod *= civilization.effect_mod;
    mods.gold_mod *= civilization.effect_mod;
    mods.military_mod *= civilization.effect_mod;
    mods.research_mod *= civilization.effect_mod;
    mods.research_points_flat *= civilization.effect_mod;
    mods.growth_mod *= civilization.effect_mod;
    mods.defense_bonus *= civilization.effect_mod;      // 防御加成也受文明影响
    mods.attack_bonus *= civilization.effect_mod;
    mods.tax_mod *= civilization.effect_mod;
    mods.building_cost_mod /= civilization.effect_mod;   // 注意：成本系数，文明越高成本越低（但该值越大表示成本增加，所以乘以系数可能不合理，我们改为成本 = 基础 / civilization.effect_mod？这里保持简单，直接相乘，后续可调整）
    if (mods.building_cost_mod < 0.3) mods.building_cost_mod = 0.3;
    if (mods.building_cost_mod > 3.0) mods.building_cost_mod = 3.0;
    mods.road_speed_mod *= civilization.effect_mod;
    // 叛乱风险：文明越低，风险越高（系数大于1）
    mods.rebellion_risk_mod *= 1.0 + (1.0 - civilization.effect_mod) * 0.5;  // 当civ_effect_mod=0.5时，风险=1.25；=1.0时，风险=1.0；=1.5时，风险=0.75
    mods.maintenance_mod *= civilization.effect_mod;    // 维护费受文明影响
    // 政策：重商主义、战争领主、启蒙
    auto it = ctx.kingdom_policies.find(id);
    if (it != ctx.kingdom_policies.end()) {
        switch (it->second) {
            case Policy::MERCHANT:
                mods.food_mod *= 0.9;  // -10% 粮食产出
                mods.gold_mod *= 1.3;  // +30% 贸易税收
                break;
            case Policy::WAR_LORD:
                mods.maintenance_mod *= 0.8; // -20% 军队维护费
                mods.population_cap_mod *= 1.2; // +20% 人口上限
                break;
            case Policy::ENLIGHTENED:
                mods.research_mod *= 1.3; // +30% 科研点
                break;
        }
    }
    if (story_research_mod != 0.0) {
        mods.research_mod *= (1.0 + story_research_mod);
    }

    // FR-5A3: doctrine modifiers must be applied after the base modifier reset.
    ReligionSystem::apply_doctrine_modifiers(ctx, *this);

    // 同步标签：遍历所有已拥有科技，将 UNLOCK_FLAG 效果中的 tag 加入集合（集合自动去重）
    for (TechID tid : tech.owned) {
        for (const TechNode& tech : globalTechPool) {
            if (tech.id == tid) {
                for (const Effect& eff : tech.effects) {
                    if (eff.stat == EffectStat::UNLOCK_FLAG && !eff.tag.empty()) {
                        unlocked_flags.insert(eff.tag);
                    }
                }
                break;
            }
        }
    }
}

bool Kingdom::has_coastal_settlement(const WorldData& world) const {
    // 任一定居点八邻域内存在海洋格（海拔 <= 0）即视为沿海。
    const int dx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
    const int dy[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    for (const auto& s : territory.settlements) {
        for (int d = 0; d < 8; ++d) {
            int nx = s.pos.x + dx[d];
            int ny = s.pos.y + dy[d];
            if (!world.inside(nx, ny)) continue;
            if (world.get(LAYER_ELEVATION, nx, ny) <= 0.0) return true;
        }
    }
    return false;
}

double Kingdom::get_mortality_rate() const {
    // 基准死亡率经医疗科技/卫生条件修正，范围 0.2~2.0 倍
    double rate = 0.010 * mods.mortality_mod;
    return std::max(0.0, std::min(0.5, rate));
}

bool Kingdom::has_flag(const std::string& flag) const {
    return unlocked_flags.find(flag) != unlocked_flags.end();
}
