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
#include <vector>

#include "Common.h"
#include "Constants.h"
#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "WarSystem.h"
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

TEST_CASE(test_troop_counter_logic) {
    war::CombatInputs archers_vs_inf = base_inputs();
    archers_vs_inf.attacker_army = 100.0;
    archers_vs_inf.attacker_archers = 100.0;
    archers_vs_inf.defender_army = 100.0;
    archers_vs_inf.defender_infantry = 100.0;

    war::CombatInputs inf_vs_archers = base_inputs();
    inf_vs_archers.attacker_army = 100.0;
    inf_vs_archers.attacker_infantry = 100.0;
    inf_vs_archers.defender_army = 100.0;
    inf_vs_archers.defender_archers = 100.0;

    double atk_disadvantaged = war::compute_attack_power(archers_vs_inf);
    double atk_advantaged = war::compute_attack_power(inf_vs_archers);
    CHECK(atk_advantaged > atk_disadvantaged);

    war::CombatInputs field_arc_vs_inf = base_inputs();
    field_arc_vs_inf.on_settlement = false;
    field_arc_vs_inf.defender_army = 100.0;
    field_arc_vs_inf.defender_archers = 100.0;
    field_arc_vs_inf.attacker_infantry = 100.0;

    war::CombatInputs field_inf_vs_arc = base_inputs();
    field_inf_vs_arc.on_settlement = false;
    field_inf_vs_arc.defender_army = 100.0;
    field_inf_vs_arc.defender_infantry = 100.0;
    field_inf_vs_arc.attacker_archers = 100.0;

    CHECK(war::compute_defense_power(field_inf_vs_arc) >
          war::compute_defense_power(field_arc_vs_inf));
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

TEST_CASE(surrender_transfers_settlements_on_ceded_tiles) {
    auto run = [](bool a_surrenders) {
        GameContext ctx;
        ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
        ctx.resize_matrices(2);
        ctx.warMatrix[0][1] = 1;
        ctx.warMatrix[1][0] = 1;

        std::vector<Kingdom> ks(2);
        ks[0].id = 0;
        ks[0].name = "A";
        ks[0].alive = true;
        ks[1].id = 1;
        ks[1].name = "B";
        ks[1].alive = true;

        Kingdom& loser = a_surrenders ? ks[0] : ks[1];
        Kingdom& winner = a_surrenders ? ks[1] : ks[0];
        loser.military.infantry = 1.0;
        loser.politics.stability = 10.0;
        winner.military.infantry = 50.0;
        winner.politics.stability = 80.0;

        for (int x = 0; x < 10; ++x) {
            int idx = linear_index(x, 0, WORLD_WIDTH);
            loser.territory.tiles.insert(idx);
            ctx.ownerMap[0][x] = loser.id;
            ctx.controlMap[0][x] = 1.0;
            Settlement city(x, 0, 100 + x, x == 0, "S" + std::to_string(x), 1.0, 1.0);
            city.id = x;
            city.local_treasury = 100.0 + x;
            city.buildings = {BuildingType::FARM, BuildingType::MARKET};
            city.happiness = 10.0;
            city.local_culture = {{0.9, 0.8, 0.7, 0.6}};
            city.local_religions[ReligionType::MONOTHEIST] = 1.0;
            loser.territory.settlements.push_back(city);

            Person person;
            person.name = "p" + std::to_string(x);
            person.kingdom_id = loser.id;
            person.settlement_id = x;
            person.is_alive = true;
            person.pressure = 10.0;
            ctx.add_person(person);
        }

        Settlement winner_capital(30, 30, 500, true, "W", 1.0, 1.0);
        winner_capital.id = 100;
        winner.territory.settlements.push_back(winner_capital);
        ctx.ownerMap[30][30] = winner.id;

        check_surrender(ctx, ks[0], ks[1], 3);
        CHECK_EQ(ctx.eventQueue.size(), static_cast<size_t>(1));
        GameContext::InternalEvent ev = ctx.eventQueue.front();
        ctx.eventQueue.pop();
        CHECK(ev.type == InternalEventType::SURRENDER);
        CHECK_EQ(ev.sub_type, 2);

        CHECK_EQ(loser.territory.tiles.size(), static_cast<size_t>(9));
        CHECK_EQ(loser.territory.settlements.size(), static_cast<size_t>(9));
        CHECK_EQ(winner.territory.tiles.size(), static_cast<size_t>(1));
        CHECK_EQ(winner.territory.settlements.size(), static_cast<size_t>(2));
        CHECK_EQ(ctx.warMatrix[0][1], 0);

        int loser_capitals = 0;
        for (const auto& s : loser.territory.settlements) {
            int idx = linear_index(s.pos.x, s.pos.y, WORLD_WIDTH);
            CHECK(loser.territory.tiles.count(idx) == 1);
            CHECK_EQ(ctx.ownerMap[s.pos.y][s.pos.x], loser.id);
            if (s.is_capital) ++loser_capitals;
        }
        CHECK_EQ(loser_capitals, 1);

        const Settlement* moved = nullptr;
        for (const auto& s : winner.territory.settlements) {
            if (s.id != 100) moved = &s;
        }
        CHECK(moved != nullptr);
        if (moved == nullptr) return;
        CHECK_EQ(moved->population, 100 + moved->id);
        CHECK(std::abs(moved->local_treasury - (100.0 + moved->id)) < 1e-9);
        CHECK_EQ(moved->buildings.size(), static_cast<size_t>(2));
        CHECK(!moved->is_capital);
        CHECK_EQ(moved->occupied_until_turn, 3 + Balance::OCCUPATION_TURNS);
        CHECK_EQ(moved->former_owner_kingdom_id, loser.id);
        CHECK(!moved->local_issues.empty());
        CHECK(moved->local_issues.back().find("被占领") != std::string::npos);

        Person* resident = nullptr;
        for (Person& p : ctx.persons) {
            if (p.settlement_id == moved->id) resident = &p;
        }
        CHECK(resident != nullptr);
        if (resident != nullptr) {
            CHECK_EQ(resident->kingdom_id, winner.id);
            CHECK(resident->kingdom_relations[loser.id] > 0.0);
            CHECK(resident->pressure > 10.0);
            bool has_homeland_trauma = false;
            for (const std::string& trauma : resident->traumas) {
                if (trauma.find("失去祖国") != std::string::npos) has_homeland_trauma = true;
            }
            CHECK(has_homeland_trauma);
        }

        for (int idx : winner.territory.tiles) {
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            CHECK_EQ(ctx.ownerMap[y][x], winner.id);
            for (const auto& s : loser.territory.settlements) {
                CHECK(!(s.pos.x == x && s.pos.y == y));
            }
        }

        process_occupations(ctx, ks, 4);
        CHECK(moved->occupation_resistance > 0.0);
        bool occupation_issue = false;
        for (const std::string& issue : moved->local_issues) {
            if (issue.find("占领区") != std::string::npos) occupation_issue = true;
        }
        CHECK(occupation_issue);

        process_occupations(ctx, ks, 3 + Balance::OCCUPATION_TURNS);
        CHECK_EQ(moved->occupied_until_turn, -1);
        CHECK(std::abs(moved->occupation_resistance) < 1e-9);
        for (const std::string& issue : moved->local_issues) {
            CHECK(issue.find("占领区") == std::string::npos);
            CHECK(issue.find("被占领") == std::string::npos);
        }
    };

    run(true);
    run(false);
}

TEST_CASE(test_war_report_generation) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(2);
    ctx.global_rng.seed(1);

    WorldData world(WORLD_WIDTH, WORLD_HEIGHT);

    std::vector<Kingdom> ks(2);
    ks[0].id = 0;
    ks[0].name = "HorseClan";
    ks[0].military.cavalry = 10000.0;
    ks[0].culture.values = {};
    ks[1].id = 1;
    ks[1].name = "BowClan";
    ks[1].military.archers = 1.0;
    ks[1].culture.values = {};

    int a_idx = linear_index(0, 0, WORLD_WIDTH);
    int b_idx = linear_index(1, 0, WORLD_WIDTH);
    ks[0].territory.tiles.insert(a_idx);
    ks[1].territory.tiles.insert(b_idx);
    ctx.ownerMap[0][0] = 0;
    ctx.ownerMap[0][1] = 1;
    ctx.controlMap[0][0] = 0.25;
    ctx.controlMap[0][1] = 0.25;
    ks[0].territory.settlements.push_back(Settlement(0, 0, 200, true, "HorseKeep", 1.0, 1.0));
    ks[1].territory.settlements.push_back(Settlement(1, 0, 200, true, "BowKeep", 1.0, 1.0));

    ctx.warMatrix[0][1] = 1;
    ctx.warMatrix[1][0] = 1;

    for (int turn = 1; turn <= 40; ++turn) {
        process_wars(ctx, ks, world, turn);
        if (!ctx.globalEventLog.empty()) break;
        if (ks[1].territory.tiles.empty() || ks[0].territory.tiles.empty()) break;
        if (ctx.ownerMap[0][0] < 0 || ctx.ownerMap[0][1] < 0) break;
        if (ctx.ownerMap[0][0] == ctx.ownerMap[0][1]) break;
    }

    CHECK(!ctx.globalEventLog.empty());
    const EventRecord* report = nullptr;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.type != EventType::WAR) continue;
        if (event.description.find("HorseClan") != std::string::npos &&
            event.description.find("BowClan") != std::string::npos &&
            (event.description.find("尸体") != std::string::npos ||
             event.description.find("人") != std::string::npos ||
             event.description.find("头颅") != std::string::npos ||
             event.description.find("家庭") != std::string::npos ||
             event.description.find("守军") != std::string::npos)) {
            report = &event;
            break;
        }
    }
    CHECK(report != nullptr);
    if (report != nullptr) {
        CHECK(report->description.find("【战报】") == 0);
        CHECK(report->description.find("HorseClan") != std::string::npos);
        CHECK(report->description.find("BowClan") != std::string::npos);
        CHECK(report->description.find("尸体") != std::string::npos ||
              report->description.find("人") != std::string::npos ||
              report->description.find("头颅") != std::string::npos);
    }
}
