#include "test_framework.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "GameContext.h"
#include "Kingdom.h"
#include "OutputSystem.h"
#include "PersonSystem.h"
#include "Types.h"
#include "UtilityEvaluator.h"

namespace {

Kingdom make_psychology_kingdom(int id, const std::string& name) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = name;
    kingdom.alive = true;
    kingdom.politics.stability = 50.0;
    kingdom.politics.legitimacy = 50.0;
    kingdom.economy.treasury = 100.0;
    return kingdom;
}

Person make_psychology_person(int kingdom_id, const std::string& name) {
    Person person;
    person.name = name;
    person.kingdom_id = kingdom_id;
    person.is_alive = true;
    return person;
}

}  // namespace

TEST_CASE(cr2_trauma_is_permanent_and_rewrites_values) {
    GameContext ctx;
    Person person = make_psychology_person(1, "受难者");
    person.values["honor"] = 0.9;
    person.values["vengeance"] = 0.0;
    const int id = ctx.add_person(person);

    PersonSystem::add_trauma(ctx, id, "被国王背叛", 40, 10, "国王撕毁盟约");
    const Person* victim = ctx.find_person(id);
    CHECK(victim != nullptr);
    CHECK_EQ(victim->mood, 10);
    CHECK_EQ(victim->traumas.size(), static_cast<size_t>(1));
    CHECK(victim->traumas[0] == "被国王背叛");
    CHECK(std::abs(victim->values.at("honor") - 0.0) < 1e-12);
    CHECK(std::abs(victim->values.at("vengeance") - 1.0) < 1e-12);

    PersonSystem::add_trauma(ctx, id, "被国王背叛", 40, 11, "再次想起");
    CHECK_EQ(victim->traumas.size(), static_cast<size_t>(1));
    CHECK_EQ(victim->mood, 10);
}

TEST_CASE(cr2_trauma_to_city_only_hits_residents) {
    GameContext ctx;
    Person resident = make_psychology_person(1, "居民");
    resident.settlement_id = 7;
    const int resident_id = ctx.add_person(resident);
    Person outsider = make_psychology_person(1, "外人");
    outsider.settlement_id = 8;
    const int outsider_id = ctx.add_person(outsider);

    PersonSystem::add_trauma_to_city(ctx, 7, "目睹屠城", 35, 20, "城市陷落");
    CHECK_EQ(ctx.find_person(resident_id)->traumas.size(), static_cast<size_t>(1));
    CHECK(ctx.find_person(resident_id)->traumas[0] == "目睹屠城");
    CHECK_EQ(ctx.find_person(outsider_id)->traumas.size(), static_cast<size_t>(0));
}

TEST_CASE(cr2_mood_responds_to_state_and_is_clamped) {
    GameContext ctx;
    Kingdom kingdom = make_psychology_kingdom(1, "苦国");
    kingdom.politics.stability = 10.0;
    kingdom.politics.legitimacy = 10.0;
    kingdom.politics.tax_rate = 0.5;
    kingdom.economy.treasury = -50.0;
    ctx.resize_matrices(kingdom.id + 2);
    ctx.warMatrix[kingdom.id][0] = 1;
    ctx.warMatrix[0][kingdom.id] = 1;

    Person person = make_psychology_person(1, "苦民");
    person.mood = 80;
    person.pressure = 95.0;
    person.satisfaction[NeedType::WEALTH] = 0.0;
    person.satisfaction[NeedType::POWER] = 0.0;
    person.satisfaction[NeedType::SECURITY] = 0.0;
    const int id = ctx.add_person(person);

    PersonSystem::update_mood(ctx, kingdom, 10);
    const Person* unhappy = ctx.find_person(id);
    CHECK(unhappy->mood < 80);
    CHECK(unhappy->mood >= 0);

    GameContext prosperous_ctx;
    Kingdom prosperous = make_psychology_kingdom(2, "盛世");
    prosperous.politics.stability = 90.0;
    prosperous.politics.legitimacy = 90.0;
    prosperous.politics.tax_rate = 0.1;
    prosperous.economy.treasury = 1000.0;
    Person happy_person = make_psychology_person(2, "幸福者");
    happy_person.mood = 10;
    happy_person.pressure = 0.0;
    happy_person.satisfaction[NeedType::WEALTH] = 100.0;
    happy_person.satisfaction[NeedType::POWER] = 100.0;
    happy_person.satisfaction[NeedType::SECURITY] = 100.0;
    const int happy_id = prosperous_ctx.add_person(happy_person);

    PersonSystem::update_mood(prosperous_ctx, prosperous, 10);
    CHECK(prosperous_ctx.find_person(happy_id)->mood > 10);
    CHECK(prosperous_ctx.find_person(happy_id)->mood <= 100);
}

TEST_CASE(cr2_insanity_requires_both_low_mood_and_high_pressure) {
    Person person = make_psychology_person(1, "疯子");
    person.mood = 9;
    person.pressure = 81.0;
    CHECK(PersonSystem::is_insane(person));
    person.pressure = 80.0;
    CHECK(!PersonSystem::is_insane(person));
    person.pressure = 81.0;
    person.mood = 10;
    CHECK(!PersonSystem::is_insane(person));
}

TEST_CASE(cr2_honor_blocks_assassination_and_madness_boosts_it) {
    UtilityEvaluator evaluator;
    ActionDescriptor assassinate;
    assassinate.id = "assassinate";
    assassinate.base_utility = 0.0;

    Person actor = make_psychology_person(1, "刺客");
    actor.id = 1;
    actor.martial = 50.0;
    actor.pressure = 70.0;
    actor.values["honor"] = 0.5;
    Person target = make_psychology_person(2, "目标");
    target.id = 2;
    target.martial = 50.0;

    const double calm = evaluator.evaluate(assassinate, actor, target, nullptr);
    actor.mood = 5;
    actor.pressure = 90.0;
    const double mad = evaluator.evaluate(assassinate, actor, target, nullptr);
    CHECK(mad > calm);

    actor.mood = 50;
    actor.pressure = 70.0;
    actor.values["honor"] = 1.0;
    CHECK(std::abs(evaluator.evaluate(assassinate, actor, target, nullptr)) < 1e-12);
}

TEST_CASE(cr2_vengeance_raises_war_utility_against_hatred_kingdom) {
    UtilityEvaluator evaluator;
    GameContext ctx;
    Kingdom actor = make_psychology_kingdom(1, "复仇国");
    Kingdom target = make_psychology_kingdom(2, "仇国");
    Person ruler = make_psychology_person(1, "复仇王");
    const int ruler_id = ctx.add_person(ruler);
    actor.ruler.person_id = ruler_id;
    Person* stored_ruler = ctx.find_person(ruler_id);
    stored_ruler->kingdom_relations[2] = -50.0;
    stored_ruler->values["vengeance"] = 0.0;

    ActionDescriptor war;
    war.id = "declare_war";
    war.base_utility = 0.0;
    const double without = evaluator.evaluate(war, actor, target, &ctx);
    stored_ruler->values["vengeance"] = 1.0;
    const double with = evaluator.evaluate(war, actor, target, &ctx);
    CHECK(with > without);
    CHECK(std::abs((with - without) - 30.0) < 1e-9);
}

TEST_CASE(cr2_honor_blocks_declaring_war_on_ally) {
    UtilityEvaluator evaluator;
    GameContext ctx;
    ctx.allianceMatrix.assign(3, std::vector<bool>(3, false));
    ctx.allianceMatrix[1][2] = true;
    Kingdom actor = make_psychology_kingdom(1, "守约国");
    Kingdom target = make_psychology_kingdom(2, "盟国");
    Person ruler = make_psychology_person(1, "守约王");
    ruler.values["honor"] = 1.0;
    const int ruler_id = ctx.add_person(ruler);
    actor.ruler.person_id = ruler_id;

    ActionDescriptor war;
    war.id = "declare_war";
    war.base_utility = 0.0;
    CHECK(std::abs(evaluator.evaluate(war, actor, target, &ctx)) < 1e-12);
}

TEST_CASE(cr2_madness_world_history_only_for_famous_people) {
    GameContext ctx;
    Kingdom kingdom = make_psychology_kingdom(1, "疯狂国");
    Person ruler = make_psychology_person(1, "疯狂王");
    ruler.mood = 0;
    ruler.pressure = 90.0;
    const int ruler_id = ctx.add_person(ruler);
    kingdom.ruler.person_id = ruler_id;

    PersonSystem::update_mood(ctx, kingdom, 10);
    bool ruler_event = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find("【暴君之殇】") != std::string::npos) {
            ruler_event = true;
        }
    }
    CHECK(ruler_event);

    GameContext common_ctx;
    Kingdom common_kingdom = make_psychology_kingdom(2, "平凡国");
    Person commoner = make_psychology_person(2, "平凡人");
    commoner.mood = 0;
    commoner.pressure = 90.0;
    common_ctx.add_person(commoner);
    PersonSystem::update_mood(common_ctx, common_kingdom, 10);
    for (const EventRecord& event : common_ctx.globalEventLog) {
        CHECK(event.description.find("【暴君之殇】") == std::string::npos);
    }
}

TEST_CASE(cr2_legends_include_mood_and_trauma_line) {
    GameContext ctx;
    Kingdom kingdom = make_psychology_kingdom(1, "记载国");
    Person person = make_psychology_person(1, "受难者");
    person.mood = 12;
    person.traumas.push_back("目睹屠城");
    person.traumas.push_back("丧子之痛");
    kingdom.notable_people.push_back(person);

    const std::string dir = "/tmp/civilization_cr2_legends";
    mkdir(dir.c_str(), 0700);
    write_legends_file(ctx, {kingdom}, dir);

    std::ifstream input(dir + "/legends.txt");
    CHECK(input.good());
    const std::string content((std::istreambuf_iterator<char>(input)),
                              std::istreambuf_iterator<char>());
    CHECK(content.find("心理状态: 抑郁 (Mood: 12) | 创伤: 目睹屠城、丧子之痛") !=
          std::string::npos);

    input.close();
    std::remove((dir + "/legends.txt").c_str());
    rmdir(dir.c_str());
}
