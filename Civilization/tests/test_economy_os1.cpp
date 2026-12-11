#include "test_framework.h"

#include <cmath>
#include <string>
#include <vector>

#include "DataRegistry.h"
#include "EconomySystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PropertyResolver.h"
#include "ScriptEngine.h"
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

Person make_person(int id, int kingdom_id, int settlement_id, bool commoner,
                   double wealth_preference) {
    Person person;
    person.id = id;
    person.name = "NPC" + std::to_string(id);
    person.kingdom_id = kingdom_id;
    person.settlement_id = settlement_id;
    person.is_commoner = commoner;
    person.is_alive = true;
    person.preference[NeedType::WEALTH] = wealth_preference;
    return person;
}

Settlement make_city(int id, int population) {
    Settlement settlement(10, 10, population, false, "测试城", 1.0, 1.0);
    settlement.id = id;
    return settlement;
}

}  // namespace

TEST_CASE(os1_local_production_creates_private_wealth_and_treasury) {
    ensure_registry();
    GameContext ctx;
    ctx.global_rng.seed(123);
    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.name = "测试王国";
    kingdom.alive = true;
    kingdom.politics.tax_rate = 0.2;
    kingdom.territory.settlements.push_back(make_city(1, 100));

    Person person = make_person(0, 0, 1, true, 1.4);
    const int person_id = ctx.add_person(person);
    WorldData world(10, 10);

    collect_resources(ctx, kingdom, world, 1);

    const Person* saved = ctx.find_person(person_id);
    CHECK(saved != nullptr);
    CHECK(saved->private_wealth > 0.0);
    CHECK(kingdom.economy.treasury > 0.0);
    CHECK(kingdom.territory.settlements[0].local_treasury > 0.0);
}

TEST_CASE(os1_tax_evasion_records_secret_and_local_issue) {
    ensure_registry();
    GameContext ctx;
    ctx.global_rng.seed(7);
    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.name = "逃税王国";
    kingdom.alive = true;
    kingdom.politics.tax_rate = 0.25;
    kingdom.territory.settlements.push_back(make_city(1, 100));

    Person person = make_person(0, 0, 1, true, 2.5);
    const int person_id = ctx.add_person(person);
    WorldData world(10, 10);

    bool found_secret = false;
    for (int turn = 1; turn <= 80 && !found_secret; ++turn) {
        collect_resources(ctx, kingdom, world, turn);
        const Person* saved = ctx.find_person(person_id);
        if (saved != nullptr && !saved->hidden_secrets.empty()) found_secret = true;
    }
    const Person* saved = ctx.find_person(person_id);
    CHECK(saved != nullptr);
    CHECK(found_secret);
    if (saved != nullptr) {
        CHECK(saved->hidden_secrets[0].find("十车货物") != std::string::npos);
    }
    CHECK(!kingdom.territory.settlements[0].local_issues.empty());
}

TEST_CASE(os1_local_issue_phase_transition_creates_visible_crisis) {
    ensure_registry();
    GameContext ctx;
    ctx.global_rng.seed(11);
    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.name = "危机王国";
    kingdom.alive = true;
    kingdom.politics.tax_rate = 0.2;
    Settlement city = make_city(1, 100);
    city.local_issues = {"逃税：甲", "贪污：乙", "逃税：丙"};
    kingdom.territory.settlements.push_back(city);

    Person person = make_person(0, 0, 1, true, 1.2);
    person.pressure = 10.0;
    const int person_id = ctx.add_person(person);
    WorldData world(10, 10);

    collect_resources(ctx, kingdom, world, 42);

    const Person* saved = ctx.find_person(person_id);
    CHECK(saved != nullptr);
    if (saved != nullptr) CHECK(saved->pressure > 10.0);
    CHECK(kingdom.territory.settlements[0].local_issues.size() < 3);
    bool found_event = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find("抗税暴动") != std::string::npos) {
            found_event = true;
            CHECK(event.turn == 42);
            CHECK(event.primary_kingdom_id == 0);
            break;
        }
    }
    CHECK(found_event);
}

TEST_CASE(os1_army_payroll_reaches_commander_and_can_corrupt) {
    ensure_registry();
    GameContext ctx;
    ctx.global_rng.seed(19);
    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.name = "军饷王国";
    kingdom.alive = true;
    kingdom.economy.treasury = 1000000.0;
    kingdom.military.infantry = 100.0;

    Person commander = make_person(0, 0, -1, false, 3.0);
    const int commander_id = ctx.add_person(commander);
    Commander c("CorruptCommander", 0.5, 0.5);
    c.person_id = commander_id;
    c.active = true;
    kingdom.military.commanders.push_back(c);

    WorldData world(10, 10);
    bool corrupted = false;
    for (int turn = 1; turn <= 80 && !corrupted; ++turn) {
        collect_resources(ctx, kingdom, world, turn);
        const Person* saved = ctx.find_person(commander_id);
        if (saved != nullptr && !saved->hidden_secrets.empty()) corrupted = true;
    }

    const Person* saved = ctx.find_person(commander_id);
    CHECK(saved != nullptr);
    if (saved != nullptr) {
        CHECK(saved->private_wealth > 0.0);
        CHECK(corrupted);
        if (!saved->hidden_secrets.empty()) {
            CHECK(saved->hidden_secrets[0].find("克扣") != std::string::npos);
        }
    }
    CHECK(kingdom.military.corruption_penalty > 0.0);
}

TEST_CASE(os1_property_resolver_exposes_private_wealth_and_local_treasury) {
    PropertyResolver resolver;
    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.economy.treasury = 77.0;
    Settlement city = make_city(5, 100);
    city.local_treasury = 12.5;
    city.local_issues = {"逃税：甲", "贪污：乙"};
    kingdom.territory.settlements.push_back(city);
    Person person = make_person(0, 0, 5, true, 1.0);
    person.private_wealth = 33.0;

    CHECK(std::abs(resolver.resolve_property("person.private_wealth", &person, &kingdom) -
                   33.0) < 1e-12);
    CHECK(std::abs(resolver.resolve_property("settlement.local_treasury", &person, &kingdom) -
                   12.5) < 1e-12);
    CHECK(std::abs(resolver.resolve_property("settlement.local_issues_count", &person,
                                             &kingdom) - 2.0) < 1e-12);
    CHECK(std::abs(resolver.resolve_property("kingdom.treasury", &person, &kingdom) -
                   77.0) < 1e-12);
    CHECK(resolver.is_writable("person.private_wealth"));
    CHECK(resolver.is_writable("kingdom.treasury"));
    CHECK(!resolver.is_writable("settlement.local_treasury"));

    resolver.set_property("person.private_wealth", &person, &kingdom, 44.0);
    CHECK(std::abs(person.private_wealth - 44.0) < 1e-12);
    resolver.set_property("kingdom.treasury", &person, &kingdom, 88.0);
    CHECK(std::abs(kingdom.economy.gold - 88.0) < 1e-12);
}

TEST_CASE(os1_serialization_roundtrips_private_wealth_and_local_issues) {
    Person person = make_person(9, 1, 2, true, 1.5);
    person.private_wealth = 1234.5;
    person.hidden_secrets = {"第 1 年，向王室隐瞒了十车货物的税款。",
                             "第 2 年，克扣了 30% 的军饷。"};

    MemorySnapshotWriter person_writer;
    PersonSerializer(person).serialize_into(person_writer);
    Person restored_person;
    MemorySnapshotReader person_reader(person_writer.bytes());
    PersonSerializer(restored_person).deserialize_from(person_reader);
    CHECK(std::abs(restored_person.private_wealth - 1234.5) < 1e-12);
    CHECK_EQ(restored_person.hidden_secrets.size(), static_cast<size_t>(2));
    CHECK(restored_person.hidden_secrets[1] == person.hidden_secrets[1]);
    CHECK(person_reader.eof());

    Settlement city = make_city(2, 50);
    city.local_treasury = 88.25;
    city.local_issues = {"逃税：甲", "贪污：乙"};
    MemorySnapshotWriter city_writer;
    snapshot_detail::write_settlement(city_writer, city);
    Settlement restored_city;
    MemorySnapshotReader city_reader(city_writer.bytes());
    restored_city = snapshot_detail::read_settlement(city_reader);
    CHECK(std::abs(restored_city.local_treasury - 88.25) < 1e-12);
    CHECK_EQ(restored_city.local_issues.size(), static_cast<size_t>(2));
    CHECK(city_reader.eof());

    MilitaryState military;
    military.corruption_penalty = 0.12;
    MemorySnapshotWriter military_writer;
    MilitaryStateSerializer(military).serialize_into(military_writer);
    MilitaryState restored_military;
    MemorySnapshotReader military_reader(military_writer.bytes());
    MilitaryStateSerializer(restored_military).deserialize_from(military_reader);
    CHECK(std::abs(restored_military.corruption_penalty - 0.12) < 1e-12);
    CHECK(military_reader.eof());
}

TEST_CASE(os1_crown_tax_action_taxes_all_kingdom_private_wealth) {
    GameContext ctx;
    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.economy.treasury = 10.0;
    Person a = make_person(0, 0, -1, false, 1.0);
    Person b = make_person(1, 0, -1, true, 1.0);
    a.private_wealth = 100.0;
    b.private_wealth = 50.0;
    const int a_id = ctx.add_person(a);
    const int b_id = ctx.add_person(b);

    ScriptEngine engine(&ctx);
    CHECK(engine.load_text(
        "[script]\n"
        "id = coronation_tax\n"
        "effect_all:\n"
        "    kingdom.crown_tax = 0.1\n"));
    CHECK(engine.run(ctx.find_person(a_id), &kingdom));

    const Person* restored_a = ctx.find_person(a_id);
    const Person* restored_b = ctx.find_person(b_id);
    CHECK(restored_a != nullptr);
    CHECK(restored_b != nullptr);
    if (restored_a != nullptr) CHECK(std::abs(restored_a->private_wealth - 90.0) < 1e-12);
    if (restored_b != nullptr) CHECK(std::abs(restored_b->private_wealth - 45.0) < 1e-12);
    CHECK(std::abs(kingdom.economy.treasury - 25.0) < 1e-12);
}

TEST_CASE(os1_economy_treasury_serialization_keeps_gold_alias) {
    EconomyState economy;
    economy.treasury = 99.5;
    MemorySnapshotWriter writer;
    EconomyStateSerializer(economy).serialize_into(writer);
    EconomyState restored;
    MemorySnapshotReader reader(writer.bytes());
    EconomyStateSerializer(restored).deserialize_from(reader);
    CHECK(std::abs(restored.treasury - 99.5) < 1e-12);
    CHECK(std::abs(restored.gold - 99.5) < 1e-12);
    CHECK(reader.eof());
}
