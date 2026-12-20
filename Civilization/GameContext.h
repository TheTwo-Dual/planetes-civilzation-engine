// ============================================================
// ============================================================
#ifndef CIVILIZATION_GAMECONTEXT_H
#define CIVILIZATION_GAMECONTEXT_H

#include <vector>
#include <array>
#include <cstdint>
#include <random>
#include <queue>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "Faction.h"
#include "TradeState.h"

enum class MarketCycle : int { BALANCED = 0, SELLERS = 1, BUYERS = 2 };
enum class Policy : int { MERCHANT = 0, WAR_LORD = 1, ENLIGHTENED = 2 };

// CR-8: 1 回合 = 3 个月，四季按 turn % 4 轮转。
enum class Season : int { SPRING = 0, SUMMER = 1, AUTUMN = 2, WINTER = 3 };

inline const char* season_name(Season season) {
    switch (season) {
        case Season::SPRING: return "春";
        case Season::SUMMER: return "夏";
        case Season::AUTUMN: return "秋";
        case Season::WINTER: return "冬";
    }
    return "春";
}

inline double season_food_multiplier(Season season) {
    switch (season) {
        case Season::SPRING:
        case Season::SUMMER: return 0.3;
        case Season::AUTUMN: return 2.0;
        case Season::WINTER: return 0.0;
    }
    return 1.0;
}

struct PendingWarDeclaration {
    int turn = -1;
    int aggressor_id = -1;
    std::string aggressor_name;
    std::string first_text;
    std::vector<std::string> target_names;
};

struct WorldChronicleState {
    int famine_deaths_this_year = 0;
    int plague_deaths_this_year = 0;
    int refugees_this_year = 0;
    int alive_kingdoms_last_year = -1;
    int prosperity_streak = 0;
    long long total_pop_last_year = -1;
    double total_treasury_last_year = -1.0;
    double max_tech_last_year = -1.0;
    int tech_stagnation_streak = 0;
    int climate_crisis_epoch = -1;
    bool world_famine_recorded = false;
    bool world_plague_recorded = false;
    bool golden_age_recorded = false;
    bool world_religion_recorded = false;
    bool mass_extinction_recorded = false;
    bool great_migration_recorded = false;
    bool tech_revolution_recorded = false;
    bool world_war_seen = false;
    int world_war_peak = 0;
    bool world_peace_recorded = false;
    bool economic_boom_recorded = false;
    bool depression_recorded = false;
    bool renaissance_recorded = false;
    bool schism_recorded = false;
    bool unification_recorded = false;
    bool warlord_age_recorded = false;
    bool population_boom_recorded = false;
    bool population_collapse_recorded = false;
    bool urban_revolution_recorded = false;
    bool tech_stagnation_recorded = false;
    bool mercenary_age_recorded = false;
    bool famine_recovery_recorded = false;
    bool plague_recovery_recorded = false;
    bool golden_twilight_recorded = false;
    bool faith_schism_recorded = false;
    bool war_aftermath_recorded = false;
    bool tech_diffusion_recorded = false;
    bool migration_settlement_recorded = false;
    bool dark_age_recorded = false;
    bool religious_war_era_recorded = false;
    bool succession_war_era_recorded = false;
    bool trade_war_era_recorded = false;
    bool independence_war_era_recorded = false;
    bool extinction_war_era_recorded = false;
    bool unification_war_era_recorded = false;
    int last_world_famine_turn = -1;
    int last_world_plague_turn = -1;
    int last_golden_age_turn = -1;
    int last_world_religion_turn = -1;
    int last_mass_extinction_turn = -1;
    int last_great_migration_turn = -1;
    int last_tech_revolution_turn = -1;
    int last_world_peace_turn = -1;
};

struct GameContext {
    std::vector<std::vector<int>> ownerMap;
    std::vector<std::vector<double>> controlMap;
    std::vector<std::vector<std::array<double, CULTURE_DIM>>> cultureMap;
    std::vector<std::vector<int>> roadMap;
    std::vector<std::vector<int>> warMatrix;
    std::vector<std::vector<WarState>> warStateMatrix;
    std::vector<std::vector<bool>> allianceMatrix;
    std::vector<std::vector<double>> diplomacyMatrix;
    std::vector<EventRecord> globalEventLog;
    // event_id -> globalEventLog 下标；只用于查找，不参与遍历。
    std::unordered_map<int, size_t> global_event_index;
    int next_global_event_id = 0;  // 兼容旧分配器
    int next_event_id = 0;         // MA2: 事件 ID 权威分配器
    // MA2: 当前动作/事件的因果父节点；register_global_event 会自动继承。
    int current_causal_parent_event_id = -1;
    // 可选史诗战争记录；默认关闭时不影响原有 golden 行为。
    int deadliest_battle_deaths = 0;
    std::string deadliest_battle_name;
    std::vector<PendingWarDeclaration> pending_war_declarations;
    WorldChronicleState world_chronicle;

    // Z23: 具体外交条约。矩阵是条约状态的投影，条约才是可追溯的实体。
    std::vector<Treaty> active_treaties;
    // 被撕毁条约的不可变历史，供背叛判定与叙事展示读取。
    std::vector<Treaty> betrayal_history;
    int next_treaty_id = 0;

    // Z24: 地图上真实存在的商路与商队。条约/贸易额是生成条件，商队才是可劫掠实体。
    std::vector<TradeRoute> trade_routes;
    int next_trade_route_id = 0;
    std::vector<Caravan> active_caravans;
    int next_caravan_id = 0;
    struct InternalEvent {
        InternalEventType type;
        int kingdom_id;
        int target_id;
        double value;
        int turn;
        int sub_type;
        std::string extra_data;
        int parent_event_id = -1;  // MA2: 延迟事件保留因果父节点
    };
    std::queue<InternalEvent> eventQueue;
    std::mt19937 global_rng;
    ClimateEpoch climate_epoch = ClimateEpoch::NORMAL;
    TradeState trade;
    MarketCycle market_cycle = MarketCycle::BALANCED;
    int next_policy_turn = 20;
    int next_market_cycle_turn = 50;
    std::unordered_map<int, Policy> kingdom_policies;

    // 微观人物实体库。ID 从 0 单调递增，不回收，保证决定论。
    std::vector<Person> persons;
    // ID -> persons 下标。只做查找，不参与遍历；避免动作检索反复 O(N) 扫描。
    mutable std::map<int, size_t> person_index;

    // FR-5A3: 具体宗教实例库。id 单调递增，兼容实例占 1..4，新实例从 5 起。
    std::vector<ReligionInstance> religion_instances;
    int next_religion_id = 1;

    // FR-6A0: 阵营状态；A2 起由 FactionSystem 形成、维护并持久化。
    std::vector<Faction> factions;
    int next_faction_id = 1;
    std::vector<FactionCommonAction> faction_actions;
    int next_faction_action_id = 1;
    // kingdom_id -> earliest turn it may join a faction again.
    std::map<int, int> faction_join_cooldown_until;
    // Output directory used by FactionSystem::process_politics() for trace rows.
    std::string faction_trace_dir;

    std::uint64_t simulation_seed = SIMULATION_RANDOM_SEED;
    // 城市 -> (存活人物压力合计, 人数)，供城市压力查询复用。
    mutable std::map<int, std::pair<double, int>> person_pressure_by_city;
    mutable bool person_pressure_cache_valid = false;
    int next_person_id = 0;

    // 文物库。ID 同样单调递增，按 ID 排序输出即得到稳定的列传顺序。
    std::vector<Artifact> artifacts;
    int next_artifact_id = 0;

    // CR-6: 文化产物实体库。active_cultural_work_id 仅在触发脚本 hook 时
    // 指向当前作品，供 work.is_destroyed 等只读属性解析。
    std::vector<CulturalWork> cultural_works;
    int next_cultural_work_id = 0;
    int active_cultural_work_id = -1;

    // 人物网络的多维距离矩阵，键由 NetworkSystem::distance_key(a,b) 生成。
    std::unordered_map<std::int64_t, double> network_distance;

    // CR-7B: persistent micro-script variables. Key is "<script_id>:<name>";
    // std::map keeps snapshot output deterministic.
    std::map<std::string, double> script_vars;

    int current_turn = 0;
    Season current_season = Season::SPRING;

    GameContext();

    void init_maps(int width, int height);
    void resize_matrices(size_t new_size);

    int add_person(Person person);
    void remove_person(int id);
    Person* find_person(int id);
    const Person* find_person(int id) const;
    void rebuild_person_pressure_cache() const;
    const std::map<int, std::pair<double, int>>& person_pressure_cache() const;

    int add_artifact(Artifact artifact);
    Artifact* find_artifact(int id);
    const Artifact* find_artifact(int id) const;

    int add_cultural_work(CulturalWork work);
    CulturalWork* find_cultural_work(int id);
    const CulturalWork* find_cultural_work(int id) const;

    int register_global_event(EventRecord& event);
    // 分配 ID、继承因果父节点并写入 globalEventLog。
    int push_global_event(EventRecord& event);
    // 为历史上直接 push 的普通事件补齐唯一 ID。
    void ensure_event_ids();
    EventRecord* find_event(int id);
    const EventRecord* find_event(int id) const;

    int add_treaty(Treaty treaty);
    Treaty* find_treaty(int id);
    const Treaty* find_treaty(int id) const;
    const Treaty* find_active_treaty(int party_a, int party_b) const;
    const Treaty* find_active_treaty(int party_a, int party_b, TreatyType type) const;
};

#endif // CIVILIZATION_GAMECONTEXT_H

