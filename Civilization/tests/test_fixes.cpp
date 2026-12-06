#include "test_framework.h"

#include <cmath>
#include <vector>

#include "Common.h"
#include "Constants.h"
#include "DiplomacySystem.h"
#include "DataRegistry.h"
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
