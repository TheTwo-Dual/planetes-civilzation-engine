#include "test_framework.h"

#include <cmath>
#include <string>

#include "GameContext.h"
#include "Kingdom.h"
#include "PersonSystem.h"
#include "Types.h"

TEST_CASE(person_registry_links_ruler_and_commander) {
    GameContext ctx;
    Kingdom k;
    k.id = 3;
    k.name = "北境王国";
    k.alive = true;
    k.ruler.name = "Aster";
    k.ruler.age = 40;

    Commander c("Bran", 0.6, 0.2);
    c.birth_turn = 0;
    k.military.commanders.push_back(c);

    PersonSystem::sync_kingdom_persons(ctx, k, 10);

    CHECK_EQ(ctx.persons.size(), static_cast<size_t>(2));
    CHECK(k.ruler.person_id >= 0);
    CHECK(k.military.commanders[0].person_id >= 0);
    CHECK(k.ruler.person_id != k.military.commanders[0].person_id);

    const Person* ruler = ctx.find_person(k.ruler.person_id);
    CHECK(ruler != nullptr);
    CHECK(ruler->name == "Aster");
    CHECK_EQ(ruler->kingdom_id, 3);
    CHECK_EQ(ruler->age, 40);
    CHECK(ruler->is_alive);
    CHECK_EQ(ruler->birth_turn, 0);
    CHECK_EQ(ruler->life_events.size(), static_cast<size_t>(2));

    const Person* commander = ctx.find_person(k.military.commanders[0].person_id);
    CHECK(commander != nullptr);
    CHECK(commander->name == "Bran");
    CHECK_EQ(commander->kingdom_id, 3);
    CHECK_EQ(commander->age, 30);
    CHECK(std::abs(commander->ambition - 60.0) < 1e-12);
    CHECK(std::abs(commander->loyalty - 80.0) < 1e-12);
    CHECK(std::abs(commander->martial - 70.0) < 1e-12);

    // 幂等：重复同步不能复制人物记录。
    PersonSystem::sync_kingdom_persons(ctx, k, 11);
    CHECK_EQ(ctx.persons.size(), static_cast<size_t>(2));
}

TEST_CASE(person_retirement_marks_dead_and_disconnects) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.name = "测试王国";
    k.alive = true;
    k.ruler.name = "Old";
    k.ruler.age = 70;
    Commander c("Comm", 0.5, 0.5);
    k.military.commanders.push_back(c);

    PersonSystem::sync_kingdom_persons(ctx, k, 1);
    int ruler_id = k.ruler.person_id;
    int commander_id = k.military.commanders[0].person_id;

    PersonSystem::retire_ruler_person(ctx, k, 20, "老王驾崩。");
    CHECK_EQ(k.ruler.person_id, -1);
    const Person* ruler = ctx.find_person(ruler_id);
    CHECK(ruler != nullptr);
    CHECK(!ruler->is_alive);
    CHECK_EQ(ruler->death_turn, 20);

    PersonSystem::retire_kingdom_persons(ctx, k, 21, "测试王国灭亡。");
    const Person* commander = ctx.find_person(commander_id);
    CHECK(commander != nullptr);
    CHECK(!commander->is_alive);
    CHECK_EQ(commander->death_turn, 21);
}
