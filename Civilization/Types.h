// ============================================================
// ============================================================
#ifndef CIVILIZATION_TYPES_H
#define CIVILIZATION_TYPES_H

#include <vector>
#include <string>
#include <array>
#include <functional>
#include <map>
#include <unordered_map>

#include "Constants.h"
#include "Enums.h"

// MA1: 通用动作总线。实体不直接调用某个系统的决策函数，而是先枚举动作与目标，
// 再由 UtilityEvaluator 统一打分，ActionSystem 选择最高效用动作。
enum class ActionScope { KINGDOM, SETTLEMENT, PERSON };
// PERSON_OR_SETTLEMENT：同一动作描述可执行到人物或城市目标（CR-2 疯狂暴走）。
enum class ActionTargetScope { KINGDOM, SETTLEMENT, PERSON, PERSON_OR_SETTLEMENT };

struct ActionDescriptor {
    std::string id;                 // 如 "vassalize", "marry", "assassinate"
    ActionScope actor_scope = ActionScope::KINGDOM;
    ActionTargetScope target_scope = ActionTargetScope::KINGDOM;
    double base_utility = 0.0;      // 动作基础效用
    std::string narrative_key;      // 非空时覆盖默认 "ma.<id>" 叙事 key
};

// CR-3: 动作组合器的候选与选择结果。候选按 Actor 收集，Top 1 与 Top 2
// 动作可组成一个组合动作；目标 id/scope 随候选一起保留，供执行器解析。
struct ActionCandidate {
    ActionDescriptor action;
    int target_id = -1;
    int target_group_id = -1;  // 同一组合目标（通常是目标王国 id）
    ActionTargetScope target_scope = ActionTargetScope::KINGDOM;
    double utility = 0.0;
};

struct ActionPlan {
    ActionCandidate primary;
    ActionCandidate secondary;
    bool has_secondary = false;
    // CR-7B: external action_combos.txt rule selected for this plan.
    bool external_combo = false;
    std::string combo_id;
    std::string combo_narrative_key;
    bool allow_war_combo = false;

    bool has_primary() const { return !primary.action.id.empty(); }
};

struct ActionResult {
    bool executed = false;
    std::string narrative_key;      // 写入 narrative.txt 的 key
    std::map<std::string, std::string> context;  // 上下文参数
};

struct Position {
    int x, y;
    Position(int _x = 0, int _y = 0) : x(_x), y(_y) {}
    bool operator==(const Position& other) const {
        return x == other.x && y == other.y;
    }
    bool operator!=(const Position& other) const {
        return !(*this == other);
    }
};
namespace std {
template<> struct hash<Position> {
    size_t operator()(const Position& p) const {
        return std::hash<int>()(p.x) ^ (std::hash<int>()(p.y) << 1);
    }
};
}

struct Effect {
    EffectStat stat = EffectStat::FOOD;
    double value = 0.0;
    int duration = 0;
    std::string target = "self";
    double chance = 1.0;
    std::string tag;
    Effect() = default;
    Effect(EffectStat s, double v, int d = 0, std::string t = "self", double c = 1.0, std::string tg = "")
        : stat(s), value(v), duration(d), target(t), chance(c), tag(tg) {}
};

struct Condition {
    ConditionStat stat = ConditionStat::FOOD;
    std::string op;
    double value_num = 0.0;
    bool value_bool = true;
    std::string value_str;
    bool has_value_num = false;
    bool has_value_bool = false;
    Condition() = default;
    Condition(ConditionStat s, const std::string& o, double v)
        : stat(s), op(o), value_num(v), has_value_num(true) {}
    Condition(ConditionStat s, const std::string& o, bool v)
        : stat(s), op(o), value_bool(v), has_value_bool(true) {}
    Condition(ConditionStat s, const std::string& o, const std::string& v)
        : stat(s), op(o), value_str(v), has_value_num(false), has_value_bool(false) {}
};

struct GameContext;
struct Kingdom;
struct WorldData;

struct MemoryEvent {
    int turn = 0;
    int target_kingdom_id = -1;
    std::string target_name;
    std::string description;
    double emotion = 0.0;   // >0 羁绊/感恩，<0 仇恨
    MemoryEvent() = default;
    MemoryEvent(int t, int target, const std::string& desc, double e)
        : turn(t), target_kingdom_id(target), description(desc), emotion(e) {}
};

// 人物抽象需求：所有行为都由需求满足度与个人偏好计算效用。
enum class NeedType { WEALTH, POWER, SECURITY };

// 微观人物实体：国家意志最终要落到具体的人身上。
// 王国现有的 ruler/commander 字段暂时保留用于输出与旧逻辑，
// person_id 指向 GameContext::persons 中的权威记录。
struct Person {
    int id = -1;
    std::string name;
    bool is_commoner = false;  // 名字池阶级：true=平民/叛乱者，false=贵族/王室
    // CR-1: 从城市人口中提拔的具名平民代表。每位代表承载 family_size 人。
    bool is_commoner_representative = false;
    std::string occupation;    // 铁匠 / 农夫领袖 / 异端牧师
    int family_size = 0;       // 已从城市人口中扣除的代表人口
    int kingdom_id = -1;
    int settlement_id = -1;  // 所在 Settlement::id，-1 表示尚未分配
    ReligionType religion_type = ReligionType::PAGAN;
    int religion_id = -1;    // FR-5A3: 具体 ReligionInstance id；-1 表示尚未分配
    int age = 20;
    bool is_alive = true;
    int birth_turn = 0;
    int death_turn = -1;

    // 当前需求的满足度（0~100，越低越匮乏）
    std::map<NeedType, double> satisfaction = {
        {NeedType::WEALTH, 50.0},
        {NeedType::POWER, 50.0},
        {NeedType::SECURITY, 50.0}
    };

    // 个人偏好权重（天生固定，1.0 为基准）
    std::map<NeedType, double> preference = {
        {NeedType::WEALTH, 1.0},
        {NeedType::POWER, 1.0},
        {NeedType::SECURITY, 1.0}
    };

    double martial = 50.0;   // 武勇：影响带兵作战能力
    double education = 0.5;  // 教育/知识倾向：影响启蒙政策投票
    double pressure = 0.0;   // 微观生存/权力压力 P
    // CR-2: 社会心理状态。mood 是 0~100 的情绪值，traumas 永久保留，
    // values 是效用函数读取的核心价值观（honor / vengeance / survival）。
    int mood = 50;
    std::vector<std::string> traumas;
    std::unordered_map<std::string, double> values = {
        {"honor", 0.5}, {"vengeance", 0.0}, {"survival", 0.5}
    };
    // CR-4: 被附庸国的具名人物会秘密积累复国主义压力，直接进入 P 值。
    double revanchism = 0.0;
    // CR-5: 百战余生的个人威望；影响篡位与驻军哗变。
    double prestige = 0.0;
    double inertia = 0.0;    // 微观惯性 I：封地、关系、功勋与子嗣
    double loyalty = 50.0;   // 对当前王国的忠诚；被盟友背叛时会被直接击穿
    double pref_raid = 0.0;  // 掠夺/暴力倾向，由经历与性格形成，不受器物影响
    double private_wealth = 0.0;  // OS1: 个人可被征税、可被继承的私产
    // OS3: 将领离开城市时随身携带的野战军；来源城市驻军相应减少。
    double led_troops = 0.0;
    int army_source_settlement_id = -1;
    // OS4: 学者/工匠的科研能力；科技产出由具体人物而非国家公式决定。
    double research_skill = 0.0;
    bool is_scholar = false;
    std::vector<std::string> hidden_secrets;  // OS1: 逃税、贪污等隐性账本
    bool dangerous_rebel = false;  // P >= theta_meta * I
    bool merchant_supply_cut = false;  // 战时富商断供，持续抽干国库
    double defeat_pressure = 0.0;      // 国家战败后，有野心者的短期机会压力

    // 家族与血脉
    int father_id = -1;               // 父系 PersonID
    int mother_id = -1;               // 母系 PersonID
    std::vector<int> children_ids;    // 子嗣 PersonID 列表
    int last_idle_turn = 0;           // 上次参与战斗或治理的回合
    int last_action_turn = -999;      // MA2: 上次动作回合，防止每回合重复暗杀
    bool adulthood_processed = false; // 是否已结算 16 岁成年继承

    // 关系与记忆
    std::map<int, double> relations;          // 目标 PersonID -> 好感/仇恨
    std::map<int, double> kingdom_relations;  // 目标 KingdomID -> 好感/仇恨
    std::vector<std::string> life_events;               // 个人传记流水账
    std::vector<int> memory_event_ids;                  // 亲历的史诗事件 GlobalEventRecord ID
};

// FR-5A3: 具体宗教实例。family 是阶段 A 的机制模板，id 才是信仰身份。
struct ReligionInstance {
    int id = -1;
    std::string name;
    std::string archetype_id;  // 可为空
    ReligionType family = ReligionType::PAGAN;
    std::array<double, RELIGION_DOCTRINE_DIM> doctrine{};
    std::array<double, RELIGION_DOCTRINE_DIM> birth_doctrine{};
    int parent_id = -1;
    int born_turn = -1;
    int founder_person_id = -1;
    int origin_city_id = -1;
    int origin_kingdom_id = -1;
    bool is_heresy = false;
    bool is_reform = false;
    int schism_pressure = 0;
};

// 稀有物品：拥有独立的历史轨迹，会随人物死亡、政变与亡国而流转。
struct Artifact {
    int id = -1;
    std::string name;            // 例如：“百战之剑”、“旧王冠”
    std::string type;            // "Weapon", "Crown", "Armor"
    int current_owner_id = -1;   // 当前持有者的 PersonID；-1 表示无主
    int creator_id = -1;         // 锻造者/初代拥有者
    int kingdom_id = -1;         // 文物所属王国，用于王冠合法性绑定
    double legitimacy_bonus = 0.0;  // 王冠的正统性象征（稳定度与惯性 I）
    int blood_soaked = 0;        // 历史击杀记录，仅作传记，不提供加成
    bool is_destroyed = false;   // 是否被摧毁/熔毁
    std::vector<std::string> lore_events;  // 它的历史记录
};

// CR-6: 文化产物是实体，不是统计值。作品绑定在具体城市上，
// 会消耗国库、被掠夺、被焚毁，并持续作用于文化/宗教向量。
enum class WorkType { EPIC, POEM, SCRIPTURE, SCULPTURE };

struct CulturalWork {
    int id = -1;
    WorkType type = WorkType::EPIC;
    std::string title;
    int creator_id = -1;
    int origin_kingdom_id = -1;
    int city_id = -1;              // 创作/当前所在城市
    int turn_created = 0;
    double cultural_weight = 0.0;  // 文化影响力
    bool is_destroyed = false;
    // CR-6 扩展：当前持有国、原始国教与已知晓该作品的王国。
    int owner_kingdom_id = -1;
    ReligionType origin_religion = ReligionType::PAGAN;
    std::string origin_culture_key;
    std::vector<int> known_kingdom_ids;
    std::string destruction_reason;
    std::string city_name;  // 最近一次所在城市名，便于失传后仍可追溯
};

struct Commander {
    std::string name;
    int person_id = -1;  // 指向 GameContext::persons
    double aggression = 0.5;
    double caution = 0.5;
    int wins = 0;
    int losses = 0;
    bool active = true;
    int birth_turn = 0;       // 登场回合
    int death_turn = -1;      // 死亡/退役回合
    std::string epithet;      // 称号（如“铁血将军”、“常胜侯”）
    int battles_won = 0;      // 夺取城池的次数
    bool is_commoner = false; // 平民出身的将领
    std::vector<MemoryEvent> memories;  // 个人记忆（仇恨/羁绊）
    Commander() = default;
    Commander(const std::string& n, double agg, double cau, bool commoner = false)
        : name(n), aggression(agg), caution(cau), is_commoner(commoner) {}
};

struct Settlement {
    int id = -1;
    Position pos;
    int population = 0;
    int tier = 1;  // 聚落等级：1=村落, 2=城镇, 3=都市, 4=巨型都市
    bool is_capital = false;
    std::string name;
    double political_weight = 0.0;
    double military_weight = 0.0;
    double garrison = 0.0;
    int support_arrival_turn = -1;
    int support_source_settlement_id = -1;
    // OS3: 局部围城与军阀化状态；粮食/税款按城市独立消耗。
    bool is_besieged = false;
    int besieged_by_kingdom_id = -1;
    int siege_start_turn = -1;
    int siege_parent_event_id = -1;  // MA2: 引发本次围城的宣战/动作事件
    int siege_turns = 0;
    int siege_initial_population = 0;
    double siege_remaining_food = 0.0;
    int siege_last_tick_turn = -1;
    bool warlord_controlled = false;
    int warlord_person_id = -1;
    int mutiny_cooldown_until = -1;
    std::vector<BuildingType> buildings;
    Settlement() = default;
    Settlement(int x, int y, int pop, bool capital, const std::string& nm,
               double pol_w, double mil_w)
        : pos(x, y), population(pop), tier(1), is_capital(capital), name(nm),
          political_weight(pol_w), military_weight(mil_w) {}
    std::vector<int> age_groups;
    void init_age_groups(int total_pop, GameContext& ctx);
    void age_population();
    void sync_age_groups_to_population(GameContext& ctx);
    int get_total_pop() const;
    std::map<BuildingType, int> assigned_workers;
    int total_workers = 0;
    void init_workers(GameContext& ctx);
    void assign_worker_to_building(BuildingType bt);
    int get_assigned_workers(BuildingType bt) const;
    void update_total_workers();
    std::vector<BuildingType> construction_queue;
    std::vector<int> construction_progress;
    void advance_construction(bool allow_progress = true);
    bool has_construction() const;
    int get_build_turns_for_type(BuildingType bt) const;
    double happiness = Balance::INITIAL_HAPPINESS;
    // OS1: 城市暂存税款与尚未升格的隐性事件池。
    double local_treasury = 0.0;
    std::vector<std::string> local_issues;
    // OS2: 城市级文化与宗教构成；国家层面只做加权汇总。
    std::array<double, CULTURE_DIM> local_culture{};
    std::map<ReligionType, double> local_religions;
    int dominant_religion_id = -1;  // FR-5A3: 本城多数信仰的具体实例
    int culture_clash_cooldown_until = -1;
    // MA3: 城市级动作冷却，避免高危城市每回合重复暴动/独立。
    int last_action_turn = -999;
    // CR-4: 屠城后的废墟状态；重新占领者必须支付 rebuild_cost 才能恢复。
    bool ruined = false;
    double rebuild_cost = 0.0;
    // CR-5: 城市所在地形，供 Z25 属性与战斗叙事读取。
    int terrain_type = 0;
    // FR-3D: 被割让/占领的城市保留原归属，并在占领期内产生反抗倾向。
    int occupied_until_turn = -1;
    int former_owner_kingdom_id = -1;
    double occupation_resistance = 0.0;
    bool is_occupied(int turn) const { return occupied_until_turn > turn; }
    // Z21: 灾害与卫生状态按聚落独立记录，避免全国一刀切。
    double sanitation = 100.0;
    int plague_timer = 0;
    int plague_cooldown_until = -1;
    int famine_cooldown_until = -1;
    void update_happiness(const Kingdom& k, const GameContext& ctx);
};

struct KingRecord {
    std::string name;
    int reign_start_turn = 0;
    int reign_end_turn = -1;
    KingRecord() = default;
    KingRecord(const std::string& n, int start)
        : name(n), reign_start_turn(start), reign_end_turn(-1) {}
};

// 外交条约实体：外交关系不再只是布尔矩阵，而是可签订、可到期、可撕毁的具体契约。
enum class TreatyType { PEACE, ALLIANCE, TRADE, NON_AGGRESSION };

struct Treaty {
    int id = -1;
    TreatyType type = TreatyType::PEACE;
    int party_a = -1;       // 发起国
    int party_b = -1;       // 接受国
    int sign_turn = 0;      // 签订回合
    int expire_turn = -1;   // 过期回合（-1 为永久）
    double trust = 0.0;     // 基于双方历史记忆与关系的信任度
    int breaker_id = -1;    // 撕毁国 ID（若被撕毁）
    int broken_turn = -1;   // 撕毁回合，用于外交档案追溯
    std::string name;       // 例如《铁锤高地停战协定》
};

// Z24: 地图上的实体商路。城市 ID 对应 Settlement::id，而非王国 ID。
struct TradeRoute {
    int id = -1;
    int city_a = -1;         // 起点聚落 ID
    int city_b = -1;         // 终点聚落 ID
    std::string name;        // 动态生成的商路名，如“铁锤高地-王都贸易线”
    double wealth = 0.0;     // 商路富庶度，决定商队规模和利润
    bool is_active = true;
};

// Z24: 在地图上往返的商队。progress 为 0-100 的路线进度。
struct Caravan {
    int id = -1;
    int route_id = -1;
    int owner_kingdom = -1;
    double cargo_value = 0.0;
    int progress = 0;
};

struct EventRecord {
    int id = -1;                 // 兼容旧字段：与 event_id 同步
    int event_id = -1;           // MA2: 事件唯一 ID
    int parent_event_id = -1;    // MA2: 因果链父事件 ID
    std::string name;            // NPC 生成的专属事件名
    int turn = 0;
    std::string timestamp;
    EventType type = EventType::POLITICAL;
    int primary_kingdom_id = -1;
    std::vector<int> involved_kingdom_ids;
    std::string description;
    bool is_international = false;
    int x = -1, y = -1;
    EventRecord() = default;
    EventRecord(int t, const std::string& ts, EventType ty, int k,
                const std::string& desc, bool intl = false, int _x = -1, int _y = -1)
        : turn(t), timestamp(ts), type(ty), primary_kingdom_id(k),
          description(desc), is_international(intl), x(_x), y(_y) {}
};

// Z22: 带唯一 ID 与专属名的全局史诗事件记录。
using GlobalEventRecord = EventRecord;

struct Ruin {
    int x = 0, y = 0;
    double danger = 0.0;
    double wealth = 0.0;
    std::string name;
    int origin_kingdom_id = -1;
    Ruin() = default;
    Ruin(int _x, int _y, double d, double w, const std::string& n, int oid = -1)
        : x(_x), y(_y), danger(d), wealth(w), name(n), origin_kingdom_id(oid) {}
};

struct WarState {
    int start_turn;
    double exhaustion;
    bool offered_peace;
    int peace_offer_turn;
    int parent_event_id = -1;  // MA2: 宣战事件 ID，供围城/哗变事件继承
    // 本方向战争由哪位人物统帅，以及他是否因私仇获得攻击加成。
    int commander_person_id = -1;
    bool private_grudge = false;
    // CR-8: 战争进度 0~100；冬季行军减半，进度满后才会发生会战。
    double campaign_progress = 0.0;
    WarState() : start_turn(-1), exhaustion(0.0), offered_peace(false), peace_offer_turn(-1) {}
};

#endif // CIVILIZATION_TYPES_H
