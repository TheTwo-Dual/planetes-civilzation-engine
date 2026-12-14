#include "test_framework.h"

#include <cmath>
#include <string>
#include <vector>

#include "ActionExecutor.h"
#include "ActionRegistry.h"
#include "ActionSystem.h"
#include "CultureWeight.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "Types.h"
#include "UtilityEvaluator.h"

namespace {

Kingdom make_ma3_kingdom(int id, const std::string& name) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = name;
    kingdom.alive = true;
    kingdom.military.infantry = 100.0;
    kingdom.politics.stability = 60.0;
    kingdom.politics.legitimacy = 30.0;
    kingdom.economy.treasury = 1000.0;
    return kingdom;
}

Settlement make_ma3_city(int id, const std::string& name, int population,
                         bool capital, int x, int y) {
    Settlement city(x, y, population, capital, name, 0.8, 0.5);
    city.id = id;
    city.garrison = 10.0;
    city.happiness = 50.0;
    city.local_treasury = 100.0;
    return city;
}

const ActionDescriptor& action_of(ActionRegistry& registry, const std::string& id) {
    const ActionDescriptor* action = registry.find_action(id);
    static ActionDescriptor fallback;
    return action == nullptr ? fallback : *action;
}

int event_id_of(const ActionResult& result) {
    return std::stoi(result.context.at("event_id"));
}

bool has_event_text(const GameContext& ctx, const std::string& text) {
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find(text) != std::string::npos) return true;
    }
    return false;
}

}  // namespace

TEST_CASE(ma3_registry_exposes_cross_layer_actions) {
    ActionRegistry registry;
    CHECK(registry.find_action("secede") != nullptr);
    CHECK(registry.find_action("riot") != nullptr);
    CHECK(registry.find_action("usurp") != nullptr);
    CHECK(registry.find_action("flee") != nullptr);
    CHECK(registry.find_action("aid") != nullptr);
    CHECK_EQ(registry.get_actions(ActionScope::SETTLEMENT).size(), static_cast<size_t>(2));
    CHECK_EQ(registry.get_actions(ActionScope::PERSON).size(), static_cast<size_t>(10));
}

TEST_CASE(ma3_utility_uses_heresy_pressure_troops_and_treasury) {
    GameContext ctx;
    ctx.init_maps(8, 8);
    Kingdom kingdom = make_ma3_kingdom(0, "测试国");
    Settlement capital = make_ma3_city(0, "首都", 1000, true, 2, 2);
    Settlement frontier = make_ma3_city(1, "边疆", 2000, false, 5, 5);
    frontier.local_religions[ReligionType::PAGAN] = 0.1;
    frontier.local_religions[ReligionType::POLYTHEIST] = 0.9;
    kingdom.territory.settlements = {capital, frontier};
    kingdom.politics.religion_type = ReligionType::PAGAN;
    kingdom.culture.values.fill(0.5);
    frontier.local_culture.fill(0.9);

    Person resident;
    resident.name = "边疆居民";
    resident.kingdom_id = 0;
    resident.settlement_id = frontier.id;
    resident.pressure = 90.0;
    ctx.add_person(resident);

    ActionRegistry registry;
    UtilityEvaluator evaluator;
    const double secede = evaluator.evaluate(
        action_of(registry, "secede"), frontier, kingdom, &ctx);
    CHECK(secede >= 60.0);

    Person actor;
    actor.name = "野心将领";
    actor.kingdom_id = 0;
    actor.pressure = 90.0;
    actor.led_troops = 20.0;
    actor.martial = 80.0;
    Person ruler;
    ruler.name = "旧王";
    ruler.kingdom_id = 0;
    ruler.martial = 20.0;
    const int ruler_id = ctx.add_person(ruler);
    kingdom.ruler.person_id = ruler_id;
    const double usurp = evaluator.evaluate(
        action_of(registry, "usurp"), actor, kingdom, &ctx);
    CHECK(usurp >= 60.0);

    const double aid = evaluator.evaluate(
        action_of(registry, "aid"), kingdom, frontier, &ctx);
    CHECK(aid >= 60.0);
}

TEST_CASE(ma3_secede_moves_city_and_creates_causal_foundation) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(16, 16);
    ctx.resize_matrices(1);

    std::vector<Kingdom> kingdoms;
    Kingdom parent = make_ma3_kingdom(0, "母国");
    Settlement capital = make_ma3_city(0, "母国都城", 1000, true, 2, 2);
    Settlement frontier = make_ma3_city(1, "独立城", 2000, false, 5, 5);
    frontier.local_religions[ReligionType::PAGAN] = 0.1;
    frontier.local_religions[ReligionType::POLYTHEIST] = 0.9;
    parent.territory.settlements = {capital, frontier};
    parent.territory.tiles.insert(2 * WORLD_WIDTH + 2);
    parent.territory.tiles.insert(5 * WORLD_WIDTH + 5);
    ctx.ownerMap[2][2] = 0;
    ctx.ownerMap[5][5] = 0;
    kingdoms.push_back(parent);

    ActionRegistry registry;
    ActionExecutor executor;
    ActionResult result = executor.execute(
        action_of(registry, "secede"), kingdoms[0].territory.settlements[1],
        kingdoms[0], ctx, 50, &kingdoms);
    CHECK(result.executed);
    CHECK_EQ(kingdoms.size(), static_cast<size_t>(2));
    CHECK_EQ(kingdoms[0].territory.settlements.size(), static_cast<size_t>(1));
    CHECK_EQ(kingdoms[1].territory.settlements.size(), static_cast<size_t>(1));
    CHECK(kingdoms[1].territory.settlements[0].is_capital);
    CHECK_EQ(kingdoms[1].territory.settlements[0].name, std::string("独立城"));
    CHECK_EQ(ctx.ownerMap[5][5], 1);
    CHECK_EQ(ctx.warMatrix[0][1], 1);
    CHECK(has_event_text(ctx, "【城市独立】"));

    const int action_event_id = event_id_of(result);
    const EventRecord* action_event = ctx.find_event(action_event_id);
    CHECK(action_event != nullptr && action_event->parent_event_id >= 0);
    bool child_has_parent = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.parent_event_id == action_event_id) child_has_parent = true;
    }
    CHECK(child_has_parent);
}

TEST_CASE(ma3_riot_damages_local_economy) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);
    std::vector<Kingdom> kingdoms;
    Kingdom kingdom = make_ma3_kingdom(0, "动荡国");
    Settlement city = make_ma3_city(1, "暴动城", 1000, true, 2, 2);
    kingdom.territory.settlements.push_back(city);
    kingdoms.push_back(kingdom);

    ActionRegistry registry;
    ActionExecutor executor;
    const double before = kingdoms[0].territory.settlements[0].local_treasury;
    ActionResult result = executor.execute(
        action_of(registry, "riot"), kingdoms[0].territory.settlements[0],
        kingdoms[0].territory.settlements[0], ctx, 10, &kingdoms);
    CHECK(result.executed);
    CHECK(kingdoms[0].territory.settlements[0].local_treasury < before);
    CHECK(has_event_text(ctx, "【暴动】"));
    CHECK(ctx.find_event(event_id_of(result))->parent_event_id >= 0);
}

TEST_CASE(ma3_usurp_replaces_ruler_and_kills_old_one) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(1);
    std::vector<Kingdom> kingdoms;
    Kingdom kingdom = make_ma3_kingdom(0, "政变国");

    Person old_ruler;
    old_ruler.name = "旧王";
    old_ruler.kingdom_id = 0;
    old_ruler.martial = 20.0;
    const int old_id = ctx.add_person(old_ruler);
    kingdom.ruler.person_id = old_id;
    kingdom.ruler.name = old_ruler.name;
    Person actor;
    actor.name = "篡位者";
    actor.kingdom_id = 0;
    actor.martial = 80.0;
    const int actor_id = ctx.add_person(actor);
    kingdoms.push_back(kingdom);

    ActionRegistry registry;
    ActionExecutor executor;
    ActionResult result = executor.execute(
        action_of(registry, "usurp"), *ctx.find_person(actor_id),
        kingdoms[0], ctx, 20, &kingdoms);
    CHECK(result.executed);
    CHECK_EQ(kingdoms[0].ruler.person_id, actor_id);
    CHECK(!ctx.find_person(old_id)->is_alive);
    CHECK(has_event_text(ctx, "【篡位】"));
    CHECK(ctx.find_event(event_id_of(result))->parent_event_id >= 0);
}

TEST_CASE(ma3_flee_moves_scholar_and_knowledge) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    std::vector<Kingdom> kingdoms;
    Kingdom source = make_ma3_kingdom(0, "战乱国");
    source.tech.level = 2.0;
    Kingdom target = make_ma3_kingdom(1, "邻国");
    Settlement source_city = make_ma3_city(0, "故城", 1000, true, 2, 2);
    Settlement target_city = make_ma3_city(1, "新城", 1000, true, 3, 2);
    source.territory.settlements.push_back(source_city);
    target.territory.settlements.push_back(target_city);
    kingdoms.push_back(source);
    kingdoms.push_back(target);

    Person scholar;
    scholar.name = "流亡学者";
    scholar.kingdom_id = 0;
    scholar.settlement_id = 0;
    scholar.is_scholar = true;
    scholar.research_skill = 80.0;
    scholar.pressure = 80.0;
    const int scholar_id = ctx.add_person(scholar);

    ActionRegistry registry;
    ActionExecutor executor;
    ActionResult result = executor.execute(
        action_of(registry, "flee"), *ctx.find_person(scholar_id),
        kingdoms[1], ctx, 30, &kingdoms);
    CHECK(result.executed);
    CHECK_EQ(ctx.find_person(scholar_id)->kingdom_id, 1);
    CHECK(kingdoms[0].tech.level < 2.0);
    CHECK(kingdoms[1].tech.level > 1.0);
    CHECK(has_event_text(ctx, "【叛逃】"));
    CHECK(ctx.find_event(event_id_of(result))->parent_event_id >= 0);
}

TEST_CASE(ma3_aid_spends_treasury_and_lowers_pressure) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);
    Kingdom kingdom = make_ma3_kingdom(0, "富国");
    Settlement city = make_ma3_city(1, "灾城", 1000, true, 2, 2);
    kingdom.territory.settlements.push_back(city);
    Person resident;
    resident.name = "灾民";
    resident.kingdom_id = 0;
    resident.settlement_id = 1;
    resident.pressure = 80.0;
    const int resident_id = ctx.add_person(resident);

    ActionRegistry registry;
    ActionExecutor executor;
    const double before_gold = kingdom.economy.treasury;
    ActionResult result = executor.execute(
        action_of(registry, "aid"), kingdom,
        kingdom.territory.settlements[0], ctx, 40);
    CHECK(result.executed);
    CHECK(kingdom.economy.treasury < before_gold);
    CHECK(ctx.find_person(resident_id)->pressure < 80.0);
    CHECK(has_event_text(ctx, "【赈灾】"));
    CHECK(ctx.find_event(event_id_of(result))->parent_event_id >= 0);
}
