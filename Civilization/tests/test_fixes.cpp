#include "test_framework.h"

#include <cmath>
#include <vector>

#include "Common.h"
#include "Constants.h"
#include "DiplomacySystem.h"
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
