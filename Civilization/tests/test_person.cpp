#include "test_framework.h"

#include <cmath>
#include <string>

#include "GameContext.h"
#include "Kingdom.h"
#include "PersonSystem.h"
#include "PoliticsSystem.h"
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

TEST_CASE(person_personality_dynamics_crosses_thresholds) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.name = "K";
    k.alive = true;
    k.politics.tax_rate = 0.4;
    k.lost_battle_this_turn = true;
    k.turn_start_settlements = 1;
    k.territory.settlements.resize(1);

    Person p;
    p.name = "Aster";
    p.kingdom_id = 0;
    p.age = 30;
    p.loyalty = 21.4;
    p.ambition = 79.9;
    p.last_idle_turn = 0;
    int pid = ctx.add_person(p);
    PersonSystem::refresh_notable_people(ctx, k);

    ctx.current_turn = 30;
    update_personality_dynamics(ctx, k);

    const Person* after = ctx.find_person(pid);
    CHECK(after != nullptr);
    CHECK(std::abs(after->loyalty - 19.9) < 1e-9);
    CHECK(std::abs(after->ambition - 80.4) < 1e-9);
    bool disloyal = false;
    bool ambitious = false;
    for (const std::string& event : after->life_events) {
        if (event.find("逐渐对朝廷心生反意") != std::string::npos) disloyal = true;
        if (event.find("野心也开始膨胀") != std::string::npos) ambitious = true;
    }
    CHECK(disloyal);
    CHECK(ambitious);
}

TEST_CASE(person_annual_reproduction_creates_child_with_family_links) {
    GameContext ctx;
    ctx.global_rng.seed(7);
    Kingdom k;
    k.id = 0;
    k.name = "K";
    k.alive = true;

    Person father;
    father.name = "Father";
    father.kingdom_id = 0;
    father.age = 30;
    father.ambition = 60.0;
    father.loyalty = 70.0;
    father.martial = 80.0;
    int father_id = ctx.add_person(father);

    Person mother;
    mother.name = "Mother";
    mother.kingdom_id = 0;
    mother.age = 30;
    mother.ambition = 40.0;
    mother.loyalty = 60.0;
    mother.martial = 50.0;
    int mother_id = ctx.add_person(mother);
    PersonSystem::refresh_notable_people(ctx, k);

    int child_id = -1;
    for (int turn = 0; turn < 100 && child_id < 0; ++turn) {
        PersonSystem::annual_reproduction(ctx, k, turn);
        for (const Person& p : ctx.persons) {
            if (p.father_id == father_id && p.mother_id == mother_id) {
                child_id = p.id;
                break;
            }
        }
    }

    CHECK(child_id >= 0);
    const Person* child = ctx.find_person(child_id);
    CHECK(child != nullptr);
    CHECK_EQ(child->kingdom_id, 0);
    CHECK_EQ(child->age, 0);
    CHECK(child->is_alive);
    CHECK(child->ambition >= 0.0 && child->ambition <= 100.0);
    CHECK(child->loyalty >= 0.0 && child->loyalty <= 100.0);
    CHECK(child->martial >= 0.0 && child->martial <= 100.0);

    const Person* f = ctx.find_person(father_id);
    const Person* m = ctx.find_person(mother_id);
    CHECK(f != nullptr && m != nullptr);
    bool father_link = false;
    bool mother_link = false;
    for (int id : f->children_ids) if (id == child_id) father_link = true;
    for (int id : m->children_ids) if (id == child_id) mother_link = true;
    CHECK(father_link);
    CHECK(mother_link);

    bool child_event = false;
    for (const std::string& event : child->life_events) {
        if (event.find("出生于") != std::string::npos &&
            event.find("Father") != std::string::npos &&
            event.find("Mother") != std::string::npos) {
            child_event = true;
        }
    }
    CHECK(child_event);
}

TEST_CASE(person_adulthood_and_death_inherit_hatred) {
    GameContext ctx;
    Person father;
    father.name = "Philip";
    father.kingdom_id = 0;
    father.age = 40;
    father.kingdom_relations[7] = -80.0;
    int father_id = ctx.add_person(father);

    Person mother;
    mother.name = "Olympias";
    mother.kingdom_id = 0;
    mother.age = 40;
    mother.kingdom_relations[7] = -60.0;
    int mother_id = ctx.add_person(mother);

    Person child;
    child.name = "Alexander";
    child.kingdom_id = 0;
    child.age = 16;
    child.father_id = father_id;
    child.mother_id = mother_id;
    child.loyalty = 80.0;
    int child_id = ctx.add_person(child);

    std::vector<Kingdom> kingdoms(8);
    kingdoms[7].id = 7;
    kingdoms[7].name = "Enemy";

    PersonSystem::process_adulthood(ctx, kingdoms, 20);
    const Person* c = ctx.find_person(child_id);
    CHECK(c != nullptr);
    CHECK(c->adulthood_processed);
    CHECK(std::abs(c->kingdom_relations.at(7) + 40.0) < 1e-9);
    bool oath = false;
    for (const std::string& event : c->life_events) {
        if (event.find("自幼听闻 Enemy 的暴行") != std::string::npos) oath = true;
    }
    CHECK(oath);

    PersonSystem::mark_person_dead(ctx, father_id, 30, "病逝。");
    c = ctx.find_person(child_id);
    CHECK(c != nullptr);
    CHECK(std::abs(c->loyalty - 75.0) < 1e-9);
    CHECK(std::abs(c->kingdom_relations.at(7) + 64.0) < 1e-9);
}

TEST_CASE(person_rebel_family_purge_sets_blood_feud) {
    GameContext ctx;
    Kingdom mother;
    mother.id = 0;
    mother.name = "Mother";
    mother.alive = true;

    Person father;
    father.name = "Father";
    father.kingdom_id = 0;
    int father_id = ctx.add_person(father);
    Person mother_person;
    mother_person.name = "MotherPerson";
    mother_person.kingdom_id = 0;
    int mother_id = ctx.add_person(mother_person);
    Person child;
    child.name = "Child";
    child.kingdom_id = 0;
    int child_id = ctx.add_person(child);
    Person rebel;
    rebel.name = "Rebel";
    rebel.kingdom_id = 1;
    rebel.father_id = father_id;
    rebel.mother_id = mother_id;
    rebel.children_ids.push_back(child_id);
    int rebel_id = ctx.add_person(rebel);
    PersonSystem::refresh_notable_people(ctx, mother);

    PersonSystem::purge_rebel_family(ctx, mother, rebel_id, 40);

    CHECK(!ctx.find_person(father_id)->is_alive);
    CHECK(!ctx.find_person(mother_id)->is_alive);
    CHECK(!ctx.find_person(child_id)->is_alive);
    const Person* r = ctx.find_person(rebel_id);
    CHECK(r != nullptr);
    CHECK(std::abs(r->kingdom_relations.at(0) + 100.0) < 1e-9);
    bool vengeance = false;
    for (const std::string& event : r->life_events) {
        if (event.find("血洗王都") != std::string::npos) vengeance = true;
    }
    CHECK(vengeance);
}
