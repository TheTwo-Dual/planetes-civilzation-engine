#include "test_framework.h"

#include <array>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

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

std::string make_temp_dir() {
    char tmpl[] = "/tmp/civ_faction_a3_XXXXXX";
    char* path = mkdtemp(tmpl);
    return path != nullptr ? std::string(path) : std::string();
}

void cleanup_dir(const std::string& dir) {
    if (dir.empty()) return;
    std::remove((dir + "/faction_trace.csv").c_str());
    rmdir(dir.c_str());
}

std::string read_file(const std::string& path) {
    std::ifstream in(path);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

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

    int active_factions() const {
        int count = 0;
        for (const Faction& faction : ctx.factions) {
            if (faction.status != FactionStatus::DISSOLVED) ++count;
        }
        return count;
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

void reset_action_state(Faction& faction) {
    faction.active_action_id = -1;
    faction.last_action_turn = -999;
}

}  // namespace

TEST_CASE(fr6a0_a3_trade_pact_forms_and_applies_existing_lane_bonus) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    factions.set("1");
    econ.unset();
    SyntheticWorld world;
    run_politics(world, 40);

    Faction* faction = first_active(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    FactionCommonAction* action = active_action(world.ctx, *faction);
    CHECK(action != nullptr);
    if (action == nullptr) return;
    CHECK(action->type == FactionActionType::TRADE_PACT);
    CHECK(action->status == FactionActionStatus::ACTIVE);
    CHECK(action->support >= 0.50);

    int member_a = -1;
    int member_b = -1;
    for (const TradeLane& lane : world.ctx.trade.routes) {
        if (FactionUtil::has_member(*faction, lane.from_kingdom) &&
            FactionUtil::has_member(*faction, lane.to_kingdom)) {
            member_a = lane.from_kingdom;
            member_b = lane.to_kingdom;
            break;
        }
    }
    CHECK(member_a >= 0);
    CHECK(member_b >= 0);
    if (member_a >= 0 && member_b >= 0) {
        CHECK(FactionSystem::trade_pact_multiplier(world.ctx, member_a,
                                                   member_b, 41) > 1.049);
        CHECK(FactionSystem::trade_pact_multiplier(world.ctx, member_a,
                                                   member_b, 41) < 1.051);
    }
    CHECK(FactionSystem::trade_pact_multiplier(world.ctx, 0, 1, 41) <= 1.001);

    run_politics(world, 60);
    CHECK(has_event_name(world.ctx, "阵营贸易协定"));
}

TEST_CASE(fr6a0_a3_econ_disabled_keeps_formation_but_no_actions_or_trade_changes) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    factions.set("1");
    econ.set("0");
    SyntheticWorld world;
    const std::vector<TradeLane> routes_before = world.ctx.trade.routes;
    std::vector<double> treasury_before;
    for (const Kingdom& kingdom : world.kingdoms) {
        treasury_before.push_back(kingdom.economy.treasury);
    }
    run_politics(world, 40);

    CHECK(world.active_factions() > 0);
    CHECK(world.ctx.faction_actions.empty());
    CHECK(!has_event_name(world.ctx, "阵营贸易协定"));
    CHECK(!has_event_name(world.ctx, "阵营护航"));
    CHECK(!has_event_name(world.ctx, "阵营救济"));
    CHECK_EQ(world.ctx.trade.routes.size(), routes_before.size());
    for (size_t i = 0; i < routes_before.size(); ++i) {
        CHECK_EQ(world.ctx.trade.routes[i].profit_multiplier,
                 routes_before[i].profit_multiplier);
    }
    for (size_t i = 0; i < world.kingdoms.size(); ++i) {
        CHECK_EQ(world.kingdoms[i].economy.treasury, treasury_before[i]);
    }
}

TEST_CASE(fr6a0_a3_action_expires_and_allows_a_new_action) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    factions.set("1");
    econ.unset();
    SyntheticWorld world;
    run_politics(world, 40);
    Faction* faction = first_active(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    const int first_id = faction->active_action_id;
    CHECK(first_id >= 0);
    run_politics(world, 50);
    CHECK_EQ(faction->active_action_id, first_id);

    run_politics(world, 60);
    bool first_expired = false;
    for (const FactionCommonAction& action : world.ctx.faction_actions) {
        if (action.id == first_id) {
            first_expired = action.status == FactionActionStatus::EXPIRED;
        }
    }
    CHECK(first_expired);
    CHECK(faction->active_action_id >= 0);
    CHECK(faction->active_action_id != first_id);
}

TEST_CASE(fr6a0_a3_relief_moves_food_and_treasury_without_creating_them) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    factions.set("1");
    econ.unset();
    SyntheticWorld world;
    run_politics(world, 40);
    Faction* faction = first_active(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;

    int recipient = -1;
    for (const FactionMember& member : faction->members) {
        if (member.role == FactionRole::CORE &&
            member.kingdom_id != faction->leader_kingdom_id) {
            recipient = member.kingdom_id;
            break;
        }
    }
    CHECK(recipient >= 0);
    if (recipient < 0) return;
    for (Kingdom& kingdom : world.kingdoms) {
        kingdom.population.food = 100000.0;
        if (kingdom.id == recipient) kingdom.population.food = 0.0;
    }
    double food_before = 0.0;
    double treasury_before = 0.0;
    for (const Kingdom& kingdom : world.kingdoms) {
        food_before += kingdom.population.food;
        treasury_before += kingdom.economy.treasury;
    }
    reset_action_state(*faction);
    world.ctx.faction_actions.clear();

    run_politics(world, 50);
    FactionCommonAction* action = active_action(world.ctx, *faction);
    CHECK(action != nullptr);
    if (action == nullptr) return;
    CHECK(action->type == FactionActionType::RELIEF);
    CHECK(has_event_name(world.ctx, "阵营救济"));

    double food_after = 0.0;
    double treasury_after = 0.0;
    double recipient_stability = 0.0;
    for (const Kingdom& kingdom : world.kingdoms) {
        food_after += kingdom.population.food;
        treasury_after += kingdom.economy.treasury;
        if (kingdom.id == recipient) {
            recipient_stability = kingdom.politics.stability;
        }
    }
    CHECK(food_after >= food_before - 1e-6);
    CHECK(food_after <= food_before + 1e-6);
    CHECK(treasury_after >= treasury_before - 1e-6);
    CHECK(treasury_after <= treasury_before + 1e-6);
    CHECK(recipient_stability >= 80.0);
}

TEST_CASE(fr6a0_a3_convoy_reduces_raid_multiplier_only_for_members) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    factions.set("1");
    econ.unset();
    SyntheticWorld world;
    Faction faction;
    faction.id = 1;
    faction.status = FactionStatus::ACTIVE;
    faction.leader_kingdom_id = 0;
    FactionMember leader;
    leader.kingdom_id = 0;
    leader.role = FactionRole::LEADER;
    faction.members.push_back(leader);
    FactionMember core;
    core.kingdom_id = 1;
    core.role = FactionRole::CORE;
    faction.members.push_back(core);
    world.ctx.factions.push_back(faction);

    FactionCommonAction action;
    action.id = 1;
    action.faction_id = 1;
    action.type = FactionActionType::CONVOY;
    action.status = FactionActionStatus::ACTIVE;
    action.start_turn = 0;
    action.expire_turn = 100;
    world.ctx.faction_actions.push_back(action);

    CHECK(FactionSystem::convoy_raid_multiplier(world.ctx, 0, 50) < 0.51);
    CHECK(FactionSystem::convoy_raid_multiplier(world.ctx, 1, 50) < 0.51);
    CHECK(FactionSystem::convoy_raid_multiplier(world.ctx, 2, 50) > 0.99);
    CHECK(FactionSystem::convoy_raid_multiplier(world.ctx, 0, 100) > 0.99);
}

TEST_CASE(fr6a0_a3_does_not_touch_matrices_treaties_religion_or_global_rng) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    factions.set("1");
    econ.unset();
    SyntheticWorld world;
    const std::vector<std::vector<int>> war_before = world.ctx.warMatrix;
    const std::vector<std::vector<bool>> alliance_before =
        world.ctx.allianceMatrix;
    const std::vector<std::vector<double>> diplomacy_before =
        world.ctx.diplomacyMatrix;
    const size_t treaties_before = world.ctx.active_treaties.size();
    const std::array<double, CULTURE_DIM> culture_before =
        world.kingdoms[0].culture.values;
    const int religion_before = world.kingdoms[0].official_religion_id;

    world.ctx.global_rng.seed(12345);
    const unsigned int rng_before = world.ctx.global_rng();
    world.ctx.global_rng.seed(12345);

    run_politics(world, 40);

    CHECK(world.ctx.warMatrix == war_before);
    CHECK(world.ctx.allianceMatrix == alliance_before);
    CHECK(world.ctx.diplomacyMatrix == diplomacy_before);
    CHECK_EQ(world.ctx.active_treaties.size(), treaties_before);
    CHECK(world.kingdoms[0].culture.values == culture_before);
    CHECK_EQ(world.kingdoms[0].official_religion_id, religion_before);
    CHECK_EQ(world.ctx.global_rng(), rng_before);
}

TEST_CASE(fr6a0_a3_trace_records_active_action) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv econ("CIV_FACTION_ECON");
    ScopedEnv trace("CIV_FACTION_TRACE");
    factions.set("1");
    econ.unset();
    trace.set("1");
    const std::string dir = make_temp_dir();
    CHECK(!dir.empty());
    if (dir.empty()) return;
    SyntheticWorld world;
    world.ctx.faction_trace_dir = dir;
    CHECK(FactionSystem::write_trace_header(dir));
    run_politics(world, 40);

    const std::string text = read_file(FactionSystem::trace_path(dir));
    CHECK(text.find("TRADE_PACT") != std::string::npos);
    cleanup_dir(dir);
}
