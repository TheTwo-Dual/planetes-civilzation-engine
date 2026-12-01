// ============================================================
// Kingdom.h - ����ʵ��
// ���������ģ���� 2.0.0��C++14�������߼����
// ============================================================
#ifndef CIVILIZATION_KINGDOM_H
#define CIVILIZATION_KINGDOM_H

#include <algorithm>
#include <array>
#include <vector>
#include <string>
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
    // ����/�Ƽ����С��޷�������� mod �ĳ�����Ч������ update_cached_effects �������ѣ�
    double research_points_flat = 0.0;   // ֱ���о���ӳɣ�ÿ�غ��ۼӣ�
    double culture_change_mod = 0.0;     // �Ļ���Ǩ��������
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
    std::unordered_map<int, double> npp_penalty;
    std::unordered_map<int, double> soil_penalty;
};

struct PopulationState {
    double food = 0.0;
    int max_population = 0;
    double sanitation = 100.0; // 0~100
    int plague_timer = 0;      // >0 = plague active
    double literacy = 0.05;    // 基础识字率 5%
};

struct CultureState {
    std::array<double, CULTURE_DIM> values;
};

struct TechState {
    double level = Balance::INITIAL_TECH_LEVEL;
    std::vector<TechID> owned;
};

struct TerritoryState {
    std::vector<Settlement> settlements;
    std::unordered_set<int> tiles;
    int max_territory_size = 0;
    std::vector<BuildingType> wonders_built;
};

struct MilitaryState {
    double infantry = 0.0;
    double cavalry = 0.0;
    double archers = 0.0;
    std::vector<Commander> commanders;

    double army() const { return infantry + cavalry + archers; }
};

struct EconomyState {
    double gold = 0.0;
};

struct PoliticsState {
    double stability = Balance::INITIAL_STABILITY;
    double tax_rate = Balance::INITIAL_TAX_RATE;
    double cohesion = Balance::INITIAL_COHESION;
    GovernmentType gov_type = GovernmentType::TRIBAL;
    ReligionType religion_type = ReligionType::PAGAN;
    bool has_heresy = false;
    double noble_power = 30.0;
    double merchant_power = 30.0;
    double clergy_power = 30.0;
    double counter_intel = 20.0;
};

struct DiplomacyState {
    std::vector<int> allies;
    double espionage_points = 0.0;
};

struct WarDomainState {
    int timer = 0;
    int peace_timer = 0;
    int total_wars = 0;
    bool in_world_war = false;
};

struct Kingdom {
    int id = -1;
    std::string name;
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
    int last_auto_settlement_turn = -999;

    WarDomainState war;
    int active_cmd_index = 0;

    CivilizationState civilization;

    RulerState ruler;
    DiplomacyState diplomacy;
    std::unordered_set<std::string> unlocked_flags;   // ������ǩ���ϣ���Ƽ�/�¼������������ǩ��

    // �洢ÿ��������о�ƫ�ã�����AI���ߣ�
    std::unordered_map<std::string, double> domain_urgency;
    std::unordered_map<std::string, double> domain_progress; // ���غϸ������о��˶���

    // ����
    CachedModifiers mods;

    std::unordered_set<int> road_tiles;
    std::unordered_set<int> supply_stations;   // ����վ���ڸ����������

    // �ֺ��ָ�״̬����¼ÿ�����ӵ����ֺ����µ�NPP/������ʧ�������𲽻ָ�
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

    bool has_coastal_settlement() const;
    double get_mortality_rate() const; // ��ǰƽ�������ʣ���ҽ�ƿƼ�Ӱ�죩
    bool has_flag(const std::string& flag) const; // �Ƿ��ѽ���ĳ�ؼ���ǩ

    double effective_tech() const {
        return tech.level * (1.0 + civilization.level * Balance::CIV_LEVEL_TECH_MOD);
    }

    // ��Ч�⽻�������Ը����ֵ���ӽ���/�Ƽ��ṩ�� DIPLOMACY ���������ü��� [0,1]
    double effective_diplomacy() const {
        return std::max(0.0, std::min(1.0, personality.diplomacy + mods.diplomacy_mod));
    }

    void update_cached_effects(GameContext& ctx);
};

#endif // CIVILIZATION_KINGDOM_H
