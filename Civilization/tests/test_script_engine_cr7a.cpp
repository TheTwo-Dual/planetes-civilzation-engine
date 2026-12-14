// CR-7A micro script tests: variables, arithmetic, conditionals and bounded loops.
#include "test_framework.h"

#include <cmath>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "GameContext.h"
#include "Kingdom.h"
#include "ScriptEngine.h"
#include "Types.h"

namespace {

Settlement make_city(int id, const std::string& name) {
    Settlement city(0, 0, 100, false, name, 1.0, 1.0);
    city.id = id;
    city.tier = 1;
    return city;
}

Person make_person(int id, int kingdom_id) {
    Person person;
    person.id = id;
    person.kingdom_id = kingdom_id;
    person.is_alive = true;
    return person;
}

}  // namespace

TEST_CASE(cr7a_let_arithmetic_and_precedence) {
    GameContext context;
    Person person;
    person.pressure = 80.0;
    person.loyalty = 0.0;
    person.inertia = 0.0;
    Kingdom kingdom;
    kingdom.id = 1;
    kingdom.economy.treasury = 100.0;

    const std::string source =
        "[script]\n"
        "trigger_all:\n"
        "    person.pressure > 0\n"
        "effect_all:\n"
        "    let x = person.pressure * 0.5 + 10\n"
        "    let y = (person.pressure + 20) / 2\n"
        "    let z = 2 + 3 * 4\n"
        "    kingdom.gold -= x\n"
        "    person.loyalty = y\n"
        "    person.inertia = z\n";

    ScriptEngine engine(&context);
    CHECK(engine.load_text(source));
    CHECK(engine.run(&person, &kingdom));
    CHECK(std::fabs(kingdom.economy.treasury - 50.0) < 1e-9);
    CHECK(std::fabs(person.loyalty - 50.0) < 1e-9);
    CHECK(std::fabs(person.inertia - 14.0) < 1e-9);
}

TEST_CASE(cr7a_effect_if_and_else_branches) {
    GameContext context;
    Person person;
    person.pressure = 50.0;
    person.mood = 10;
    Kingdom kingdom;
    kingdom.id = 1;

    const std::string source =
        "[script]\n"
        "effect_all:\n"
        "    effect_if person.mood < 20:\n"
        "        person.pressure += 20\n"
        "    else:\n"
        "        person.pressure += 5\n";

    ScriptEngine engine(&context);
    CHECK(engine.load_text(source));
    CHECK(engine.run(&person, &kingdom));
    CHECK(std::fabs(person.pressure - 70.0) < 1e-9);

    person.mood = 50;
    person.pressure = 50.0;
    CHECK(engine.run(&person, &kingdom));
    CHECK(std::fabs(person.pressure - 55.0) < 1e-9);

    const std::string nested_source =
        "[script]\n"
        "effect_all:\n"
        "    effect_if person.mood < 20:\n"
        "        person.pressure += 20\n"
        "    else:\n"
        "        effect_if person.mood < 60:\n"
        "            person.pressure += 7\n"
        "        else:\n"
        "            person.pressure += 3\n";
    ScriptEngine nested(&context);
    CHECK(nested.load_text(nested_source));

    person.mood = 50;
    person.pressure = 50.0;
    CHECK(nested.run(&person, &kingdom));
    CHECK(std::fabs(person.pressure - 57.0) < 1e-9);

    person.mood = 80;
    person.pressure = 50.0;
    CHECK(nested.run(&person, &kingdom));
    CHECK(std::fabs(person.pressure - 53.0) < 1e-9);
}

TEST_CASE(cr7a_loops_iterate_by_id_and_mutate_context) {
    GameContext context;
    context.current_turn = 3;

    Kingdom kingdom;
    kingdom.id = 1;
    kingdom.territory.settlements.push_back(make_city(3, "c3"));
    kingdom.territory.settlements.push_back(make_city(1, "c1"));
    kingdom.territory.settlements.push_back(make_city(2, "c2"));

    context.persons.push_back(make_person(3, 1));
    context.persons.push_back(make_person(1, 1));
    context.persons.push_back(make_person(2, 1));

    Person outer;
    outer.id = 99;
    outer.kingdom_id = 1;
    outer.loyalty = 0.0;

    const std::string source =
        "[script]\n"
        "effect_all:\n"
        "    let count = 0\n"
        "    for_each_settlement_in_kingdom:\n"
        "        loop.settlement.local_issues = loop.settlement.id\n"
        "    for_each_person_in_kingdom:\n"
        "        loop.person.pressure = loop.person.id\n"
        "        person.loyalty = loop.person.id\n"
        "        count += 1\n"
        "    person.inertia = count\n";

    ScriptEngine engine(&context);
    CHECK(engine.load_text(source));
    CHECK(engine.run(&outer, &kingdom));

    CHECK_EQ(kingdom.territory.settlements[0].local_issues.size(), static_cast<size_t>(3));
    CHECK_EQ(kingdom.territory.settlements[1].local_issues.size(), static_cast<size_t>(1));
    CHECK_EQ(kingdom.territory.settlements[2].local_issues.size(), static_cast<size_t>(2));
    CHECK(std::fabs(context.persons[0].pressure - 3.0) < 1e-9);
    CHECK(std::fabs(context.persons[1].pressure - 1.0) < 1e-9);
    CHECK(std::fabs(context.persons[2].pressure - 2.0) < 1e-9);
    CHECK(std::fabs(outer.loyalty - 3.0) < 1e-9);
    CHECK(std::fabs(outer.inertia - 3.0) < 1e-9);
}

TEST_CASE(cr7a_treaty_loop_exposes_loop_treaty) {
    GameContext context;
    Kingdom kingdom;
    kingdom.id = 1;

    Treaty treaty_b;
    treaty_b.id = 2;
    treaty_b.party_a = 1;
    treaty_b.party_b = 2;
    treaty_b.trust = 0.0;
    Treaty treaty_a;
    treaty_a.id = 1;
    treaty_a.party_a = 1;
    treaty_a.party_b = 3;
    treaty_a.trust = 0.0;
    context.active_treaties.push_back(treaty_b);
    context.active_treaties.push_back(treaty_a);

    Person outer;
    outer.id = 99;
    outer.kingdom_id = 1;
    outer.loyalty = 0.0;

    const std::string source =
        "[script]\n"
        "effect_all:\n"
        "    for_each_treaty_in_kingdom:\n"
        "        loop.treaty.trust += 5\n"
        "        person.loyalty = loop.treaty.id\n";

    ScriptEngine engine(&context);
    CHECK(engine.load_text(source));
    CHECK(engine.run(&outer, &kingdom));
    CHECK(std::fabs(context.active_treaties[0].trust - 5.0) < 1e-9);
    CHECK(std::fabs(context.active_treaties[1].trust - 5.0) < 1e-9);
    CHECK(std::fabs(outer.loyalty - 2.0) < 1e-9);
}

TEST_CASE(cr7a_operation_budget_aborts_safely) {
    GameContext context;
    Kingdom kingdom;
    kingdom.id = 1;
    for (int i = 0; i < 100; ++i) {
        kingdom.territory.settlements.push_back(make_city(i, "city"));
    }
    for (int i = 0; i < 50; ++i) {
        context.persons.push_back(make_person(i, 1));
    }
    Person outer;
    outer.id = 999;
    outer.kingdom_id = 1;

    const std::string source =
        "[script]\n"
        "effect_all:\n"
        "    for_each_settlement_in_kingdom:\n"
        "        for_each_person_in_kingdom:\n"
        "            person.pressure += 0\n";

    std::ostringstream warnings;
    std::streambuf* old_buffer = std::cerr.rdbuf(warnings.rdbuf());
    ScriptEngine engine(&context);
    const bool loaded = engine.load_text(source);
    const bool ran = engine.run(&outer, &kingdom);
    std::cerr.rdbuf(old_buffer);

    CHECK(loaded);
    CHECK(!ran);
    CHECK(warnings.str().find("operation budget exceeded") != std::string::npos);
}

TEST_CASE(cr7a_illegal_and_readonly_loop_writes_warn_and_skip) {
    GameContext context;
    Person person;
    person.is_alive = true;
    Kingdom kingdom;
    kingdom.id = 1;

    const std::string source =
        "[script]\n"
        "effect_all:\n"
        "    let bad = person.pressur + 1\n"
        "    loop.person.is_alive = 0\n"
        "    person.loyalty = 0\n";

    std::ostringstream warnings;
    std::streambuf* old_buffer = std::cerr.rdbuf(warnings.rdbuf());
    ScriptEngine engine(&context);
    const bool loaded = engine.load_text(source);
    const bool ran = engine.run(&person, &kingdom);
    std::cerr.rdbuf(old_buffer);

    CHECK(loaded);
    CHECK(ran);
    CHECK(warnings.str().find("person.pressur") != std::string::npos);
    CHECK(warnings.str().find("read-only") != std::string::npos);
    CHECK(person.is_alive);
    CHECK(std::fabs(person.loyalty) < 1e-9);
}
