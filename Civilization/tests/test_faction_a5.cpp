#include "test_framework.h"

#include <array>
#include <cstdlib>
#include <string>
#include <vector>

#include "Faction.h"
#include "FactionSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PersonSystem.h"
#include "TradeState.h"

namespace {

struct ScopedEnv {
    explicit ScopedEnv(const char* key) : key_(key) {
        const char* old = std::getenv(key);
        if (old != nullptr) {
            had_old_ = true;
            old_ = old;
        }
    }
    ~ScopedEnv() {
        if (had_old_) {
            setenv(key_.c_str(), old_.c_str(), 1);
        } else {
            unsetenv(key_.c_str());
        }
    }
    void set(const char* value) { setenv(key_.c_str(), value, 1); }
    void unset() { unsetenv(key_.c_str()); }

private:
    std::string key_;
    std::string old_;
    bool had_old_ = false;
};

Kingdom make_kingdom(int id, int cluster, int power) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = "K" + std::to_string(id);
    kingdom.alive = true;
    kingdom.culture.key = "C" + std::to_string(cluster);
    static const double kCultures[3][4] = {
        {0.20, 0.80, 0.30, 0.70},
        {0.70, 0.30, 0.80, 0.40},
        {0.40, 0.60, 0.50, 0.90}};
    for (int i = 0; i < CULTURE_DIM; ++i) {
        kingdom.culture.values[i] = kCultures[cluster][i];
    }
    kingdom.politics.gov_type = static_cast<GovernmentType>(cluster % 5);
    kingdom.politics.religion_type = static_cast<ReligionType>(cluster % 4);
    kingdom.politics.legitimacy = 80.0;
    kingdom.politics.stability = 80.0;
    kingdom.personality.aggression = 1.0;
    kingdom.personality.caution = 0.0;
    kingdom.economy.treasury = 1000.0 + 100.0 * power;
    kingdom.military.infantry = 200.0 + 20.0 * power;
    kingdom.military.archers = 80.0 + 5.0 * power;
    kingdom.military.morale = 80.0;
    kingdom.tech.level = 1.0 + 0.1 * power;
    kingdom.population.food = 100000.0;
    kingdom.ruler.name = "R" + std::to_string(id);

    Settlement capital;
    capital.id = 100 + id;
    capital.pos = Position(id % 10, id / 10);
    capital.population = 5000 + 100 * power;
    capital.is_capital = true;
    capital.name = "首都" + std::to_string(id);
    kingdom.territory.settlements.push_back(capital);
    return kingdom;
}

struct SyntheticWorld {
    GameContext ctx;
    std::vector<Kingdom> kingdoms;

    explicit SyntheticWorld(int count = 18) {
        ctx.init_maps(20, 20);
        ctx.resize_matrices(40);
        ctx.simulation_seed = 12345;
        for (int i = 0; i < count; ++i) {
            kingdoms.push_back(make_kingdom(i, i % 3, i / 3));
        }
        for (const Kingdom& kingdom : kingdoms) {
            const Settlement& capital = kingdom.territory.settlements[0];
            SettlementRecord record;
            record.id = capital.id;
            record.kingdom_id = kingdom.id;
            record.name = capital.name;
            record.pos = capital.pos;
            record.production.food = (kingdom.id % 3 == 0) ? 30.0 : 5.0;
            record.production.metal = (kingdom.id % 3 == 1) ? 20.0 : 4.0;
            record.production.wood = (kingdom.id % 3 == 2) ? 25.0 : 6.0;
            ctx.trade.records[record.id] = record;
        }
        for (int i = 0; i < count; ++i) {
            for (int j = i + 1; j < count; ++j) {
                if (i % 3 != j % 3) continue;
                TradeLane lane;
                lane.id = static_cast<int>(ctx.trade.routes.size()) + 1;
                lane.from_id = kingdoms[i].territory.settlements[0].id;
                lane.to_id = kingdoms[j].territory.settlements[0].id;
                lane.from_kingdom = i;
                lane.to_kingdom = j;
                lane.status = RouteStatus::Active;
                lane.last_flow.food = 5.0;
                lane.last_flow.metal = 5.0;
                lane.last_flow.wood = 5.0;
                lane.profit_multiplier = 1.0;
                ctx.trade.routes.push_back(lane);
                ctx.allianceMatrix[i][j] = true;
                ctx.allianceMatrix[j][i] = true;
            }
        }
    }
};

void run_politics(SyntheticWorld& world, int turn) {
    FactionSystem::process_politics(world.ctx, world.kingdoms, turn);
}

void run_defense(SyntheticWorld& world, int turn) {
    FactionSystem::process_common_defense(world.ctx, world.kingdoms, turn);
}

Faction* first_active(SyntheticWorld& world) {
    for (Faction& faction : world.ctx.factions) {
        if (faction.status == FactionStatus::ACTIVE) return &faction;
    }
    return nullptr;
}

FactionCommonAction* active_action(GameContext& ctx, Faction& faction) {
    for (FactionCommonAction& action : ctx.faction_actions) {
        if (action.id == faction.active_action_id &&
            action.status == FactionActionStatus::ACTIVE) {
            return &action;
        }
    }
    return nullptr;
}

int action_count(const GameContext& ctx, FactionActionType type) {
    int count = 0;
    for (const FactionCommonAction& action : ctx.faction_actions) {
        if (action.type == type) ++count;
    }
    return count;
}

int faction_action_count(const GameContext& ctx, int faction_id,
                         FactionActionType type) {
    int count = 0;
    for (const FactionCommonAction& action : ctx.faction_actions) {
        if (action.faction_id == faction_id && action.type == type) ++count;
    }
    return count;
}

bool has_event_name(const GameContext& ctx, const std::string& name) {
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.name == name) return true;
    }
    return false;
}

int event_count(const GameContext& ctx, const std::string& name, int turn) {
    int count = 0;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.turn == turn && event.name == name) ++count;
    }
    return count;
}

Faction* prepare_faction(SyntheticWorld& world) {
    run_politics(world, 40);
    Faction* faction = first_active(world);
    if (faction == nullptr) return nullptr;
    faction->active_action_id = -1;
    faction->last_action_turn = -999;
    faction->legitimacy = 0.50;
    for (FactionMember& member : faction->members) {
        member.loyalty = 1.0;
    }
    return faction;
}

int member_id(const Faction& faction, size_t index) {
    return faction.members[index].kingdom_id;
}

int external_id(const Faction& faction, int count) {
    for (int id = 0; id < count; ++id) {
        if (!FactionUtil::has_member(faction, id)) return id;
    }
    return -1;
}

void seed_ruler(SyntheticWorld& world, int id) {
    if (id < 0 || id >= static_cast<int>(world.kingdoms.size())) return;
    PersonSystem::sync_ruler_person(world.ctx, world.kingdoms[id], 40);
}

void set_war(SyntheticWorld& world, int a, int b) {
    world.ctx.warMatrix[a][b] = 1;
    world.ctx.warMatrix[b][a] = 1;
    world.ctx.warStateMatrix[a][b].start_turn = 50;
    world.ctx.warStateMatrix[b][a].start_turn = 50;
}

}  // namespace

TEST_CASE(fr6a0_a5_common_defense_proposes_and_joins_via_normal_war_entry) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    ScopedEnv defense("CIV_FACTION_DEFENSE");
    factions.set("1");
    econ.set("0");
    diplo.set("0");
    defense.set("1");

    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    CHECK(faction->members.size() >= 3);
    if (faction->members.size() < 3) return;

    const int defender = member_id(*faction, 1);
    const int attacker = external_id(*faction,
                                     static_cast<int>(world.kingdoms.size()));
    CHECK(attacker >= 0);
    if (attacker < 0) return;
    for (const FactionMember& member : faction->members) {
        seed_ruler(world, member.kingdom_id);
    }
    seed_ruler(world, attacker);
    world.kingdoms[attacker].military.infantry = 100000.0;
    world.kingdoms[attacker].military.archers = 50000.0;
    set_war(world, defender, attacker);

    const std::vector<std::vector<bool>> alliance_before =
        world.ctx.allianceMatrix;
    run_defense(world, 60);

    FactionCommonAction* action = active_action(world.ctx, *faction);
    CHECK(action != nullptr);
    if (action == nullptr) return;
    CHECK(action->type == FactionActionType::COMMON_DEFENSE);
    CHECK_EQ(action->proposer_kingdom_id, faction->leader_kingdom_id);
    CHECK_EQ(action->target_kingdom_id, attacker);
    CHECK(has_event_name(world.ctx, "阵营共同防御"));
    CHECK(world.ctx.allianceMatrix == alliance_before);
    CHECK_EQ(world.ctx.warMatrix[defender][attacker], 1);
    CHECK(event_count(world.ctx, "阵营共同防御", 60) <= 2);
    CHECK(event_count(world.ctx, "阵营参战", 60) +
              event_count(world.ctx, "拒绝共同防御", 60) <= 2);

    int joined_members = 0;
    for (const FactionMember& member : faction->members) {
        if (member.kingdom_id == defender) continue;
        if (world.ctx.warMatrix[member.kingdom_id][attacker] != 0) {
            ++joined_members;
        }
    }
    CHECK(joined_members >= 1);
}

TEST_CASE(fr6a0_a5_client_follows_patron_into_war) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    ScopedEnv defense("CIV_FACTION_DEFENSE");
    factions.set("1");
    econ.set("0");
    diplo.set("0");
    defense.set("1");

    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    CHECK(faction->members.size() >= 3);
    if (faction->members.size() < 3) return;

    const int leader = faction->leader_kingdom_id;
    const int client = member_id(*faction, faction->members.size() - 1);
    const int attacker = external_id(*faction,
                                     static_cast<int>(world.kingdoms.size()));
    CHECK(client != leader);
    CHECK(attacker >= 0);
    if (client == leader || attacker < 0) return;

    FactionMember* client_member = FactionUtil::find_member(*faction, client);
    CHECK(client_member != nullptr);
    if (client_member == nullptr) return;
    client_member->role = FactionRole::CLIENT;
    world.kingdoms[client].is_vassal = true;
    world.kingdoms[client].overlord_kingdom_id = leader;
    for (const FactionMember& member : faction->members) {
        seed_ruler(world, member.kingdom_id);
    }
    seed_ruler(world, attacker);
    world.kingdoms[attacker].military.infantry = 100000.0;
    world.kingdoms[attacker].military.archers = 50000.0;
    set_war(world, leader, attacker);

    run_defense(world, 60);
    FactionCommonAction* action = active_action(world.ctx, *faction);
    CHECK(action != nullptr);
    if (action == nullptr) return;
    CHECK(action->type == FactionActionType::COMMON_DEFENSE);
    CHECK_EQ(world.ctx.warMatrix[client][attacker], 1);
    CHECK_EQ(world.ctx.warMatrix[attacker][client], 1);
}

TEST_CASE(fr6a0_a5_defense_takes_priority_over_ongoing_action) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    ScopedEnv defense("CIV_FACTION_DEFENSE");
    factions.set("1");
    econ.set("0");
    diplo.set("0");
    defense.set("1");

    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;

    FactionCommonAction economic;
    economic.id = world.ctx.next_faction_action_id++;
    economic.faction_id = faction->id;
    economic.type = FactionActionType::TRADE_PACT;
    economic.status = FactionActionStatus::ACTIVE;
    economic.proposer_kingdom_id = faction->leader_kingdom_id;
    economic.start_turn = 40;
    economic.expire_turn = 80;
    world.ctx.faction_actions.push_back(economic);
    const int economic_id = economic.id;
    faction->active_action_id = economic_id;
    faction->last_action_turn = 40;

    const int defender = member_id(*faction, 1);
    const int attacker = external_id(*faction,
                                     static_cast<int>(world.kingdoms.size()));
    set_war(world, defender, attacker);
    run_defense(world, 60);

    bool economic_expired = false;
    for (const FactionCommonAction& stored : world.ctx.faction_actions) {
        if (stored.id == economic_id &&
            stored.status == FactionActionStatus::EXPIRED) {
            economic_expired = true;
        }
    }
    CHECK(economic_expired);
    FactionCommonAction* action = active_action(world.ctx, *faction);
    CHECK(action != nullptr);
    if (action == nullptr) return;
    CHECK(action->type == FactionActionType::COMMON_DEFENSE);
}

TEST_CASE(fr6a0_a5_leader_refusal_lowers_legitimacy) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    ScopedEnv defense("CIV_FACTION_DEFENSE");
    factions.set("1");
    econ.set("0");
    diplo.set("0");
    defense.set("1");

    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    CHECK(faction->members.size() >= 3);
    if (faction->members.size() < 3) return;

    const int leader = faction->leader_kingdom_id;
    const int defender = member_id(*faction, 1);
    const int attacker = external_id(*faction,
                                     static_cast<int>(world.kingdoms.size()));
    CHECK(attacker >= 0);
    if (attacker < 0) return;
    set_war(world, defender, attacker);
    world.kingdoms[leader].war.timer = 10;
    world.kingdoms[attacker].military.infantry = 0.0;
    world.kingdoms[attacker].military.archers = 0.0;
    world.kingdoms[attacker].economy.treasury = 0.0;
    world.kingdoms[leader].personality.aggression = 0.0;
    world.kingdoms[leader].personality.caution = 1.0;
    FactionMember* leader_member = FactionUtil::find_member(*faction, leader);
    CHECK(leader_member != nullptr);
    if (leader_member != nullptr) leader_member->loyalty = 0.0;
    // Make the leader's affinity to the defender as low as possible.
    world.kingdoms[leader].culture.values[0] = 1.0;
    world.kingdoms[leader].culture.values[1] = 0.0;
    world.kingdoms[leader].culture.values[2] = 1.0;
    world.kingdoms[leader].culture.values[3] = 0.0;
    world.kingdoms[leader].politics.religion_type = ReligionType::PAGAN;
    world.kingdoms[leader].politics.gov_type = GovernmentType::TRIBAL;
    world.ctx.trade.routes.clear();
    for (auto& row : world.ctx.allianceMatrix) {
        for (auto&& value : row) value = false;
    }

    const double before = faction->legitimacy;
    run_defense(world, 60);

    FactionCommonAction* action = active_action(world.ctx, *faction);
    CHECK(action != nullptr);
    if (action == nullptr) return;
    CHECK(action->type == FactionActionType::COMMON_DEFENSE);
    CHECK(faction->legitimacy < before - 0.099);
    CHECK(has_event_name(world.ctx, "拒绝共同防御"));
}

TEST_CASE(fr6a0_a5_same_war_is_not_repeated) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    ScopedEnv defense("CIV_FACTION_DEFENSE");
    factions.set("1");
    econ.set("0");
    diplo.set("0");
    defense.set("1");

    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    const int defender = member_id(*faction, 1);
    const int attacker = external_id(*faction,
                                     static_cast<int>(world.kingdoms.size()));
    set_war(world, defender, attacker);
    run_defense(world, 60);
    CHECK_EQ(faction_action_count(world.ctx, faction->id,
                                  FactionActionType::COMMON_DEFENSE),
             1);
    run_defense(world, 70);
    CHECK_EQ(faction_action_count(world.ctx, faction->id,
                                  FactionActionType::COMMON_DEFENSE),
             1);
}

TEST_CASE(fr6a0_a5_defense_switch_off_has_no_effect) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    ScopedEnv defense("CIV_FACTION_DEFENSE");
    factions.set("1");
    econ.set("0");
    diplo.set("0");
    defense.set("0");

    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    const int defender = member_id(*faction, 1);
    const int attacker = external_id(*faction,
                                     static_cast<int>(world.kingdoms.size()));
    set_war(world, defender, attacker);
    const std::vector<std::vector<int>> war_before = world.ctx.warMatrix;
    const std::vector<std::vector<bool>> alliance_before =
        world.ctx.allianceMatrix;
    const size_t actions_before = world.ctx.faction_actions.size();

    run_defense(world, 60);
    CHECK_EQ(world.ctx.faction_actions.size(), actions_before);
    CHECK(world.ctx.warMatrix == war_before);
    CHECK(world.ctx.allianceMatrix == alliance_before);
    CHECK(!has_event_name(world.ctx, "阵营共同防御"));
    CHECK(!has_event_name(world.ctx, "阵营参战"));
    CHECK(!has_event_name(world.ctx, "拒绝共同防御"));
}
