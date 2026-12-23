// ============================================================
// HistoryExporter.h - 只读历史快照与相变溯源
// 运行时只记录 Person/Kingdom 状态，不修改任何物理规则。
// ============================================================
#ifndef CIVILIZATION_HISTORY_EXPORTER_H
#define CIVILIZATION_HISTORY_EXPORTER_H

#include <string>
#include <vector>

#include "Faction.h"

struct GameContext;
struct Kingdom;

namespace HistoryExporter {

struct PersonHistoryState {
    int turn = -1;
    int person_id = -1;
    int kingdom_id = -1;
    std::string name;
    double pressure = 0.0;
    double inertia = 0.0;
    double private_wealth = 0.0;
    double wealth_satisfaction = 0.0;
    double power_satisfaction = 0.0;
    double security_satisfaction = 0.0;
    double wealth_preference = 1.0;
    double power_preference = 1.0;
    double security_preference = 1.0;
    double distance_to_ruler = -1.0;
    double max_same_kingdom_distance = -1.0;
    bool dangerous_rebel = false;
};

struct KingdomHistoryState {
    int turn = -1;
    int kingdom_id = -1;
    std::string name;
    bool alive = false;
    int population = 0;
    int settlements = 0;
    double sanitation = 0.0;
    double stability = 0.0;
    double gold = 0.0;
    double average_pressure = 0.0;
    double average_inertia = 0.0;
    double average_survival_satisfaction = 0.0;
    double average_wealth_satisfaction = 0.0;
    int ruler_person_id = -1;
    std::string ruler_name;
    bool is_vassal = false;
    int overlord_kingdom_id = -1;
    std::string overlord_name;
};

struct FactionMemberHistoryState {
    int kingdom_id = -1;
    std::string name;
    FactionRole role = FactionRole::CORE;
    double loyalty = 0.0;
    int joined_turn = -1;
};

struct FactionHistoryState {
    int faction_id = -1;
    std::string name;
    FactionCharter charter = FactionCharter::MIXED;
    FactionStatus status = FactionStatus::ACTIVE;
    int founded_turn = -1;
    int dissolved_turn = -1;
    int leader_kingdom_id = -1;
    std::string leader_name;
    double cohesion = 0.0;
    double legitimacy = 0.5;
    std::vector<FactionMemberHistoryState> members;
};

struct TurnHistorySnapshot {
    int turn = -1;
    std::vector<KingdomHistoryState> kingdoms;
    std::vector<PersonHistoryState> persons;
    std::vector<FactionHistoryState> factions;
};

void reset();
void capture_turn(const GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn);
void write_world_history_file(const GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                              const std::string& dir);

}  // namespace HistoryExporter

#endif  // CIVILIZATION_HISTORY_EXPORTER_H
