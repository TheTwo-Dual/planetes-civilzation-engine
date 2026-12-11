#include "test_framework.h"

#include <cmath>
#include <string>

#include "Constants.h"
#include "DataRegistry.h"
#include "Enums.h"
#include "EventSystem.h"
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

TEST_CASE(settlement_plague_tick_cuts_only_local_population) {
    GameContext ctx;
    ctx.global_rng.seed(1);
    Kingdom k;
    k.id = 0;
    k.name = "Testland";
    k.personality.industriousness = 0.0;
    k.population.food = 100000.0;
    k.population.sanitation = 100.0;
    k.military.infantry = 100.0;
    k.military.cavalry = 50.0;
    k.military.archers = 25.0;
    k.territory.settlements.push_back(make_city(1000, true));
    k.territory.settlements[0].sanitation = 10.0;
    k.territory.settlements[0].plague_timer = 1;
    k.population.plague_timer = 1;
    int pop_before = k.total_population();

    grow_population(ctx, k, 7);

    CHECK_EQ(k.territory.settlements[0].plague_timer, 0);
    CHECK_EQ(k.population.plague_timer, 0);
    CHECK(k.total_population() < pop_before);
    CHECK(k.total_population() >= Balance::MIN_SETTLEMENT_POP);
    CHECK(std::abs(k.military.infantry - 100.0) < 1e-9);
    CHECK(std::abs(k.military.cavalry - 50.0) < 1e-9);
    CHECK(std::abs(k.military.archers - 25.0) < 1e-9);
    CHECK(!ctx.globalEventLog.empty());
    CHECK(ctx.globalEventLog.back().type == EventType::DISASTER);
    CHECK(ctx.globalEventLog.back().primary_kingdom_id == 0);
}

TEST_CASE(settlement_plague_outbreak_is_local_and_cooldown_blocks_retrigger) {
    GameContext ctx;
    ctx.global_rng.seed(3);
    Kingdom k;
    k.id = 1;
    k.name = "Filth";
    k.population.food = 100000.0;
    k.territory.settlements.push_back(make_city(800, true));
    k.territory.settlements.push_back(make_city(400, false));
    Settlement& city = k.territory.settlements[0];
    city.sanitation = 10.0;
    int neighbor_before = k.territory.settlements[1].population;

    CHECK(trigger_settlement_plague(ctx, k, city, 3));
    CHECK(city.plague_timer >= 3);
    CHECK(city.plague_timer <= 5);
    CHECK(city.plague_cooldown_until > 3);
    CHECK_EQ(k.territory.settlements[1].population, neighbor_before);
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(1));
    CHECK(ctx.globalEventLog.back().type == EventType::DISASTER);
    CHECK(ctx.globalEventLog.back().description.find("【黑死病】") == 0);

    const int timer = city.plague_timer;
    city.plague_timer = 0;
    CHECK(!trigger_settlement_plague(ctx, k, city, 3));
    CHECK_EQ(city.plague_timer, 0);
    CHECK_EQ(timer >= 3, true);
}

TEST_CASE(settlement_famine_hits_one_city_and_sets_cooldown) {
    GameContext ctx;
    Kingdom k;
    k.id = 2;
    k.name = "Hungryland";
    k.population.food = 0.0;
    k.territory.settlements.push_back(make_city(1200, true));
    int first_before = k.territory.settlements[0].population;

    CHECK(trigger_settlement_famine(ctx, k, 30, "测试歉收"));
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(1));
    CHECK(ctx.globalEventLog.back().type == EventType::DISASTER);
    CHECK(ctx.globalEventLog.back().description.find("【饥荒】") == 0);
    CHECK(k.territory.settlements[0].population < first_before);
    CHECK(k.territory.settlements[0].famine_cooldown_until > 30);
    CHECK(!trigger_settlement_famine(ctx, k, 30, "测试歉收"));
}
