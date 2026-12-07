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

TEST_CASE(person_founding_seeds_king_two_nobles_and_general) {
    GameContext ctx;
    Kingdom k;
    k.id = 2;
    k.name = "测试王国";
    k.alive = true;
    k.ruler.name = "OldKing";
    k.ruler.age = 40;

    Commander general("General", 0.5, 0.5);
    k.military.commanders.push_back(general);
    k.active_cmd_index = 0;

    PersonSystem::seed_founding_people(ctx, k, 10);

    CHECK(k.people_seeded);
    CHECK_EQ(ctx.persons.size(), static_cast<size_t>(4));
    CHECK_EQ(k.notable_people.size(), static_cast<size_t>(4));
    CHECK(k.ruler.person_id >= 0);
    CHECK(k.military.commanders[0].person_id >= 0);

    const Person* gp = ctx.find_person(k.military.commanders[0].person_id);
    CHECK(gp != nullptr);
    CHECK(gp->name == "General");
    CHECK(gp->martial >= 90.0);

    int ambitious = 0;
    int loyal = 0;
    for (const Person& p : k.notable_people) {
        if (p.ambition > 80.0 && p.loyalty < 20.0) ambitious++;
        if (p.ambition < 50.0 && p.loyalty > 60.0) loyal++;
    }
    CHECK_EQ(ambitious, 1);
    CHECK(loyal >= 1);

    PersonSystem::seed_founding_people(ctx, k, 11);
    CHECK_EQ(ctx.persons.size(), static_cast<size_t>(4));
}

TEST_CASE(person_warlord_uses_highest_martial_and_private_grudge) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.name = "K";
    k.alive = true;
    k.ruler.name = "King";
    k.ruler.age = 40;
    Commander general("General", 0.5, 0.5);
    k.military.commanders.push_back(general);
    k.active_cmd_index = 0;

    PersonSystem::seed_founding_people(ctx, k, 1);
    Person* gp = ctx.find_person(k.military.commanders[0].person_id);
    CHECK(gp != nullptr);
    gp->martial = 99.0;
    k.military.commanders[0].memories.push_back(MemoryEvent(1, 7, "old grudge", -40.0));

    PersonSystem::WarLeader leader = PersonSystem::choose_warlord(ctx, k, 7, 20);
    CHECK_EQ(leader.person_id, gp->id);
    CHECK(leader.private_grudge);
    CHECK_EQ(k.active_cmd_index, 0);
    CHECK(ctx.find_person(gp->id)->kingdom_relations[7] <= -40.0);
}

TEST_CASE(person_war_declaration_text_is_causal) {
    Kingdom aggressor;
    aggressor.ruler.name = "King";
    Kingdom target;
    target.name = "Enemy";
    PersonSystem::WarLeader leader;
    leader.name = "General";
    CHECK(PersonSystem::war_declaration_text(aggressor, target, leader) ==
          "在 General 的煽动下，King 下令对 Enemy 宣战！");
}

TEST_CASE(person_rebel_candidate_promotes_to_new_kingdom) {
    GameContext ctx;
    Kingdom mother;
    mother.id = 0;
    mother.name = "Mother";
    mother.alive = true;
    mother.ruler.name = "OldKing";
    mother.ruler.age = 50;
    Commander general("General", 0.5, 0.5);
    mother.military.commanders.push_back(general);
    mother.active_cmd_index = 0;

    PersonSystem::seed_founding_people(ctx, mother, 5);
    int rebel_id = PersonSystem::find_rebel_candidate(ctx, mother);
    CHECK(rebel_id >= 0);
    const Person* before = ctx.find_person(rebel_id);
    CHECK(before != nullptr);
    CHECK(before->ambition > 80.0);
    CHECK(before->loyalty < 20.0);

    Kingdom rebel;
    rebel.id = 1;
    rebel.name = "Rebel";
    rebel.alive = true;
    CHECK(PersonSystem::promote_rebel(ctx, mother, rebel, rebel_id, 50));

    const Person* after = ctx.find_person(rebel_id);
    CHECK(after != nullptr);
    CHECK_EQ(after->kingdom_id, 1);
    CHECK(after->life_events.back().find("发动叛变，建立新国") != std::string::npos);
    CHECK_EQ(rebel.ruler.person_id, rebel_id);
    CHECK(rebel.ruler.name == after->name);
    CHECK_EQ(rebel.ruler.history.size(), static_cast<size_t>(1));

    bool still_in_mother = false;
    for (const Person& p : mother.notable_people) {
        if (p.id == rebel_id) still_in_mother = true;
    }
    CHECK(!still_in_mother);
}

TEST_CASE(person_kingdom_death_retires_all_notable_people) {
    GameContext ctx;
    Kingdom k;
    k.id = 3;
    k.name = "Fallen";
    k.alive = true;
    k.ruler.name = "King";
    k.ruler.age = 45;
    Commander general("General", 0.5, 0.5);
    k.military.commanders.push_back(general);
    k.active_cmd_index = 0;

    PersonSystem::seed_founding_people(ctx, k, 7);
    CHECK_EQ(k.notable_people.size(), static_cast<size_t>(4));

    PersonSystem::retire_kingdom_persons(ctx, k, 30, "王国灭亡。");
    CHECK_EQ(k.ruler.person_id, -1);
    for (const Person& p : k.notable_people) {
        CHECK(!p.is_alive);
        CHECK_EQ(p.death_turn, 30);
    }
}
