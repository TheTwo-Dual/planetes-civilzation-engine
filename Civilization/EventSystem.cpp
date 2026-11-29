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
#include "WorldData.h"
#include "EventSystem.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "Common.h"
#include "DataRegistry.h"

static std::unordered_map<int, std::unordered_map<int, int>> event_cooldowns;


bool event_on_cooldown(int event_id, int kingdom_id, int current_turn, int cooldown) {
    auto it_kingdom = event_cooldowns.find(event_id);
    if (it_kingdom == event_cooldowns.end()) return false;
    auto it_turn = it_kingdom->second.find(kingdom_id);
    if (it_turn == it_kingdom->second.end()) return false;
    return (current_turn - it_turn->second) < cooldown;
}
void mark_event_triggered(int event_id, int kingdom_id, int turn) {
    event_cooldowns[event_id][kingdom_id] = turn;
}
void check_global_events(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    // 获取当前月份（假设每年1月调用）
    int total_months = turn * 3;
    int current_month = total_months % 12;
    if (current_month != 0) return;  // 仅在每年1月检查

    for (auto& ge : globalGlobalEvents) {
        // 检查是否处于冷却期
        if (ge.global_cooldown > 0 && ge.last_triggered_turn != -1 &&
            (turn - ge.last_triggered_turn) < ge.global_cooldown) {
            continue;
        }
        // 若仅触发一次且已触发，跳过
        if (ge.is_one_time && ge.triggered_once) continue;

        // 执行条件检查
        if (!ge.condition(kingdoms, world, turn)) continue;

        // 条件满足，触发事件
        ge.last_triggered_turn = turn;
        ge.triggered_once = true;

        // 对每个存活王国应用效果
        for (auto& k : kingdoms) {
            if (!k.alive) continue;
            apply_effects(ctx, k, ge.effects);
        }

        // 记录事件
        std::string desc = ge.description;
        // 可以替换占位符，这里不扩展
        EventRecord event(turn, format_time(turn), EventType::INTERNATIONAL, -1, desc, true);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] 全球事件触发: " << ge.name << " - " << desc << std::endl;

        // 若事件仅触发一次，或设置了冷却，则不再检查其他事件（可让多个事件同时触发，但为控制节奏，每次只触发一个）
        // 这里我们每次只触发一个事件（避免多事件同时爆发），按优先级可调整顺序
        break;  // 每次只触发一个
    }
}
void process_domestic_events(GameContext& ctx, Kingdom& k, int turn) {
    int triggered = 0;
    std::uniform_real_distribution<double> prob(0.0, 1.0);

    for (EventTemplate& ev : globalEventTemplates) {
        if (triggered >= MAX_DOMESTIC_EVENTS_PER_TURN) break;
        if (ev.scope != "domestic") continue;
        if (!ev.record) continue;
        if (event_on_cooldown(ev.id, k.id, turn, ev.cooldown)) continue;

        bool conditions_met = true;
        for (const Condition& cond : ev.conditions) {
            if (!evaluate_condition(k, cond, turn)) {
                conditions_met = false;
                break;
            }
        }
        if (!conditions_met) continue;

        if (prob(ctx.global_rng) < ev.probability) {
            apply_effects(ctx, k, ev.effects);
            mark_event_triggered(ev.id, k.id, turn);
            std::string desc = ev.message;
            size_t pos = desc.find("{kingdom}");
            if (pos != std::string::npos) desc.replace(pos, 9, k.name);
            EventRecord event(turn, format_time(turn),
                              ev.type, k.id, desc, false);
            ctx.globalEventLog.push_back(event);
            std::cout << "[" << turn << "] " << desc << std::endl;
            triggered++;
        }
    }
}
void process_hidden_events(GameContext& ctx, Kingdom& k, int turn) {
    int triggered = 0;
    std::uniform_real_distribution<double> prob(0.0, 1.0);

    for (EventTemplate& ev : globalEventTemplates) {
        if (triggered >= MAX_HIDDEN_EVENTS_PER_TURN) break;
        if (ev.scope != "hidden") continue;
        if (event_on_cooldown(ev.id, k.id, turn, ev.cooldown)) continue;

        bool conditions_met = true;
        for (const Condition& cond : ev.conditions) {
            if (!evaluate_condition(k, cond, turn)) {
                conditions_met = false;
                break;
            }
        }
        if (!conditions_met) continue;

        if (prob(ctx.global_rng) < ev.probability) {
            apply_effects(ctx, k, ev.effects);
            mark_event_triggered(ev.id, k.id, turn);
            triggered++;
        }
    }
}
bool is_settlement_affected_by_disaster(const Settlement& s, const WorldData& world,
                                        const EventTemplate& ev, double& intensity) {
    int x = s.pos.x, y = s.pos.y;
    intensity = 0.0;  // 默认无影响

    if (ev.name == "火山爆发") {
        // 检查火山活动强度（LAYER_VOLCANIC 值 0~2）
        double vol = world.get(LAYER_VOLCANIC, x, y);
        if (vol > 0.0) {
            intensity = vol / 2.0;  // 归一化到0~1
            return true;
        }
        // 也可检查周围一定半径内是否有火山（简化略）
        return false;
    }
    else if (ev.name == "洪水") {
        double elev = world.get(LAYER_ELEVATION, x, y);
        double precip = world.get(LAYER_PRECIP, x, y);
        // 海拔<10且降水>1000 或 海拔<5且降水>800 等
        if (elev < 10.0 && precip > 1000.0) {
            intensity = std::min(1.0, (10.0 - elev) / 10.0 * 0.5 + (precip - 1000.0) / 1000.0 * 0.5);
            return true;
        }
        if (elev < 5.0 && precip > 800.0) {
            intensity = std::min(1.0, (5.0 - elev) / 5.0 * 0.5 + (precip - 800.0) / 800.0 * 0.5);
            return true;
        }
        return false;
    }
    else if (ev.name == "干旱") {
        double aridity = world.get(LAYER_ARIDITY, x, y);
        double precip = world.get(LAYER_PRECIP, x, y);
        // 干旱指数>2 或 降水<300
        if (aridity > 2.0 || precip < 300.0) {
            intensity = std::min(1.0, (aridity - 2.0) / 3.0 * 0.7 + (300.0 - precip) / 300.0 * 0.3);
            return true;
        }
        return false;
    }
    else if (ev.name == "地震") {
        // 地震受基岩类型影响：沉积岩和火山岩更易受灾
        int bedrock = static_cast<int>(world.get(LAYER_BEDROCK, x, y));
        double base_prob = 0.0;
        if (bedrock == static_cast<int>(BedrockType::SEDIMENTARY)) base_prob = 0.8;
        else if (bedrock == static_cast<int>(BedrockType::VOLCANIC)) base_prob = 0.7;
        else if (bedrock == static_cast<int>(BedrockType::METAMORPHIC)) base_prob = 0.4;
        else base_prob = 0.3;
        // 结合地形坡度修正
        double slope = world.get(LAYER_SLOPE, x, y);
        if (slope > 0.5) base_prob += 0.2;
        intensity = std::min(1.0, base_prob);
        return (intensity > 0.3);  // 只有强度>0.3才视为受灾
    }
    else if (ev.name == "瘟疫") {
        // 瘟疫与人口密度相关（定居点人口/该格承载力？简化使用人口数）
        int pop = s.population;
        if (pop > 100) {
            intensity = std::min(1.0, (pop - 100) / 400.0 * 0.8 + 0.2);
            return true;
        }
        return false;
    }
    else if (ev.name == "暴风雪") {
        double elev = world.get(LAYER_ELEVATION, x, y);
        int biome = static_cast<int>(world.get(LAYER_BIOME, x, y));
        bool cold_biome = (biome == static_cast<int>(Biome::SNOW_PLAINS) ||
                           biome == static_cast<int>(Biome::SNOW_FOREST) ||
                           biome == static_cast<int>(Biome::TUNDRA) ||
                           biome == static_cast<int>(Biome::ICE_CAP) ||
                           biome == static_cast<int>(Biome::GLACIER));
        if (elev > 100.0 || cold_biome) {
            intensity = std::min(1.0, (elev - 100.0) / 200.0 * 0.6 + (cold_biome ? 0.4 : 0.0));
            return true;
        }
        return false;
    }
    // 其他灾害可扩展
    return false;
}
void recover_disaster_environment(Kingdom& k, WorldData& world, int turn) {
    for (auto it = k.disaster.npp_penalty.begin(); it != k.disaster.npp_penalty.end(); ) {
        it->second -= Balance::DISASTER_RECOVERY_RATE;
        if (it->second < 0.0) it->second = 0.0;
        int idx = it->first;
        int x = idx % WORLD_WIDTH, y = idx / WORLD_WIDTH;
        double current_npp = world.get(LAYER_NPP, x, y);
        double original_estimate = current_npp / (1.0 - it->second + 0.001);
        double recovered = original_estimate * Balance::DISASTER_RECOVERY_RATE;
        world.set(LAYER_NPP, x, y, std::min(original_estimate, current_npp + recovered));
        if (it->second == 0.0) it = k.disaster.npp_penalty.erase(it);
        else ++it;
    }
    for (auto it = k.disaster.soil_penalty.begin(); it != k.disaster.soil_penalty.end(); ) {
        it->second -= Balance::DISASTER_RECOVERY_RATE * 0.5;
        if (it->second < 0.0) it->second = 0.0;
        int idx = it->first;
        int x = idx % WORLD_WIDTH, y = idx / WORLD_WIDTH;
        double current_soil = world.get(LAYER_SOIL_FERT, x, y);
        world.set(LAYER_SOIL_FERT, x, y, std::min(5.0, current_soil + Balance::DISASTER_RECOVERY_RATE * 0.5));
        if (it->second == 0.0) it = k.disaster.soil_penalty.erase(it);
        else ++it;
    }
}
void destroy_buildings_prioritized(GameContext& ctx, Settlement& s, int count) {
    if (s.buildings.empty() || count <= 0) return;
    // 定义脆弱建筑类别（优先摧毁）
    std::vector<BuildingType> fragile = {
        BuildingType::FARM,
        BuildingType::GRANARY,
        BuildingType::IRRIGATION_DITCH,
        BuildingType::WINDMILL,
        BuildingType::GREENHOUSE,
        BuildingType::WELL,
        BuildingType::WATCHTOWER,
        BuildingType::TEMPLE,
        BuildingType::MONUMENT
    };
    std::vector<BuildingType> normal = {
        BuildingType::MARKET,
        BuildingType::MARKET_SQUARE,
        BuildingType::TRADING_POST,
        BuildingType::MINT,
        BuildingType::GUILD_HALL,
        BuildingType::WAREHOUSE,
        BuildingType::TAVERN,
        BuildingType::BARRACKS,
        BuildingType::TRAINING_GROUND,
        BuildingType::ARCHERY_RANGE,
        BuildingType::STABLE,
        BuildingType::SIEGE_WORKSHOP,
        BuildingType::WALL,
        BuildingType::FORTRESS,
        BuildingType::MOAT,
        BuildingType::ACADEMY,
        BuildingType::LIBRARY,
        BuildingType::UNIVERSITY,
        BuildingType::OBSERVATORY,
        BuildingType::SAGE_HALL,
        BuildingType::CATHEDRAL,
        BuildingType::THEATER,
        BuildingType::ARENA,
        BuildingType::HOSPITAL,
        BuildingType::ORPHANAGE,
        BuildingType::BATHHOUSE,
        BuildingType::AQUEDUCT,
        BuildingType::HARBOR,
        BuildingType::SHIPYARD,
        BuildingType::LIGHTHOUSE,
        BuildingType::FISHERY,
        BuildingType::MINE,
    };
    // 分类当前建筑
    std::vector<BuildingType> fragile_present, normal_present;
    for (BuildingType bt : s.buildings) {
        if (std::find(fragile.begin(), fragile.end(), bt) != fragile.end())
            fragile_present.push_back(bt);
        else
            normal_present.push_back(bt);
    }
    // 先摧毁脆弱建筑
    std::shuffle(fragile_present.begin(), fragile_present.end(), ctx.global_rng);
    int destroyed = 0;
    for (BuildingType bt : fragile_present) {
        if (destroyed >= count) break;
        auto it = std::find(s.buildings.begin(), s.buildings.end(), bt);
        if (it != s.buildings.end()) {
            s.buildings.erase(it);
            destroyed++;
        }
    }
    // 若还需摧毁，从普通建筑中随机删
    if (destroyed < count) {
        std::shuffle(normal_present.begin(), normal_present.end(), ctx.global_rng);
        for (BuildingType bt : normal_present) {
            if (destroyed >= count) break;
            auto it = std::find(s.buildings.begin(), s.buildings.end(), bt);
            if (it != s.buildings.end()) {
                s.buildings.erase(it);
                destroyed++;
            }
        }
    }
}
void apply_disasters(GameContext& ctx, Kingdom& k, const WorldData& world, int turn) {
    if (turn < 20) return;
    int triggered = 0;
    std::uniform_real_distribution<double> prob(0.0, 1.0);

    for (EventTemplate& ev : globalEventTemplates) {
        if (triggered >= MAX_DISASTERS_PER_TURN) break;
        if (ev.type != EventType::DISASTER) continue;
        if (ev.scope != "domestic") continue;
        if (event_on_cooldown(ev.id, k.id, turn, ev.cooldown)) continue;

        // 检查王国整体条件（如果有）
        bool conditions_met = true;
        for (const Condition& cond : ev.conditions) {
            if (!evaluate_condition(k, cond, turn)) {
                conditions_met = false;
                break;
            }
        }
        if (!conditions_met) continue;

        // 收集受影响的定居点及其强度
        struct AffectedSettlement {
            int index;
            double intensity;
        };
        std::vector<AffectedSettlement> affected;
        for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
            double intensity = 0.0;
            if (is_settlement_affected_by_disaster(k.territory.settlements[i], world, ev, intensity)) {
                affected.push_back({static_cast<int>(i), intensity});
            }
        }
        if (affected.empty()) continue;

        // 触发判定（使用模板基础概率，可结合强度调整）
        double trigger_prob = ev.probability;
        // 若平均强度较高，增加触发概率（可选）
        double avg_intensity = 0.0;
        for (auto& a : affected) avg_intensity += a.intensity;
        avg_intensity /= affected.size();
        trigger_prob *= (0.8 + 0.4 * avg_intensity); // 强度高则更易触发
        trigger_prob = std::min(1.0, trigger_prob);
        // 全球变暖：灾害触发概率翻倍
        if (ctx.climate_epoch == ClimateEpoch::GLOBAL_WARMING) {
            trigger_prob = std::min(1.0, trigger_prob * 2.0);
        }

        if (prob(ctx.global_rng) >= trigger_prob) continue;

        // ---- 灾害触发 ----
        mark_event_triggered(ev.id, k.id, turn);

        // 从模板中提取基础效果值（负值表示损失）
        double base_pop_loss_ratio = 0.0;
        double base_gold_loss = 0.0;
        double base_stab_loss = 0.0;
        for (const Effect& eff : ev.effects) {
            if (eff.stat == EffectStat::POPULATION) base_pop_loss_ratio = eff.value;
            else if (eff.stat == EffectStat::GOLD) base_gold_loss = eff.value;
            else if (eff.stat == EffectStat::STABILITY) base_stab_loss = eff.value;
        }

        // 对每个受影响的定居点应用效果（强度加权）
        for (auto& a : affected) {
            Settlement& s = k.territory.settlements[a.index];
            double intensity = a.intensity;
            // 人口损失（按比例，强度越大损失越大）
            if (base_pop_loss_ratio < 0.0) {
                double loss_ratio = (-base_pop_loss_ratio) * (0.5 + 0.5 * intensity);
                int reduction = static_cast<int>(std::llround(s.population * loss_ratio));
                s.population = std::max(Balance::MIN_SETTLEMENT_POP, s.population - reduction);
            }
            // 金币损失（按强度加权，且根据定居点人口规模调整）
            if (base_gold_loss < 0.0) {
                double gold_multiplier = 0.5 + 0.5 * intensity;
                // 根据定居点人口调整金币损失（大城损失更多）
                double pop_factor = std::min(1.0, s.population / 100.0);
                double loss = (-base_gold_loss) * gold_multiplier * (0.5 + 0.5 * pop_factor);
                k.economy.gold = std::max(0.0, k.economy.gold - loss);
            }
            // 稳定度损失
            if (base_stab_loss < 0.0) {
                double stab_loss = (-base_stab_loss) * (0.5 + 0.5 * intensity);
                k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - stab_loss);
            }

            // 建筑摧毁：1~2个，强度高时摧毁更多
            int destroy_count = 1 + static_cast<int>(intensity * 2); // 1~3个
            destroy_count = std::min(destroy_count, static_cast<int>(s.buildings.size()));
            if (destroy_count > 0) {
                destroy_buildings_prioritized(ctx, s, destroy_count);
            }

            // 环境后效：降低NPP和土壤肥力（记录惩罚）
            int idx = linear_index(s.pos.x, s.pos.y, WORLD_WIDTH);
            double npp_penalty = intensity * Balance::NPP_DISASTER_REDUCTION;
            double soil_penalty = intensity * Balance::SOIL_DISASTER_REDUCTION;
            if (npp_penalty > 0.01) {
                // 累加惩罚（多次灾害可叠加）
                k.disaster.npp_penalty[idx] = std::min(1.0, k.disaster.npp_penalty[idx] + npp_penalty);
            }
            if (soil_penalty > 0.01) {
                k.disaster.soil_penalty[idx] = std::min(5.0, k.disaster.soil_penalty[idx] + soil_penalty);
            }
        }

        // 记录事件（包含受影响定居点数和最大强度）
        std::string desc = ev.message;
        size_t pos = desc.find("{kingdom}");
        if (pos != std::string::npos) {
            desc.replace(pos, 9, k.name);
            desc += "（影响 " + std::to_string(affected.size()) + " 个定居点，最大强度 " +
                    std::to_string(affected.front().intensity) + "）";
        }
        EventRecord event(turn, format_time(turn),
                          ev.type, k.id, desc, false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << desc << std::endl;

        triggered++;
    }
}
