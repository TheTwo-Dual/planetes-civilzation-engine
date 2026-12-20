#include "Faction.h"

#include <set>

namespace FactionUtil {

const char* charter_name(FactionCharter charter) {
    switch (charter) {
        case FactionCharter::TRADE: return "TRADE";
        case FactionCharter::DEFENSE: return "DEFENSE";
        case FactionCharter::BALANCE: return "BALANCE";
        case FactionCharter::CULTURE: return "CULTURE";
        case FactionCharter::MIXED: return "MIXED";
    }
    return "MIXED";
}

const char* status_name(FactionStatus status) {
    switch (status) {
        case FactionStatus::ACTIVE: return "ACTIVE";
        case FactionStatus::DISSOLVING: return "DISSOLVING";
        case FactionStatus::DISSOLVED: return "DISSOLVED";
    }
    return "ACTIVE";
}

const char* role_name(FactionRole role) {
    switch (role) {
        case FactionRole::LEADER: return "LEADER";
        case FactionRole::CORE: return "CORE";
        case FactionRole::CLIENT: return "CLIENT";
        case FactionRole::OBSERVER: return "OBSERVER";
    }
    return "CORE";
}

const char* action_type_name(FactionActionType type) {
    switch (type) {
        case FactionActionType::TRADE_PACT: return "TRADE_PACT";
        case FactionActionType::CONVOY: return "CONVOY";
        case FactionActionType::COMMON_DEFENSE: return "COMMON_DEFENSE";
        case FactionActionType::SANCTION: return "SANCTION";
        case FactionActionType::MEDIATION: return "MEDIATION";
        case FactionActionType::RELIEF: return "RELIEF";
        case FactionActionType::RECOGNITION: return "RECOGNITION";
    }
    return "TRADE_PACT";
}

const char* action_status_name(FactionActionStatus status) {
    switch (status) {
        case FactionActionStatus::PROPOSED: return "PROPOSED";
        case FactionActionStatus::ACTIVE: return "ACTIVE";
        case FactionActionStatus::SUCCEEDED: return "SUCCEEDED";
        case FactionActionStatus::DECLINED: return "DECLINED";
        case FactionActionStatus::FAILED: return "FAILED";
        case FactionActionStatus::EXPIRED: return "EXPIRED";
    }
    return "PROPOSED";
}

FactionMember* find_member(Faction& faction, int kingdom_id) {
    for (FactionMember& member : faction.members) {
        if (member.kingdom_id == kingdom_id) return &member;
    }
    return nullptr;
}

const FactionMember* find_member(const Faction& faction, int kingdom_id) {
    for (const FactionMember& member : faction.members) {
        if (member.kingdom_id == kingdom_id) return &member;
    }
    return nullptr;
}

bool has_member(const Faction& faction, int kingdom_id) {
    return find_member(faction, kingdom_id) != nullptr;
}

int count_role(const Faction& faction, FactionRole role) {
    int count = 0;
    for (const FactionMember& member : faction.members) {
        if (member.role == role) ++count;
    }
    return count;
}

bool validate(const Faction& faction, std::string* reason) {
    auto fail = [&](const char* text) {
        if (reason != nullptr) *reason = text;
        return false;
    };

    if (faction.id < 0) return fail("faction id must be non-negative");

    std::set<int> kingdom_ids;
    int leaders = 0;
    int voting_members = 0;
    for (const FactionMember& member : faction.members) {
        if (member.kingdom_id < 0) return fail("member kingdom id must be non-negative");
        if (!kingdom_ids.insert(member.kingdom_id).second) {
            return fail("duplicate faction member");
        }
        if (member.role == FactionRole::LEADER) ++leaders;
        if (member.role == FactionRole::LEADER ||
            member.role == FactionRole::CORE) {
            ++voting_members;
        }
    }

    if (faction.status == FactionStatus::ACTIVE) {
        if (faction.leader_kingdom_id < 0) return fail("active faction has no leader");
        if (leaders != 1) return fail("active faction must have exactly one leader");
        if (voting_members < 3) return fail("active faction needs at least three voting members");
        const FactionMember* leader = find_member(faction, faction.leader_kingdom_id);
        if (leader == nullptr || leader->role != FactionRole::LEADER) {
            return fail("leader id does not match a LEADER member");
        }
    } else {
        if (leaders > 1) return fail("faction has multiple leaders");
        if (leaders == 1 &&
            (faction.leader_kingdom_id < 0 ||
             find_member(faction, faction.leader_kingdom_id) == nullptr)) {
            return fail("leader id does not match a member");
        }
    }

    if (faction.cohesion < 0.0 || faction.cohesion > 1.0) {
        return fail("cohesion outside [0, 1]");
    }
    if (faction.legitimacy < 0.0 || faction.legitimacy > 1.0) {
        return fail("legitimacy outside [0, 1]");
    }
    for (double value : faction.culture_centroid) {
        if (value < 0.0 || value > 1.0) return fail("culture centroid outside [0, 1]");
    }
    for (const auto& entry : faction.religion_profile) {
        if (entry.first < 0) return fail("religion profile has negative id");
        if (entry.second < 0.0 || entry.second > 1.0) {
            return fail("religion profile share outside [0, 1]");
        }
    }

    if (reason != nullptr) reason->clear();
    return true;
}

}  // namespace FactionUtil
