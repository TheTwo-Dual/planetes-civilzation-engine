// ============================================================
// test_serialization.cpp - ISerializable contract + version policy
//
// Phase 4 exit criteria: contract tests and serialization round-trip
// tests. These use the in-memory snapshot backend; no on-disk format
// is committed in this phase.
// ============================================================
#include "test_framework.h"

#include <cmath>
#include <map>
#include <stdexcept>
#include <vector>

#include "contracts/MemorySnapshot.h"
#include "contracts/StateSerializers.h"
#include "Constants.h"
#include "Kingdom.h"

TEST_CASE(snapshot_header_accepts_current_rejects_newer) {
    MemorySnapshotWriter writer;
    write_snapshot_header(writer, kSnapshotSchemaVersion);
    MemorySnapshotReader reader(writer.bytes());
    uint32_t version = 0;
    CHECK(read_snapshot_header(reader, version));
    CHECK_EQ(version, kSnapshotSchemaVersion);

    MemorySnapshotWriter newer;
    write_snapshot_header(newer, kSnapshotSchemaVersion + 1);
    MemorySnapshotReader newer_reader(newer.bytes());
    uint32_t newer_version = 0;
    CHECK(!read_snapshot_header(newer_reader, newer_version));
    CHECK_EQ(newer_version, kSnapshotSchemaVersion + 1);
}

TEST_CASE(serialize_politics_roundtrip) {
    PoliticsState source;
    source.stability = 61.5;
    source.tax_rate = 0.27;
    source.cohesion = 0.83;
    source.legitimacy = -12.5;
    source.gov_type = GovernmentType::REPUBLICAN;
    source.religion_type = ReligionType::MONOTHEIST;
    source.has_heresy = true;
    source.noble_power = 41.5;
    source.merchant_power = 22.25;
    source.clergy_power = 63.75;
    source.counter_intel = 27.5;

    MemorySnapshotWriter writer;
    PoliticsStateSerializer out(source);
    CHECK_EQ(out.schema_version(), kSnapshotSchemaVersion);
    out.serialize_into(writer);

    PoliticsState restored;
    MemorySnapshotReader reader(writer.bytes());
    PoliticsStateSerializer in(restored);
    in.deserialize_from(reader);

    CHECK(std::abs(restored.stability - source.stability) < 1e-12);
    CHECK(std::abs(restored.tax_rate - source.tax_rate) < 1e-12);
    CHECK(std::abs(restored.cohesion - source.cohesion) < 1e-12);
    CHECK(std::abs(restored.legitimacy - source.legitimacy) < 1e-12);
    CHECK(restored.gov_type == source.gov_type);
    CHECK(restored.religion_type == source.religion_type);
    CHECK(restored.has_heresy == source.has_heresy);
    CHECK(std::abs(restored.noble_power - source.noble_power) < 1e-12);
    CHECK(std::abs(restored.merchant_power - source.merchant_power) < 1e-12);
    CHECK(std::abs(restored.clergy_power - source.clergy_power) < 1e-12);
    CHECK(std::abs(restored.counter_intel - source.counter_intel) < 1e-12);
    CHECK(reader.eof());
}

TEST_CASE(serialize_war_domain_roundtrip) {
    WarDomainState source;
    source.timer = 12;
    source.peace_timer = 7;
    source.total_wars = 3;
    source.in_world_war = true;

    MemorySnapshotWriter writer;
    WarDomainStateSerializer out(source);
    out.serialize_into(writer);

    WarDomainState restored;
    MemorySnapshotReader reader(writer.bytes());
    WarDomainStateSerializer in(restored);
    in.deserialize_from(reader);

    CHECK_EQ(restored.timer, source.timer);
    CHECK_EQ(restored.peace_timer, source.peace_timer);
    CHECK_EQ(restored.total_wars, source.total_wars);
    CHECK(restored.in_world_war == source.in_world_war);
    CHECK(reader.eof());
}

TEST_CASE(serialize_diplomacy_roundtrip) {
    DiplomacyState source;
    source.allies = {1, 4, 7};
    source.espionage_points = 18.5;

    MemorySnapshotWriter writer;
    DiplomacyStateSerializer out(source);
    out.serialize_into(writer);

    DiplomacyState restored;
    MemorySnapshotReader reader(writer.bytes());
    DiplomacyStateSerializer in(restored);
    in.deserialize_from(reader);

    CHECK_EQ(restored.allies.size(), source.allies.size());
    for (size_t i = 0; i < source.allies.size(); ++i)
        CHECK_EQ(restored.allies[i], source.allies[i]);
    CHECK(std::abs(restored.espionage_points - source.espionage_points) < 1e-12);
    CHECK(reader.eof());
}

TEST_CASE(serialize_tech_roundtrip) {
    TechState source;
    source.level = 9.25;
    source.owned = {static_cast<TechID>(1), static_cast<TechID>(4),
                    static_cast<TechID>(9)};

    MemorySnapshotWriter writer;
    TechStateSerializer out(source);
    out.serialize_into(writer);

    TechState restored;
    MemorySnapshotReader reader(writer.bytes());
    TechStateSerializer in(restored);
    in.deserialize_from(reader);

    CHECK(std::abs(restored.level - source.level) < 1e-12);
    CHECK_EQ(restored.owned.size(), source.owned.size());
    for (size_t i = 0; i < source.owned.size(); ++i)
        CHECK(restored.owned[i] == source.owned[i]);
    CHECK(reader.eof());
}

TEST_CASE(serialize_culture_roundtrip) {
    CultureState source;
    for (size_t i = 0; i < source.values.size(); ++i)
        source.values[i] = 0.1 * static_cast<double>(i + 1);

    MemorySnapshotWriter writer;
    CultureStateSerializer out(source);
    out.serialize_into(writer);

    CultureState restored;
    MemorySnapshotReader reader(writer.bytes());
    CultureStateSerializer in(restored);
    in.deserialize_from(reader);

    for (size_t i = 0; i < source.values.size(); ++i)
        CHECK(std::abs(restored.values[i] - source.values[i]) < 1e-12);
    CHECK(reader.eof());
}

TEST_CASE(serialize_military_roundtrip) {
    MilitaryState source;
    source.infantry = 42.0;
    source.cavalry = 3.5;
    source.archers = 1.25;
    source.commanders.push_back(Commander("Han", 0.7, 0.2));
    source.commanders[0].person_id = 42;
    source.commanders[0].wins = 4;
    source.commanders[0].losses = 1;
    source.commanders[0].active = false;

    MemorySnapshotWriter writer;
    MilitaryStateSerializer out(source);
    out.serialize_into(writer);

    MilitaryState restored;
    MemorySnapshotReader reader(writer.bytes());
    MilitaryStateSerializer in(restored);
    in.deserialize_from(reader);

    CHECK(std::abs(restored.infantry - source.infantry) < 1e-12);
    CHECK(std::abs(restored.cavalry - source.cavalry) < 1e-12);
    CHECK(std::abs(restored.archers - source.archers) < 1e-12);
    CHECK(std::abs(restored.army() - source.army()) < 1e-12);
    CHECK_EQ(restored.commanders.size(), static_cast<size_t>(1));
    CHECK(restored.commanders[0].name == "Han");
    CHECK_EQ(restored.commanders[0].person_id, 42);
    CHECK(std::abs(restored.commanders[0].aggression - 0.7) < 1e-12);
    CHECK(std::abs(restored.commanders[0].caution - 0.2) < 1e-12);
    CHECK_EQ(restored.commanders[0].wins, 4);
    CHECK_EQ(restored.commanders[0].losses, 1);
    CHECK(!restored.commanders[0].active);
    CHECK(reader.eof());
}

TEST_CASE(serialize_territory_roundtrip) {
    TerritoryState source;
    Settlement a(3, 4, 120, true, "alpha", 0.6, 0.4);
    a.id = 17;
    a.buildings.push_back(static_cast<BuildingType>(1));
    a.buildings.push_back(static_cast<BuildingType>(5));
    a.age_groups = {10, 20, 30};
    a.assigned_workers[static_cast<BuildingType>(1)] = 2;
    a.total_workers = 2;
    a.construction_queue.push_back(static_cast<BuildingType>(5));
    a.construction_progress.push_back(3);
    a.happiness = 0.75;
    a.sanitation = 42.5;
    a.plague_timer = 2;
    a.plague_cooldown_until = 99;
    a.famine_cooldown_until = 88;
    source.settlements.push_back(a);

    Settlement b(9, 8, 60, false, "beta", 0.2, 0.1);
    b.id = 23;
    b.garrison = 7.5;
    b.support_arrival_turn = 12;
    b.support_source_settlement_id = 0;
    source.settlements.push_back(b);

    source.tiles.insert(42);
    source.tiles.insert(7);
    source.tiles.insert(1001);
    source.max_territory_size = 3;

    MemorySnapshotWriter writer;
    TerritoryStateSerializer out(source);
    out.serialize_into(writer);

    TerritoryState restored;
    MemorySnapshotReader reader(writer.bytes());
    TerritoryStateSerializer in(restored);
    in.deserialize_from(reader);

    CHECK_EQ(restored.settlements.size(), static_cast<size_t>(2));
    const Settlement& ra = restored.settlements[0];
    CHECK_EQ(ra.id, 17);
    CHECK(ra.pos == a.pos);
    CHECK_EQ(ra.population, a.population);
    CHECK(ra.is_capital);
    CHECK(ra.name == "alpha");
    CHECK(std::abs(ra.political_weight - 0.6) < 1e-12);
    CHECK(std::abs(ra.military_weight - 0.4) < 1e-12);
    CHECK_EQ(ra.buildings.size(), static_cast<size_t>(2));
    CHECK_EQ(ra.age_groups.size(), static_cast<size_t>(3));
    CHECK_EQ(ra.age_groups[2], 30);
    CHECK_EQ(ra.assigned_workers.size(), static_cast<size_t>(1));
    CHECK_EQ(ra.total_workers, 2);
    CHECK_EQ(ra.construction_queue.size(), static_cast<size_t>(1));
    CHECK_EQ(ra.construction_progress[0], 3);
    CHECK(std::abs(ra.happiness - 0.75) < 1e-12);
    CHECK(std::abs(ra.sanitation - 42.5) < 1e-12);
    CHECK_EQ(ra.plague_timer, 2);
    CHECK_EQ(ra.plague_cooldown_until, 99);
    CHECK_EQ(ra.famine_cooldown_until, 88);

    const Settlement& rb = restored.settlements[1];
    CHECK_EQ(rb.id, 23);
    CHECK(std::abs(rb.garrison - 7.5) < 1e-12);
    CHECK_EQ(rb.support_arrival_turn, 12);
    CHECK_EQ(rb.support_source_settlement_id, 0);

    CHECK_EQ(restored.tiles.size(), static_cast<size_t>(3));
    CHECK(restored.tiles.count(7) == 1);
    CHECK(restored.tiles.count(42) == 1);
    CHECK(restored.tiles.count(1001) == 1);
    CHECK_EQ(restored.max_territory_size, 3);
    CHECK(reader.eof());
}

TEST_CASE(serialize_script_vars_roundtrip) {
    std::map<std::string, double> source;
    source["hook_a:cooldown"] = 10.0;
    source["hook_a:threshold"] = -2.5;
    source["hook_b:counter"] = 1.0e9;

    MemorySnapshotWriter writer;
    ScriptVarStateSerializer out(source);
    CHECK_EQ(out.schema_version(), kSnapshotSchemaVersion);
    out.serialize_into(writer);

    std::map<std::string, double> restored;
    MemorySnapshotReader reader(writer.bytes());
    ScriptVarStateSerializer in(restored);
    in.deserialize_from(reader);

    CHECK_EQ(restored.size(), source.size());
    CHECK(std::abs(restored["hook_a:cooldown"] - 10.0) < 1e-12);
    CHECK(std::abs(restored["hook_a:threshold"] + 2.5) < 1e-12);
    CHECK(std::abs(restored["hook_b:counter"] - 1.0e9) < 1e-6);
    CHECK(reader.eof());
}

TEST_CASE(serialize_states_share_one_snapshot) {
    PopulationState population;
    population.food = 88.5;
    population.max_population = 900;
    population.sanitation = 42.5;
    population.plague_timer = 3;

    EconomyState economy;
    economy.gold = 250.0;

    PoliticsState politics;
    politics.stability = 55.0;
    politics.tax_rate = 0.2;
    politics.cohesion = 0.5;

    MemorySnapshotWriter writer;
    write_snapshot_header(writer, kSnapshotSchemaVersion);
    PopulationStateSerializer(population).serialize_into(writer);
    EconomyStateSerializer(economy).serialize_into(writer);
    PoliticsStateSerializer(politics).serialize_into(writer);

    MemorySnapshotReader reader(writer.bytes());
    uint32_t version = 0;
    CHECK(read_snapshot_header(reader, version));
    CHECK_EQ(version, kSnapshotSchemaVersion);

    PopulationState restored_population;
    PopulationStateSerializer(restored_population).deserialize_from(reader);
    EconomyState restored_economy;
    EconomyStateSerializer(restored_economy).deserialize_from(reader);
    PoliticsState restored_politics;
    PoliticsStateSerializer(restored_politics).deserialize_from(reader);

    CHECK(std::abs(restored_population.food - 88.5) < 1e-12);
    CHECK_EQ(restored_population.max_population, 900);
    CHECK(std::abs(restored_population.sanitation - 42.5) < 1e-12);
    CHECK_EQ(restored_population.plague_timer, 3);
    CHECK(std::abs(restored_economy.gold - 250.0) < 1e-12);
    CHECK(std::abs(restored_politics.stability - 55.0) < 1e-12);
    CHECK(reader.eof());
}

TEST_CASE(memory_snapshot_rejects_string_overrun) {
    // A declared string length larger than the remaining buffer must be
    // rejected, not used to index past the end.
    MemorySnapshotWriter writer;
    writer.write_u32(0xFFFFFFFFu);
    MemorySnapshotReader reader(writer.bytes());

    bool threw = false;
    try {
        reader.read_string();
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

TEST_CASE(serialize_person_roundtrip) {
    Person source;
    source.id = 7;
    source.name = "Aster";
    source.kingdom_id = 3;
    source.age = 41;
    source.is_alive = false;
    source.birth_turn = 12;
    source.death_turn = 53;
    source.satisfaction[NeedType::WEALTH] = 71.5;
    source.satisfaction[NeedType::POWER] = 33.25;
    source.satisfaction[NeedType::SECURITY] = 88.0;
    source.preference[NeedType::WEALTH] = 1.5;
    source.preference[NeedType::POWER] = 0.75;
    source.preference[NeedType::SECURITY] = 1.25;
    source.martial = 88.0;
    source.relations[9] = -12.5;
    source.relations[2] = 4.0;
    source.kingdom_relations[1] = 8.0;
    source.kingdom_relations[5] = -3.5;
    source.life_events.push_back("born");
    source.life_events.push_back("crowned");
    source.father_id = 2;
    source.mother_id = 3;
    source.children_ids.push_back(4);
    source.children_ids.push_back(5);
    source.last_idle_turn = 17;
    source.adulthood_processed = true;
    source.settlement_id = 5;
    source.religion_type = ReligionType::MONOTHEIST;
    source.pref_raid = 37.5;
    source.mood = 13;
    source.traumas.push_back("目睹屠城");
    source.traumas.push_back("被国王背叛");
    source.values["honor"] = 0.0;
    source.values["vengeance"] = 1.0;
    source.values["survival"] = 0.75;

    MemorySnapshotWriter writer;
    PersonSerializer out(source);
    out.serialize_into(writer);

    Person restored;
    MemorySnapshotReader reader(writer.bytes());
    PersonSerializer in(restored);
    in.deserialize_from(reader);

    CHECK_EQ(restored.id, 7);
    CHECK(restored.name == "Aster");
    CHECK_EQ(restored.kingdom_id, 3);
    CHECK_EQ(restored.age, 41);
    CHECK(!restored.is_alive);
    CHECK_EQ(restored.birth_turn, 12);
    CHECK_EQ(restored.death_turn, 53);
    CHECK_EQ(restored.satisfaction.size(), static_cast<size_t>(3));
    CHECK_EQ(restored.preference.size(), static_cast<size_t>(3));
    CHECK(std::abs(restored.satisfaction.at(NeedType::WEALTH) - 71.5) < 1e-12);
    CHECK(std::abs(restored.satisfaction.at(NeedType::POWER) - 33.25) < 1e-12);
    CHECK(std::abs(restored.satisfaction.at(NeedType::SECURITY) - 88.0) < 1e-12);
    CHECK(std::abs(restored.preference.at(NeedType::WEALTH) - 1.5) < 1e-12);
    CHECK(std::abs(restored.preference.at(NeedType::POWER) - 0.75) < 1e-12);
    CHECK(std::abs(restored.preference.at(NeedType::SECURITY) - 1.25) < 1e-12);
    CHECK(std::abs(restored.martial - 88.0) < 1e-12);
    CHECK_EQ(restored.relations.size(), static_cast<size_t>(2));
    CHECK(std::abs(restored.relations[9] + 12.5) < 1e-12);
    CHECK(std::abs(restored.relations[2] - 4.0) < 1e-12);
    CHECK_EQ(restored.kingdom_relations.size(), static_cast<size_t>(2));
    CHECK(std::abs(restored.kingdom_relations[1] - 8.0) < 1e-12);
    CHECK(std::abs(restored.kingdom_relations[5] + 3.5) < 1e-12);
    CHECK_EQ(restored.life_events.size(), static_cast<size_t>(2));
    CHECK(restored.life_events[0] == "born");
    CHECK(restored.life_events[1] == "crowned");
    CHECK_EQ(restored.father_id, 2);
    CHECK_EQ(restored.mother_id, 3);
    CHECK_EQ(restored.children_ids.size(), static_cast<size_t>(2));
    CHECK_EQ(restored.children_ids[0], 4);
    CHECK_EQ(restored.children_ids[1], 5);
    CHECK_EQ(restored.last_idle_turn, 17);
    CHECK(restored.adulthood_processed);
    CHECK_EQ(restored.settlement_id, 5);
    CHECK_EQ(static_cast<int>(restored.religion_type),
             static_cast<int>(ReligionType::MONOTHEIST));
    CHECK(std::abs(restored.pref_raid - 37.5) < 1e-12);
    CHECK_EQ(restored.mood, 13);
    CHECK_EQ(restored.traumas.size(), static_cast<size_t>(2));
    CHECK(restored.traumas[0] == "目睹屠城");
    CHECK(restored.traumas[1] == "被国王背叛");
    CHECK(std::abs(restored.values.at("honor") - 0.0) < 1e-12);
    CHECK(std::abs(restored.values.at("vengeance") - 1.0) < 1e-12);
    CHECK(std::abs(restored.values.at("survival") - 0.75) < 1e-12);
    CHECK(reader.eof());
}

TEST_CASE(serialize_person_registry_roundtrip) {
    std::vector<Person> source(2);
    source[0].id = 0;
    source[0].name = "A";
    source[1].id = 1;
    source[1].name = "B";
    source[1].kingdom_id = 2;

    MemorySnapshotWriter writer;
    PersonRegistrySerializer out(source);
    out.serialize_into(writer);

    std::vector<Person> restored;
    MemorySnapshotReader reader(writer.bytes());
    PersonRegistrySerializer in(restored);
    in.deserialize_from(reader);

    CHECK_EQ(restored.size(), static_cast<size_t>(2));
    CHECK_EQ(restored[0].id, 0);
    CHECK(restored[0].name == "A");
    CHECK_EQ(restored[1].id, 1);
    CHECK(restored[1].name == "B");
    CHECK_EQ(restored[1].kingdom_id, 2);
    CHECK(reader.eof());
}

TEST_CASE(serialize_artifact_roundtrip) {
    Artifact source;
    source.id = 7;
    source.name = "旧王冠";
    source.type = "Crown";
    source.current_owner_id = 3;
    source.creator_id = 2;
    source.kingdom_id = 4;
    source.legitimacy_bonus = 20.0;
    source.blood_soaked = 9;
    source.is_destroyed = false;
    source.lore_events = {"第 20 年，由 威廉明娜 打造。",
                          "第 35 年，此剑沾染了敌将 汤姆 的鲜血。"};

    MemorySnapshotWriter writer;
    ArtifactSerializer out(source);
    CHECK_EQ(out.schema_version(), kSnapshotSchemaVersion);
    out.serialize_into(writer);

    Artifact restored;
    MemorySnapshotReader reader(writer.bytes());
    ArtifactSerializer in(restored);
    in.deserialize_from(reader);

    CHECK_EQ(restored.id, source.id);
    CHECK(restored.name == source.name);
    CHECK(restored.type == source.type);
    CHECK_EQ(restored.current_owner_id, source.current_owner_id);
    CHECK_EQ(restored.creator_id, source.creator_id);
    CHECK_EQ(restored.kingdom_id, source.kingdom_id);
    CHECK(std::abs(restored.legitimacy_bonus - source.legitimacy_bonus) < 1e-12);
    CHECK_EQ(restored.blood_soaked, source.blood_soaked);
    CHECK_EQ(restored.is_destroyed, source.is_destroyed);
    CHECK_EQ(restored.lore_events.size(), source.lore_events.size());
    for (size_t i = 0; i < source.lore_events.size(); ++i)
        CHECK(restored.lore_events[i] == source.lore_events[i]);
    CHECK(reader.eof());
}

TEST_CASE(serialize_artifact_registry_roundtrip) {
    std::vector<Artifact> source(2);
    source[0].id = 0;
    source[0].name = "旧王冠";
    source[0].type = "Crown";
    source[1].id = 1;
    source[1].name = "百战之剑";
    source[1].type = "Weapon";
    source[1].current_owner_id = 9;
    source[1].lore_events.push_back("第 50 年，王冠易主。");

    MemorySnapshotWriter writer;
    ArtifactRegistrySerializer out(source);
    out.serialize_into(writer);

    std::vector<Artifact> restored;
    MemorySnapshotReader reader(writer.bytes());
    ArtifactRegistrySerializer in(restored);
    in.deserialize_from(reader);

    CHECK_EQ(restored.size(), static_cast<size_t>(2));
    CHECK_EQ(restored[0].id, 0);
    CHECK(restored[0].name == "旧王冠");
    CHECK(restored[0].type == "Crown");
    CHECK_EQ(restored[1].current_owner_id, 9);
    CHECK_EQ(restored[1].lore_events.size(), static_cast<size_t>(1));
    CHECK(reader.eof());
}
