// ============================================================
// ============================================================
#ifndef CIVILIZATION_KINGDOM_H
#define CIVILIZATION_KINGDOM_H

#include <algorithm>
#include <array>
#include <vector>
#include <string>
#include <set>
#include <unordered_set>
#include <unordered_map>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "TechData.h"
#include "GameContext.h"
#include "DataRegistry.h"

struct CachedModifiers {
    double food_mod = 1.0;
    double gold_mod = 1.0;
    double military_mod = 1.0;
    double research_mod = 1.0;
    double growth_mod = 1.0;
    double defense_bonus = 0.0;
    double attack_bonus = 0.0;
    double tax_mod = 1.0;
    double building_cost_mod = 1.0;
    double road_speed_mod = 1.0;
    double rebellion_risk_mod = 1.0;
    double maintenance_mod = 1.0;
    double stability_regen_mod = 1.0;
    double expansion_cost_mod = 1.0;
    double settlement_cost_mod = 1.0;
    double population_cap_mod = 1.0;
    double war_exhaustion_mod = 1.0;
    double mortality_mod = 1.0;
    double diplomacy_mod = 0.0;
    double soil_degrade_mod = 0.0;
    double research_points_flat = 0.0;
    double culture_change_mod = 0.0;
};

struct Personality {
    double aggression = 0.5;
    double greed = 0.5;
    double caution = 0.5;
    double industriousness = 0.5;
    double diplomacy = 0.5;
};

struct RulerState {
    std::string name;
    int person_id = -1;  // 指向 GameContext::persons
    int age = 30;
    std::vector<KingRecord> history;
    std::vector<std::string> recent_names;
    std::vector<MemoryEvent> memories;   // 国王个人记忆（仇恨/羁绊）
};

struct CivilizationState {
    int level = 0;
    double points = 0.0;
    double health = 1.0;
    int decline_timer = 0;
    double effect_mod = 1.0;
    int upgrade_timer = 0;
    int downgrade_timer = 0;
};

struct DisasterState {
    std::map<int, double> npp_penalty;
    std::map<int, double> soil_penalty;
};

struct PopulationState {
    double food = 0.0;
    int max_population = 0;
    double sanitation = 100.0; // 0~100
    int plague_timer = 0;      // >0 = plague active
    double literacy = 0.05;    // 基础识字率 5%
};

struct CultureState {
    std::array<double, CULTURE_DIM> values{};
    std::string key;  // named culture definition; empty means legacy random culture
};

struct TechState {
    double level = Balance::INITIAL_TECH_LEVEL;
    std::vector<TechID> owned;
};

struct TerritoryState {
    std::vector<Settlement> settlements;
    std::set<int> tiles;
    int max_territory_size = 0;
    std::vector<BuildingType> wonders_built;
};

struct MilitaryState {
    double infantry = 0.0;
    double cavalry = 0.0;
    double archers = 0.0;
    std::vector<Commander> commanders;
    // OS1: 军饷被克扣后，军队战斗力临时下降；每回合自然衰减。
    double corruption_penalty = 0.0;
    // OS3: 连续欠饷回合数，驱动城市驻军哗变。
    int unpaid_turns = 0;
    // CR-5: 军队士气 0~100；围城、欠饷、惨败会击穿士气并触发溃逃。
    double morale = 100.0;

    double army() const { return infantry + cavalry + archers; }
};

struct EconomyState {
    // OS1: gold 保留为旧代码/旧快照兼容别名，权威语义是国库 treasury。
    union {
        double treasury = 0.0;
        double gold;
    };
};

struct PoliticsState {
    double stability = Balance::INITIAL_STABILITY;
    double tax_rate = Balance::INITIAL_TAX_RATE;
    double cohesion = Balance::INITIAL_COHESION;
    // 政权合法性/惯性：负值表示失去王冠或旧都后的持续统治赤字。
    double legitimacy = 100.0;
    GovernmentType gov_type = GovernmentType::TRIBAL;
    ReligionType religion_type = ReligionType::PAGAN;
    bool has_heresy = false;
    double noble_power = 30.0;
    double merchant_power = 30.0;
    double clergy_power = 30.0;
    double counter_intel = 20.0;
    // CR-8: 税率改革与政令推行进度；-1 表示没有待决事项。
    double pending_tax_rate = -1.0;
    double pending_tax_old_rate = -1.0;
    int pending_tax_turns = 0;
    int pending_tax_required = 0;
    int pending_policy = -1;
    int pending_policy_old = -1;
    int pending_policy_turns = 0;
    int pending_policy_required = 0;
};

struct DiplomacyState {
    std::vector<int> allies;
    double espionage_points = 0.0;
};

struct WarDomainState {
    // 已发生的会战次数；外交战争状态由 warMatrix 判定，战时惩罚强度仍以会战次数为代理。
    int timer = 0;
    int peace_timer = 0;
    int total_wars = 0;
};

struct Kingdom {
    int id = -1;
    std::string name;
    int official_religion_id = -1;  // FR-5A3: 国教的具体 ReligionInstance id
    CultureState culture;

    TerritoryState territory;

    MilitaryState military;
    EconomyState economy;
    PopulationState population;
    PoliticsState politics;

    TechState tech;

    Personality personality;

    bool alive = true;
    int establish_turn = 0;
    int death_turn = -1;
    std::string death_reason;
    // MA2: 附庸关系。一个附庸只能有一个宗主，且不允许附庸再拥有附庸。
    bool is_vassal = false;
    int overlord_kingdom_id = -1;
    int vassalized_by_event_id = -1;
    // MA2: 联姻冷却，避免每回合重复联姻把全球外交刷成同盟。
    int last_marriage_turn = -999;
    // MA2: 王国级人物动作冷却，避免每个精英每回合都派刺客。
    int last_person_action_turn = -999;
    // MA3: 赈灾冷却，避免富国每回合把钱撒进同一座城。
    int last_aid_turn = -999;
    int last_auto_settlement_turn = -999;
    int last_failed_coup_turn = -999;
    // CR-4: 屠城后的“文明之敌”状态；到期前持续拉低外交并被邻国优先宣战。
    int last_massacre_turn = -999;
    int massacre_notoriety_until = -999;

    WarDomainState war;
    int active_cmd_index = 0;

    CivilizationState civilization;

    RulerState ruler;
    // 本国所有有名字的人物（国王、贵族、将领；含已故者，供 legends 使用）。
    std::vector<Person> notable_people;
    bool people_seeded = false;
    // 每回合重置的战争结算缓存，供性格演化读取。
    int turn_start_tiles = 0;
    int turn_start_settlements = 0;
    bool won_battle_this_turn = false;
    bool lost_battle_this_turn = false;
    int last_battle_commander_person_id = -1;
    DiplomacyState diplomacy;
    std::set<std::string> unlocked_flags;

    std::map<std::string, double> domain_urgency;
    std::map<std::string, double> domain_progress;

    CachedModifiers mods;
    // 外置事件带来的持续科研加成（0.5 表示 +50%），由 update_cached_effects 消费。
    double story_research_mod = 0.0;

    std::set<int> road_tiles;
    std::set<int> supply_stations;

    DisasterState disaster;
    
    Position get_capital_position() const {
        for (const auto& s : territory.settlements) {
            if (s.is_capital) return s.pos;
        }
        return Position(-1, -1);
    }

    int total_population() const {
        int total = 0;
        for (const auto& s : territory.settlements) total += s.population;
        return total;
    }

    bool has_coastal_settlement(const WorldData& world) const;
    double get_mortality_rate() const;
    bool has_flag(const std::string& flag) const;

    double effective_tech() const {
        return tech.level * (1.0 + civilization.level * Balance::CIV_LEVEL_TECH_MOD);
    }

    double effective_diplomacy() const {
        return std::max(0.0, std::min(1.0, personality.diplomacy + mods.diplomacy_mod));
    }

    void update_cached_effects(GameContext& ctx);
};

#endif // CIVILIZATION_KINGDOM_H
