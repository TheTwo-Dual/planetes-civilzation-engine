#include "test_framework.h"

#include "Constants.h"
#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "TradeSystem.h"
#include "WorldData.h"

namespace {

WorldData make_world(int w, int h) {
    return WorldData(w, h);
}

void fill_plain(WorldData& world, int x0, int y0, int x1, int y1) {
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            world.set(LAYER_TERRAIN, x, y, static_cast<double>(TerrainClass::LOW_PLAIN));
        }
    }
}

void claim_block(GameContext& ctx, int kingdom_id, int x0, int y0, int x1, int y1) {
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            ctx.ownerMap[y][x] = kingdom_id;
        }
    }
}

int chebyshev_tiles(int R) {
    return (2 * R + 1) * (2 * R + 1);
}

} // namespace

TEST_CASE(trade_plain_food_production_matches_radius) {
    GameContext ctx;
    ctx.init_maps(11, 11);
    WorldData world = make_world(11, 11);
    fill_plain(world, 0, 0, 10, 10);
    claim_block(ctx, 0, 3, 3, 7, 7);

    Kingdom k;
    k.id = 0;
    k.alive = true;
    Settlement s(5, 5, 10, true, "PlainKeep", 1.0, 1.0);
    found_settlement(ctx, s, k.id, 0);
    k.territory.settlements.push_back(s);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(k);

    const std::mt19937 rng_before = ctx.global_rng;
    update_trade(ctx, kingdoms, world, 0);
    CHECK(ctx.global_rng == rng_before);

    const SettlementRecord& rec = ctx.trade.records[s.id];
    const double expected_food =
        static_cast<double>(chebyshev_tiles(TradeBalance::kProdRadius)) *
        TradeBalance::kFoodPerPlainTile;
    CHECK_EQ(rec.production.food, expected_food);
    CHECK_EQ(rec.production.metal, 0.0);
    CHECK_EQ(rec.last_calc_turn, 0);
}

TEST_CASE(trade_mineral_metal_production_matches_deposit) {
    GameContext ctx;
    ctx.init_maps(11, 11);
    WorldData world = make_world(11, 11);
    fill_plain(world, 0, 0, 10, 10);
    claim_block(ctx, 0, 3, 3, 7, 7);
    world.set(LAYER_MINERAL, 6, 5, 3.0);
    world.set(LAYER_MINERAL, 4, 4, 2.0);

    Kingdom k;
    k.id = 0;
    k.alive = true;
    Settlement s(5, 5, 10, false, "MineTown", 0.3, 0.4);
    found_settlement(ctx, s, k.id, 0);
    k.territory.settlements.push_back(s);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(k);

    const std::mt19937 rng_before = ctx.global_rng;
    update_trade(ctx, kingdoms, world, 1);
    CHECK(ctx.global_rng == rng_before);

    const SettlementRecord& rec = ctx.trade.records[s.id];
    const double expected_metal =
        (3.0 + 2.0) * TradeBalance::kMetalPerMineralUnit;
    CHECK_EQ(rec.production.metal, expected_metal);
    CHECK_EQ(rec.production.food,
             static_cast<double>(chebyshev_tiles(TradeBalance::kProdRadius)) *
             TradeBalance::kFoodPerPlainTile);
}

TEST_CASE(trade_production_skips_unowned_and_foreign_tiles) {
    GameContext ctx;
    ctx.init_maps(11, 11);
    WorldData world = make_world(11, 11);
    fill_plain(world, 0, 0, 10, 10);
    claim_block(ctx, 0, 3, 3, 7, 7);
    ctx.ownerMap[6][5] = -1;
    ctx.ownerMap[4][5] = 1;
    world.set(LAYER_MINERAL, 5, 6, 9.0);
    world.set(LAYER_MINERAL, 5, 4, 9.0);
    world.set(LAYER_MINERAL, 5, 5, 1.0);

    Kingdom k;
    k.id = 0;
    k.alive = true;
    Settlement s(5, 5, 10, true, "Border", 1.0, 1.0);
    found_settlement(ctx, s, k.id, 0);
    k.territory.settlements.push_back(s);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(k);
    update_trade(ctx, kingdoms, world, 0);

    const SettlementRecord& rec = ctx.trade.records[s.id];
    CHECK_EQ(rec.production.metal, 1.0 * TradeBalance::kMetalPerMineralUnit);
    CHECK_EQ(rec.production.food,
             static_cast<double>(chebyshev_tiles(TradeBalance::kProdRadius) - 2) *
             TradeBalance::kFoodPerPlainTile);
}

TEST_CASE(trade_production_is_cached_until_interval) {
    GameContext ctx;
    ctx.init_maps(11, 11);
    WorldData world = make_world(11, 11);
    fill_plain(world, 0, 0, 10, 10);
    claim_block(ctx, 0, 3, 3, 7, 7);

    Kingdom k;
    k.id = 0;
    k.alive = true;
    Settlement s(5, 5, 10, true, "Cache", 1.0, 1.0);
    found_settlement(ctx, s, k.id, 0);
    k.territory.settlements.push_back(s);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(k);
    update_trade(ctx, kingdoms, world, 0);
    CHECK_EQ(ctx.trade.records[s.id].last_calc_turn, 0);
    CHECK_EQ(ctx.trade.records[s.id].production.metal, 0.0);

    world.set(LAYER_MINERAL, 5, 5, 4.0);
    update_trade(ctx, kingdoms, world, 4);
    CHECK_EQ(ctx.trade.records[s.id].last_calc_turn, 0);
    CHECK_EQ(ctx.trade.records[s.id].production.metal, 0.0);

    update_trade(ctx, kingdoms, world, 5);
    CHECK_EQ(ctx.trade.records[s.id].last_calc_turn, 5);
    CHECK_EQ(ctx.trade.records[s.id].production.metal, 4.0);
}

TEST_CASE(trade_production_clamps_map_edge) {
    GameContext ctx;
    ctx.init_maps(8, 8);
    WorldData world = make_world(8, 8);
    fill_plain(world, 0, 0, 7, 7);
    claim_block(ctx, 0, 0, 0, 7, 7);

    Kingdom k;
    k.id = 0;
    k.alive = true;
    Settlement s(0, 0, 10, true, "Corner", 1.0, 1.0);
    found_settlement(ctx, s, k.id, 0);
    k.territory.settlements.push_back(s);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(k);
    update_trade(ctx, kingdoms, world, 0);

    const int R = TradeBalance::kProdRadius;
    const int tiles = (R + 1) * (R + 1);
    CHECK_EQ(ctx.trade.records[s.id].production.food,
             static_cast<double>(tiles) * TradeBalance::kFoodPerPlainTile);
}
