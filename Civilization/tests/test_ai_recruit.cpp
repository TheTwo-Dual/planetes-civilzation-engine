#include "test_framework.h"

#include "Constants.h"
#include "EconomySystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "WorldData.h"

TEST_CASE(test_ai_recruit_composition) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(1);

    Kingdom k;
    k.id = 0;
    k.alive = true;
    k.economy.gold = 5000.0;
    k.population.food = 5000.0;
    k.personality.aggression = 0.85;
    k.personality.industriousness = 1.0;
    k.politics.stability = 80.0;
    k.military.infantry = 0.0;
    k.military.cavalry = 0.0;
    k.military.archers = 0.0;
    k.territory.settlements.push_back(Settlement(3, 3, 2000, true, "Keep", 1.0, 1.0));

    WorldData world(8, 8);
    recruit_army(ctx, k, 1);
    CHECK(k.military.cavalry > 0.0);
    CHECK(k.military.army() > 0.0);
    CHECK(k.economy.gold < 5000.0);
}
