#include "test_framework.h"

#include <cstdlib>
#include <vector>

#include "Enums.h"
#include "GameContext.h"
#include "RoadSystem.h"
#include "WorldData.h"

TEST_CASE(astar_path_shapes) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    WorldData world(WORLD_WIDTH, WORLD_HEIGHT);
    for (int y = 0; y < WORLD_HEIGHT; ++y) {
        for (int x = 0; x < WORLD_WIDTH; ++x) {
            world.set(LAYER_ELEVATION, x, y, 1.0);
            world.set(LAYER_SLOPE, x, y, 0.0);
        }
    }

    std::vector<Position> path;
    bool ok = astar_find_path(ctx, 10, 10, 40, 10, world, path);
    CHECK(ok);
    CHECK_EQ(static_cast<int>(path.size()), 30);
    if (!path.empty()) {
        CHECK_EQ(path.back().x, 40);
        CHECK_EQ(path.back().y, 10);
    }
    for (size_t i = 1; i < path.size(); ++i) {
        int step = std::abs(path[i].x - path[i - 1].x) + std::abs(path[i].y - path[i - 1].y);
        CHECK_EQ(step, 1);
    }

    path.clear();
    ok = astar_find_path(ctx, 5, 5, 5, 5, world, path);
    CHECK(ok);
    CHECK(path.empty());

    path.clear();
    ok = astar_find_path(ctx, -1, 0, 10, 10, world, path);
    CHECK(!ok);
}
