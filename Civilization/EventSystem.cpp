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
#include "ScriptHooks.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "Common.h"
#include "DataRegistry.h"
#include "PersonDecisionSystem.h"
#include "NarrativeSystem.h"
#include "NameGenerator.h"
#include "PersonSystem.h"

namespace {

constexpr int WORLD_FAMINE_DEATH_THRESHOLD = 50;
constexpr int WORLD_PLAGUE_DEATH_THRESHOLD = 10;
constexpr int WORLD_MIGRATION_THRESHOLD = 200;
constexpr int GOLDEN_AGE_STREAK_YEARS = 1;
constexpr double GOLDEN_AGE_STABILITY = 45.0;
constexpr double GOLDEN_AGE_TECH = 1.0;
constexpr double WORLD_RELIGION_SHARE = 0.55;
constexpr int WORLD_RELIGION_MIN_TURN = 20;
constexpr int MASS_EXTINCTION_DROP = 2;
constexpr double WORLD_TECH_THRESHOLD = 2.0;

std::string format_tech_level(double level) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << level;
    return out.str();
}

std::string religion_label(ReligionType religion) {
    switch (religion) {
    case ReligionType::PAGAN: return "原始信仰";
    case ReligionType::POLYTHEIST: return "多神教";
    case ReligionType::MONOTHEIST: return "一神教";
    case ReligionType::HUMANIST: return "人文主义";
    }
    return "未知信仰";
}

void emit_world_event(GameContext& ctx, EventType type, const std::string& name,
                      const std::string& text, int turn,
                      const std::vector<int>& involved) {
    EventRecord event(turn, format_time(turn), type,
                      involved.empty() ? -1 : involved.front(), text, true);
    event.name = name;
    event.involved_kingdom_ids = involved;
    ctx.push_global_event(event);
    std::cout << "[" << turn << "] " << event.description << std::endl;
}

std::string world_event_name(const char* type) {
    return NameGenerator::generate_epic_event_name("", "", type);
}

}  // namespace

static std::map<int, std::map<int, int>> event_cooldowns;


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
void reset_event_cooldowns() {
    event_cooldowns.clear();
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
        if (ev.is_story) continue;
        // 瘟疫由年度聚落波次统一处理；其他灾害仍保留原有事件通道。
        if (ev.name == "瘟疫") continue;
        if (ev.scope != "domestic") continue;
        if (!ev.record) continue;
        if (event_on_cooldown(ev.id, k.id, turn, ev.cooldown)) continue;

        bool conditions_met = true;
        for (const Condition& cond : ev.conditions) {
            if (!evaluate_condition(k, cond, turn, &ctx)) {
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
        if (ev.is_story) continue;
        if (ev.name == "瘟疫") continue;
        if (ev.scope != "hidden") continue;
        if (event_on_cooldown(ev.id, k.id, turn, ev.cooldown)) continue;

        bool conditions_met = true;
        for (const Condition& cond : ev.conditions) {
            if (!evaluate_condition(k, cond, turn, &ctx)) {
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
        // Z21: 瘟疫只由聚落自身的卫生度决定，不再把全国人口当成一个整体。
        if (s.population > 100 && s.sanitation < 45.0) {
            intensity = std::min(1.0, (45.0 - s.sanitation) / 45.0);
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
namespace {

double settlement_building_capacity_bonus(const Settlement& s) {
    double bonus = 0.0;
    for (BuildingType bt : s.buildings) {
        switch (bt) {
            case BuildingType::FARM:             bonus += 140.0; break;
            case BuildingType::GRANARY:          bonus += 100.0; break;
            case BuildingType::IRRIGATION_DITCH: bonus += 100.0; break;
            case BuildingType::GREENHOUSE:       bonus += 120.0; break;
            case BuildingType::WINDMILL:         bonus += 60.0;  break;
            case BuildingType::FISHERY:          bonus += 100.0; break;
            default: break;
        }
    }
    return bonus;
}

}  // namespace

double settlement_carrying_capacity(const Settlement& s) {
    // 小城靠周边农田即可养活；大城市需要更多仓储、灌溉与渔业设施。
    return std::max(100.0, 500.0 + s.tier * 500.0 + settlement_building_capacity_bonus(s));
}

double settlement_sanitation_score(const Kingdom& k, const Settlement& s) {
    // 城市卫生不能高于王国整体公共卫生水平太多；全国性缺医少药会拖累每座城。
    double score = std::min(100.0, k.population.sanitation + 5.0);
    const double density_threshold = 450.0 + std::max(0, s.tier - 1) * 250.0;
    if (s.population > density_threshold) {
        score -= (s.population - density_threshold) / 5.0;
    } else if (s.population > 350) {
        score -= (s.population - 350) / 25.0;
    }
    // 绝对人口也会压低卫生：即便城市等级高，人口密集的城区仍更易滋生疫病。
    score -= std::min(60.0, s.population / 8.0);

    double positive_bonus = 0.0;
    for (BuildingType bt : s.buildings) {
        if (bt == BuildingType::AQUEDUCT)  positive_bonus += 20.0;
        if (bt == BuildingType::BATHHOUSE) positive_bonus += 15.0;
        if (bt == BuildingType::HOSPITAL)  positive_bonus += 20.0;
    }
    for (TechID tid : k.tech.owned) {
        if (tid == TechID::PUBLIC_SANITATION) positive_bonus += 15.0;
        if (tid == TechID::EPIDEMIOLOGY)      positive_bonus += 15.0;
    }
    score += std::min(45.0, positive_bonus);
    score -= std::max(0, s.tier - 1) * 12.0;
    return std::max(0.0, std::min(100.0, score));
}

bool trigger_settlement_famine(GameContext& ctx, Kingdom& k, int turn,
                               const std::string& cause) {
    if (k.territory.settlements.empty()) return false;
    const int total_pop = k.total_population();
    if (total_pop <= 0) return false;
    const double food_ratio = k.population.food / static_cast<double>(total_pop);

    int best_index = -1;
    double best_severity = 0.0;
    for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
        Settlement& s = k.territory.settlements[i];
        if (s.famine_cooldown_until > turn) continue;
        const double pressure = s.population / settlement_carrying_capacity(s);
        const double supply_gap = std::max(0.0, 0.65 - food_ratio) / 0.65;
        const double capacity_gap = std::max(0.0, pressure - 1.0);
        const double severity = std::max(supply_gap, capacity_gap);
        if (severity <= 0.0) continue;
        if (severity > best_severity) {
            best_severity = severity;
            best_index = static_cast<int>(i);
        }
    }
    if (best_index < 0) return false;

    Settlement& s = k.territory.settlements[best_index];
    const double loss_ratio = std::min(0.10, 0.03 + 0.04 * best_severity);
    int reduction = static_cast<int>(std::llround(s.population * loss_ratio));
    reduction = std::min(reduction, s.population - Balance::MIN_SETTLEMENT_POP);
    reduction = std::max(0, reduction);
    if (reduction <= 0) return false;
    s.population -= reduction;
    if (!s.age_groups.empty()) s.sync_age_groups_to_population(ctx);
    record_world_famine_deaths(ctx, reduction);
    s.happiness = std::max(0.0, s.happiness - 8.0);
    k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 1.5);
    s.famine_cooldown_until = turn + Balance::SETTLEMENT_FAMINE_COOLDOWN;

    const std::uint64_t seed =
        static_cast<std::uint64_t>(turn) * 131u +
        static_cast<std::uint64_t>(k.id + 1) * 7u +
        static_cast<std::uint64_t>(s.id + 1) * 17u +
        static_cast<std::uint64_t>(std::hash<std::string>{}(cause));
    std::string desc = NarrativeTranslator::get_narrative_random(
        "tpl.local_disaster", seed,
        {{"kingdom", k.name},
         {"settlement", s.name},
         {"turn", std::to_string(turn)},
         {"cause", cause},
         {"dead", std::to_string(reduction)}});
    desc = "【饥荒】" + desc + "（" + s.name + " 断粮，" +
           std::to_string(reduction) + " 人死亡）";
    EventRecord event(turn, format_time(turn), EventType::DISASTER, k.id, desc, false);
    if (reduction >= Balance::EPIC_DISASTER_DEATH_THRESHOLD) {
        event.name = NameGenerator::generate_epic_event_name("", s.name, "famine");
        event.description += "，史称【" + event.name + "】";
        ctx.register_global_event(event);
        PersonSystem::remember_event_for_settlement(ctx, s.id, event.id);
    }
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << event.description << std::endl;
    return true;
}

bool trigger_settlement_plague(GameContext& ctx, Kingdom& k, Settlement& s, int turn,
                               bool announce) {
    if (s.plague_timer > 0 || s.plague_cooldown_until > turn) return false;
    std::uniform_int_distribution<int> duration(3, 5);
    s.plague_timer = duration(ctx.global_rng);
    s.plague_cooldown_until = turn + Balance::SETTLEMENT_PLAGUE_COOLDOWN;
    s.sanitation = std::max(0.0, s.sanitation - 10.0);

    int loss = static_cast<int>(std::llround(s.population * 0.02));
    loss = std::min(loss, s.population - Balance::MIN_SETTLEMENT_POP);
    loss = std::max(0, loss);
    s.population -= loss;
    if (!s.age_groups.empty()) s.sync_age_groups_to_population(ctx);
    record_world_plague_deaths(ctx, loss);
    s.happiness = std::max(0.0, s.happiness - 10.0);
    k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 2.0);

    if (announce) {
        const std::uint64_t seed =
            static_cast<std::uint64_t>(turn) * 131u +
            static_cast<std::uint64_t>(k.id + 1) * 7u +
            static_cast<std::uint64_t>(s.id + 1) * 17u;
        std::string desc = NarrativeTranslator::get_narrative_random(
            "grammar.disaster.local_plague", seed,
            {{"kingdom", k.name},
             {"settlement", s.name},
             {"turn", std::to_string(turn)},
             {"cause", "卫生系统崩溃"}});
        desc = "【黑死病】" + desc + "（" + s.name + " 死亡 " +
               std::to_string(loss) + " 人）";
        EventRecord event(turn, format_time(turn), EventType::DISASTER, k.id, desc, false);
        event.name = NameGenerator::generate_epic_event_name("", s.name, "plague");
        event.description += "，史称【" + event.name + "】";
        ctx.register_global_event(event);
        PersonSystem::remember_event_for_settlement(ctx, s.id, event.id);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << event.description << std::endl;
    }
    return true;
}

void progress_settlement_plague(GameContext& ctx, Kingdom& k, int turn) {
    int max_timer = 0;
    for (Settlement& s : k.territory.settlements) {
        if (s.plague_timer <= 0) continue;
        int loss = static_cast<int>(std::llround(s.population * 0.02));
        loss = std::min(loss, s.population - Balance::MIN_SETTLEMENT_POP);
        loss = std::max(0, loss);
        s.population -= loss;
        if (!s.age_groups.empty()) s.sync_age_groups_to_population(ctx);
        record_world_plague_deaths(ctx, loss);
        s.plague_timer--;
        max_timer = std::max(max_timer, s.plague_timer);
        if (s.plague_timer == 0) {
            const std::string desc = k.name + " 的 " + s.name +
                                     " 的瘟疫终于平息，人口锐减。";
            EventRecord event(turn, format_time(turn), EventType::DISASTER, k.id, desc, false);
            ctx.globalEventLog.push_back(event);
            std::cout << "[" << turn << "] " << desc << std::endl;
        }
    }
    // 兼容旧系统：王国级字段只作为“是否有聚落正在瘟疫”的汇总标记。
    k.population.plague_timer = max_timer;
}

void apply_settlement_plague_wave(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (turn < Balance::PLAGUE_WAVE_MIN_TURN || turn % 4 != 0) return;

    struct Candidate {
        Kingdom* kingdom;
        Settlement* settlement;
        double sanitation;
    };
    std::vector<Candidate> candidates;
    for (Kingdom& k : kingdoms) {
        if (!k.alive) continue;
        for (Settlement& s : k.territory.settlements) {
            if (s.plague_timer > 0 || s.plague_cooldown_until > turn) continue;
            const double effective_sanitation = std::min(s.sanitation, k.population.sanitation);
            if (effective_sanitation >= 50.0) continue;
            candidates.push_back({&k, &s, effective_sanitation});
        }
    }
    if (candidates.empty()) return;

    double probability = Balance::PLAGUE_WAVE_BASE_PROB;
    const double lowest_sanitation = candidates.front().sanitation;
    if (lowest_sanitation < 35.0) probability = std::max(probability, 0.5);
    if (ctx.climate_epoch == ClimateEpoch::GLOBAL_WARMING) probability *= 1.5;
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    if (roll(ctx.global_rng) >= probability) return;

    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                  return a.sanitation < b.sanitation;
              });
    const int count = 1;
    for (int i = 0; i < count; ++i) {
        trigger_settlement_plague(ctx, *candidates[i].kingdom,
                                  *candidates[i].settlement, turn);
    }
}

void record_world_famine_deaths(GameContext& ctx, int deaths) {
    if (deaths <= 0 || !optional_feature_enabled("CIV_EPIC_WORLD_RECORDS")) return;
    ctx.world_chronicle.famine_deaths_this_year += deaths;
}

void record_world_plague_deaths(GameContext& ctx, int deaths) {
    if (deaths <= 0 || !optional_feature_enabled("CIV_EPIC_WORLD_RECORDS")) return;
    ctx.world_chronicle.plague_deaths_this_year += deaths;
}

void record_world_refugees(GameContext& ctx, int refugees) {
    if (refugees <= 0 || !optional_feature_enabled("CIV_EPIC_WORLD_RECORDS")) return;
    ctx.world_chronicle.refugees_this_year += refugees;
}

void check_world_milestones(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (!optional_feature_enabled("CIV_EPIC_WORLD_RECORDS")) return;

    WorldChronicleState& wc = ctx.world_chronicle;
    std::vector<int> alive_ids;
    long long total_pop = 0;
    double sum_stability = 0.0;
    double sum_tech = 0.0;
    double max_tech = 0.0;
    std::string tech_kingdom;
    std::map<ReligionType, double> religion_pop;
    int plague_cities = 0;

    for (size_t i = 0; i < kingdoms.size(); ++i) {
        const Kingdom& k = kingdoms[i];
        if (!k.alive) continue;
        alive_ids.push_back(k.id);
        total_pop += k.total_population();
        sum_stability += k.politics.stability;
        sum_tech += k.tech.level;
        if (k.tech.level > max_tech) {
            max_tech = k.tech.level;
            tech_kingdom = k.name;
        }
        for (const Settlement& s : k.territory.settlements) {
            if (s.plague_timer > 0) ++plague_cities;
            double local_total = 0.0;
            for (const auto& entry : s.local_religions) local_total += entry.second;
            if (local_total <= 0.0) {
                religion_pop[k.politics.religion_type] += s.population;
            } else {
                for (const auto& entry : s.local_religions) {
                    religion_pop[entry.first] += s.population * entry.second / local_total;
                }
            }
        }
    }

    const int alive = static_cast<int>(alive_ids.size());
    const double avg_stability = alive > 0 ? sum_stability / alive : 0.0;
    const double avg_tech = alive > 0 ? sum_tech / alive : 0.0;

    if (!wc.world_famine_recorded &&
        wc.famine_deaths_this_year >= WORLD_FAMINE_DEATH_THRESHOLD) {
        const std::string name = world_event_name("world_famine");
        std::string text = NarrativeTranslator::get_narrative_random(
            "epic.world_famine", static_cast<std::uint64_t>(turn) * 131u + 1u,
            {{"name", name},
             {"dead", std::to_string(wc.famine_deaths_this_year)},
             {"kingdoms", std::to_string(alive)},
             {"turn", std::to_string(turn)}});
        if (text == "An event happened.") {
            text = "【大饥荒】" + name + " 席卷大陆，" +
                   std::to_string(wc.famine_deaths_this_year) + " 人在一年内死去。";
        }
        emit_world_event(ctx, EventType::DISASTER, name, text, turn, alive_ids);
        wc.world_famine_recorded = true;
        // 饥荒幸存者离乡，形成可被大迁徙事件读取的难民流。
        record_world_refugees(ctx, wc.famine_deaths_this_year * 4);
    }

    if (!wc.world_plague_recorded &&
        (wc.plague_deaths_this_year >= WORLD_PLAGUE_DEATH_THRESHOLD ||
         plague_cities >= 1)) {
        const std::string name = world_event_name("world_plague");
        std::string text = NarrativeTranslator::get_narrative_random(
            "epic.world_plague", static_cast<std::uint64_t>(turn) * 131u + 2u,
            {{"name", name},
             {"dead", std::to_string(wc.plague_deaths_this_year)},
             {"cities", std::to_string(plague_cities)},
             {"kingdoms", std::to_string(alive)},
             {"turn", std::to_string(turn)}});
        if (text == "An event happened.") {
            text = "【大瘟疫】" + name + " 在 " + std::to_string(plague_cities) +
                   " 座城市爆发，" + std::to_string(wc.plague_deaths_this_year) +
                   " 人没能活过这个冬天。";
        }
        emit_world_event(ctx, EventType::DISASTER, name, text, turn, alive_ids);
        wc.world_plague_recorded = true;
    }

    if (alive >= 3 && avg_stability >= GOLDEN_AGE_STABILITY &&
        avg_tech >= GOLDEN_AGE_TECH) {
        ++wc.prosperity_streak;
    } else {
        wc.prosperity_streak = 0;
    }
    if (!wc.golden_age_recorded && wc.prosperity_streak >= GOLDEN_AGE_STREAK_YEARS) {
        const std::string name = world_event_name("golden");
        std::string text = NarrativeTranslator::get_narrative_random(
            "epic.golden_age", static_cast<std::uint64_t>(turn) * 131u + 3u,
            {{"name", name},
             {"stability", std::to_string(static_cast<int>(avg_stability))},
             {"tech", format_tech_level(avg_tech)},
             {"kingdoms", std::to_string(alive)},
             {"years", std::to_string(wc.prosperity_streak)}});
        if (text == "An event happened.") {
            text = "【黄金时代】" + name + " 降临大陆：" +
                   std::to_string(alive) + " 个王国在长期动荡后迎来难得的繁荣。";
        }
        emit_world_event(ctx, EventType::CULTURAL, name, text, turn, alive_ids);
        wc.golden_age_recorded = true;
    }

    if (!wc.tech_revolution_recorded && max_tech >= WORLD_TECH_THRESHOLD) {
        const std::string name = world_event_name("tech");
        const std::string tech = format_tech_level(max_tech);
        std::string text = NarrativeTranslator::get_narrative_random(
            "epic.tech_revolution", static_cast<std::uint64_t>(turn) * 131u + 7u,
            {{"name", name},
             {"kingdom", tech_kingdom},
             {"tech", tech},
             {"turn", std::to_string(turn)}});
        if (text == "An event happened.") {
            text = "【技术革命】" + tech_kingdom + " 的学院率先达到 " + tech +
                   " 级技术，" + name + " 从此改写大陆的生产方式。";
        }
        emit_world_event(ctx, EventType::TECHNOLOGICAL, name, text, turn, alive_ids);
        wc.tech_revolution_recorded = true;
    }

    if (!wc.world_religion_recorded && turn >= WORLD_RELIGION_MIN_TURN &&
        alive >= 3 && total_pop >= 500 && !religion_pop.empty()) {
        double best_pop = 0.0;
        ReligionType best_religion = ReligionType::PAGAN;
        for (const auto& entry : religion_pop) {
            if (entry.second > best_pop) {
                best_pop = entry.second;
                best_religion = entry.first;
            }
        }
        const double share = best_pop / static_cast<double>(total_pop);
        if (share >= WORLD_RELIGION_SHARE) {
            const std::string name = world_event_name("faith");
            const std::string religion = religion_label(best_religion);
            std::string text = NarrativeTranslator::get_narrative_random(
                "epic.world_religion", static_cast<std::uint64_t>(turn) * 131u + 4u,
                {{"name", name},
                 {"religion", religion},
                 {"share", std::to_string(static_cast<int>(share * 100.0))},
                 {"kingdoms", std::to_string(alive)}});
            if (text == "An event happened.") {
                text = "【信仰大一统】" + religion + " 的信徒已占世界人口的 " +
                       std::to_string(static_cast<int>(share * 100.0)) +
                       "%，" + name + " 成为这个时代的共同信仰。";
            }
            emit_world_event(ctx, EventType::RELIGIOUS, name, text, turn, alive_ids);
            wc.world_religion_recorded = true;
        }
    }

    if (!wc.mass_extinction_recorded && wc.alive_kingdoms_last_year >= 5 &&
        alive <= wc.alive_kingdoms_last_year - MASS_EXTINCTION_DROP) {
        const int fallen = wc.alive_kingdoms_last_year - alive;
        const std::string name = world_event_name("collapse");
        std::string text = NarrativeTranslator::get_narrative_random(
            "epic.mass_extinction", static_cast<std::uint64_t>(turn) * 131u + 5u,
            {{"name", name},
             {"fallen", std::to_string(fallen)},
             {"alive", std::to_string(alive)},
             {"turn", std::to_string(turn)}});
        if (text == "An event happened.") {
            text = "【文明断层】一年之内 " + std::to_string(fallen) +
                   " 个王国灭亡，" + name + " 成为史官对这段黑暗岁月的称呼。";
        }
        emit_world_event(ctx, EventType::EXTINCTION, name, text, turn, alive_ids);
        wc.mass_extinction_recorded = true;
    }

    if (!wc.great_migration_recorded &&
        wc.refugees_this_year >= WORLD_MIGRATION_THRESHOLD) {
        const std::string name = world_event_name("migration");
        std::string text = NarrativeTranslator::get_narrative_random(
            "epic.great_migration", static_cast<std::uint64_t>(turn) * 131u + 6u,
            {{"name", name},
             {"refugees", std::to_string(wc.refugees_this_year)},
             {"kingdoms", std::to_string(alive)},
             {"turn", std::to_string(turn)}});
        if (text == "An event happened.") {
            text = "【大迁徙】" + std::to_string(wc.refugees_this_year) +
                   " 名气候难民越过边境，" + name + " 改变了大陆的人口版图。";
        }
        emit_world_event(ctx, EventType::MIGRATION, name, text, turn, alive_ids);
        wc.great_migration_recorded = true;
    }

    wc.alive_kingdoms_last_year = alive;
    wc.famine_deaths_this_year = 0;
    wc.plague_deaths_this_year = 0;
    wc.refugees_this_year = 0;
}

void apply_disasters(GameContext& ctx, Kingdom& k, const WorldData& world, int turn) {
    if (turn < 20) return;
    int triggered = 0;
    int total_dead = 0;
    std::uniform_real_distribution<double> prob(0.0, 1.0);

    for (EventTemplate& ev : globalEventTemplates) {
        if (triggered >= MAX_DISASTERS_PER_TURN) break;
        if (ev.is_story) continue;
        if (ev.type != EventType::DISASTER) continue;
        if (ev.scope != "domestic") continue;
        // Z21: 瘟疫由年度聚落波次统一判定，避免每国每回合再掷一次骰子。
        if (ev.name == "瘟疫") continue;
        if (event_on_cooldown(ev.id, k.id, turn, ev.cooldown)) continue;

        // 检查王国整体条件（如果有）
        bool conditions_met = true;
        for (const Condition& cond : ev.conditions) {
            if (!evaluate_condition(k, cond, turn, &ctx)) {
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
                reduction = std::min(reduction, s.population - Balance::MIN_SETTLEMENT_POP);
                reduction = std::max(0, reduction);
                s.population -= reduction;
                total_dead += reduction;
            }
            // 金币损失（按强度加权，且根据定居点人口规模调整）
            if (base_gold_loss < 0.0) {
                double gold_multiplier = 0.5 + 0.5 * intensity;
                // 根据定居点人口调整金币损失（大城损失更多）
                double pop_factor = std::min(1.0, s.population / 100.0);
                double loss = (-base_gold_loss) * gold_multiplier * (0.5 + 0.5 * pop_factor);
                k.economy.treasury = std::max(0.0, k.economy.treasury - loss);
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
        std::string desc;
        const bool lore_disaster = (ev.name == "瘟疫" || ev.name == "饥荒");
        if (lore_disaster && !affected.empty()) {
            const Settlement& first = k.territory.settlements[affected.front().index];
            const std::uint64_t seed =
                static_cast<std::uint64_t>(turn) * 131u +
                static_cast<std::uint64_t>(ev.id) * 17u +
                static_cast<std::uint64_t>(k.id + 1) * 7u;
            desc = NarrativeTranslator::get_narrative_random(
                "tpl.disaster", seed,
                {{"kingdom", k.name},
                 {"settlement", first.name},
                 {"turn", std::to_string(turn)},
                 {"cause", ev.name},
                 {"dead", std::to_string(total_dead)}});
            desc = (ev.name == "瘟疫" ? "【黑死病】" : "【饥荒】") + desc;
            desc += "（" + std::to_string(total_dead) + " 人死亡，影响 " +
                    std::to_string(affected.size()) + " 个定居点，最大强度 " +
                    std::to_string(affected.front().intensity) + "）";
        } else {
            desc = ev.message;
            size_t pos = desc.find("{kingdom}");
            if (pos != std::string::npos) {
                desc.replace(pos, 9, k.name);
                desc += "（影响 " + std::to_string(affected.size()) + " 个定居点，最大强度 " +
                        std::to_string(affected.front().intensity) + "）";
            }
        }
        EventRecord event(turn, format_time(turn),
                          ev.type, k.id, desc, false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << desc << std::endl;

        ScriptHooks::trigger_hook("hook_disaster_end", ctx,
                                  ctx.find_person(k.ruler.person_id), &k);
        triggered++;
    }
}

namespace {

double story_stat_value(const Kingdom& k, const std::string& stat) {
    if (stat == "population") return static_cast<double>(k.total_population());
    if (stat == "sanitation") return k.population.sanitation;
    if (stat == "gold") return k.economy.treasury;
    if (stat == "stability") return k.politics.stability;
    if (stat == "food") return k.population.food;
    if (stat == "army") return k.military.army();
    if (stat == "tech_level") return k.tech.level;
    if (stat == "civilization_level") return static_cast<double>(k.civilization.level);
    if (stat == "tax_rate") return k.politics.tax_rate;
    return 0.0;
}

bool compare_story_value(double actual, const std::string& op, double expected) {
    if (op == ">") return actual > expected;
    if (op == ">=") return actual >= expected;
    if (op == "<") return actual < expected;
    if (op == "<=") return actual <= expected;
    if (op == "==") return std::abs(actual - expected) < 1e-9;
    if (op == "!=") return std::abs(actual - expected) >= 1e-9;
    return false;
}

bool story_condition_met(const GameContext& ctx, const Kingdom& k,
                         const StoryCondition& cond) {
    if (cond.stat == "person_pressure") {
        for (const Person& p : ctx.persons) {
            if (!p.is_alive || p.kingdom_id != k.id) continue;
            if (compare_story_value(p.pressure, cond.op, cond.value)) return true;
        }
        return false;
    }
    return compare_story_value(story_stat_value(k, cond.stat), cond.op, cond.value);
}

void replace_kingdom_token(std::string& text, const std::string& kingdom_name) {
    const std::string token = "{kingdom}";
    size_t pos = 0;
    while ((pos = text.find(token, pos)) != std::string::npos) {
        text.replace(pos, token.size(), kingdom_name);
        pos += kingdom_name.size();
    }
}

void apply_population_delta(GameContext& ctx, Kingdom& k, double pct, double absolute) {
    const int total = k.total_population();
    if (total <= 0) return;

    for (auto& s : k.territory.settlements) {
        int delta = static_cast<int>(std::llround(s.population * pct));
        if (absolute != 0.0) {
            delta += static_cast<int>(std::llround(absolute * s.population / total));
        }
        const int target = std::max(Balance::MIN_SETTLEMENT_POP, s.population + delta);
        s.population = target;
        s.sync_age_groups_to_population(ctx);
    }
}

void apply_story_effect(GameContext& ctx, Kingdom& k, const StoryEffect& effect) {
    if (effect.key == "population_pct") {
        apply_population_delta(ctx, k, effect.value, 0.0);
    } else if (effect.key == "population") {
        apply_population_delta(ctx, k, 0.0, effect.value);
    } else if (effect.key == "pressure_bonus") {
        for (auto& p : ctx.persons) {
            if (p.is_alive && p.kingdom_id == k.id) {
                p.pressure = std::max(0.0, p.pressure + effect.value);
            }
        }
    } else if (effect.key == "sat_wealth_bonus") {
        for (auto& p : ctx.persons) {
            if (!p.is_alive || p.kingdom_id != k.id) continue;
            if (PersonDecision::preference_value(p, NeedType::WEALTH) <
                Balance::STORY_WEALTH_PREF_THRESHOLD) {
                continue;
            }
            double& sat = p.satisfaction[NeedType::WEALTH];
            sat = std::max(0.0, std::min(100.0, sat + effect.value));
        }
    } else if (effect.key == "research_pct") {
        k.story_research_mod = std::max(
            -0.9, std::min(Balance::STORY_RESEARCH_MOD_CAP,
                           k.story_research_mod + effect.value));
        k.mods.research_mod *= (1.0 + effect.value);
    } else if (effect.key == "gold_pct") {
        k.economy.treasury = std::max(0.0, k.economy.treasury * (1.0 + effect.value));
    } else if (effect.key == "gold") {
        k.economy.treasury = std::max(0.0, k.economy.treasury + effect.value);
    } else if (effect.key == "stability") {
        k.politics.stability = std::max(
            MIN_STABILITY, std::min(MAX_STABILITY, k.politics.stability + effect.value));
    } else if (effect.key == "food") {
        k.population.food = std::max(0.0, k.population.food + effect.value);
    } else if (effect.key == "sanitation") {
        k.population.sanitation = std::max(
            0.0, std::min(100.0, k.population.sanitation + effect.value));
    } else if (effect.key == "army") {
        k.military.infantry = std::max(0.0, k.military.infantry + effect.value);
    }
}

}  // namespace

void process_story_events(GameContext& ctx, Kingdom& k, int turn) {
    if (turn % 10 != 0) return;

    std::uniform_real_distribution<double> roll(0.0, 1.0);
    for (EventTemplate& ev : globalEventTemplates) {
        if (!ev.is_story || !ev.valid) continue;
        if (turn < ev.min_turn) continue;
        if (event_on_cooldown(ev.id, k.id, turn, ev.cooldown)) continue;

        bool conditions_met = true;
        for (const StoryCondition& cond : ev.story_conditions) {
            if (!story_condition_met(ctx, k, cond)) {
                conditions_met = false;
                break;
            }
        }
        if (!conditions_met) continue;
        if (ev.probability < 1.0 && roll(ctx.global_rng) >= ev.probability) continue;

        const int pop_before = k.total_population();
        for (const StoryEffect& effect : ev.story_effects) {
            apply_story_effect(ctx, k, effect);
        }
        const int pop_after = k.total_population();
        mark_event_triggered(ev.id, k.id, turn);

        std::string settlement = k.name;
        for (const Settlement& s : k.territory.settlements) {
            if (s.is_capital) { settlement = s.name; break; }
        }
        if (settlement == k.name && !k.territory.settlements.empty()) {
            settlement = k.territory.settlements.front().name;
        }
        const int dead = std::max(0, pop_before - pop_after);
        const std::string ruler_name = k.ruler.name.empty() ? k.name : k.ruler.name;

        std::string desc;
        if (!ev.narrative_key.empty()) {
            const std::uint64_t seed =
                static_cast<std::uint64_t>(turn) * 131u +
                static_cast<std::uint64_t>(ev.id) * 17u +
                static_cast<std::uint64_t>(k.id + 1) * 7u;
            std::map<std::string, std::string> args = {
                {"kingdom", k.name},
                {"settlement", settlement},
                {"place", settlement},
                {"turn", std::to_string(turn)},
                {"cause", ev.script_id},
                {"reason", ev.script_id},
                {"dead", std::to_string(dead)},
                {"person", ruler_name},
                {"name", ruler_name},
                {"target", ruler_name},
                {"victim", ruler_name},
                {"new_kingdom", k.name},
                {"attacker", k.name},
                {"defender", k.name},
                {"allies_count", "0"},
                {"ally_count", "0"},
                {"start", std::to_string(turn)},
                {"end", std::to_string(turn)},
                {"avg_P", "0"},
                {"avg_I", "0"},
                {"extra_desc", ""}
            };
            desc = NarrativeTranslator::get_narrative_random(ev.narrative_key, seed, args);
            if (ev.script_id == "black_death" || ev.script_id == "plague") {
                desc = "【黑死病】" + desc + "（" + std::to_string(dead) + " 人死亡）";
            } else if (ev.script_id == "famine") {
                desc = "【饥荒】" + desc + "（" + std::to_string(dead) + " 人死亡）";
            } else if (ev.script_id == "golden_age") {
                desc = "【黄金时代】" + desc;
            }
        } else {
            desc = ev.narrative;
            replace_kingdom_token(desc, k.name);
        }
        EventRecord event(turn, format_time(turn), ev.type, k.id, desc, false);
        event.involved_kingdom_ids.push_back(k.id);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << desc << std::endl;
    }
}
