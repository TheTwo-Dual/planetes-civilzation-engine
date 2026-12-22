// ============================================================
// FactionSystem.h - FR-6A0 faction system entry points
//
// A1/A2/A3/A4/A5 scope: deterministic formation, membership, leadership,
// dissolution, bounded economic actions, bounded sanctions/mediation, and
// common-defense consultation. No alliance/war matrix writes, forced treaties,
// or automatic war declarations.
// ============================================================
#ifndef CIVILIZATION_FACTIONSYSTEM_H
#define CIVILIZATION_FACTIONSYSTEM_H

#include <string>
#include <vector>

#include "GameContext.h"
#include "Kingdom.h"

namespace FactionSystem {

constexpr const char* kTraceFileName = "faction_trace.csv";
constexpr const char* kTraceHeader =
    "turn,faction_id,faction_name,charter,leader_id,leader_name,"
    "member_count,core_count,client_count,cohesion,legitimacy,"
    "power_share,active_action,event";

bool enabled();
bool trace_enabled();
// FR-6A0 A3: economic actions default on when factions are enabled; set
// CIV_FACTION_ECON=0 to disable them without disabling formation.
bool econ_enabled();
// FR-6A0 A4: sanctions and mediation default on when factions are enabled; set
// CIV_FACTION_DIPLO=0 to disable them without disabling formation.
bool diplo_enabled();
// FR-6A0 A5: common-defense consultation defaults on when factions are enabled;
// set CIV_FACTION_DEFENSE=0 to disable it without disabling formation.
bool defense_enabled();

std::string trace_path(const std::string& output_dir);
bool write_trace_header(const std::string& output_dir);

// Multipliers are neutral when A3 is disabled or no matching active action
// exists. They only affect existing trade lanes; no route is created here.
double trade_pact_multiplier(const GameContext& ctx, int a, int b, int turn);
double convoy_raid_multiplier(const GameContext& ctx, int kingdom_id, int turn);
double sanction_trade_multiplier(const GameContext& ctx, int kingdom_id, int turn);

// FR-6A0 A2: deterministic evaluation. Disabled means no state, event,
// trace, or RNG activity at all.
void process_politics(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);
// FR-6A0 A5: run after ally_join_wars and before process_wars. Uses only the
// normal WarSystem join entry; never writes war/alliance matrices directly.
void process_common_defense(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                            int turn);

}  // namespace FactionSystem

#endif  // CIVILIZATION_FACTIONSYSTEM_H
