#include "test_framework.h"

#include <string>

#include "GameContext.h"
#include "Kingdom.h"
#include "NameGenerator.h"
#include "NarrativeSystem.h"
#include "NetworkSystem.h"
#include "PersonSystem.h"
#include "Types.h"
#include "WorldData.h"

TEST_CASE(toponymy_loads_fallback_when_file_missing) {
    NameGenerator::load("toponymy_file_that_does_not_exist.txt");
    CHECK(!NameGenerator::generate_geo_name(true, "要塞").empty());
    CHECK(NameGenerator::generate_epic_event_name("甲", "乙城", "war").find('_') !=
          std::string::npos);
    NameGenerator::load("data/toponymy.txt");
}

TEST_CASE(toponymy_geo_name_uses_class_and_terrain) {
    NameGenerator::load("data/toponymy.txt");
    const std::string commoner = NameGenerator::generate_geo_name(true, "要塞");
    const std::string noble = NameGenerator::generate_geo_name(false, "河谷");
    CHECK(commoner.find("要塞") != std::string::npos);
    CHECK(noble.find("河谷") != std::string::npos);
    CHECK(commoner != noble);
}

TEST_CASE(toponymy_epic_event_names_are_unique) {
    NameGenerator::load("data/toponymy.txt");
    const std::string first =
        NameGenerator::generate_epic_event_name("铁锤若望", "黑沼要塞", "war");
    const std::string second =
        NameGenerator::generate_epic_event_name("铁锤若望", "黑沼要塞", "war");
    CHECK(first != second);
    CHECK(first.find("黑沼要塞") != std::string::npos);
}

TEST_CASE(toponymy_settlement_name_uses_namer_class) {
    GameContext ctx;
    ctx.init_maps(10, 10);
    WorldData world(10, 10);
    world.set(LAYER_TERRAIN, 5, 5, static_cast<double>(TerrainClass::LOW_PLAIN));

    Kingdom kingdom;
    kingdom.id = 0;
    Person ruler;
    ruler.id = 0;
    ruler.name = "平民将领";
    ruler.is_commoner = true;
    ruler.kingdom_id = 0;
    ctx.add_person(ruler);
    kingdom.ruler.person_id = 0;

    const std::string name =
        generate_npc_settlement_name(ctx, kingdom, world, 5, 5, false);
    CHECK(name.find("平原") != std::string::npos);
}

TEST_CASE(epic_memory_ids_are_unique_and_referenced_by_narrative) {
    NameGenerator::load("data/toponymy.txt");
    NarrativeTranslator::load_narrative_file("data/narrative.txt");

    GameContext ctx;
    EventRecord first;
    first.name = "黑沼要塞大屠杀";
    ctx.register_global_event(first);
    ctx.globalEventLog.push_back(first);
    EventRecord second;
    second.name = "黑沼要塞黑色瘟疫";
    ctx.register_global_event(second);
    ctx.globalEventLog.push_back(second);

    CHECK(first.id >= 0);
    CHECK(second.id > first.id);
    CHECK(ctx.find_event(first.id) != nullptr);
    CHECK(ctx.find_event(first.id)->name == "黑沼要塞大屠杀");

    Person person;
    person.id = 0;
    person.name = "幸存者";
    person.memory_event_ids.push_back(first.id);
    const std::string text = PersonSystem::memory_narrative(ctx, person, "rebellion");
    CHECK(text.find("黑沼要塞大屠杀") != std::string::npos);
}

TEST_CASE(shared_epic_memory_reduces_network_distance) {
    GameContext ctx;
    Person a;
    a.id = 0;
    a.kingdom_id = 0;
    a.settlement_id = 0;
    Person b;
    b.id = 1;
    b.kingdom_id = 0;
    b.settlement_id = 0;
    ctx.add_person(a);
    ctx.add_person(b);
    const double before = NetworkSystem::total_distance(ctx, 0, 1);

    Person* pa = ctx.find_person(0);
    Person* pb = ctx.find_person(1);
    pa->memory_event_ids.push_back(7);
    pb->memory_event_ids.push_back(7);
    const double after = NetworkSystem::total_distance(ctx, 0, 1);
    CHECK(after < before);
    CHECK(after >= 0.5);
}
