#include "test_framework.h"

#include <cmath>
#include <string>
#include <vector>

#include "Common.h"
#include "Constants.h"
#include "DataRegistry.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "KingdomFactory.h"
#include "Types.h"
#include "WorldData.h"

namespace {

WorldData make_land_world() {
    WorldData world(WORLD_WIDTH, WORLD_HEIGHT);
    for (int y = 0; y < WORLD_HEIGHT; ++y) {
        for (int x = 0; x < WORLD_WIDTH; ++x) {
            world.set(LAYER_ELEVATION, x, y, 1.0);
            world.set(LAYER_TERRAIN, x, y, 0.0);
            world.set(LAYER_BIOME, x, y, 0.0);
        }
    }
    return world;
}

Person make_rebel(int kingdom_id, int settlement_id, const std::string& name) {
    Person p;
    p.name = name;
    p.kingdom_id = kingdom_id;
    p.settlement_id = settlement_id;
    p.is_alive = true;
    p.pressure = 80.0;
    p.martial = 60.0;
    return p;
}

}  // namespace

TEST_CASE(fr3d_create_kingdom_syncs_founding_people_to_capital) {
    init_data_registry();
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    WorldData world = make_land_world();
    std::vector<Kingdom> kingdoms;

    const int id = create_kingdom(ctx, kingdoms, world, 5, 5, 0);
    CHECK_EQ(id, 0);
    CHECK_EQ(kingdoms.size(), static_cast<size_t>(1));
    if (kingdoms.empty() || kingdoms[0].territory.settlements.empty()) return;

    const Kingdom& k = kingdoms[0];
    const int capital_id = k.territory.settlements.front().id;
    CHECK(capital_id >= 0);

    int people = 0;
    for (const Person& p : ctx.persons) {
        if (p.kingdom_id != k.id) continue;
        ++people;
        CHECK(p.settlement_id >= 0);
        CHECK_EQ(p.settlement_id, capital_id);
    }
    CHECK(people > 0);

    const Person* ruler = ctx.find_person(k.ruler.person_id);
    CHECK(ruler != nullptr);
    if (ruler != nullptr) CHECK_EQ(ruler->settlement_id, capital_id);
}

TEST_CASE(fr3d_create_kingdom_refuses_past_cap) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    WorldData world = make_land_world();
    std::vector<Kingdom> kingdoms(MAX_KINGDOM_COUNT);
    for (size_t i = 0; i < kingdoms.size(); ++i) {
        kingdoms[i].id = static_cast<int>(i);
        kingdoms[i].alive = true;
    }

    const size_t before = kingdoms.size();
    CHECK_EQ(create_kingdom(ctx, kingdoms, world, 5, 5, 0), -1);
    CHECK_EQ(kingdoms.size(), before);

    Kingdom original;
    original.id = 0;
    CHECK_EQ(create_kingdom_from_rebellion(ctx, kingdoms, world, original, 0, 0, 0), -1);
    CHECK_EQ(kingdoms.size(), before);
}

TEST_CASE(fr3d_rebellion_factory_moves_capital_and_people) {
    init_data_registry();
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    WorldData world = make_land_world();

    Kingdom original;
    original.id = 0;
    original.name = "母国";
    original.alive = true;
    original.culture.values = {{0.2, 0.2, 0.2, 0.2}};
    original.politics.religion_type = ReligionType::PAGAN;
    original.population.food = 1000.0;
    original.tech.level = 2.0;

    Settlement capital(10, 10, 1000, true, "首都", 1.0, 1.0);
    capital.id = 10;
    capital.local_culture = {{0.9, 0.8, 0.7, 0.6}};
    capital.local_religions[ReligionType::MONOTHEIST] = 1.0;
    capital.local_treasury = 100.0;
    capital.garrison = 60.0;
    capital.buildings = {BuildingType::FARM, BuildingType::MARKET,
                         BuildingType::GRANARY, BuildingType::TEMPLE,
                         BuildingType::GUILD_HALL, BuildingType::TAVERN,
                         BuildingType::WELL, BuildingType::MINE};
    Settlement second(20, 20, 300, false, "第二城", 1.0, 1.0);
    second.id = 11;
    original.territory.settlements = {capital, second};
    original.territory.tiles.insert(linear_index(10, 10, WORLD_WIDTH));
    original.territory.tiles.insert(linear_index(20, 20, WORLD_WIDTH));
    ctx.ownerMap[10][10] = 0;
    ctx.ownerMap[20][20] = 0;

    const int leader_id = ctx.add_person(make_rebel(0, 10, "叛军领袖"));
    const int resident_id = ctx.add_person(make_rebel(0, 10, "首都居民"));
    std::vector<Kingdom> kingdoms = {original};

    const int new_id = create_kingdom_from_rebellion(
        ctx, kingdoms, world, kingdoms[0], 10, leader_id, 50);
    CHECK_EQ(new_id, 1);
    CHECK_EQ(kingdoms.size(), static_cast<size_t>(2));
    if (new_id < 0) return;

    const Kingdom& mother = kingdoms[0];
    const Kingdom& rebel = kingdoms[1];
    CHECK_EQ(mother.territory.settlements.size(), static_cast<size_t>(1));
    CHECK_EQ(mother.territory.settlements.front().id, 11);
    CHECK(mother.territory.settlements.front().is_capital);
    CHECK_EQ(mother.territory.tiles.count(linear_index(10, 10, WORLD_WIDTH)),
             static_cast<size_t>(0));
    CHECK_EQ(mother.territory.tiles.count(linear_index(20, 20, WORLD_WIDTH)),
             static_cast<size_t>(1));

    CHECK_EQ(rebel.territory.settlements.size(), static_cast<size_t>(1));
    const Settlement& rebel_city = rebel.territory.settlements.front();
    CHECK_EQ(rebel_city.id, 10);
    CHECK(rebel_city.is_capital);
    CHECK(rebel_city.population >= 800 && rebel_city.population <= 900);
    CHECK(std::abs(rebel_city.local_treasury - 70.0) < 1e-9);
    CHECK(rebel_city.buildings.size() < static_cast<size_t>(8));
    CHECK_EQ(rebel.economy.treasury, 0.0);
    CHECK_EQ(rebel.ruler.person_id, leader_id);
    CHECK_EQ(rebel.territory.tiles.count(linear_index(10, 10, WORLD_WIDTH)),
             static_cast<size_t>(1));
    CHECK_EQ(ctx.ownerMap[10][10], 1);

    const Person* leader = ctx.find_person(leader_id);
    const Person* resident = ctx.find_person(resident_id);
    CHECK(leader != nullptr);
    CHECK(resident != nullptr);
    if (leader != nullptr) CHECK_EQ(leader->kingdom_id, 1);
    if (resident != nullptr) {
        CHECK_EQ(resident->kingdom_id, 1);
        CHECK(resident->pressure > 80.0);
    }
    CHECK(std::abs(rebel.population.food - 1000.0 * rebel_city.population / 1300.0) < 1e-9);
}
