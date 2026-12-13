// ============================================================
// test_combat_cr5.cpp - terrain, unit counters, morale and rout
// ============================================================
#include "test_framework.h"

#include <cmath>
#include <random>

#include "Constants.h"
#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PropertyResolver.h"
#include "Types.h"
#include "WarSystem.h"
#include "contracts/MemorySnapshot.h"
#include "contracts/StateSerializers.h"
#include "war/AttackCalc.h"
#include "war/CasualtyCalc.h"
#include "war/DefenseCalc.h"

namespace {

war::CombatInputs cr5_inputs() {
    war::CombatInputs in;
    in.tile_x = 10;
    in.tile_y = 10;
    in.terrain = static_cast<int>(TerrainClass::LOW_PLAIN);
    in.coast = 0;
    in.attacker_capital_x = 0;
    in.attacker_capital_y = 0;
    in.defender_capital_x = 0;
    in.defender_capital_y = 0;
    in.attacker_military_mod = 1.0;
    in.defender_military_mod = 1.0;
    return in;
}

}  // namespace

TEST_CASE(cr5_morale_reduces_attack_and_defense) {
    war::CombatInputs high = cr5_inputs();
    high.attacker_army = 100.0;
    high.attacker_infantry = 100.0;
    high.defender_army = 100.0;
    high.defender_infantry = 100.0;
    high.attacker_morale = 100.0;
    high.defender_morale = 100.0;

    war::CombatInputs low = high;
    low.attacker_morale = 20.0;
    low.defender_morale = 20.0;

    CHECK(war::compute_attack_power(high) > war::compute_attack_power(low));
    CHECK(war::compute_defense_power(high) > war::compute_defense_power(low));
}

TEST_CASE(cr5_cavalry_is_strong_on_plains_and_weak_in_mountains) {
    war::CombatInputs cavalry_plain = cr5_inputs();
    cavalry_plain.attacker_army = 100.0;
    cavalry_plain.attacker_cavalry = 100.0;
    cavalry_plain.defender_army = 100.0;
    cavalry_plain.defender_infantry = 100.0;
    cavalry_plain.terrain = static_cast<int>(TerrainClass::LOW_PLAIN);

    war::CombatInputs infantry_plain = cavalry_plain;
    infantry_plain.attacker_cavalry = 0.0;
    infantry_plain.attacker_infantry = 100.0;

    CHECK(war::compute_attack_power(cavalry_plain) >
          war::compute_attack_power(infantry_plain));

    war::CombatInputs cavalry_mountain = cavalry_plain;
    cavalry_mountain.terrain = static_cast<int>(TerrainClass::MOUNTAIN);
    war::CombatInputs infantry_mountain = infantry_plain;
    infantry_mountain.terrain = static_cast<int>(TerrainClass::MOUNTAIN);

    CHECK(war::compute_attack_power(cavalry_mountain) <
          war::compute_attack_power(infantry_mountain));
}

TEST_CASE(cr5_wetland_penalizes_attack_and_increases_losses) {
    war::CombatInputs dry = cr5_inputs();
    dry.attacker_army = 100.0;
    dry.attacker_infantry = 100.0;
    dry.defender_army = 100.0;
    dry.defender_infantry = 100.0;
    dry.moisture = 0.1;

    war::CombatInputs wet = dry;
    wet.moisture = 0.9;
    CHECK(war::compute_attack_power(dry) > war::compute_attack_power(wet));

    war::CasualtyInputs base;
    base.attacker_wins = true;
    base.attack_power = 100.0;
    base.defense_power = 50.0;
    base.attacker_army = 100.0;
    base.defender_army = 100.0;

    std::mt19937 dry_rng(1234);
    std::mt19937 wet_rng(1234);
    const war::CasualtyResult dry_cas = war::compute_casualties(base, dry_rng);
    war::CasualtyInputs wet_in = base;
    wet_in.attacker_loss_multiplier = Balance::WETLAND_CASUALTY_MULT;
    const war::CasualtyResult wet_cas = war::compute_casualties(wet_in, wet_rng);
    CHECK(wet_cas.attacker_loss > dry_cas.attacker_loss);
}

TEST_CASE(cr5_low_morale_increases_casualties) {
    war::CasualtyInputs base;
    base.attacker_wins = true;
    base.attack_power = 100.0;
    base.defense_power = 50.0;
    base.attacker_army = 100.0;
    base.defender_army = 100.0;

    std::mt19937 high_rng(1234);
    std::mt19937 low_rng(1234);
    const war::CasualtyResult high = war::compute_casualties(base, high_rng);
    war::CasualtyInputs low_in = base;
    low_in.attacker_morale = 20.0;
    low_in.defender_morale = 20.0;
    const war::CasualtyResult low = war::compute_casualties(low_in, low_rng);
    CHECK(low.attacker_loss > high.attacker_loss);
    CHECK(low.defender_loss > high.defender_loss);
}

TEST_CASE(cr5_rout_thresholds) {
    CHECK(!should_rout(100.0, 10.0, 100.0));
    CHECK(should_rout(100.0, 31.0, 100.0));
    CHECK(should_rout(100.0, 10.0, 19.0));
    CHECK(!should_rout(0.0, 10.0, 0.0));
}

TEST_CASE(cr5_last_stand_thresholds) {
    CHECK(should_last_stand(80.0, 100.0, 100.0));
    CHECK(!should_last_stand(79.0, 100.0, 100.0));
    CHECK(!should_last_stand(90.0, 100.0, 250.0));
}

TEST_CASE(cr5_morale_drops_from_siege_and_unpaid_wages) {
    GameContext ctx;
    Kingdom kingdom;
    kingdom.alive = true;
    kingdom.military.morale = 100.0;
    kingdom.economy.treasury = 100.0;
    Settlement city;
    city.id = 1;
    city.is_besieged = true;
    kingdom.territory.settlements.push_back(city);

    update_army_morale(ctx, kingdom, 10);
    CHECK(std::abs(kingdom.military.morale - 90.0) < 1e-9);

    kingdom.territory.settlements.clear();
    kingdom.military.unpaid_turns = 1;
    update_army_morale(ctx, kingdom, 11);
    CHECK(std::abs(kingdom.military.morale - 80.0) < 1e-9);
}

TEST_CASE(cr5_morale_recovers_under_good_commander) {
    GameContext ctx;
    Kingdom kingdom;
    kingdom.alive = true;
    kingdom.military.morale = 40.0;
    kingdom.economy.treasury = 100.0;

    Person commander_person;
    commander_person.is_alive = true;
    commander_person.martial = 90.0;
    commander_person.pressure = 0.0;
    const int person_id = ctx.add_person(commander_person);
    Commander commander("宿将", 0.5, 0.5);
    commander.person_id = person_id;
    kingdom.military.commanders.push_back(commander);
    kingdom.active_cmd_index = 0;

    update_army_morale(ctx, kingdom, 10);
    CHECK(kingdom.military.morale > 40.0);
    CHECK(kingdom.military.morale <= 100.0);
}

TEST_CASE(cr5_military_morale_and_settlement_terrain_properties) {
    PropertyResolver resolver;
    Kingdom kingdom;
    kingdom.military.morale = 37.5;

    Person person;
    person.settlement_id = 7;
    Settlement city;
    city.id = 7;
    city.terrain_type = static_cast<int>(TerrainClass::MOUNTAIN);
    kingdom.territory.settlements.push_back(city);

    CHECK(std::abs(resolver.resolve_property("military.morale", &person, &kingdom) -
                   37.5) < 1e-12);
    CHECK(std::abs(resolver.resolve_property("settlement.terrain_type", &person,
                                             &kingdom) -
                   static_cast<double>(TerrainClass::MOUNTAIN)) < 1e-12);
    CHECK(resolver.is_writable("military.morale"));
    resolver.set_property("military.morale", &person, &kingdom, 120.0);
    CHECK(std::abs(kingdom.military.morale - 100.0) < 1e-12);
    CHECK(resolver.is_writable("person.prestige"));
    resolver.set_property("person.prestige", &person, &kingdom, 66.0);
    CHECK(std::abs(person.prestige - 66.0) < 1e-12);
}

TEST_CASE(cr5_morale_and_terrain_serialization_roundtrip) {
    MilitaryState military;
    military.morale = 42.25;
    MemorySnapshotWriter military_writer;
    MilitaryStateSerializer(military).serialize_into(military_writer);
    MilitaryState restored_military;
    MemorySnapshotReader military_reader(military_writer.bytes());
    MilitaryStateSerializer(restored_military).deserialize_from(military_reader);
    CHECK(std::abs(restored_military.morale - 42.25) < 1e-12);
    CHECK(military_reader.eof());

    Settlement city;
    city.id = 3;
    city.terrain_type = static_cast<int>(TerrainClass::HILL);
    MemorySnapshotWriter city_writer;
    snapshot_detail::write_settlement(city_writer, city);
    MemorySnapshotReader city_reader(city_writer.bytes());
    Settlement restored_city = snapshot_detail::read_settlement(city_reader);
    CHECK_EQ(restored_city.terrain_type, static_cast<int>(TerrainClass::HILL));
    CHECK(city_reader.eof());

    Person person;
    person.prestige = 55.0;
    MemorySnapshotWriter person_writer;
    snapshot_detail::write_person(person_writer, person);
    MemorySnapshotReader person_reader(person_writer.bytes());
    Person restored_person = snapshot_detail::read_person(person_reader);
    CHECK(std::abs(restored_person.prestige - 55.0) < 1e-12);
    CHECK(person_reader.eof());
}
