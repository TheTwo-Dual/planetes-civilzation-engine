#include "test_framework.h"

#include <cmath>
#include <string>
#include <vector>

#include "GameContext.h"
#include "Kingdom.h"
#include "PersonSystem.h"
#include "TechSystem.h"
#include "contracts/MemorySnapshot.h"
#include "contracts/StateSerializers.h"

namespace {

Settlement make_city(int id, int x, int y, int population, bool capital) {
    Settlement city(x, y, population, capital, "学城" + std::to_string(id), 1.0, 1.0);
    city.id = id;
    city.happiness = 70.0;
    return city;
}

Person make_scholar(int id, int kingdom_id, int settlement_id, double skill) {
    Person person;
    person.id = id;
    person.name = "学者" + std::to_string(id);
    person.kingdom_id = kingdom_id;
    person.settlement_id = settlement_id;
    person.is_alive = true;
    person.is_scholar = true;
    person.research_skill = skill;
    person.education = 0.8;
    person.satisfaction[NeedType::WEALTH] = 0.0;
    person.satisfaction[NeedType::POWER] = 0.0;
    person.satisfaction[NeedType::SECURITY] = 0.0;
    person.preference[NeedType::WEALTH] = 3.0;
    person.preference[NeedType::POWER] = 3.0;
    person.preference[NeedType::SECURITY] = 3.0;
    return person;
}

bool has_event(const GameContext& ctx, const std::string& needle) {
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find(needle) != std::string::npos) return true;
    }
    return false;
}

}  // namespace

TEST_CASE(os4_person_scholar_fields_roundtrip) {
    Person source;
    source.id = 7;
    source.name = "沈括";
    source.is_scholar = true;
    source.research_skill = 77.5;

    MemorySnapshotWriter writer;
    PersonSerializer out(source);
    out.serialize_into(writer);

    Person restored;
    MemorySnapshotReader reader(writer.bytes());
    PersonSerializer in(restored);
    in.deserialize_from(reader);

    CHECK(restored.is_scholar);
    CHECK(std::abs(restored.research_skill - 77.5) < 1e-12);
}

TEST_CASE(os4_scholar_research_is_suppressed_by_siege_and_pressure) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(1);

    Kingdom k;
    k.id = 0;
    k.alive = true;
    k.mods.research_mod = 1.0;
    k.politics.tax_rate = 0.1;
    k.population.literacy = 0.5;
    Settlement city = make_city(1, 2, 2, 5000, true);
    city.buildings.push_back(BuildingType::ACADEMY);
    city.buildings.push_back(BuildingType::LIBRARY);
    city.buildings.push_back(BuildingType::UNIVERSITY);
    k.territory.settlements.push_back(city);
    ctx.add_person(make_scholar(1, 0, 1, 80.0));

    const double normal = scholar_research_points(ctx, k, 0);
    CHECK(normal > 0.0);

    k.territory.settlements[0].is_besieged = true;
    const double besieged = scholar_research_points(ctx, k, 0);
    CHECK(std::abs(besieged - normal * 0.5) < 1e-12);

    k.territory.settlements[0].is_besieged = false;
    Person* scholar = ctx.find_person(1);
    scholar->pressure = 90.0;
    const double pressured = scholar_research_points(ctx, k, 0);
    CHECK(std::abs(pressured - normal * 0.5) < 1e-12);

    k.territory.settlements[0].famine_cooldown_until = 5;
    const double starving = scholar_research_points(ctx, k, 0);
    CHECK(std::abs(starving - normal * 0.25) < 1e-12);

    ctx.resize_matrices(2);
    ctx.warMatrix[0][1] = 1;
    ctx.warMatrix[1][0] = 1;
    const double at_war = scholar_research_points(ctx, k, 0);
    CHECK(std::abs(at_war - starving * Balance::TECH_WAR_RESEARCH_PENALTY) < 1e-12);

    scholar->is_alive = false;
    CHECK(std::abs(scholar_research_points(ctx, k, 0)) < 1e-12);
}

TEST_CASE(os4_scholar_spawn_uses_population_and_education_buildings) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(1);

    Kingdom k;
    k.id = 0;
    k.alive = true;
    k.territory.settlements.push_back(make_city(1, 2, 2, 100, true));
    k.population.literacy = 0.1;

    PersonSystem::spawn_scholars(ctx, k, 0);
    int scholars = 0;
    for (const Person& person : ctx.persons) {
        if (person.is_alive && person.is_scholar) ++scholars;
    }
    CHECK_EQ(scholars, 1);

    k.territory.settlements[0].buildings.push_back(BuildingType::LIBRARY);
    k.territory.settlements[0].buildings.push_back(BuildingType::UNIVERSITY);
    for (int turn = 1; turn < 80; ++turn) {
        PersonSystem::spawn_scholars(ctx, k, turn);
    }
    int expanded = 0;
    for (const Person& person : ctx.persons) {
        if (person.is_alive && person.is_scholar) ++expanded;
    }
    CHECK(expanded > scholars);
}

TEST_CASE(os4_scholar_exile_moves_knowledge_to_tolerant_neighbor) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(2);
    ctx.global_rng.seed(42);

    std::vector<Kingdom> kingdoms(2);
    for (int i = 0; i < 2; ++i) {
        kingdoms[i].id = i;
        kingdoms[i].name = i == 0 ? "战乱国" : "包容国";
        kingdoms[i].alive = true;
        kingdoms[i].tech.level = i == 0 ? 2.0 : 1.0;
    }
    kingdoms[0].politics.stability = 10.0;
    kingdoms[0].politics.cohesion = 10.0;
    kingdoms[0].politics.tax_rate = 0.5;
    kingdoms[1].politics.stability = 90.0;
    kingdoms[1].politics.cohesion = 80.0;
    kingdoms[1].politics.tax_rate = 0.1;
    kingdoms[1].politics.religion_type = ReligionType::HUMANIST;

    Settlement from_city = make_city(1, 1, 1, 2000, true);
    Settlement to_city = make_city(2, 2, 1, 2000, true);
    kingdoms[0].territory.settlements.push_back(from_city);
    kingdoms[1].territory.settlements.push_back(to_city);
    kingdoms[0].territory.tiles.insert(1 * WORLD_WIDTH + 1);
    kingdoms[1].territory.tiles.insert(1 * WORLD_WIDTH + 2);
    ctx.ownerMap[1][1] = 0;
    ctx.ownerMap[1][2] = 1;

    ctx.add_person(make_scholar(1, 0, 1, 80.0));
    Person* scholar = ctx.find_person(1);
    CHECK(scholar != nullptr);

    for (int turn = 1; turn < 80 && scholar->kingdom_id == 0; ++turn) {
        PersonSystem::process_scholar_exile(ctx, kingdoms, turn);
    }

    CHECK_EQ(scholar->kingdom_id, 1);
    CHECK(kingdoms[0].tech.level < 2.0);
    CHECK(kingdoms[1].tech.level > 1.0);
    CHECK(has_event(ctx, "【学者流亡】"));
}

TEST_CASE(os4_religious_persecution_can_kill_scholar_and_trigger_knowledge_gap) {
    use_example_hooks_for_test();
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(1);
    ctx.global_rng.seed(9);

    Kingdom k;
    k.id = 0;
    k.alive = true;
    k.politics.religion_type = ReligionType::MONOTHEIST;
    k.politics.clergy_power = 90.0;
    k.politics.has_heresy = true;
    Settlement city = make_city(1, 2, 2, 2000, true);
    k.territory.settlements.push_back(city);
    Person scholar = make_scholar(1, 0, 1, 80.0);
    scholar.religion_type = ReligionType::PAGAN;
    ctx.add_person(scholar);

    for (int turn = 0; turn < 100; ++turn) {
        Person* current = ctx.find_person(1);
        if (current == nullptr || !current->is_alive) break;
        PersonSystem::process_scholar_persecution(ctx, k, turn);
    }

    Person* victim = ctx.find_person(1);
    CHECK(victim != nullptr);
    CHECK(!victim->is_alive);
    CHECK(has_event(ctx, "【异端审判】"));
    CHECK(has_event(ctx, "【知识断层】"));
}
