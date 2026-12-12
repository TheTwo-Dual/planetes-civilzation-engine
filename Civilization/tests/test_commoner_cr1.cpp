#include "test_framework.h"

#include <cmath>
#include <string>
#include <vector>

#include "ActionExecutor.h"
#include "ActionRegistry.h"
#include "ActionSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "PersonSystem.h"
#include "Types.h"
#include "UtilityEvaluator.h"

namespace {

Kingdom make_cr1_kingdom(int id, const std::string& name) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = name;
    kingdom.alive = true;
    kingdom.politics.stability = 60.0;
    kingdom.politics.legitimacy = 50.0;
    kingdom.politics.religion_type = ReligionType::PAGAN;
    kingdom.economy.treasury = 1000.0;
    return kingdom;
}

Settlement make_cr1_city(int id, const std::string& name, int population,
                         bool capital) {
    Settlement city(10 + id, 10 + id, population, capital, name, 0.8, 0.5);
    city.id = id;
    city.happiness = 60.0;
    city.garrison = 0.0;
    city.local_treasury = 100.0;
    return city;
}

Person make_representative(int kingdom_id, int city_id) {
    Person person;
    person.name = "代表";
    person.is_commoner = true;
    person.is_commoner_representative = true;
    person.occupation = "铁匠";
    person.family_size = 20;
    person.kingdom_id = kingdom_id;
    person.settlement_id = city_id;
    person.is_alive = true;
    return person;
}

bool has_event_text(const GameContext& ctx, const std::string& text) {
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find(text) != std::string::npos) return true;
    }
    return false;
}

bool has_issue(const Settlement& city, const std::string& text) {
    for (const std::string& issue : city.local_issues) {
        if (issue.find(text) != std::string::npos) return true;
    }
    return false;
}

}  // namespace

TEST_CASE(cr1_promotes_at_most_two_representatives_and_deducts_family_population) {
    GameContext ctx;
    ctx.global_rng.seed(20261206);
    Kingdom kingdom = make_cr1_kingdom(1, "测试王国");
    kingdom.territory.settlements.push_back(make_cr1_city(1, "大城", 1000, true));

    PersonSystem::promote_commoners(ctx, kingdom, 10, true);
    CHECK_EQ(ctx.persons.size(), static_cast<size_t>(2));
    CHECK_EQ(kingdom.territory.settlements[0].population, 960);
    for (const Person& person : ctx.persons) {
        CHECK(person.is_commoner);
        CHECK(person.is_commoner_representative);
        CHECK_EQ(person.family_size, 20);
        CHECK_EQ(person.settlement_id, 1);
        CHECK(!person.occupation.empty());
    }

    PersonSystem::promote_commoners(ctx, kingdom, 11, true);
    CHECK_EQ(ctx.persons.size(), static_cast<size_t>(2));
    CHECK_EQ(kingdom.territory.settlements[0].population, 960);
}

TEST_CASE(cr1_does_not_promote_at_or_below_500_without_urban_fallback) {
    GameContext ctx;
    ctx.global_rng.seed(7);
    Kingdom kingdom = make_cr1_kingdom(1, "小国");
    kingdom.territory.settlements.push_back(make_cr1_city(1, "小城", 500, true));

    PersonSystem::promote_commoners(ctx, kingdom, 10, true);
    CHECK_EQ(ctx.persons.size(), static_cast<size_t>(0));
    CHECK_EQ(kingdom.territory.settlements[0].population, 500);

    kingdom.territory.settlements[0].population = 501;
    PersonSystem::promote_commoners(ctx, kingdom, 11, true);
    CHECK_EQ(ctx.persons.size(), static_cast<size_t>(1));
    CHECK_EQ(kingdom.territory.settlements[0].population, 481);
}

TEST_CASE(cr1_trade_war_interruption_adds_commoner_pressure_and_local_issue) {
    GameContext ctx;
    ctx.global_rng.seed(99);
    Kingdom kingdom = make_cr1_kingdom(1, "贸易国");
    kingdom.territory.settlements.push_back(make_cr1_city(1, "商都", 1000, true));
    PersonSystem::promote_commoners(ctx, kingdom, 10, true);
    CHECK_EQ(ctx.persons.size(), static_cast<size_t>(2));

    Person* representative = &ctx.persons[0];
    representative->pressure = 0.0;
    TradeLane lane;
    lane.from_id = 1;
    lane.to_id = 2;
    lane.status = RouteStatus::Interrupted;
    lane.reason = InterruptReason::War;
    ctx.trade.routes.push_back(lane);

    PersonSystem::update_commoner_pressure(ctx, kingdom, 10);
    CHECK(representative->pressure > 0.0);
    CHECK(has_issue(kingdom.territory.settlements[0], "商路断绝"));
    CHECK(has_issue(kingdom.territory.settlements[0], "物价飞涨"));
}

TEST_CASE(cr1_riot_utility_requires_pressure_and_low_happiness) {
    UtilityEvaluator evaluator;
    ActionRegistry registry;
    const ActionDescriptor* riot = registry.find_action("riot", ActionScope::PERSON);
    CHECK(riot != nullptr);

    Person representative = make_representative(1, 1);
    representative.pressure = 90.0;
    Settlement city = make_cr1_city(1, "怒城", 1000, true);
    city.happiness = 20.0;
    const double high = evaluator.evaluate(*riot, representative, city, nullptr);
    CHECK(high >= 60.0);

    city.happiness = 40.0;
    CHECK_EQ(evaluator.evaluate(*riot, representative, city, nullptr), 0.0);

    city.happiness = 20.0;
    representative.pressure = 60.0;
    CHECK_EQ(evaluator.evaluate(*riot, representative, city, nullptr), 0.0);
}

TEST_CASE(cr1_successful_riot_writes_world_history_and_failed_riot_does_not) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    ActionExecutor executor;
    ActionRegistry registry;
    const ActionDescriptor* riot = registry.find_action("riot", ActionScope::PERSON);
    CHECK(riot != nullptr);

    GameContext ctx;
    Kingdom kingdom = make_cr1_kingdom(1, "怒国");
    Settlement city = make_cr1_city(1, "怒城", 1000, true);
    city.happiness = 20.0;
    kingdom.territory.settlements.push_back(city);
    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(kingdom);

    Person representative = make_representative(1, 1);
    representative.pressure = 95.0;
    representative.martial = 50.0;
    const int person_id = ctx.add_person(representative);
    Person* actor = ctx.find_person(person_id);
    Settlement& mutable_city = kingdoms[0].territory.settlements[0];

    ActionResult success = executor.execute(*riot, *actor, mutable_city, ctx, 20, &kingdoms);
    CHECK(success.executed);
    CHECK_EQ(success.context.at("riot_success"), "1");
    CHECK(has_event_text(ctx, "【暴动】"));
    CHECK(has_issue(mutable_city, "平民暴动"));

    GameContext failed_ctx;
    Kingdom failed_kingdom = make_cr1_kingdom(2, "稳国");
    Settlement failed_city = make_cr1_city(2, "稳城", 1000, true);
    failed_city.happiness = 20.0;
    failed_city.garrison = 200.0;
    failed_kingdom.territory.settlements.push_back(failed_city);
    std::vector<Kingdom> failed_kingdoms;
    failed_kingdoms.push_back(failed_kingdom);
    Person failed_rep = make_representative(2, 2);
    failed_rep.pressure = 95.0;
    failed_rep.martial = 50.0;
    const int failed_id = failed_ctx.add_person(failed_rep);
    ActionResult failed = executor.execute(
        *riot, *failed_ctx.find_person(failed_id),
        failed_kingdoms[0].territory.settlements[0], failed_ctx, 20, &failed_kingdoms);
    CHECK(failed.executed);
    CHECK_EQ(failed.context.at("riot_success"), "0");
    CHECK(!has_event_text(failed_ctx, "【暴动】"));
    CHECK(has_issue(failed_kingdoms[0].territory.settlements[0], "镇压"));
}

TEST_CASE(cr1_petition_costs_legitimacy_and_relieves_city_pressure) {
    ActionExecutor executor;
    ActionRegistry registry;
    const ActionDescriptor* petition = registry.find_action("petition");
    CHECK(petition != nullptr);

    GameContext ctx;
    Kingdom kingdom = make_cr1_kingdom(1, "请愿国");
    Settlement city = make_cr1_city(1, "请愿城", 1000, true);
    city.happiness = 40.0;
    kingdom.territory.settlements.push_back(city);
    Person representative = make_representative(1, 1);
    representative.pressure = 60.0;
    const int person_id = ctx.add_person(representative);
    Person* actor = ctx.find_person(person_id);

    const double old_treasury = kingdom.economy.treasury;
    const double old_legitimacy = kingdom.politics.legitimacy;
    ActionResult result = executor.execute(
        *petition, *actor, kingdom, ctx, 30, nullptr);
    CHECK(result.executed);
    CHECK(kingdom.economy.treasury < old_treasury);
    CHECK(kingdom.politics.legitimacy < old_legitimacy);
    CHECK(kingdom.territory.settlements[0].happiness > 40.0);
    CHECK(actor->pressure < 60.0);
    CHECK(!actor->life_events.empty());
}

TEST_CASE(cr1_join_rebellion_moves_representative_and_family_to_target) {
    ActionExecutor executor;
    ActionRegistry registry;
    const ActionDescriptor* join = registry.find_action("join_rebellion");
    CHECK(join != nullptr);

    GameContext ctx;
    Kingdom source = make_cr1_kingdom(1, "旧国");
    source.territory.settlements.push_back(make_cr1_city(1, "旧城", 1000, true));
    Kingdom target = make_cr1_kingdom(2, "异端国");
    target.territory.settlements.push_back(make_cr1_city(2, "圣城", 500, true));
    std::vector<Kingdom> kingdoms = {source, target};

    Person representative = make_representative(1, 1);
    representative.pressure = 80.0;
    const int person_id = ctx.add_person(representative);
    Person* actor = ctx.find_person(person_id);
    const int target_population = kingdoms[1].territory.settlements[0].population;

    ActionResult result = executor.execute(
        *join, *actor, kingdoms[1], ctx, 40, &kingdoms);
    CHECK(result.executed);
    CHECK_EQ(actor->kingdom_id, 2);
    CHECK_EQ(actor->settlement_id, 2);
    CHECK_EQ(kingdoms[1].territory.settlements[0].population, target_population + 20);
    CHECK(has_issue(kingdoms[0].territory.settlements[0], "流亡"));
    CHECK(has_issue(kingdoms[1].territory.settlements[0], "接纳"));
}

TEST_CASE(cr1_commoner_representative_uses_ma_action_bus) {
    GameContext ctx;
    Kingdom kingdom = make_cr1_kingdom(1, "动作国");
    Settlement city = make_cr1_city(1, "动作城", 1000, true);
    city.happiness = 60.0;
    kingdom.territory.settlements.push_back(city);
    std::vector<Kingdom> kingdoms = {kingdom};

    Person representative = make_representative(1, 1);
    representative.pressure = 80.0;
    representative.last_action_turn = -999;
    const int person_id = ctx.add_person(representative);

    const bool executed = ActionSystem::run_action_tick(ctx, kingdoms, 10, 60.0);
    CHECK(executed);
    const Person* actor = ctx.find_person(person_id);
    CHECK(actor != nullptr);
    bool commoner_action = false;
    for (const std::string& event : actor->life_events) {
        if (event.find("请愿") != std::string::npos ||
            event.find("暴动") != std::string::npos ||
            event.find("投奔") != std::string::npos) {
            commoner_action = true;
        }
    }
    CHECK(commoner_action);
}
