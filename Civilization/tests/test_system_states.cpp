// ============================================================
// test_system_states.cpp - domain-state extraction invariants
//
// Phase 3 moves domain fields out of Kingdom into per-system State structs.
// These tests pin the default values and the behaviour of the accessors that
// still live on the aggregate root.
// ============================================================
#include "test_framework.h"

#include <cmath>

#include "Constants.h"
#include "GameContext.h"
#include "Kingdom.h"

TEST_CASE(tech_state_defaults) {
    Kingdom k;
    CHECK(std::abs(k.tech.level - Balance::INITIAL_TECH_LEVEL) < 1e-12);
    CHECK(k.tech.owned.empty());
}

TEST_CASE(tech_state_drives_effective_tech) {
    Kingdom k;
    k.tech.level = 4.0;
    k.civilization.level = 0;
    CHECK(std::abs(k.effective_tech() - 4.0) < 1e-12);

    k.civilization.level = 2;
    double expected = 4.0 * (1.0 + 2.0 * Balance::CIV_LEVEL_TECH_MOD);
    CHECK(std::abs(k.effective_tech() - expected) < 1e-12);
}

TEST_CASE(culture_state_shape) {
    Kingdom k;
    CHECK_EQ(k.culture.values.size(), static_cast<size_t>(CULTURE_DIM));
}

TEST_CASE(population_state_defaults) {
    Kingdom k;
    CHECK(std::abs(k.population.food) < 1e-12);
    CHECK_EQ(k.population.max_population, 0);
    CHECK(std::abs(k.population.sanitation - 100.0) < 1e-12);
    CHECK_EQ(k.population.plague_timer, 0);
}

TEST_CASE(territory_state_defaults) {
    Kingdom k;
    CHECK(k.territory.settlements.empty());
    CHECK(k.territory.tiles.empty());
    CHECK_EQ(k.territory.max_territory_size, 0);

    k.territory.tiles.insert(42);
    CHECK_EQ(static_cast<int>(k.territory.tiles.size()), 1);

    Position cap = k.get_capital_position();
    CHECK_EQ(k.total_population(), 0);
    CHECK(cap.x == -1 && cap.y == -1);
}

TEST_CASE(military_state_defaults) {
    Kingdom k;
    CHECK(std::abs(k.military.army()) < 1e-12);
    CHECK(std::abs(k.military.cavalry) < 1e-12);
    CHECK(std::abs(k.military.archers) < 1e-12);
    k.military.infantry = 7.5;
    CHECK(std::abs(k.military.army() - 7.5) < 1e-12);
    CHECK(k.military.commanders.empty());
}

TEST_CASE(personality_state_defaults) {
    Kingdom k;
    CHECK(std::abs(k.personality.aggression - 0.5) < 1e-12);
    CHECK(std::abs(k.personality.diplomacy - 0.5) < 1e-12);
    CHECK(std::abs(k.civilization.level) < 1e-12);
}

TEST_CASE(economy_state_defaults) {
    Kingdom k;
    CHECK(std::abs(k.economy.gold) < 1e-12);
    k.economy.gold = 123.0;
    CHECK(std::abs(k.economy.gold - 123.0) < 1e-12);
}

TEST_CASE(politics_state_defaults) {
    Kingdom k;
    CHECK(std::abs(k.politics.stability - Balance::INITIAL_STABILITY) < 1e-12);
    CHECK(std::abs(k.politics.tax_rate - Balance::INITIAL_TAX_RATE) < 1e-12);
    CHECK(std::abs(k.politics.cohesion - Balance::INITIAL_COHESION) < 1e-12);
    CHECK(k.politics.gov_type == GovernmentType::TRIBAL);
    CHECK(k.politics.religion_type == ReligionType::PAGAN);
    CHECK(!k.politics.has_heresy);
    CHECK(std::abs(k.politics.noble_power - 30.0) < 1e-12);
    CHECK(std::abs(k.politics.merchant_power - 30.0) < 1e-12);
    CHECK(std::abs(k.politics.clergy_power - 30.0) < 1e-12);
    CHECK(std::abs(k.politics.counter_intel - 20.0) < 1e-12);
}

TEST_CASE(diplomacy_state_defaults) {
    Kingdom k;
    CHECK(k.diplomacy.allies.empty());
    CHECK(std::abs(k.diplomacy.espionage_points) < 1e-12);
    k.diplomacy.allies.push_back(3);
    CHECK_EQ(k.diplomacy.allies.size(), static_cast<size_t>(1));
}

TEST_CASE(war_domain_state_defaults) {
    Kingdom k;
    CHECK_EQ(k.war.timer, 0);
    CHECK_EQ(k.war.peace_timer, 0);
    CHECK_EQ(k.war.total_wars, 0);
    CHECK(!k.war.in_world_war);
}

TEST_CASE(cached_effects_preserve_rebellion_risk_mod) {
    GameContext ctx;
    Kingdom k;
    k.unlocked_flags.insert("centralized");
    k.civilization.effect_mod = 1.0;
    k.update_cached_effects(ctx);
    CHECK(std::abs(k.mods.rebellion_risk_mod - 0.95) < 1e-12);

    k.civilization.effect_mod = 0.5;
    k.update_cached_effects(ctx);
    CHECK(std::abs(k.mods.rebellion_risk_mod - 1.1875) < 1e-12);
}

TEST_CASE(cached_effects_building_cost_falls_with_civ) {
    GameContext ctx;
    Kingdom k;
    k.civilization.effect_mod = 2.0;
    k.update_cached_effects(ctx);
    CHECK(std::abs(k.mods.building_cost_mod - 0.5) < 1e-12);

    k.civilization.effect_mod = 0.5;
    k.update_cached_effects(ctx);
    CHECK(std::abs(k.mods.building_cost_mod - 2.0) < 1e-12);

    k.civilization.effect_mod = 0.3;
    k.update_cached_effects(ctx);
    CHECK(std::abs(k.mods.building_cost_mod - 3.0) < 1e-12);
}
