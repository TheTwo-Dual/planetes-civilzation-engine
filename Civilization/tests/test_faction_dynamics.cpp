#include "test_framework.h"

#include <cmath>
#include <string>
#include <vector>

#include "FactionSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "Types.h"

namespace {

Person make_person(const std::string& name, int kingdom_id, double martial,
                   double pressure, double inertia) {
    Person p;
    p.name = name;
    p.kingdom_id = kingdom_id;
    p.martial = martial;
    p.pressure = pressure;
    p.inertia = inertia;
    p.preference[NeedType::WEALTH] = 1.0;
    p.preference[NeedType::POWER] = 1.0;
    p.preference[NeedType::SECURITY] = 1.0;
    return p;
}

}  // namespace

TEST_CASE(faction_contact_frequency_builds_social_distance) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.alive = true;
    const int a = ctx.add_person(make_person("A", 0, 50.0, 0.0, 1.0));
    const int b = ctx.add_person(make_person("B", 0, 50.0, 0.0, 1.0));

    for (int i = 0; i < 10; ++i) FactionSystem::update_contacts(ctx, {k}, i);

    CHECK(std::abs(FactionSystem::contact_frequency(ctx, a, b) - 10.0) < 1e-9);
    CHECK(std::abs(FactionSystem::social_distance(ctx, a, b) - 1.0 / 10.1) < 1e-9);
    CHECK(FactionSystem::social_distance(ctx, a, b) < 0.2);
}

TEST_CASE(faction_emerges_from_close_shared_pressure) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.alive = true;
    const int a = ctx.add_person(make_person("A", 0, 80.0, 5.0, 1.0));
    const int b = ctx.add_person(make_person("B", 0, 75.0, 4.0, 1.0));
    for (int i = 0; i < 10; ++i) FactionSystem::update_contacts(ctx, {k}, i);

    FactionSystem::rebuild_factions(ctx, {k}, 10);

    const Person* pa = ctx.find_person(a);
    const Person* pb = ctx.find_person(b);
    CHECK(pa != nullptr);
    CHECK(pb != nullptr);
    CHECK(pa->faction_id >= 0);
    CHECK_EQ(pa->faction_id, pb->faction_id);
    CHECK(pa->faction_type == "主战党");
    CHECK_EQ(pa->faction_policy, static_cast<int>(Policy::WAR_LORD));

    int faction_id = -1;
    int policy = -1;
    std::vector<int> members;
    std::string type;
    CHECK(FactionSystem::dominant_faction(ctx, k, faction_id, policy, members, type));
    CHECK_EQ(members.size(), static_cast<size_t>(2));
    CHECK_EQ(policy, static_cast<int>(Policy::WAR_LORD));
}

TEST_CASE(faction_coup_replaces_ruler_and_rewards_allies) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.name = "测试王国";
    k.alive = true;
    k.ruler.name = "老王";
    k.ruler.person_id = -1;
    ctx.kingdom_policies[k.id] = Policy::MERCHANT;

    const int leader = ctx.add_person(make_person("新王", 0, 90.0, 6.0, 1.0));
    const int ally = ctx.add_person(make_person("盟友", 0, 50.0, 5.0, 1.0));
    Person* leader_person = ctx.find_person(leader);
    Person* ally_person = ctx.find_person(ally);
    CHECK(leader_person != nullptr);
    CHECK(ally_person != nullptr);
    leader_person->faction_id = 7;
    leader_person->faction_type = "主战党";
    leader_person->faction_policy = static_cast<int>(Policy::WAR_LORD);
    ally_person->faction_id = 7;
    ally_person->faction_type = "主战党";
    ally_person->faction_policy = static_cast<int>(Policy::WAR_LORD);

    std::vector<Kingdom> kingdoms{k};
    FactionSystem::process_faction_actions(ctx, kingdoms, 40);

    CHECK_EQ(kingdoms[0].ruler.person_id, leader);
    const Person* old_king = ctx.find_person(leader);
    CHECK(old_king != nullptr);
    CHECK(old_king->is_alive);
    CHECK(!ctx.globalEventLog.empty());
    bool saw_coup = false;
    bool saw_reward = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find("集体政变") != std::string::npos) saw_coup = true;
        if (event.description.find("获封加爵") != std::string::npos) saw_reward = true;
    }
    CHECK(saw_coup);
    CHECK(saw_reward);
}
