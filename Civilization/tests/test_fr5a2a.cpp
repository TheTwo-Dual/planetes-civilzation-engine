#include "test_framework.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "ActionExecutor.h"
#include "ActionRegistry.h"
#include "Common.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "NetworkSystem.h"
#include "PopulationSystem.h"
#include "Types.h"
#include "WarSystem.h"
#include "WorldData.h"

namespace {

Person make_person(const std::string& name, int kingdom_id, int settlement_id,
                   double wealth) {
    Person p;
    p.name = name;
    p.kingdom_id = kingdom_id;
    p.settlement_id = settlement_id;
    p.religion_type = ReligionType::PAGAN;
    p.satisfaction[NeedType::WEALTH] = wealth;
    p.pressure = 2.0;
    p.inertia = 1.0;
    p.martial = 50.0;
    p.is_alive = true;
    return p;
}

Settlement make_city(int id, int x, int y, int population, bool capital,
                     const std::string& name) {
    Settlement city(x, y, population, capital, name, 0.8, 0.5);
    city.id = id;
    city.garrison = 10.0;
    return city;
}

void fill_habitable(WorldData& world) {
    for (int y = 0; y < world.height; ++y) {
        for (int x = 0; x < world.width; ++x) {
            world.set(LAYER_LAND_OCEAN, x, y, 1.0);
            world.set(LAYER_TERRAIN, x, y, 0.0);
            world.set(LAYER_BIOME, x, y, 0.0);
        }
    }
}

Kingdom make_kingdom(int id, const std::string& name) {
    Kingdom k;
    k.id = id;
    k.name = name;
    k.alive = true;
    k.politics.stability = 60.0;
    k.politics.tax_rate = 0.1;
    k.economy.treasury = 100.0;
    k.military.infantry = 50.0;
    k.tech.level = 1.0;
    k.population.food = 100.0;
    return k;
}

void add_resonance_people(GameContext& ctx, int kingdom_id, int settlement_id) {
    ctx.add_person(make_person("甲", kingdom_id, settlement_id, 50.0));
    ctx.add_person(make_person("乙", kingdom_id, settlement_id, 50.0));
    ctx.add_person(make_person("丙", kingdom_id, settlement_id, 50.0));
}

bool has_local_issue(const Settlement& city, const std::string& text) {
    return std::find(city.local_issues.begin(), city.local_issues.end(), text) !=
           city.local_issues.end();
}

const ActionDescriptor* find_action(ActionRegistry& registry, const std::string& id) {
    return registry.find_action(id);
}

}  // namespace

TEST_CASE(fr5a2a_single_city_resonance_cannot_take_last_capital) {
    GameContext ctx;
    ctx.init_maps(16, 16);
    ctx.resize_matrices(1);
    std::vector<Kingdom> kingdoms;
    Kingdom mother = make_kingdom(0, "单城国");
    mother.territory.settlements.push_back(
        make_city(1, 2, 2, 100, true, "唯一都城"));
    mother.territory.tiles.insert(linear_index(2, 2, WORLD_WIDTH));
    kingdoms.push_back(mother);
    add_resonance_people(ctx, 0, 1);

    WorldData world(16, 16);
    fill_habitable(world);
    NetworkSystem::process_resonance(ctx, kingdoms, world, 10);

    CHECK_EQ(kingdoms.size(), static_cast<size_t>(1));
    CHECK_EQ(kingdoms[0].territory.settlements.size(), static_cast<size_t>(1));
    CHECK(kingdoms[0].territory.settlements[0].is_capital);
    CHECK(has_local_issue(kingdoms[0].territory.settlements[0],
                          "【共振流产】无可用非首都城市"));
}

TEST_CASE(fr5a2a_multi_city_resonance_secedes_with_non_capital_city) {
    GameContext ctx;
    ctx.init_maps(16, 16);
    ctx.resize_matrices(1);
    std::vector<Kingdom> kingdoms;
    Kingdom mother = make_kingdom(0, "多城国");
    mother.territory.settlements.push_back(
        make_city(1, 2, 2, 100, true, "都城"));
    mother.territory.settlements.push_back(
        make_city(2, 4, 2, 80, false, "外城"));
    mother.territory.settlements.push_back(
        make_city(3, 6, 2, 60, false, "远城"));
    mother.territory.tiles.insert(linear_index(2, 2, WORLD_WIDTH));
    mother.territory.tiles.insert(linear_index(4, 2, WORLD_WIDTH));
    mother.territory.tiles.insert(linear_index(6, 2, WORLD_WIDTH));
    kingdoms.push_back(mother);
    add_resonance_people(ctx, 0, 1);

    WorldData world(16, 16);
    fill_habitable(world);
    NetworkSystem::process_resonance(ctx, kingdoms, world, 11);

    CHECK_EQ(kingdoms.size(), static_cast<size_t>(2));
    CHECK_EQ(kingdoms[0].territory.settlements.size(), static_cast<size_t>(2));
    CHECK(kingdoms[0].territory.settlements[0].is_capital);
    CHECK_EQ(kingdoms[0].territory.settlements[0].id, 1);
    CHECK_EQ(kingdoms[1].territory.settlements.size(), static_cast<size_t>(1));
    CHECK_EQ(kingdoms[1].territory.settlements[0].pos.x, 4);
    CHECK_EQ(kingdoms[1].territory.settlements[0].pos.y, 2);
}

TEST_CASE(fr5a2a_massacre_keeps_ruined_city_and_emits_ruin_event) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    ctx.warMatrix[0][1] = 1;
    ctx.warMatrix[1][0] = 1;

    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_kingdom(0, "屠城国");
    actor.economy.treasury = 1000.0;
    Kingdom target = make_kingdom(1, "受害国");
    target.territory.settlements.push_back(
        make_city(10, 2, 2, 500, true, "血城"));
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    Person commander;
    commander.name = "铁手将军";
    commander.kingdom_id = 0;
    commander.is_alive = true;
    const int commander_id = ctx.add_person(commander);
    Commander record("铁手将军", 0.8, 0.2);
    record.person_id = commander_id;
    kingdoms[0].military.commanders.push_back(record);

    ActionRegistry registry;
    ActionExecutor executor;
    const ActionDescriptor* massacre = find_action(registry, "massacre");
    CHECK(massacre != nullptr);
    if (massacre == nullptr) return;
    const ActionResult result = executor.execute(
        *massacre, kingdoms[0], kingdoms[1].territory.settlements[0], ctx,
        60, &kingdoms);

    CHECK(result.executed);
    CHECK_EQ(kingdoms[1].territory.settlements.size(), static_cast<size_t>(1));
    const Settlement& razed = kingdoms[1].territory.settlements[0];
    CHECK_EQ(razed.population, 0);
    CHECK(razed.ruined);
    CHECK_EQ(kingdoms[1].total_population(), 0);
    bool found_ruin_event = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find("【城市废弃】") != std::string::npos &&
            event.description.find("血城") != std::string::npos) {
            found_ruin_event = true;
            break;
        }
    }
    CHECK(found_ruin_event);
}

TEST_CASE(fr5a2a_deserted_cleanup_keeps_ruined_city) {
    GameContext ctx;
    ctx.init_maps(8, 8);
    Kingdom k = make_kingdom(0, "废墟国");
    k.territory.settlements.push_back(make_city(1, 2, 2, 100, true, "都城"));
    Settlement ruin = make_city(2, 4, 4, 0, false, "废墟城");
    ruin.ruined = true;
    k.territory.settlements.push_back(ruin);
    k.territory.settlements.push_back(make_city(3, 6, 6, 0, false, "空村"));
    k.territory.tiles.insert(linear_index(2, 2, WORLD_WIDTH));
    k.territory.tiles.insert(linear_index(4, 4, WORLD_WIDTH));
    k.territory.tiles.insert(linear_index(6, 6, WORLD_WIDTH));

    remove_deserted_settlements(ctx, k);

    CHECK_EQ(k.territory.settlements.size(), static_cast<size_t>(2));
    bool has_ruin = false;
    bool has_empty = false;
    for (const Settlement& s : k.territory.settlements) {
        if (s.id == 2) has_ruin = true;
        if (s.id == 3) has_empty = true;
    }
    CHECK(has_ruin);
    CHECK(!has_empty);
    CHECK_EQ(k.total_population(), 100);
}

TEST_CASE(fr5a2a_capital_reassignment_prefers_largest_population) {
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(1);
    Kingdom loser = make_kingdom(0, "败国");
    loser.territory.settlements.push_back(make_city(1, 2, 2, 10, false, "小城"));
    loser.territory.settlements.push_back(make_city(2, 4, 4, 80, false, "大城"));
    loser.territory.settlements.push_back(make_city(3, 6, 6, 30, false, "中城"));
    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(loser);

    ensure_capital_after_loss(ctx, loser, &kingdoms, 20);

    CHECK(loser.territory.settlements[0].is_capital == false);
    CHECK(loser.territory.settlements[1].is_capital);
    CHECK(loser.territory.settlements[2].is_capital == false);
}

TEST_CASE(fr5a2a_capital_reassignment_without_settlements_triggers_extinction) {
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(1);
    Kingdom loser = make_kingdom(0, "无地国");
    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(loser);

    ensure_capital_after_loss(ctx, loser, &kingdoms, 21);

    CHECK(!loser.alive);
    CHECK_EQ(loser.death_reason, std::string("领土丧失殆尽"));
}

TEST_CASE(fr5a2a_surrender_reassigns_capital_for_surviving_loser) {
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    Kingdom loser = make_kingdom(0, "投降国");
    Kingdom winner = make_kingdom(1, "受降国");
    loser.territory.settlements.push_back(make_city(1, 2, 2, 10, false, "小城"));
    loser.territory.settlements.push_back(make_city(2, 4, 4, 80, false, "大城"));
    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(loser);
    kingdoms.push_back(winner);

    apply_surrender(ctx, kingdoms[0], kingdoms[1], 30, &kingdoms);

    CHECK(kingdoms[0].alive);
    CHECK(kingdoms[0].territory.settlements[1].is_capital);
}
