#include "test_framework.h"

#include <string>
#include <vector>

#include "ActionExecutor.h"
#include "ActionRegistry.h"
#include "ActionSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "PersonSystem.h"
#include "UtilityEvaluator.h"

namespace {

Kingdom make_kingdom(int id, const std::string& name) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = name;
    kingdom.alive = true;
    kingdom.politics.religion_type = ReligionType::PAGAN;
    kingdom.politics.stability = 60.0;
    kingdom.politics.legitimacy = 60.0;
    kingdom.economy.treasury = 200.0;
    kingdom.military.infantry = 100.0;
    return kingdom;
}

Settlement make_city(int id, const std::string& name, int population) {
    Settlement city(2, 2, population, true, name, 0.8, 0.5);
    city.id = id;
    city.garrison = 20.0;
    city.happiness = 50.0;
    city.local_treasury = 100.0;
    city.local_religions[ReligionType::PAGAN] = 1.0;
    return city;
}

int result_event_id(const ActionResult& result) {
    const auto found = result.context.find("event_id");
    return found == result.context.end() ? -1 : std::stoi(found->second);
}

const ActionDescriptor* person_action(ActionRegistry& registry,
                                      const std::string& id,
                                      ActionTargetScope target_scope) {
    return registry.find_action(id, ActionScope::PERSON, target_scope);
}

}  // namespace

TEST_CASE(cr2_registry_exposes_irrational_actions) {
    ActionRegistry registry;
    CHECK(registry.find_action("madness_rampage", ActionScope::PERSON) != nullptr);
    CHECK(registry.find_action("martyrdom", ActionScope::PERSON) != nullptr);
    CHECK(registry.find_action("desert_and_plunder", ActionScope::PERSON) != nullptr);
    CHECK(person_action(registry, "madness_rampage", ActionTargetScope::PERSON) != nullptr);
    CHECK(person_action(registry, "madness_rampage", ActionTargetScope::SETTLEMENT) != nullptr);
}

TEST_CASE(cr2_madness_rampage_has_highest_utility_for_broken_commoner) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);

    Kingdom kingdom = make_kingdom(0, "故国");
    Settlement city = make_city(10, "灰烬城", 1000);
    kingdom.territory.settlements.push_back(city);

    Person commoner;
    commoner.name = "绝望的平民代表";
    commoner.is_commoner = true;
    commoner.is_commoner_representative = true;
    commoner.kingdom_id = kingdom.id;
    commoner.settlement_id = city.id;
    commoner.mood = 5;
    commoner.pressure = 95.0;
    commoner.traumas.push_back("屠城");
    const int commoner_id = ctx.add_person(commoner);

    Person foreign_target;
    foreign_target.name = "邻国贵族";
    foreign_target.kingdom_id = 1;
    foreign_target.settlement_id = 99;
    foreign_target.martial = 40.0;
    const int foreign_id = ctx.add_person(foreign_target);

    Person& actor = *ctx.find_person(commoner_id);
    Person& target_person = *ctx.find_person(foreign_id);
    ActionRegistry registry;
    UtilityEvaluator evaluator;

    std::string best_id;
    double best_score = -1.0;
    for (const ActionDescriptor& action : registry.get_actions(ActionScope::PERSON)) {
        double score = 0.0;
        if (action.target_scope == ActionTargetScope::PERSON) {
            score = evaluator.evaluate(action, actor, target_person, &ctx);
        } else if (action.target_scope == ActionTargetScope::SETTLEMENT) {
            score = evaluator.evaluate(action, actor, city, &ctx);
        } else if (action.target_scope == ActionTargetScope::PERSON_OR_SETTLEMENT) {
            score = std::max(
                evaluator.evaluate(action, actor, target_person, &ctx),
                evaluator.evaluate(action, actor, city, &ctx));
        } else {
            score = evaluator.evaluate(action, actor, kingdom, &ctx);
        }
        CHECK(score >= 0.0);
        CHECK(score <= 100.0);
        if (score > best_score + 1e-9) {
            best_score = score;
            best_id = action.id;
        }
    }

    CHECK_EQ(best_id, std::string("madness_rampage"));
    CHECK(best_score >= 100.0);
}

TEST_CASE(cr2_action_system_selects_madness_rampage) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);

    Kingdom kingdom = make_kingdom(0, "故国");
    Settlement city = make_city(10, "灰烬城", 1000);
    kingdom.territory.settlements.push_back(city);

    Person commoner;
    commoner.name = "绝望的平民代表";
    commoner.is_commoner = true;
    commoner.is_commoner_representative = true;
    commoner.kingdom_id = kingdom.id;
    commoner.settlement_id = city.id;
    commoner.mood = 5;
    commoner.pressure = 95.0;
    const int commoner_id = ctx.add_person(commoner);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(kingdom);
    ActionSystem system;
    const bool executed = system.tick(ctx, kingdoms, 2, 55.0);

    CHECK(executed);
    const Person* actor = ctx.find_person(commoner_id);
    CHECK(actor != nullptr);
    if (actor != nullptr) CHECK(!actor->is_alive);
    CHECK(kingdoms[0].territory.settlements[0].population < 1000);
    CHECK_EQ(kingdoms[0].territory.settlements[0].local_treasury, 0.0);
}

TEST_CASE(cr2_madness_rampage_inherits_parent_and_destroys_city) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);

    Kingdom kingdom = make_kingdom(0, "故国");
    Settlement city = make_city(10, "灰烬城", 1000);
    kingdom.territory.settlements.push_back(city);

    Person commoner;
    commoner.name = "绝望的平民代表";
    commoner.is_commoner = true;
    commoner.is_commoner_representative = true;
    commoner.kingdom_id = kingdom.id;
    commoner.settlement_id = city.id;
    commoner.mood = 5;
    commoner.pressure = 95.0;
    const int commoner_id = ctx.add_person(commoner);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(kingdom);
    ActionRegistry registry;
    ActionExecutor executor;
    const ActionDescriptor* action = person_action(
        registry, "madness_rampage", ActionTargetScope::SETTLEMENT);
    CHECK(action != nullptr);

    EventRecord parent(1, "第 1 年", EventType::POLITICAL, kingdom.id, "父事件");
    const int parent_id = ctx.push_global_event(parent);
    ctx.current_causal_parent_event_id = parent_id;
    Settlement& city_ref = kingdoms[0].territory.settlements[0];
    Person& actor = *ctx.find_person(commoner_id);
    const int old_population = city_ref.population;
    const ActionResult result = executor.execute(
        *action, actor, city_ref, ctx, 2, &kingdoms);

    CHECK(result.executed);
    const int event_id = result_event_id(result);
    const EventRecord* event = ctx.find_event(event_id);
    CHECK(event != nullptr);
    if (event != nullptr) CHECK_EQ(event->parent_event_id, parent_id);
    CHECK(!actor.is_alive);
    CHECK(city_ref.population < old_population);
    CHECK_EQ(city_ref.local_treasury, 0.0);
}

TEST_CASE(cr2_martyrdom_inherits_parent_and_queues_rebellion) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);

    Kingdom kingdom = make_kingdom(0, "故国");
    Settlement city = make_city(10, "灰烬城", 1000);
    kingdom.territory.settlements.push_back(city);

    Person martyr;
    martyr.name = "殉道者";
    martyr.kingdom_id = kingdom.id;
    martyr.settlement_id = city.id;
    martyr.religion_type = ReligionType::MONOTHEIST;
    martyr.mood = 20;
    martyr.pressure = 85.0;
    martyr.traumas.push_back("宗教迫害");
    martyr.values["faith"] = 1.0;
    const int martyr_id = ctx.add_person(martyr);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(kingdom);
    ActionRegistry registry;
    ActionExecutor executor;
    const ActionDescriptor* action = person_action(
        registry, "martyrdom", ActionTargetScope::KINGDOM);
    CHECK(action != nullptr);

    EventRecord parent(1, "第 1 年", EventType::POLITICAL, kingdom.id, "父事件");
    const int parent_id = ctx.push_global_event(parent);
    ctx.current_causal_parent_event_id = parent_id;
    Person& actor = *ctx.find_person(martyr_id);
    Kingdom& target = kingdoms[0];
    const double old_stability = target.politics.stability;
    const ActionResult result = executor.execute(
        *action, actor, target, ctx, 2, &kingdoms);

    CHECK(result.executed);
    const int event_id = result_event_id(result);
    const EventRecord* event = ctx.find_event(event_id);
    CHECK(event != nullptr);
    if (event != nullptr) CHECK_EQ(event->parent_event_id, parent_id);
    CHECK(!actor.is_alive);
    CHECK(target.politics.has_heresy);
    CHECK(target.politics.stability < old_stability);
    CHECK(!ctx.eventQueue.empty());
    if (!ctx.eventQueue.empty()) {
        CHECK_EQ(ctx.eventQueue.front().parent_event_id, event_id);
    }
}

TEST_CASE(cr2_desert_and_plunder_inherits_parent_and_ruins_city) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);

    Kingdom kingdom = make_kingdom(0, "故国");
    Settlement city = make_city(10, "边城", 1000);
    kingdom.territory.settlements.push_back(city);
    kingdom.military.unpaid_turns = 4;

    Person commander;
    commander.name = "欠饷将领";
    commander.kingdom_id = kingdom.id;
    commander.settlement_id = city.id;
    commander.led_troops = 30.0;
    commander.loyalty = 5.0;
    const int commander_id = ctx.add_person(commander);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(kingdom);
    ActionRegistry registry;
    ActionExecutor executor;
    const ActionDescriptor* action = person_action(
        registry, "desert_and_plunder", ActionTargetScope::KINGDOM);
    CHECK(action != nullptr);

    EventRecord parent(1, "第 1 年", EventType::POLITICAL, kingdom.id, "父事件");
    const int parent_id = ctx.push_global_event(parent);
    ctx.current_causal_parent_event_id = parent_id;
    Person& actor = *ctx.find_person(commander_id);
    Kingdom& target = kingdoms[0];
    const ActionResult result = executor.execute(
        *action, actor, target, ctx, 2, &kingdoms);

    CHECK(result.executed);
    const int event_id = result_event_id(result);
    const EventRecord* event = ctx.find_event(event_id);
    CHECK(event != nullptr);
    if (event != nullptr) CHECK_EQ(event->parent_event_id, parent_id);
    CHECK_EQ(actor.kingdom_id, -1);
    CHECK_EQ(target.territory.settlements[0].local_treasury, 0.0);
    CHECK(target.territory.settlements[0].garrison < 20.0);
}
