#include "test_framework.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

#include "Faction.h"
#include "FactionNameGenerator.h"
#include "FactionSystem.h"
#include "GameContext.h"
#include "Kingdom.h"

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

private:
    std::string key_;
    std::string old_;
    bool had_old_ = false;
};

std::string make_temp_dir() {
    char tmpl[] = "/tmp/civ_faction_a2_XXXXXX";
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

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty()) lines.push_back(line);
    }
    return lines;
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
    kingdom.politics.gov_type =
        static_cast<GovernmentType>(cluster % 5);
    kingdom.politics.religion_type =
        static_cast<ReligionType>(cluster % 4);
    kingdom.politics.legitimacy = 80.0;
    kingdom.economy.treasury = 1000.0 + 100.0 * power;
    kingdom.military.infantry = 200.0 + 20.0 * power;
    kingdom.military.archers = 80.0 + 5.0 * power;
    kingdom.military.morale = 80.0;
    kingdom.tech.level = 1.0 + 0.1 * power;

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
            const int cluster = i % 3;
            kingdoms.push_back(make_kingdom(i, cluster, i / 3));
        }
        for (const Kingdom& kingdom : kingdoms) {
            const Settlement& capital = kingdom.territory.settlements[0];
            SettlementRecord record;
            record.id = capital.id;
            record.kingdom_id = kingdom.id;
            record.name = capital.name;
            record.pos = capital.pos;
            record.production.food =
                (kingdom.id % 3 == 0) ? 30.0 : 5.0;
            record.production.metal =
                (kingdom.id % 3 == 1) ? 20.0 : 4.0;
            record.production.wood =
                (kingdom.id % 3 == 2) ? 25.0 : 6.0;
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

bool has_event_name(const GameContext& ctx, const std::string& name) {
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.name == name) return true;
    }
    return false;
}

}  // namespace

TEST_CASE(fr6a0_a2_forms_three_clusters_with_valid_members) {
    ScopedEnv factions("CIV_FACTIONS");
    factions.set("1");
    SyntheticWorld world;
    run_politics(world, 40);

    CHECK(world.active_factions() >= 3);
    CHECK(world.active_factions() <= 5);
    for (const Faction& faction : world.ctx.factions) {
        if (faction.status == FactionStatus::DISSOLVED) continue;
        std::string reason;
        const bool valid = FactionUtil::validate(faction, &reason);
        CHECK(valid);
        if (!valid) {
            std::fprintf(stderr, "invalid faction %d: %s\n", faction.id,
                         reason.c_str());
        }
        CHECK(!faction.name.empty());
        CHECK_EQ(FactionUtil::count_role(faction, FactionRole::LEADER), 1);
        CHECK(FactionUtil::count_role(faction, FactionRole::CORE) +
                  FactionUtil::count_role(faction, FactionRole::LEADER) >=
              3);
        CHECK(faction.cohesion >= 0.50);
        CHECK(FactionUtil::has_member(faction, faction.leader_kingdom_id));
    }
    CHECK(has_event_name(world.ctx, "阵营成立"));
}

TEST_CASE(fr6a0_a2_does_not_touch_matrices_treaties_or_global_rng) {
    ScopedEnv factions("CIV_FACTIONS");
    factions.set("1");
    SyntheticWorld world;
    const std::vector<std::vector<int>> war_before = world.ctx.warMatrix;
    const std::vector<std::vector<bool>> alliance_before =
        world.ctx.allianceMatrix;
    const std::vector<std::vector<double>> diplomacy_before =
        world.ctx.diplomacyMatrix;
    const size_t treaties_before = world.ctx.active_treaties.size();
    const size_t events_before = world.ctx.globalEventLog.size();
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
    CHECK(world.ctx.globalEventLog.size() > events_before);
    CHECK(world.kingdoms[0].culture.values == culture_before);
    CHECK_EQ(world.kingdoms[0].official_religion_id, religion_before);
    CHECK_EQ(world.ctx.global_rng(), rng_before);
}

TEST_CASE(fr6a0_a2_leader_death_inherits_or_dissolves) {
    ScopedEnv factions("CIV_FACTIONS");
    factions.set("1");
    SyntheticWorld world;
    run_politics(world, 40);
    Faction* faction = first_active(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    const int old_leader = faction->leader_kingdom_id;
    Kingdom* leader = nullptr;
    for (Kingdom& kingdom : world.kingdoms) {
        if (kingdom.id == old_leader) leader = &kingdom;
    }
    CHECK(leader != nullptr);
    if (leader == nullptr) return;
    leader->alive = false;

    run_politics(world, 50);
    if (faction->status != FactionStatus::ACTIVE) {
        run_politics(world, 60);
        run_politics(world, 70);
    }

    CHECK(faction->status == FactionStatus::DISSOLVED ||
          faction->leader_kingdom_id != old_leader);
    if (faction->status == FactionStatus::ACTIVE) {
        CHECK(FactionUtil::validate(*faction));
        CHECK_EQ(FactionUtil::count_role(*faction, FactionRole::LEADER), 1);
        CHECK(has_event_name(world.ctx, "盟主更替"));
    }
}

TEST_CASE(fr6a0_a2_member_at_war_leaves_immediately) {
    ScopedEnv factions("CIV_FACTIONS");
    factions.set("1");
    SyntheticWorld world;
    run_politics(world, 40);
    Faction* faction = first_active(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    int target = -1;
    for (const FactionMember& member : faction->members) {
        if (member.role == FactionRole::CORE &&
            member.kingdom_id != faction->leader_kingdom_id) {
            target = member.kingdom_id;
            break;
        }
    }
    CHECK(target >= 0);
    if (target < 0) return;
    world.ctx.warMatrix[target][faction->leader_kingdom_id] = 1;
    world.ctx.warMatrix[faction->leader_kingdom_id][target] = 1;

    run_politics(world, 50);

    CHECK(!FactionUtil::has_member(*faction, target));
    CHECK(faction->status == FactionStatus::DISSOLVED ||
          FactionUtil::validate(*faction));
}

TEST_CASE(fr6a0_a2_dissolves_when_core_falls_below_three) {
    ScopedEnv factions("CIV_FACTIONS");
    factions.set("1");
    SyntheticWorld world;
    run_politics(world, 40);
    Faction* faction = first_active(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    std::vector<int> victims;
    for (const FactionMember& member : faction->members) {
        if (member.role == FactionRole::CORE &&
            member.kingdom_id != faction->leader_kingdom_id) {
            victims.push_back(member.kingdom_id);
        }
    }
    CHECK(!victims.empty());
    for (Kingdom& kingdom : world.kingdoms) {
        for (int victim : victims) {
            if (kingdom.id == victim) kingdom.alive = false;
        }
    }

    run_politics(world, 50);
    CHECK(faction->status == FactionStatus::DISSOLVING);
    run_politics(world, 60);
    run_politics(world, 70);

    CHECK(faction->status == FactionStatus::DISSOLVED);
    CHECK(has_event_name(world.ctx, "阵营解散"));
}

TEST_CASE(fr6a0_a2_trace_writes_one_row_per_active_faction) {
    ScopedEnv factions("CIV_FACTIONS");
    ScopedEnv trace("CIV_FACTION_TRACE");
    factions.set("1");
    trace.set("1");
    const std::string dir = make_temp_dir();
    CHECK(!dir.empty());
    if (dir.empty()) return;
    SyntheticWorld world;
    world.ctx.faction_trace_dir = dir;
    CHECK(FactionSystem::write_trace_header(dir));
    run_politics(world, 40);

    const std::vector<std::string> lines =
        split_lines(read_file(FactionSystem::trace_path(dir)));
    CHECK(lines.size() >= static_cast<std::size_t>(world.active_factions() + 1));
    if (!lines.empty()) CHECK_EQ(lines[0], std::string(FactionSystem::kTraceHeader));
    for (std::size_t i = 1; i < lines.size(); ++i) {
        CHECK(lines[i].find(",40,") != std::string::npos ||
              lines[i].find("40,") == 0);
    }
    cleanup_dir(dir);
}

TEST_CASE(fr6a0_a2_name_generator_is_deterministic) {
    SyntheticWorld world;
    Faction faction;
    faction.id = 1;
    faction.leader_kingdom_id = 0;
    faction.charter = FactionCharter::TRADE;
    const std::string a =
        FactionNameGenerator::generate(world.ctx, faction, world.kingdoms, 40);
    const std::string b =
        FactionNameGenerator::generate(world.ctx, faction, world.kingdoms, 40);
    CHECK_EQ(a, b);
    CHECK(!a.empty());
    Faction other = faction;
    other.id = 2;
    other.charter = FactionCharter::DEFENSE;
    const std::string c =
        FactionNameGenerator::generate(world.ctx, other, world.kingdoms, 40);
    CHECK(!c.empty());
    CHECK(a != c);
}

TEST_CASE(fr6a0_a2_vassal_follows_overlord) {
    ScopedEnv factions("CIV_FACTIONS");
    factions.set("1");
    SyntheticWorld world;
    run_politics(world, 40);
    Faction* faction = first_active(world);
    CHECK(faction != nullptr);
    if (faction == nullptr) return;
    int vassal_id = -1;
    for (const Kingdom& kingdom : world.kingdoms) {
        if (!FactionUtil::has_member(*faction, kingdom.id)) {
            vassal_id = kingdom.id;
            break;
        }
    }
    CHECK(vassal_id >= 0);
    if (vassal_id < 0) return;
    for (Kingdom& kingdom : world.kingdoms) {
        if (kingdom.id == vassal_id) {
            kingdom.is_vassal = true;
            kingdom.overlord_kingdom_id = faction->leader_kingdom_id;
        }
    }

    run_politics(world, 50);

    const FactionMember* member = FactionUtil::find_member(*faction, vassal_id);
    CHECK(member != nullptr);
    if (member != nullptr) CHECK(member->role == FactionRole::CLIENT);
}

TEST_CASE(fr6a0_a2_disabled_is_noop) {
    ScopedEnv factions("CIV_FACTIONS");
    unsetenv("CIV_FACTIONS");
    SyntheticWorld world;
    const size_t events_before = world.ctx.globalEventLog.size();
    world.ctx.global_rng.seed(12345);
    const unsigned int rng_before = world.ctx.global_rng();
    world.ctx.global_rng.seed(12345);

    run_politics(world, 40);

    CHECK(world.ctx.factions.empty());
    CHECK_EQ(world.ctx.globalEventLog.size(), events_before);
    CHECK_EQ(world.ctx.global_rng(), rng_before);
}
