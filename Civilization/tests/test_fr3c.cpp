#include "test_framework.h"

#include <string>

#include "GameContext.h"
#include "PersonSystem.h"
#include "Types.h"

TEST_CASE(fr3c_local_issues_are_fifo_bounded) {
    Settlement city;
    for (int i = 0; i < 15; ++i) {
        PersonSystem::push_local_issue(city, "issue-" + std::to_string(i));
    }
    CHECK_EQ(city.local_issues.size(), static_cast<size_t>(12));
    CHECK_EQ(city.local_issues.front(), std::string("issue-3"));
    CHECK_EQ(city.local_issues.back(), std::string("issue-14"));

    PersonSystem::push_local_issue(city, "issue-14");
    CHECK_EQ(city.local_issues.size(), static_cast<size_t>(12));
}

TEST_CASE(fr3c_person_history_lists_are_fifo_bounded) {
    Person person;
    for (int i = 0; i < 25; ++i) {
        PersonSystem::push_hidden_secret(person, "secret-" + std::to_string(i));
    }
    CHECK_EQ(person.hidden_secrets.size(), static_cast<size_t>(20));
    CHECK_EQ(person.hidden_secrets.front(), std::string("secret-5"));

    for (int i = 0; i < 55; ++i) {
        PersonSystem::push_life_event(person, "life-" + std::to_string(i));
    }
    CHECK_EQ(person.life_events.size(), static_cast<size_t>(50));
    CHECK_EQ(person.life_events.front(), std::string("life-5"));
    CHECK_EQ(person.life_events.back(), std::string("life-54"));

    GameContext ctx;
    const int person_id = ctx.add_person(person);
    for (int i = 0; i < 35; ++i) {
        PersonSystem::remember_event(ctx, person_id, i);
    }
    const Person* stored = ctx.find_person(person_id);
    CHECK(stored != nullptr);
    CHECK_EQ(stored->memory_event_ids.size(), static_cast<size_t>(30));
    CHECK_EQ(stored->memory_event_ids.front(), 5);
    CHECK_EQ(stored->memory_event_ids.back(), 34);
}
