#include "test_framework.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>

#include "Constants.h"
#include "DataRegistry.h"
#include "EventLoader.h"
#include "EventSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PersonDecisionSystem.h"
#include "NarrativeSystem.h"

namespace {

Kingdom make_story_kingdom() {
    Kingdom k;
    k.id = 0;
    k.name = "测试王国";
    k.alive = true;
    k.economy.gold = 1000.0;
    k.politics.stability = 90.0;
    k.population.sanitation = 30.0;
    Settlement s(0, 0, 100, true, "王都", 1.0, 1.0);
    s.population = 100;
    k.territory.settlements.push_back(s);
    return k;
}

const EventTemplate* find_story_event(const std::string& id) {
    for (const EventTemplate& ev : globalEventTemplates) {
        if (ev.is_story && ev.script_id == id) return &ev;
    }
    return nullptr;
}

void write_events_file(const char* path, const std::string& body) {
    std::ofstream out(path);
    out << body;
}

void remove_events_file(const char* path) {
    std::remove(path);
}

}  // namespace

TEST_CASE(story_events_load_conditions_effects_and_narrative) {
    const char* path = "story_events_test.txt";
    write_events_file(path,
        "# test file\n"
        "[event]\n"
        "id=test_plague\n"
        "type=disaster\n"
        "min_turn=0\n"
        "cooldown=20\n"
        "condition_population_gt=10\n"
        "condition_sanitation_lt=40\n"
        "effect_population_pct=-0.5\n"
        "effect_pressure_bonus=7.0\n"
        "narrative=瘟疫袭击了 {kingdom}。\n");

    CHECK(load_story_events_file(path));
    const EventTemplate* ev = find_story_event("test_plague");
    CHECK(ev != nullptr);
    if (ev != nullptr) {
        CHECK(ev->is_story);
        CHECK(ev->type == EventType::DISASTER);
        CHECK_EQ(ev->min_turn, 0);
        CHECK_EQ(ev->cooldown, 20);
        CHECK_EQ(ev->story_conditions.size(), static_cast<size_t>(2));
        CHECK_EQ(ev->story_effects.size(), static_cast<size_t>(2));
        CHECK(ev->narrative.find("{kingdom}") != std::string::npos);
    }

    remove_events_file(path);
    clear_story_events();
}

TEST_CASE(story_event_applies_population_and_pressure_with_kingdom_name) {
    const char* path = "story_events_apply_test.txt";
    write_events_file(path,
        "[event]\n"
        "id=test_plague\n"
        "min_turn=0\n"
        "cooldown=20\n"
        "condition_population_gt=10\n"
        "condition_sanitation_lt=40\n"
        "effect_population_pct=-0.5\n"
        "effect_pressure_bonus=7.0\n"
        "narrative=瘟疫袭击了 {kingdom}。\n");

    GameContext ctx;
    Kingdom k = make_story_kingdom();
    Person p;
    p.name = "臣民";
    p.kingdom_id = k.id;
    ctx.add_person(p);

    CHECK(load_story_events_file(path));
    process_story_events(ctx, k, 10);

    CHECK_EQ(k.total_population(), 50);
    CHECK(std::abs(ctx.persons[0].pressure - 7.0) < 1e-9);
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(1));
    if (!ctx.globalEventLog.empty()) {
        const std::string& desc = ctx.globalEventLog.back().description;
        CHECK(desc.find("测试王国") != std::string::npos);
        CHECK(desc.find("{kingdom}") == std::string::npos);
    }

    remove_events_file(path);
    clear_story_events();
}

TEST_CASE(story_event_cooldown_blocks_early_retrigger) {
    const char* path = "story_events_cooldown_test.txt";
    write_events_file(path,
        "[event]\n"
        "id=test_cooldown\n"
        "min_turn=0\n"
        "cooldown=20\n"
        "condition_population_gt=10\n"
        "effect_population_pct=-0.2\n"
        "narrative={kingdom} 遭遇了灾祸。\n");

    GameContext ctx;
    Kingdom k = make_story_kingdom();
    CHECK(load_story_events_file(path));

    process_story_events(ctx, k, 10);
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(1));
    process_story_events(ctx, k, 20);
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(1));
    process_story_events(ctx, k, 30);
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(2));

    remove_events_file(path);
    clear_story_events();
}

TEST_CASE(story_golden_age_boosts_research_and_wealthy_people) {
    const char* path = "story_events_golden_test.txt";
    write_events_file(path,
        "[event]\n"
        "id=test_golden_age\n"
        "min_turn=0\n"
        "condition_gold_gt=500\n"
        "condition_stability_gt=80\n"
        "effect_research_pct=0.5\n"
        "effect_sat_wealth_bonus=8.0\n"
        "narrative={kingdom} 迎来黄金时代。\n");

    GameContext ctx;
    Kingdom k = make_story_kingdom();
    Person wealthy;
    wealthy.name = "富商";
    wealthy.kingdom_id = k.id;
    wealthy.preference[NeedType::WEALTH] = 2.0;
    wealthy.satisfaction[NeedType::WEALTH] = 50.0;
    ctx.add_person(wealthy);
    Person modest;
    modest.name = "平民";
    modest.kingdom_id = k.id;
    modest.preference[NeedType::WEALTH] = 1.0;
    modest.satisfaction[NeedType::WEALTH] = 50.0;
    ctx.add_person(modest);

    CHECK(load_story_events_file(path));
    process_story_events(ctx, k, 0);

    CHECK(std::abs(k.story_research_mod - 0.5) < 1e-9);
    CHECK(std::abs(k.mods.research_mod - 1.5) < 1e-9);
    CHECK(std::abs(ctx.persons[0].satisfaction[NeedType::WEALTH] - 58.0) < 1e-9);
    CHECK(std::abs(ctx.persons[1].satisfaction[NeedType::WEALTH] - 50.0) < 1e-9);

    remove_events_file(path);
    clear_story_events();
}

TEST_CASE(story_events_missing_or_malformed_file_does_not_crash) {
    CHECK(!load_story_events_file("story_events_missing.txt"));

    GameContext ctx;
    Kingdom k = make_story_kingdom();
    process_story_events(ctx, k, 0);
    CHECK(ctx.globalEventLog.empty());

    const char* path = "story_events_broken_test.txt";
    write_events_file(path,
        "[event]\n"
        "id=broken\n"
        "condition_nonsense_gt=1\n"
        "effect_nonsense=2\n"
        "narrative=坏掉的事件。\n");
    CHECK(load_story_events_file(path));
    CHECK(find_story_event("broken") == nullptr);
    process_story_events(ctx, k, 0);
    CHECK(ctx.globalEventLog.empty());

    remove_events_file(path);
    clear_story_events();
}

TEST_CASE(story_events_default_file_contains_black_death_and_golden_age) {
    CHECK(load_story_events_default());
    const EventTemplate* black = find_story_event("black_death");
    const EventTemplate* golden = find_story_event("golden_age");
    CHECK(black != nullptr);
    CHECK(golden != nullptr);
    if (black != nullptr) CHECK_EQ(black->narrative_key, std::string("tpl.disaster"));
    if (golden != nullptr) CHECK_EQ(golden->narrative_key, std::string("grammar.disaster.golden"));
    clear_story_events();
}

TEST_CASE(story_black_death_uses_epic_disaster_lore) {
    const char* path = "story_events_black_death_test.txt";
    write_events_file(path,
        "[event]\n"
        "id=black_death\n"
        "type=disaster\n"
        "min_turn=0\n"
        "cooldown=20\n"
        "condition_population_gt=10\n"
        "effect_population_pct=-0.2\n"
        "narrative_key=tpl.disaster\n");

    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    CHECK(load_story_events_file(path));
    GameContext ctx;
    Kingdom k = make_story_kingdom();
    process_story_events(ctx, k, 10);
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(1));
    if (!ctx.globalEventLog.empty()) {
        const std::string& desc = ctx.globalEventLog.back().description;
        CHECK(desc.find("【黑死病】") == 0);
        CHECK(desc.find("测试王国") != std::string::npos ||
              desc.find("王都") != std::string::npos);
        CHECK(desc.find('{') == std::string::npos);
        CHECK(desc.find("old plague text") == std::string::npos);
    }

    remove_events_file(path);
    clear_story_events();
}

TEST_CASE(story_narrative_key_loads_and_resolves_grammar) {
    const char* path = "story_events_narrative_key_test.txt";
    write_events_file(path,
        "[event]\n"
        "id=test_lore_key\n"
        "type=disaster\n"
        "min_turn=0\n"
        "cooldown=20\n"
        "condition_population_gt=10\n"
        "effect_population_pct=-0.1\n"
        "narrative_key=tpl.disaster\n");

    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    CHECK(load_story_events_file(path));
    const EventTemplate* ev = find_story_event("test_lore_key");
    CHECK(ev != nullptr);
    if (ev != nullptr) {
        CHECK_EQ(ev->narrative_key, std::string("tpl.disaster"));
        CHECK(ev->narrative.empty());
    }
    GameContext ctx;
    Kingdom k = make_story_kingdom();
    process_story_events(ctx, k, 10);
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(1));
    if (!ctx.globalEventLog.empty()) {
        const std::string& desc = ctx.globalEventLog.back().description;
        CHECK(desc.find("测试王国") != std::string::npos ||
              desc.find("王都") != std::string::npos);
        CHECK(desc.find('{') == std::string::npos);
    }

    remove_events_file(path);
    clear_story_events();
}

TEST_CASE(story_person_pressure_condition_triggers_on_micro_state) {
    const char* path = "story_events_person_pressure_test.txt";
    write_events_file(path,
        "[event]\n"
        "id=test_pressure\n"
        "type=political\n"
        "min_turn=0\n"
        "cooldown=20\n"
        "condition_person_pressure_gt=80\n"
        "effect_stability=-1.0\n"
        "narrative_key=grammar.disaster.golden\n");

    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    CHECK(load_story_events_file(path));
    GameContext ctx;
    Kingdom k = make_story_kingdom();
    Person calm;
    calm.name = "平静者";
    calm.kingdom_id = k.id;
    calm.pressure = 10.0;
    ctx.add_person(calm);
    process_story_events(ctx, k, 10);
    CHECK(ctx.globalEventLog.empty());

    ctx.persons[0].pressure = 90.0;
    process_story_events(ctx, k, 20);
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(1));
    if (!ctx.globalEventLog.empty()) {
        CHECK(ctx.globalEventLog.back().description.find('{') == std::string::npos);
    }

    remove_events_file(path);
    clear_story_events();
}
