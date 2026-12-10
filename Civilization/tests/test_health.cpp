#include "test_framework.h"

#include <cmath>
#include <string>

#include "Constants.h"
#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PopulationSystem.h"
#include "Types.h"

namespace {

Settlement make_city(int pop, bool capital) {
    Settlement s(10, 10, pop, capital, "cap", 1.0, 1.0);
    s.age_groups.assign(Balance::AGE_GROUP_COUNT, 0);
    s.age_groups[3] = pop;
    s.population = pop;
    return s;
}

}  // namespace

TEST_CASE(sanitation_defaults_to_full_health) {
    Kingdom k;
    update_sanitation(k);
    CHECK(std::abs(k.population.sanitation - 100.0) < 1e-12);
    CHECK_EQ(k.population.plague_timer, 0);
}

TEST_CASE(sanitation_high_pop_without_medicine_is_low) {
    Kingdom k;
    k.territory.settlements.push_back(make_city(3000, true));
    update_sanitation(k);
    CHECK(std::abs(k.population.sanitation) < 1e-12);
}

TEST_CASE(sanitation_dense_tier4_city_breaks_plague_threshold) {
    Kingdom k;
    Settlement s = make_city(2200, true);
    s.tier = 4;
    s.buildings.push_back(BuildingType::AQUEDUCT);
    s.buildings.push_back(BuildingType::BATHHOUSE);
    s.buildings.push_back(BuildingType::HOSPITAL);
    k.territory.settlements.push_back(s);
    k.tech.owned.push_back(TechID::PUBLIC_SANITATION);
    k.tech.owned.push_back(TechID::EPIDEMIOLOGY);
    update_sanitation(k);
    CHECK(k.population.sanitation < 40.0);
}

TEST_CASE(sanitation_buildings_and_tech_raise_score) {
    Kingdom k;
    Settlement s = make_city(700, true);
    s.buildings.push_back(BuildingType::AQUEDUCT);
    s.buildings.push_back(BuildingType::BATHHOUSE);
    s.buildings.push_back(BuildingType::HOSPITAL);
    k.territory.settlements.push_back(s);
    k.tech.owned.push_back(TechID::PUBLIC_SANITATION);
    k.tech.owned.push_back(TechID::EPIDEMIOLOGY);
    update_sanitation(k);
    CHECK(std::abs(k.population.sanitation - 100.0) < 1e-12);
}

TEST_CASE(sanitation_population_load_breaks_threshold) {
    Kingdom k;
    k.territory.settlements.push_back(make_city(700, true));
    k.territory.settlements.push_back(make_city(700, false));
    update_sanitation(k);
    CHECK(k.population.sanitation < 40.0);
}

TEST_CASE(plague_tick_cuts_population_and_army) {
    GameContext ctx;
    ctx.global_rng.seed(1);
    Kingdom k;
    k.id = 0;
    k.name = "Testland";
    k.personality.industriousness = 0.0;
    k.population.food = 100000.0;
    k.population.sanitation = 100.0;
    k.population.plague_timer = 1;
    k.military.infantry = 100.0;
    k.military.cavalry = 50.0;
    k.military.archers = 25.0;
    k.territory.settlements.push_back(make_city(1000, true));
    int pop_before = k.total_population();

    grow_population(ctx, k, 7);

    CHECK_EQ(k.population.plague_timer, 0);
    CHECK(std::abs(k.military.infantry - 98.0) < 1e-9);
    CHECK(std::abs(k.military.cavalry - 49.0) < 1e-9);
    CHECK(std::abs(k.military.archers - 24.5) < 1e-9);
    CHECK(k.total_population() < pop_before);
    CHECK(k.total_population() >= Balance::MIN_SETTLEMENT_POP);
    CHECK(!ctx.globalEventLog.empty());
    CHECK(ctx.globalEventLog.back().type == EventType::DISASTER);
    CHECK(ctx.globalEventLog.back().primary_kingdom_id == 0);
}

TEST_CASE(plague_outbreak_when_sanitation_low) {
    GameContext ctx;
    Kingdom k;
    k.id = 1;
    k.name = "Filth";
    k.population.food = 100000.0;
    k.population.sanitation = 10.0;
    k.population.plague_timer = 0;
    k.military.infantry = 40.0;
    k.territory.settlements.push_back(make_city(800, true));

    bool outbreak = false;
    for (int seed = 0; seed < 200 && !outbreak; ++seed) {
        ctx.global_rng.seed(static_cast<unsigned>(seed));
        k.population.plague_timer = 0;
        k.territory.settlements[0].population = 800;
        k.territory.settlements[0].age_groups.assign(Balance::AGE_GROUP_COUNT, 0);
        k.territory.settlements[0].age_groups[3] = 800;
        grow_population(ctx, k, 3);
        if (k.population.plague_timer > 0) outbreak = true;
    }
    CHECK(outbreak);
    CHECK(k.population.plague_timer >= 4);
    CHECK(k.population.plague_timer <= 5);
    CHECK(!ctx.globalEventLog.empty());
    CHECK(ctx.globalEventLog.back().type == EventType::DISASTER);
}
