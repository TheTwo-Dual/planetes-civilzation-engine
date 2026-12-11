#include "test_framework.h"

#include <cmath>
#include <fstream>
#include <string>
#include <vector>

#include "Common.h"
#include "Constants.h"
#include "DiplomacySystem.h"
#include "DataRegistry.h"
#include "KingdomFactory.h"
#include "PoliticsSystem.h"
#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "Types.h"
#include "WorldData.h"

TEST_CASE(settlement_sync_preserves_external_population_loss) {
    GameContext ctx;
    Settlement s(0, 0, 100, false, "s", 0.5, 0.5);
    s.age_groups.assign(Balance::AGE_GROUP_COUNT, 0);
    s.age_groups[0] = 100;
    s.population = 60;  // 外部系统（战争/灾害）直接减员
    s.sync_age_groups_to_population(ctx);
    CHECK_EQ(s.get_total_pop(), 60);
    CHECK_EQ(s.population, 60);
}

TEST_CASE(settlement_total_pop_falls_back_to_population) {
    Settlement s(0, 0, 42, false, "s", 0.5, 0.5);
    s.age_groups.clear();
    CHECK_EQ(s.get_total_pop(), 42);
}

TEST_CASE(kingdom_coastal_detection_uses_world_elevation) {
    WorldData world(WORLD_WIDTH, WORLD_HEIGHT);
    for (int y = 0; y < WORLD_HEIGHT; ++y) {
        for (int x = 0; x < WORLD_WIDTH; ++x) {
            world.set(LAYER_ELEVATION, x, y, 1.0);
        }
    }
    Kingdom k;
    k.id = 0;
    k.territory.settlements.push_back(Settlement(10, 10, 100, true, "cap", 0.5, 0.5));
    CHECK(!k.has_coastal_settlement(world));
    world.set(LAYER_ELEVATION, 11, 10, 0.0);
    CHECK(k.has_coastal_settlement(world));
}

TEST_CASE(diplomacy_values_are_symmetric) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(2);
    std::vector<Kingdom> kingdoms(2);
    kingdoms[0].id = 0;
    kingdoms[1].id = 1;
    kingdoms[0].alive = true;
    kingdoms[1].alive = true;
    kingdoms[0].territory.tiles.insert(linear_index(5, 5, WORLD_WIDTH));
    kingdoms[1].territory.tiles.insert(linear_index(6, 5, WORLD_WIDTH));
    ctx.ownerMap[5][5] = 0;
    ctx.ownerMap[5][6] = 1;
    update_diplomacy_values(ctx, kingdoms, 0);
    CHECK(std::abs(ctx.diplomacyMatrix[0][1] - ctx.diplomacyMatrix[1][0]) < 1e-9);
}

TEST_CASE(age_losses_spare_working_age_groups) {
    GameContext ctx;
    Settlement s(0, 0, 120, false, "s", 0.5, 0.5);
    // 0-9, 10-19, 20-29, 30-39, 40-49, 50-59, 60-69, 70-79, 80+
    s.age_groups = {10, 10, 20, 20, 20, 20, 10, 5, 5};
    s.population = 100;  // 20 deaths
    s.sync_age_groups_to_population(ctx);

    CHECK_EQ(s.get_total_pop(), 100);
    int vulnerable = s.age_groups[0] + s.age_groups[1] + s.age_groups[6] +
                     s.age_groups[7] + s.age_groups[8];
    int working = s.age_groups[2] + s.age_groups[3] + s.age_groups[4] + s.age_groups[5];
    int vulnerable_lost = 40 - vulnerable;
    int working_lost = 80 - working;
    CHECK_EQ(vulnerable_lost + working_lost, 20);
    CHECK(vulnerable_lost >= 13);
    CHECK(working_lost <= 7);
}

TEST_CASE(king_death_event_triggers_succession) {
    init_data_registry();
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    std::vector<Kingdom> kingdoms(1);
    kingdoms[0].id = 0;
    kingdoms[0].alive = true;
    kingdoms[0].ruler.name = "老王";
    kingdoms[0].ruler.age = 200;
    kingdoms[0].ruler.history.push_back(KingRecord("老王", 0));
    kingdoms[0].politics.stability = 100.0;
    kingdoms[0].territory.tiles.insert(linear_index(5, 5, WORLD_WIDTH));

    for (int i = 0; i < 200 && ctx.eventQueue.empty(); ++i) {
        check_king_death(ctx, kingdoms[0], i);
    }
    CHECK_EQ(ctx.eventQueue.size(), static_cast<size_t>(1));
    GameContext::InternalEvent ev = ctx.eventQueue.front();
    ctx.eventQueue.pop();
    CHECK(ev.type == InternalEventType::KING_DEATH);
    CHECK_EQ(ev.sub_type, 1);
    CHECK(ev.extra_data.find("老王") != std::string::npos);

    // 状态必须在 check_king_death 返回前完成，而不是等到回合末。
    CHECK(kingdoms[0].ruler.age < 200);
    CHECK(kingdoms[0].ruler.name != "老王");
    CHECK(kingdoms[0].ruler.history.size() >= 2);
}

TEST_CASE(inheritance_crisis_splits_kingdom_and_owner_map) {
    init_data_registry();
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(1);

    std::vector<Kingdom> kingdoms(1);
    Kingdom& k = kingdoms[0];
    k.id = 0;
    k.alive = true;
    k.ruler.name = "老王";
    k.ruler.age = 70;
    k.ruler.history.push_back(KingRecord("老王", 0));

    Settlement capital(10, 10, 100, true, "旧都", 0.8, 0.5);
    capital.id = 0;
    Settlement city(20, 10, 80, false, "边城", 0.6, 0.6);
    city.id = 1;
    k.territory.settlements.push_back(capital);
    k.territory.settlements.push_back(city);
    k.territory.tiles.insert(linear_index(10, 10, WORLD_WIDTH));
    k.territory.tiles.insert(linear_index(20, 10, WORLD_WIDTH));
    ctx.ownerMap[10][10] = 0;
    ctx.ownerMap[10][20] = 0;
    ctx.controlMap[10][10] = 1.0;
    ctx.controlMap[10][20] = 1.0;

    Person old_king;
    old_king.id = 0;
    old_king.name = "老王";
    old_king.kingdom_id = 0;
    old_king.settlement_id = 0;
    old_king.age = 70;
    old_king.martial = 50.0;
    k.ruler.person_id = ctx.add_person(old_king);

    Person heir_a;
    heir_a.name = "长子";
    heir_a.kingdom_id = 0;
    heir_a.settlement_id = 0;
    heir_a.father_id = 0;
    heir_a.age = 35;
    heir_a.martial = 80.0;
    heir_a.pressure = 2.0;
    const int heir_a_id = ctx.add_person(heir_a);

    Person heir_b;
    heir_b.name = "次子";
    heir_b.kingdom_id = 0;
    heir_b.settlement_id = 1;
    heir_b.father_id = 0;
    heir_b.age = 32;
    heir_b.martial = 75.0;
    heir_b.pressure = 2.0;
    const int heir_b_id = ctx.add_person(heir_b);

    ctx.find_person(0)->children_ids.push_back(heir_a_id);
    ctx.find_person(0)->children_ids.push_back(heir_b_id);

    WorldData world(WORLD_WIDTH, WORLD_HEIGHT);
    apply_king_death(ctx, kingdoms[0], kingdoms, world, 50);

    CHECK_EQ(kingdoms.size(), static_cast<size_t>(2));
    CHECK(kingdoms[0].ruler.person_id == heir_a_id ||
          kingdoms[0].ruler.person_id == heir_b_id);
    CHECK_EQ(ctx.ownerMap[10][20], 1);
    CHECK(kingdoms[0].politics.legitimacy < 0.0);
    CHECK(kingdoms[1].politics.legitimacy < 0.0);
    CHECK_EQ(ctx.warMatrix[0][1], 1);
    CHECK_EQ(ctx.warMatrix[1][0], 1);
    bool new_state_has_city = false;
    for (const Settlement& s : kingdoms[1].territory.settlements) {
        if (s.pos.x == 20 && s.pos.y == 10) new_state_has_city = true;
    }
    CHECK(new_state_has_city);
    CHECK(kingdoms[1].ruler.person_id == heir_a_id ||
          kingdoms[1].ruler.person_id == heir_b_id);
    bool found_epic_crisis = false;
    for (const EventRecord& ev : ctx.globalEventLog) {
        if (ev.description.find("[继承危机]") == std::string::npos) continue;
        found_epic_crisis = true;
        CHECK(ev.description.find('{') == std::string::npos);
        CHECK(ev.description.find("宣布独立") != std::string::npos);
    }
    CHECK(found_epic_crisis);
}

TEST_CASE(name_registry_loads_external_sections_and_keeps_fallback) {
    const char* path = "names_registry_test.txt";
    {
        std::ofstream out(path);
        out << "[noble_names]\nAlice\nBob\n";
        out << "[commoner_names]\nJohn\nTom\n";
        out << "[commoner_titles]\nHammer\nLimp\n";
        out << "[king_titles]\nThe Great\n";
        out << "[commander_titles]\nThe Bold\n";
    }

    load_name_registry(path);
    CHECK_EQ(NOBLE_NAMES.size(), static_cast<size_t>(2));
    CHECK_EQ(NOBLE_NAMES[0], std::string("Alice"));
    CHECK_EQ(NOBLE_NAMES[1], std::string("Bob"));
    CHECK_EQ(HUMAN_NAMES.size(), static_cast<size_t>(2));
    CHECK_EQ(COMMONER_NAMES.size(), static_cast<size_t>(2));
    CHECK_EQ(COMMONER_NAMES[0], std::string("John"));
    CHECK_EQ(COMMONER_TITLES.size(), static_cast<size_t>(2));
    CHECK_EQ(COMMONER_TITLES[0], std::string("Hammer"));
    CHECK_EQ(KING_TITLES.size(), static_cast<size_t>(1));
    CHECK_EQ(KING_TITLES[0], std::string("The Great"));
    CHECK_EQ(COMMANDER_TITLES.size(), static_cast<size_t>(1));
    CHECK_EQ(COMMANDER_TITLES[0], std::string("The Bold"));

    GameContext name_ctx;
    const std::string noble = generate_noble_name(name_ctx);
    const std::string commoner = generate_commoner_name(name_ctx);
    CHECK(noble.find("Alice") != std::string::npos ||
          noble.find("Bob") != std::string::npos);
    CHECK(commoner.find("John") != std::string::npos ||
          commoner.find("Tom") != std::string::npos);
    CHECK(commoner.find("Hammer") != std::string::npos ||
          commoner.find("Limp") != std::string::npos ||
          commoner == "John" || commoner == "Tom");

    const std::vector<std::string> before = HUMAN_NAMES;
    load_name_registry("names_registry_missing.txt");
    CHECK(HUMAN_NAMES == before);

    std::remove(path);
    load_name_registry("data/names.txt");
    CHECK(NOBLE_NAMES.size() >= static_cast<size_t>(24));
    CHECK(std::find(NOBLE_NAMES.begin(), NOBLE_NAMES.end(), "罗兰") != NOBLE_NAMES.end());
    CHECK(std::find(COMMONER_NAMES.begin(), COMMONER_NAMES.end(), "约翰") != COMMONER_NAMES.end());
    CHECK(std::find(COMMONER_TITLES.begin(), COMMONER_TITLES.end(), "铁锤") != COMMONER_TITLES.end());
    CHECK(std::find(KING_TITLES.begin(), KING_TITLES.end(), "万民之父") != KING_TITLES.end());
    CHECK(std::find(NOBLE_NAMES.begin(), NOBLE_NAMES.end(), "腓特烈") != NOBLE_NAMES.end());
    CHECK(std::find(NOBLE_NAMES.begin(), NOBLE_NAMES.end(), "博希蒙德") != NOBLE_NAMES.end());
    CHECK(std::find(COMMONER_NAMES.begin(), COMMONER_NAMES.end(), "格蕾塔") != COMMONER_NAMES.end());
    CHECK(std::find(COMMONER_TITLES.begin(), COMMONER_TITLES.end(), "补锅匠") != COMMONER_TITLES.end());
    CHECK(std::find(KING_TITLES.begin(), KING_TITLES.end(), "瘟疫之王") != KING_TITLES.end());
}
