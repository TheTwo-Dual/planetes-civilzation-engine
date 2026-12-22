#include "test_framework.h"

#include <array>
#include <cstdlib>
#include <string>
#include <vector>

#include "Faction.h"
#include "FactionSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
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
    kingdom.personality.aggression = 0.5;
    kingdom.economy.treasury = 1000.0 + 100.0 * power;
    kingdom.military.infantry = 200.0 + 20.0 * power;
    kingdom.military.archers = 80.0 + 5.0 * power;
    kingdom.military.morale = 80.0;
    kingdom.tech.level = 1.0 + 0.1 * power;
    kingdom.population.food = 100000.0;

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

bool has_event_name(const GameContext& ctx, const std::string& name) {
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.name == name) return true;
    }
    return false;
}

Faction* prepare_faction(SyntheticWorld& world) {
    run_politics(world, 40);
    Faction* faction = first_active(world);
    if (faction == nullptr) return nullptr;
    faction->active_action_id = -1;
    faction->last_action_turn = -999;
    faction->legitimacy = 0.50;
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

void set_war(SyntheticWorld& world, int a, int b) {
    world.ctx.warMatrix[a][b] = 1;
    world.ctx.warMatrix[b][a] = 1;
    world.ctx.warStateMatrix[a][b].start_turn = 50;
    world.ctx.warStateMatrix[b][a].start_turn = 50;
}

}  // namespace

TEST_CASE(fr6a0_a4_sanction_targets_external_and_only_changes_target) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    factions.set("1");
    econ.set("0");
    diplo.set("1");
    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;

    const int member = member_id(*faction, 0);
    const int target = external_id(*faction, static_cast<int>(world.kingdoms.size()));
    CHECK(target >= 0);
    if (target < 0) return;
    set_war(world, member, target);
    const int unrelated = (target + 1) % static_cast<int>(world.kingdoms.size());
    world.ctx.diplomacyMatrix[member][target] = 50.0;
    world.ctx.diplomacyMatrix[target][member] = 50.0;
    world.ctx.diplomacyMatrix[member][unrelated] = 50.0;
    world.ctx.diplomacyMatrix[unrelated][member] = 50.0;

    run_politics(world, 60);
    FactionCommonAction* action = active_action(world.ctx, *faction);
    CHECK(action != nullptr);
    if (action == nullptr) return;
    CHECK(action->type == FactionActionType::SANCTION);
    CHECK(action->target_kingdom_id == target);
    CHECK(!FactionUtil::has_member(*faction, action->target_kingdom_id));
    CHECK(world.ctx.diplomacyMatrix[member][target] > 34.99);
    CHECK(world.ctx.diplomacyMatrix[member][target] < 35.01);
    CHECK(world.ctx.diplomacyMatrix[target][member] > 34.99);
    CHECK(world.ctx.diplomacyMatrix[target][member] < 35.01);
    CHECK_EQ(world.ctx.diplomacyMatrix[member][unrelated], 50.0);
    CHECK_EQ(world.ctx.warMatrix[member][target], 1);
    CHECK(FactionSystem::sanction_trade_multiplier(world.ctx, target, 61) < 0.901);
    CHECK(FactionSystem::sanction_trade_multiplier(world.ctx, target, 61) > 0.899);
    CHECK(has_event_name(world.ctx, "阵营制裁"));
}

TEST_CASE(fr6a0_a4_sanction_accepts_massacre_notoriety_trigger) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    factions.set("1");
    econ.set("0");
    diplo.set("1");
    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    const int target = external_id(*faction, static_cast<int>(world.kingdoms.size()));
    CHECK(target >= 0);
    if (target < 0) return;
    world.kingdoms[target].massacre_notoriety_until = 100;
    run_politics(world, 60);
    FactionCommonAction* action = active_action(world.ctx, *faction);
    CHECK(action != nullptr);
    if (action == nullptr) return;
    CHECK(action->type == FactionActionType::SANCTION);
    CHECK(action->target_kingdom_id == target);
}

TEST_CASE(fr6a0_a4_mediation_boosts_diplomacy_without_forcing_peace) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    factions.set("1");
    econ.set("0");
    diplo.set("1");
    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    CHECK(faction->members.size() >= 2);
    if (faction->members.size() < 2) return;
    const size_t client_a = faction->members.size() - 2;
    const size_t client_b = faction->members.size() - 1;
    faction->members[client_a].role = FactionRole::CLIENT;
    faction->members[client_b].role = FactionRole::CLIENT;
    const int a = member_id(*faction, client_a);
    const int b = member_id(*faction, client_b);
    set_war(world, a, b);
    world.kingdoms[a].military.infantry = 1000.0;
    world.kingdoms[b].military.infantry = 1000.0;
    world.kingdoms[a].personality.aggression = 0.9;
    world.kingdoms[b].personality.aggression = 0.9;
    world.kingdoms[a].politics.stability = 0.0;
    world.kingdoms[b].politics.stability = 0.0;
    world.ctx.warStateMatrix[a][b].exhaustion = 0.0;
    world.ctx.warStateMatrix[b][a].exhaustion = 0.0;
    world.ctx.diplomacyMatrix[a][b] = 40.0;
    world.ctx.diplomacyMatrix[b][a] = 40.0;

    run_politics(world, 60);
    FactionCommonAction* action = active_action(world.ctx, *faction);
    CHECK(action != nullptr);
    if (action == nullptr) return;
    CHECK(action->type == FactionActionType::MEDIATION);
    CHECK(world.ctx.diplomacyMatrix[a][b] > 49.99);
    CHECK(world.ctx.diplomacyMatrix[a][b] < 50.01);
    CHECK_EQ(world.ctx.warMatrix[a][b], 1);
    CHECK_EQ(world.ctx.warMatrix[b][a], 1);
    CHECK(world.ctx.find_active_treaty(a, b, TreatyType::PEACE) == nullptr);
    CHECK(has_event_name(world.ctx, "阵营调停"));
}

TEST_CASE(fr6a0_a4_mediation_proposes_peace_without_forcing_it) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    factions.set("1");
    econ.set("0");
    diplo.set("1");
    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    CHECK(faction->members.size() >= 2);
    if (faction->members.size() < 2) return;
    const int a = member_id(*faction, 0);
    const int b = member_id(*faction, 1);
    set_war(world, a, b);
    world.kingdoms[a].military.infantry = 500.0;
    world.kingdoms[b].military.infantry = 500.0;
    world.kingdoms[a].military.archers = 0.0;
    world.kingdoms[b].military.archers = 0.0;
    world.kingdoms[a].personality.aggression = 0.0;
    world.kingdoms[b].personality.aggression = 0.0;
    world.kingdoms[a].politics.stability = 100.0;
    world.kingdoms[b].politics.stability = 100.0;
    world.ctx.warStateMatrix[a][b].exhaustion = 100.0;
    world.ctx.warStateMatrix[b][a].exhaustion = 100.0;

    run_politics(world, 60);
    FactionCommonAction* action = active_action(world.ctx, *faction);
    CHECK(action != nullptr);
    if (action == nullptr) return;
    CHECK(action->type == FactionActionType::MEDIATION);
    CHECK_EQ(world.ctx.warMatrix[a][b], 1);
    CHECK_EQ(world.ctx.warMatrix[b][a], 1);
    CHECK(world.ctx.warStateMatrix[a][b].offered_peace);
    CHECK(world.ctx.warStateMatrix[b][a].offered_peace);
    CHECK(world.ctx.find_active_treaty(a, b, TreatyType::PEACE) == nullptr);
}

TEST_CASE(fr6a0_a4_diplo_disabled_has_no_action_or_matrix_effect) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    factions.set("1");
    econ.set("0");
    diplo.set("0");
    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    const int member = member_id(*faction, 0);
    const int target = external_id(*faction, static_cast<int>(world.kingdoms.size()));
    CHECK(target >= 0);
    if (target < 0) return;
    set_war(world, member, target);
    const double before = world.ctx.diplomacyMatrix[member][target];
    const std::vector<std::vector<int>> war_before = world.ctx.warMatrix;
    const std::vector<std::vector<bool>> alliance_before = world.ctx.allianceMatrix;

    run_politics(world, 60);
    CHECK(world.ctx.faction_actions.empty());
    CHECK_EQ(world.ctx.diplomacyMatrix[member][target], before);
    CHECK(world.ctx.warMatrix == war_before);
    CHECK(world.ctx.allianceMatrix == alliance_before);
    CHECK(!has_event_name(world.ctx, "阵营制裁"));
    CHECK(!has_event_name(world.ctx, "阵营调停"));
}

TEST_CASE(fr6a0_a4_diplomatic_events_respect_per_turn_cap) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv diplo("CIV_FACTION_DIPLO");
    factions.set("1");
    econ.set("0");
    diplo.set("1");
    SyntheticWorld world;
    Faction* faction = prepare_faction(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    const int target = external_id(*faction, static_cast<int>(world.kingdoms.size()));
    CHECK(target >= 0);
    if (target < 0) return;
    set_war(world, member_id(*faction, 0), target);
    world.kingdoms[target].massacre_notoriety_until = 100;
    run_politics(world, 60);

    int count = 0;
    for (const EventRecord& event : world.ctx.globalEventLog) {
        if (event.turn != 60) continue;
        if (event.name == "阵营制裁" || event.name == "阵营调停" ||
            event.name == "拒绝共同行动" || event.name == "阵营行动失败") {
            ++count;
        }
    }
    CHECK(count <= 2);
}
