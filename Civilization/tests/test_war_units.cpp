// ============================================================
// test_war_units.cpp - isolated tests for the war calculation units
//
// Each unit is a pure function of its input struct (plus the shared RNG for
// the stochastic ones). These tests pin down the formulas' invariants and,
// critically, the number of RNG draws each unit consumes so that the
// simulation's global RNG stream stays in lockstep with the legacy code.
// ============================================================
#include "test_framework.h"

#include <cmath>
#include <random>

#include "Constants.h"
#include "Enums.h"
#include "war/AttackCalc.h"
#include "war/DefenseCalc.h"
#include "war/CombatResolver.h"
#include "war/CasualtyCalc.h"
#include "war/ExhaustionUpdater.h"

namespace {

war::CombatInputs base_inputs() {
    war::CombatInputs in;
    in.tile_x = 10;
    in.tile_y = 10;
    in.terrain = static_cast<int>(TerrainClass::LOW_PLAIN);
    in.coast = 0;
    in.attacker_capital_x = 0;
    in.attacker_capital_y = 0;
    in.defender_capital_x = 0;
    in.defender_capital_y = 0;
    return in;
}

// Wraps std::mt19937 and counts engine invocations. The war units are
// templated on the engine (war::detail::*_impl), so passing this type lets
// the tests assert the RNG draw contract directly instead of reproducing the
// distribution's internal consumption and comparing engine state.
class CountingEngine {
public:
    using result_type = std::mt19937::result_type;

    explicit CountingEngine(result_type seed) : rng_(seed) {}

    static result_type min() { return std::mt19937::min(); }
    static result_type max() { return std::mt19937::max(); }

    result_type operator()() {
        ++draws_;
        return rng_();
    }

    std::size_t draws() const { return draws_; }

private:
    std::mt19937 rng_;
    std::size_t draws_ = 0;
};

} // namespace

TEST_CASE(war_attack_power_has_floor) {
    war::CombatInputs in = base_inputs();
    in.attacker_army = 1.0;
    in.attacker_capital_x = 10000; // huge distance penalty
    in.attacker_capital_y = 10000;
    in.attacker_military_mod = 0.0;
    CHECK(war::compute_attack_power(in) >= 1.0);
}

TEST_CASE(war_attack_power_terrain_ordering) {
    war::CombatInputs plain = base_inputs();
    plain.attacker_army = 100.0;
    plain.terrain = static_cast<int>(TerrainClass::LOW_PLAIN);

    war::CombatInputs mountain = base_inputs();
    mountain.attacker_army = 100.0;
    mountain.terrain = static_cast<int>(TerrainClass::MOUNTAIN);

    // Plains grant +20% attack, mountains -40%, all else equal.
    CHECK(war::compute_attack_power(plain) > war::compute_attack_power(mountain));
}

TEST_CASE(war_defense_settlement_vs_field) {
    war::CombatInputs settlement = base_inputs();
    settlement.on_settlement = true;
    settlement.defender_garrison = 2.0;

    war::CombatInputs field = base_inputs();
    field.on_settlement = false;
    field.defender_army = 2.0;

    // Garrison at a settlement gets the fortification bonus and is not scaled
    // by NON_SETTLEMENT_DEFENSE_RATIO, so it defends harder than 10% of an
    // equal-sized field army.
    CHECK(war::compute_defense_power(settlement) > war::compute_defense_power(field));
    CHECK(war::compute_defense_power(field) >= 1.0);
}

TEST_CASE(war_resolver_consumes_two_draws) {
    // Two uniform draws; each mt19937-based uniform_real_distribution consumes
    // two engine outputs, so the unit draws four engine values.
    CountingEngine eng(999);
    war::detail::resolve_combat_impl(100.0, 50.0, false, eng);
    CHECK_EQ(eng.draws(), std::size_t(4));
}

TEST_CASE(war_casualty_success_consumes_two_draws) {
    war::CasualtyInputs in;
    in.attacker_wins = true;
    in.attack_power = 200.0;
    in.defense_power = 50.0;
    in.attacker_army = 100.0;
    in.defender_army = 100.0;

    CountingEngine eng(7);
    war::detail::compute_casualties_impl(in, eng);
    CHECK_EQ(eng.draws(), std::size_t(4));
}

TEST_CASE(war_casualty_failure_consumes_two_draws) {
    war::CasualtyInputs in;
    in.attacker_wins = false;
    in.attacker_army = 100.0;
    in.defender_army = 100.0;

    CountingEngine eng(11);
    war::detail::compute_casualties_impl(in, eng);
    CHECK_EQ(eng.draws(), std::size_t(4));
}

TEST_CASE(war_casualty_success_scales_with_ratio) {
    war::CasualtyInputs strong;
    strong.attacker_wins = true;
    strong.attack_power = 400.0;
    strong.defense_power = 100.0;
    strong.attacker_army = 100.0;
    strong.defender_army = 100.0;

    war::CasualtyInputs weak;
    weak.attacker_wins = true;
    weak.attack_power = 100.0;
    weak.defense_power = 100.0;
    weak.attacker_army = 100.0;
    weak.defender_army = 100.0;

    std::mt19937 ra(21), rb(21);
    war::CasualtyResult rs = war::compute_casualties(strong, ra);
    war::CasualtyResult rw = war::compute_casualties(weak, rb);

    // A larger attack/defense ratio reduces attacker losses and increases
    // defender losses, and drains more gold from the losing side.
    CHECK(rs.attacker_loss < rw.attacker_loss);
    CHECK(rs.defender_loss > rw.defender_loss);
    CHECK(rs.defender_gold_delta < rw.defender_gold_delta);
}

TEST_CASE(war_exhaustion_consumes_one_draw) {
    war::ExhaustionInputs in;
    in.turn = 10;
    in.war_start_turn = 3;
    in.attacker_army_before = 100.0;
    in.attacker_army_after = 80.0;
    in.defender_army_before = 100.0;
    in.defender_army_after = 70.0;

    // One uniform draw -> two engine outputs for mt19937 + double.
    CountingEngine eng(5);
    war::detail::compute_exhaustion_delta_impl(in, eng);
    CHECK_EQ(eng.draws(), std::size_t(2));
}

TEST_CASE(war_exhaustion_is_bounded_and_stable) {
    war::ExhaustionInputs in;
    in.turn = 100;
    in.war_start_turn = 1;
    in.attacker_army_before = 100.0;
    in.attacker_army_after = 100.0;
    in.defender_army_before = 100.0;
    in.defender_army_after = 100.0;

    std::mt19937 rng(1234);
    double d = war::compute_exhaustion_delta(in, rng);
    CHECK(d >= 0.5);
    CHECK(d <= 10.0);

    // Determinism: identical inputs with identical seed produce identical value.
    std::mt19937 rng2(1234);
    double d2 = war::compute_exhaustion_delta(in, rng2);
    CHECK(std::abs(d - d2) < 1e-12);
}
