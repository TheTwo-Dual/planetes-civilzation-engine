#include "test_framework.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

#include "Faction.h"
#include "FactionRng.h"
#include "FactionSystem.h"
#include "GameContext.h"
#include "contracts/MemorySnapshot.h"
#include "contracts/StateSerializers.h"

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
    char tmpl[] = "/tmp/civ_faction_a1_XXXXXX";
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

Faction make_valid_faction() {
    Faction faction;
    faction.id = 1;
    faction.name = "测试商盟";
    faction.charter = FactionCharter::TRADE;
    faction.status = FactionStatus::ACTIVE;
    faction.founded_turn = 40;
    faction.leader_kingdom_id = 10;
    faction.culture_centroid = {{0.4, 0.5, 0.6, 0.3}};
    faction.religion_profile[1] = 0.5;
    faction.religion_profile[2] = 0.5;
    faction.cohesion = 0.62;
    faction.legitimacy = 0.55;
    faction.last_eval_turn = 40;
    faction.last_action_turn = 30;

    FactionMember leader;
    leader.kingdom_id = 10;
    leader.role = FactionRole::LEADER;
    leader.joined_turn = 40;
    leader.loyalty = 0.7;
    leader.contribution = 3.5;
    leader.last_vote_turn = 40;
    faction.members.push_back(leader);

    FactionMember core;
    core.kingdom_id = 11;
    core.role = FactionRole::CORE;
    core.joined_turn = 40;
    core.loyalty = 0.6;
    faction.members.push_back(core);

    FactionMember core_two;
    core_two.kingdom_id = 12;
    core_two.role = FactionRole::CORE;
    core_two.joined_turn = 40;
    core_two.loyalty = 0.55;
    faction.members.push_back(core_two);

    FactionMember client;
    client.kingdom_id = 13;
    client.role = FactionRole::CLIENT;
    client.joined_turn = 40;
    client.loyalty = 0.4;
    faction.members.push_back(client);

    return faction;
}

FactionCommonAction make_action() {
    FactionCommonAction action;
    action.id = 3;
    action.faction_id = 1;
    action.type = FactionActionType::TRADE_PACT;
    action.status = FactionActionStatus::ACTIVE;
    action.proposer_kingdom_id = 10;
    action.target_kingdom_id = -1;
    action.start_turn = 50;
    action.expire_turn = 70;
    action.support = 0.66;
    action.cost = 12.5;
    action.outcome = "test";
    return action;
}

}  // namespace

TEST_CASE(fr6a0_a1_status_is_active_without_forming) {
    Faction faction;
    CHECK(faction.status == FactionStatus::ACTIVE);
    CHECK_EQ(std::string(FactionUtil::status_name(FactionStatus::ACTIVE)),
             std::string("ACTIVE"));
    CHECK_EQ(std::string(FactionUtil::status_name(FactionStatus::DISSOLVING)),
             std::string("DISSOLVING"));
    CHECK_EQ(std::string(FactionUtil::status_name(FactionStatus::DISSOLVED)),
             std::string("DISSOLVED"));
    CHECK_EQ(kSnapshotSchemaVersion, static_cast<uint32_t>(41));
}

TEST_CASE(fr6a0_a1_member_lookup_and_validation) {
    Faction faction = make_valid_faction();
    std::string reason;
    CHECK(FactionUtil::validate(faction, &reason));
    CHECK(reason.empty());
    CHECK_EQ(faction.members.size(), static_cast<std::size_t>(4));
    CHECK_EQ(FactionUtil::count_role(faction, FactionRole::LEADER), 1);
    CHECK_EQ(FactionUtil::count_role(faction, FactionRole::CORE), 2);
    CHECK_EQ(FactionUtil::count_role(faction, FactionRole::CLIENT), 1);
    CHECK(FactionUtil::has_member(faction, 11));
    CHECK(!FactionUtil::has_member(faction, 99));
    CHECK(FactionUtil::find_member(faction, 11) != nullptr);
    CHECK(FactionUtil::find_member(faction, 99) == nullptr);

    Faction duplicate = faction;
    duplicate.members.push_back(duplicate.members[1]);
    CHECK(!FactionUtil::validate(duplicate, &reason));
    CHECK(reason.find("duplicate") != std::string::npos);

    Faction bad_leader = faction;
    bad_leader.leader_kingdom_id = 99;
    CHECK(!FactionUtil::validate(bad_leader, &reason));

    Faction too_small = faction;
    too_small.members.erase(too_small.members.begin() + 2);
    too_small.members.erase(too_small.members.begin() + 1);
    CHECK(!FactionUtil::validate(too_small, &reason));
}

TEST_CASE(fr6a0_a1_rng_is_deterministic_and_isolated) {
    FactionRng a(12345);
    FactionRng b(12345);
    CHECK_EQ(a.next_u64(), b.next_u64());
    CHECK_EQ(a.next_u64(), b.next_u64());
    CHECK_EQ(a.next_u64(), b.next_u64());

    FactionRng zero(0);
    CHECK_EQ(zero.next_u64(), 0xE220A8397B1DCDAFULL);

    CHECK(faction_seed(12345, 10, 1, 0x54524144ULL) !=
          faction_seed(12345, 10, 1, 0x434F4E56ULL));
    CHECK(faction_seed(12345, 10, 1, 0x54524144ULL) !=
          faction_seed(12345, 10, 2, 0x54524144ULL));

    GameContext ctx;
    ctx.global_rng.seed(12345);
    const unsigned int before = ctx.global_rng();
    ctx.global_rng.seed(12345);

    FactionRng isolated(faction_seed(ctx.simulation_seed, 10, 1, 0x54524144ULL));
    (void)isolated.next_u64();
    (void)isolated.next_u64();
    (void)isolated.next_u64();
    CHECK_EQ(ctx.global_rng(), before);
}

TEST_CASE(fr6a0_a1_flags_and_trace_header) {
    ScopedEnv main_flag("CIV_FACTIONS");
    ScopedEnv trace_flag("CIV_FACTION_TRACE");
    unsetenv("CIV_FACTIONS");
    unsetenv("CIV_FACTION_TRACE");

    const std::string dir = make_temp_dir();
    CHECK(!dir.empty());
    if (dir.empty()) return;

    CHECK(!FactionSystem::enabled());
    CHECK(!FactionSystem::trace_enabled());
    CHECK(!FactionSystem::write_trace_header(dir));
    CHECK(read_file(FactionSystem::trace_path(dir)).empty());

    main_flag.set("0");
    CHECK(!FactionSystem::enabled());
    CHECK(!FactionSystem::trace_enabled());
    CHECK(!FactionSystem::write_trace_header(dir));

    main_flag.set("1");
    CHECK(FactionSystem::enabled());
    CHECK(!FactionSystem::trace_enabled());
    CHECK(!FactionSystem::write_trace_header(dir));

    trace_flag.set("1");
    CHECK(FactionSystem::trace_enabled());
    CHECK(FactionSystem::write_trace_header(dir));
    const std::vector<std::string> lines =
        split_lines(read_file(FactionSystem::trace_path(dir)));
    CHECK_EQ(lines.size(), static_cast<std::size_t>(1));
    if (!lines.empty()) CHECK_EQ(lines[0], std::string(FactionSystem::kTraceHeader));

    CHECK(FactionSystem::write_trace_header(dir));
    CHECK_EQ(split_lines(read_file(FactionSystem::trace_path(dir))).size(),
             static_cast<std::size_t>(1));

    cleanup_dir(dir);
}

TEST_CASE(fr6a0_a1_faction_context_roundtrip) {
    GameContext source;
    source.next_faction_id = 9;
    source.next_faction_action_id = 4;
    source.factions.push_back(make_valid_faction());
    source.faction_actions.push_back(make_action());

    MemorySnapshotWriter writer;
    FactionContextSerializer out(source);
    CHECK_EQ(out.schema_version(), static_cast<uint32_t>(41));
    out.serialize_into(writer);

    GameContext restored;
    MemorySnapshotReader reader(writer.bytes());
    FactionContextSerializer in(restored);
    in.deserialize_from(reader);

    CHECK(reader.eof());
    CHECK_EQ(restored.next_faction_id, 9);
    CHECK_EQ(restored.next_faction_action_id, 4);
    CHECK_EQ(restored.factions.size(), static_cast<std::size_t>(1));
    CHECK_EQ(restored.faction_actions.size(), static_cast<std::size_t>(1));
    if (!restored.factions.empty()) {
        const Faction& faction = restored.factions[0];
        CHECK_EQ(faction.id, 1);
        CHECK_EQ(faction.name, std::string("测试商盟"));
        CHECK(faction.charter == FactionCharter::TRADE);
        CHECK(faction.status == FactionStatus::ACTIVE);
        CHECK_EQ(faction.leader_kingdom_id, 10);
        CHECK_EQ(faction.members.size(), static_cast<std::size_t>(4));
        CHECK(faction.members[0].role == FactionRole::LEADER);
        CHECK(faction.members[3].role == FactionRole::CLIENT);
        CHECK(std::abs(faction.culture_centroid[2] - 0.6) < 1e-12);
        CHECK_EQ(faction.religion_profile.size(), static_cast<std::size_t>(2));
        CHECK(std::abs(faction.cohesion - 0.62) < 1e-12);
        CHECK_EQ(faction.last_action_turn, 30);
        CHECK(FactionUtil::validate(faction));
    }
    if (!restored.faction_actions.empty()) {
        const FactionCommonAction& action = restored.faction_actions[0];
        CHECK_EQ(action.id, 3);
        CHECK(action.type == FactionActionType::TRADE_PACT);
        CHECK(action.status == FactionActionStatus::ACTIVE);
        CHECK_EQ(action.start_turn, 50);
        CHECK(std::abs(action.cost - 12.5) < 1e-12);
        CHECK_EQ(action.outcome, std::string("test"));
    }
}

TEST_CASE(fr6a0_a1_schema_40_migration_clears_faction_state) {
    GameContext ctx;
    ctx.next_faction_id = 7;
    ctx.next_faction_action_id = 8;
    ctx.factions.push_back(make_valid_faction());
    ctx.faction_actions.push_back(make_action());

    std::vector<uint8_t> empty;
    MemorySnapshotReader reader(empty);
    FactionContextSerializer serializer(ctx);
    serializer.deserialize_from_version(reader, 40);

    CHECK(reader.eof());
    CHECK(ctx.factions.empty());
    CHECK(ctx.faction_actions.empty());
    CHECK_EQ(ctx.next_faction_id, 1);
    CHECK_EQ(ctx.next_faction_action_id, 1);
}

TEST_CASE(fr6a0_a1_init_maps_clears_faction_state) {
    GameContext ctx;
    ctx.next_faction_id = 7;
    ctx.next_faction_action_id = 8;
    ctx.factions.push_back(make_valid_faction());
    ctx.faction_actions.push_back(make_action());

    ctx.init_maps(2, 2);
    CHECK(ctx.factions.empty());
    CHECK(ctx.faction_actions.empty());
    CHECK_EQ(ctx.next_faction_id, 1);
    CHECK_EQ(ctx.next_faction_action_id, 1);
}
