// ============================================================
// Faction.h - FR-6A0 faction data model
//
// A1/A2/A3/A4/A5 scope: data plus deterministic formation, membership, leadership,
// dissolution, bounded economic actions, bounded sanctions/mediation, and
// common-defense consultation. No diplomacy or war state changes outside the
// A4 bounded modifiers and A5 normal WarSystem join calls.
// ============================================================
#ifndef CIVILIZATION_FACTION_H
#define CIVILIZATION_FACTION_H

#include <array>
#include <map>
#include <string>
#include <vector>

#include "Types.h"

enum class FactionCharter {
    TRADE = 0,
    DEFENSE,
    BALANCE,
    CULTURE,
    MIXED
};

enum class FactionStatus {
    ACTIVE = 0,
    DISSOLVING,
    DISSOLVED
};

enum class FactionRole {
    LEADER = 0,
    CORE,
    CLIENT,
    OBSERVER
};

enum class FactionActionType {
    TRADE_PACT = 0,
    CONVOY,
    COMMON_DEFENSE,
    SANCTION,
    MEDIATION,
    RELIEF,
    RECOGNITION
};

enum class FactionActionStatus {
    PROPOSED = 0,
    ACTIVE,
    SUCCEEDED,
    DECLINED,
    FAILED,
    EXPIRED
};

struct FactionMember {
    int kingdom_id = -1;
    FactionRole role = FactionRole::CORE;
    int joined_turn = -1;
    double loyalty = 0.5;
    double contribution = 0.0;
    int last_vote_turn = -999;
    int exit_cooldown_until = -1;
    bool suspended = false;
    int exit_eval_count = 0;
    int challenge_eval_count = 0;
};

struct FactionCommonAction {
    int id = -1;
    int faction_id = -1;
    FactionActionType type = FactionActionType::TRADE_PACT;
    FactionActionStatus status = FactionActionStatus::PROPOSED;
    int proposer_kingdom_id = -1;
    int target_kingdom_id = -1;
    int start_turn = -1;
    int expire_turn = -1;
    double support = 0.0;
    double cost = 0.0;
    std::string outcome;
};

struct Faction {
    int id = -1;
    std::string name;
    FactionCharter charter = FactionCharter::MIXED;
    FactionStatus status = FactionStatus::ACTIVE;
    int founded_turn = -1;
    int dissolved_turn = -1;
    int leader_kingdom_id = -1;
    std::vector<FactionMember> members;
    std::array<double, CULTURE_DIM> culture_centroid{};
    std::map<int, double> religion_profile;
    double cohesion = 0.0;
    double legitimacy = 0.5;
    int last_eval_turn = -1;
    int last_action_turn = -999;
    int active_action_id = -1;
    int dissolve_eval_count = 0;
    std::vector<int> recent_exit_turns;
    std::string dissolution_reason;
};

namespace FactionUtil {

const char* charter_name(FactionCharter charter);
const char* status_name(FactionStatus status);
const char* role_name(FactionRole role);
const char* action_type_name(FactionActionType type);
const char* action_status_name(FactionActionStatus status);

FactionMember* find_member(Faction& faction, int kingdom_id);
const FactionMember* find_member(const Faction& faction, int kingdom_id);
bool has_member(const Faction& faction, int kingdom_id);
int count_role(const Faction& faction, FactionRole role);

// Returns false and fills reason when the in-memory shape violates an invariant.
// A1 does not create factions; this is the contract used by later stages/tests.
bool validate(const Faction& faction, std::string* reason = nullptr);

}  // namespace FactionUtil

#endif  // CIVILIZATION_FACTION_H
