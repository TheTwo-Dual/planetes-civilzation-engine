#include "test_framework.h"

#include <cmath>
#include <string>
#include <vector>

#include "DataRegistry.h"
#include "EconomySystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PoliticsSystem.h"
#include "PopulationSystem.h"
#include "PropertyResolver.h"
#include "WarSystem.h"
#include "WorldData.h"
#include "contracts/MemorySnapshot.h"
#include "contracts/StateSerializers.h"

namespace {

void ensure_registry() {
    static bool initialized = false;
    if (!initialized) {
        init_data_registry();
        initialized = true;
    }
}

Settlement make_city(int id, int x, int y, int population, bool capital) {
    Settlement city(x, y, population, capital, "城" + std::to_string(id), 1.0, 1.0);
    city.id = id;
    city.happiness = 60.0;
    return city;
}

Person make_person(int id, int kingdom_id, int settlement_id, double martial) {
    Person person;
    person.id = id;
    person.name = "NPC" + std::to_string(id);
    person.kingdom_id = kingdom_id;
    person.settlement_id = settlement_id;
    person.is_alive = true;
    person.is_commoner = false;
    person.martial = martial;
    return person;
}

}  // namespace

TEST_CASE(os3_recruitment_draws_from_one_city_and_creates_garrison) {
    ensure_registry();
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(1);

    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.name = "征兵法王国";
    kingdom.alive = true;
    kingdom.economy.treasury = 5000.0;
    kingdom.population.food = 5000.0;
    kingdom.politics.stability = 80.0;
    kingdom.personality.aggression = 0.85;
    kingdom.personality.industriousness = 1.0;
    kingdom.territory.settlements.push_back(make_city(1, 3, 3, 2000, true));
    kingdom.territory.settlements.push_back(make_city(2, 6, 3, 1800, false));

    const int pop_before = kingdom.total_population();
    const int capital_pop_before = kingdom.territory.settlements[0].population;
    const int other_pop_before = kingdom.territory.settlements[1].population;
    recruit_army(ctx, kingdom, 1);

    CHECK(kingdom.total_population() < pop_before);
    CHECK(kingdom.military.army() > 0.0);
    double garrison_total = 0.0;
    int drained_cities = 0;
    for (size_t i = 0; i < kingdom.territory.settlements.size(); ++i) {
        const Settlement& city = kingdom.territory.settlements[i];
        garrison_total += city.garrison;
        const int before = i == 0 ? capital_pop_before : other_pop_before;
        if (city.population < before) ++drained_cities;
    }
    CHECK(std::abs(garrison_total - kingdom.military.army()) < 1e-9);
    CHECK_EQ(drained_cities, 1);
}

TEST_CASE(os3_garrison_sync_includes_led_troops_and_roundtrips) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(1);

    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.alive = true;
    Settlement city = make_city(7, 4, 4, 500, true);
    city.garrison = 12.5;
    city.is_besieged = true;
    city.besieged_by_kingdom_id = 3;
    city.siege_turns = 2;
    city.siege_initial_population = 500;
    city.siege_remaining_food = 9.5;
    city.siege_last_tick_turn = 8;
    city.warlord_controlled = true;
    city.warlord_person_id = 11;
    city.mutiny_cooldown_until = 40;
    kingdom.territory.settlements.push_back(city);

    Person person = make_person(11, 0, 7, 60.0);
    person.led_troops = 3.5;
    person.army_source_settlement_id = 7;
    ctx.add_person(person);
    kingdom.military.infantry = 12.5;

    sync_military_from_garrisons(ctx, kingdom);
    CHECK(std::abs(kingdom.military.army() - 16.0) < 1e-9);

    MemorySnapshotWriter territory_writer;
    TerritoryStateSerializer out(kingdom.territory);
    out.serialize_into(territory_writer);
    TerritoryState restored;
    MemorySnapshotReader territory_reader(territory_writer.bytes());
    TerritoryStateSerializer in(restored);
    in.deserialize_from(territory_reader);
    CHECK_EQ(restored.settlements.size(), static_cast<size_t>(1));
    const Settlement& saved = restored.settlements[0];
    CHECK(saved.is_besieged);
    CHECK_EQ(saved.besieged_by_kingdom_id, 3);
    CHECK_EQ(saved.siege_turns, 2);
    CHECK(std::abs(saved.siege_remaining_food - 9.5) < 1e-12);
    CHECK(saved.warlord_controlled);
    CHECK_EQ(saved.warlord_person_id, 11);
    CHECK_EQ(saved.mutiny_cooldown_until, 40);

    MemorySnapshotWriter person_writer;
    PersonSerializer person_out(person);
    person_out.serialize_into(person_writer);
    Person restored_person;
    MemorySnapshotReader person_reader(person_writer.bytes());
    PersonSerializer person_in(restored_person);
    person_in.deserialize_from(person_reader);
    CHECK(std::abs(restored_person.led_troops - 3.5) < 1e-12);
    CHECK_EQ(restored_person.army_source_settlement_id, 7);
}

TEST_CASE(os3_siege_consumes_food_pressures_residents_and_starves_city) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(2);
    ctx.global_rng.seed(4);

    std::vector<Kingdom> kingdoms(2);
    kingdoms[0].id = 0;
    kingdoms[0].name = "守城国";
    kingdoms[0].alive = true;
    kingdoms[1].id = 1;
    kingdoms[1].name = "围城国";
    kingdoms[1].alive = true;

    Settlement city = make_city(5, 1, 1, 1000, true);
    city.garrison = 120.0;
    city.is_besieged = true;
    city.besieged_by_kingdom_id = 1;
    city.siege_start_turn = 3;
    city.siege_turns = 0;
    city.siege_initial_population = 1000;
    city.siege_remaining_food = 1.0;
    city.local_treasury = 100.0;
    kingdoms[0].territory.settlements.push_back(city);

    ctx.ownerMap[1][1] = 0;
    ctx.ownerMap[1][2] = 1;
    ctx.warMatrix[0][1] = 1;
    ctx.warMatrix[1][0] = 1;
    ctx.add_person(make_person(21, 0, 5, 50.0));

    WorldData world(8, 8);
    process_sieges(ctx, kingdoms, world, 5);

    const Settlement& besieged = kingdoms[0].territory.settlements[0];
    CHECK(besieged.is_besieged);
    CHECK(std::abs(besieged.siege_remaining_food) < 1e-12);
    CHECK(besieged.population < 1000);
    const Person* resident = ctx.find_person(21);
    CHECK(resident != nullptr);
    CHECK(resident->pressure > 0.0);
    bool found_siege_event = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find("【围城】") != std::string::npos) found_siege_event = true;
    }
    CHECK(found_siege_event);
}

TEST_CASE(os3_mutiny_creates_warlord_and_blocks_national_tax) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(1);

    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.name = "欠饷王国";
    kingdom.alive = true;
    kingdom.military.unpaid_turns = 3;
    kingdom.territory.settlements.push_back(make_city(9, 2, 2, 1000, true));
    kingdom.territory.settlements[0].garrison = 200.0;
    ctx.add_person(make_person(31, 0, 9, 70.0));

    process_garrison_mutiny(ctx, kingdom, 10);

    const Settlement& city = kingdom.territory.settlements[0];
    CHECK(city.warlord_controlled);
    CHECK_EQ(city.warlord_person_id, 31);
    bool found_mutiny_event = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find("【哗变】") != std::string::npos) found_mutiny_event = true;
    }
    CHECK(found_mutiny_event);
}

TEST_CASE(os3_property_resolver_exposes_local_military_state) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(1);

    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.alive = true;
    Settlement city = make_city(12, 1, 1, 800, true);
    city.garrison = 44.0;
    city.is_besieged = true;
    city.siege_remaining_food = 6.5;
    city.warlord_controlled = true;
    kingdom.territory.settlements.push_back(city);
    Person person = make_person(41, 0, 12, 50.0);

    PropertyResolver resolver;
    CHECK(std::abs(resolver.resolve_property("settlement.garrison", &person, &kingdom) - 44.0) < 1e-12);
    CHECK(std::abs(resolver.resolve_property("settlement.is_besieged", &person, &kingdom) - 1.0) < 1e-12);
    CHECK(std::abs(resolver.resolve_property("settlement.siege_remaining_food", &person, &kingdom) - 6.5) < 1e-12);
    CHECK(std::abs(resolver.resolve_property("settlement.warlord_controlled", &person, &kingdom) - 1.0) < 1e-12);
    CHECK(!resolver.is_writable("settlement.garrison"));
}
