#include "test_framework.h"

#include <algorithm>
#include <string>

#include "DiplomacySystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "Types.h"

namespace {

Kingdom make_kingdom(int id, const std::string& name) {
    Kingdom k;
    k.id = id;
    k.name = name;
    k.alive = true;
    k.military.infantry = 100.0;
    k.economy.gold = 200.0;
    k.ruler.name = name + "王";
    return k;
}

Person make_person(int id, int kingdom_id, const std::string& name,
                   bool commoner, double pressure) {
    Person p;
    p.id = id;
    p.kingdom_id = kingdom_id;
    p.name = name;
    p.is_commoner = commoner;
    p.is_alive = true;
    p.pressure = pressure;
    return p;
}

void add_shared_war_memory(GameContext& ctx) {
    EventRecord event;
    event.type = EventType::WAR;
    event.name = "黑沼高地_大屠杀";
    event.primary_kingdom_id = 0;
    event.involved_kingdom_ids = {0, 1};
    event.description = "【黑沼高地_大屠杀】爆发，尸山血河。";
    ctx.register_global_event(event);
    ctx.globalEventLog.push_back(event);

    Person* a = ctx.find_person(0);
    Person* b = ctx.find_person(1);
    if (a != nullptr) a->memory_event_ids.push_back(event.id);
    if (b != nullptr) b->memory_event_ids.push_back(event.id);
}

}  // namespace

TEST_CASE(treaty_trust_goes_negative_after_shared_massacre) {
    GameContext ctx;
    ctx.resize_matrices(2);
    ctx.current_turn = 10;
    Kingdom a = make_kingdom(0, "甲国");
    Kingdom b = make_kingdom(1, "乙国");

    Person ra = make_person(0, 0, "甲王", false, 1.0);
    Person rb = make_person(1, 1, "乙王", false, 1.0);
    a.ruler.person_id = ctx.add_person(ra);
    b.ruler.person_id = ctx.add_person(rb);
    add_shared_war_memory(ctx);

    const double trust = compute_treaty_trust(ctx, a, b);
    CHECK(trust < 0.0);
}

TEST_CASE(treaty_signing_records_named_treaty_and_backlash) {
    GameContext ctx;
    ctx.resize_matrices(2);
    ctx.current_turn = 10;
    Kingdom a = make_kingdom(0, "甲国");
    Kingdom b = make_kingdom(1, "乙国");

    a.ruler.person_id = ctx.add_person(make_person(0, 0, "甲王", false, 1.0));
    b.ruler.person_id = ctx.add_person(make_person(1, 1, "乙王", false, 1.0));
    ctx.add_person(make_person(2, 0, "甲国主战派", false, 4.0));
    ctx.add_person(make_person(3, 1, "乙国主战派", false, 4.0));
    add_shared_war_memory(ctx);

    const int id = sign_treaty(ctx, a, b, TreatyType::PEACE, 10, 36);
    CHECK(id >= 0);
    const Treaty* treaty = ctx.find_treaty(id);
    CHECK(treaty != nullptr);
    if (treaty != nullptr) {
        CHECK(treaty->trust < 0.0);
        CHECK(treaty->name.find("《") != std::string::npos);
        CHECK(treaty->name.find("停战协定") != std::string::npos);
        CHECK(treaty->breaker_id == -1);
    }
    CHECK(ctx.find_active_treaty(0, 1) != nullptr);
    CHECK(!ctx.find_person(2)->life_events.empty());
}

TEST_CASE(treaty_betrayal_starts_war_and_poisons_victim_memory) {
    GameContext ctx;
    ctx.resize_matrices(2);
    ctx.current_turn = 20;
    Kingdom a = make_kingdom(0, "甲国");
    Kingdom b = make_kingdom(1, "乙国");

    a.ruler.person_id = ctx.add_person(make_person(0, 0, "甲王", false, 1.0));
    b.ruler.person_id = ctx.add_person(make_person(1, 1, "乙王", false, 1.0));
    ctx.add_person(make_person(2, 1, "乙国将领", false, 2.0));
    add_shared_war_memory(ctx);

    const int id = sign_treaty(ctx, a, b, TreatyType::PEACE, 20, 36);
    Treaty* treaty = ctx.find_treaty(id);
    CHECK(treaty != nullptr);
    if (treaty == nullptr) return;

    CHECK(break_treaty(ctx, *treaty, a, b, 30, true));
    CHECK(treaty->breaker_id == 0);
    CHECK(treaty->broken_turn == 30);
    CHECK(ctx.warMatrix[0][1] == 1);
    CHECK(ctx.find_active_treaty(0, 1) == nullptr);

    const Person* victim = ctx.find_person(2);
    CHECK(victim != nullptr);
    int betrayal_id = -1;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find("[撕毁条约]") != std::string::npos &&
            event.name.find("大背叛") != std::string::npos) {
            betrayal_id = event.id;
            break;
        }
    }
    CHECK(betrayal_id >= 0);
    if (victim != nullptr) {
        CHECK(victim->loyalty < 50.0);
        CHECK(std::find(victim->memory_event_ids.begin(), victim->memory_event_ids.end(),
                        betrayal_id) != victim->memory_event_ids.end());
    }
}

TEST_CASE(treaty_expiration_removes_from_active_archive) {
    GameContext ctx;
    ctx.resize_matrices(2);
    ctx.current_turn = 10;
    Kingdom a = make_kingdom(0, "甲国");
    Kingdom b = make_kingdom(1, "乙国");
    std::vector<Kingdom> kingdoms = {a, b};

    const int id = sign_treaty(ctx, kingdoms[0], kingdoms[1], TreatyType::PEACE, 10, 5);
    CHECK(id >= 0);
    CHECK(ctx.find_active_treaty(0, 1) != nullptr);

    ctx.current_turn = 16;
    CHECK(ctx.find_active_treaty(0, 1) == nullptr);
    review_treaties(ctx, kingdoms, 16);
    CHECK(ctx.find_treaty(id) == nullptr);
}
