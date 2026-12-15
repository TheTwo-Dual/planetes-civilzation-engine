#include "test_framework.h"

#include <cmath>
#include <random>
#include <sstream>
#include <string>

#include "GameContext.h"
#include "Kingdom.h"
#include "TradeSystem.h"
#include "WorldData.h"
#include "contracts/ContractAdapters.h"

TEST_CASE(settlement_id_defaults_unassigned) {
    Settlement s;
    CHECK_EQ(s.id, -1);
}

TEST_CASE(settlement_ids_are_monotonic_and_skip_rng) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.alive = true;

    Settlement a(1, 1, 10, true, "A", 1.0, 1.0);
    found_settlement(ctx, a, k.id, 0);
    Settlement b(2, 2, 10, false, "B", 0.3, 0.4);
    found_settlement(ctx, b, k.id, 1);

    CHECK_EQ(a.id, 1);
    CHECK_EQ(b.id, 2);
    CHECK_EQ(ctx.trade.next_settlement_id, 3);
    CHECK_EQ(ctx.trade.records[a.id].founded_turn, 0);
    CHECK_EQ(ctx.trade.records[b.id].founded_turn, 1);
}

TEST_CASE(reconcile_marks_ruin_without_dropping_history) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.alive = true;

    Settlement a(1, 1, 10, true, "Keep", 1.0, 1.0);
    found_settlement(ctx, a, k.id, 3);
    k.territory.settlements.push_back(a);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(k);
    update_trade(ctx, kingdoms, WorldData(), 4);
    CHECK_EQ(ctx.trade.records[a.id].fallen_turn, -1);
    CHECK_EQ(ctx.trade.records[a.id].last_seen_turn, 4);

    kingdoms[0].territory.settlements.clear();
    update_trade(ctx, kingdoms, WorldData(), 9);
    CHECK_EQ(ctx.trade.records[a.id].fallen_turn, 9);
    CHECK_EQ(ctx.trade.records[a.id].founded_turn, 3);
    CHECK(ctx.trade.records[a.id].name == "Keep");
}

TEST_CASE(reconcile_updates_owner_without_resetting_history) {
    GameContext ctx;
    Kingdom a;
    a.id = 0;
    a.alive = true;
    Kingdom b;
    b.id = 1;
    b.alive = true;

    Settlement s(5, 5, 20, false, "Border", 0.3, 0.4);
    found_settlement(ctx, s, a.id, 2);
    a.territory.settlements.push_back(s);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(a);
    kingdoms.push_back(b);
    update_trade(ctx, kingdoms, WorldData(), 2);
    CHECK_EQ(ctx.trade.records[s.id].kingdom_id, 0);
    CHECK_EQ(ctx.trade.records[s.id].founded_turn, 2);

    kingdoms[0].territory.settlements.clear();
    kingdoms[1].territory.settlements.push_back(s);
    update_trade(ctx, kingdoms, WorldData(), 8);
    CHECK_EQ(ctx.trade.records[s.id].kingdom_id, 1);
    CHECK_EQ(ctx.trade.records[s.id].founded_turn, 2);
    CHECK_EQ(ctx.trade.records[s.id].fallen_turn, -1);
    CHECK_EQ(ctx.trade.records[s.id].last_calc_turn, 8);
}

TEST_CASE(trade_event_history_is_capped) {
    TradeState trade;
    for (int i = 0; i < 1200; ++i) {
        record_trade_event(trade, 1, i, TradeEventType::Interrupted, InterruptReason::War);
    }
    CHECK_EQ(trade.events.size(), TradeState::kMaxEvents);
    CHECK_EQ(trade.events.front().turn, 200);
    CHECK_EQ(trade.events.back().turn, 1199);
}

TEST_CASE(find_settlement_by_stable_id) {
    Kingdom k;
    Settlement a(1, 1, 10, true, "A", 1.0, 1.0);
    a.id = 7;
    Settlement b(2, 2, 10, false, "B", 0.3, 0.4);
    b.id = 11;
    k.territory.settlements.push_back(a);
    k.territory.settlements.push_back(b);
    CHECK_EQ(find_settlement_by_id(k, 11)->name, std::string("B"));
    CHECK(find_settlement_by_id(k, 99) == nullptr);
}

namespace {

struct MatchFixture {
    GameContext ctx;
    std::vector<Kingdom> kingdoms;
    Settlement a;
    Settlement b;

    MatchFixture() : a(1, 1, 10, true, "Farm", 1.0, 1.0),
                     b(8, 8, 10, false, "Mine", 0.3, 0.4) {
        kingdoms.resize(2);
        kingdoms[0].id = 0;
        kingdoms[0].alive = true;
        kingdoms[0].economy.gold = 100.0;
        kingdoms[1].id = 1;
        kingdoms[1].alive = true;
        kingdoms[1].economy.gold = 100.0;
        ctx.resize_matrices(2);
        found_settlement(ctx, a, 0, 0);
        found_settlement(ctx, b, 1, 0);
        kingdoms[0].territory.settlements.push_back(a);
        kingdoms[1].territory.settlements.push_back(b);
        ctx.trade.records[a.id].production.food = 10.0;
        ctx.trade.records[a.id].production.metal = 0.0;
        ctx.trade.records[b.id].production.food = 0.0;
        ctx.trade.records[b.id].production.metal = 8.0;
        ctx.trade.records[a.id].last_calc_turn = 1;
        ctx.trade.records[b.id].last_calc_turn = 1;
    }
};

} // namespace

TEST_CASE(trade_match_creates_active_route_without_rng_or_gold) {
    MatchFixture fx;
    const std::mt19937 rng_before = fx.ctx.global_rng;
    const double gold0 = fx.kingdoms[0].economy.gold;
    const double gold1 = fx.kingdoms[1].economy.gold;

    update_trade(fx.ctx, fx.kingdoms, WorldData(), 2);
    CHECK_EQ(fx.ctx.trade.routes.size(), static_cast<size_t>(0));

    update_trade(fx.ctx, fx.kingdoms, WorldData(), 5);
    CHECK_EQ(fx.ctx.trade.routes.size(), static_cast<size_t>(1));
    CHECK(fx.ctx.trade.routes[0].status == RouteStatus::Active);
    CHECK_EQ(fx.ctx.trade.routes[0].from_id, fx.a.id);
    CHECK_EQ(fx.ctx.trade.routes[0].to_id, fx.b.id);
    CHECK(fx.ctx.global_rng == rng_before);
    CHECK(fx.kingdoms[0].economy.gold > gold0);
    CHECK(fx.kingdoms[1].economy.gold > gold1);
}

TEST_CASE(trade_match_skips_war_and_low_diplomacy) {
    MatchFixture war_fx;
    war_fx.ctx.warMatrix[0][1] = 1;
    war_fx.ctx.warMatrix[1][0] = 1;
    update_trade(war_fx.ctx, war_fx.kingdoms, WorldData(), 5);
    CHECK_EQ(war_fx.ctx.trade.routes.size(), static_cast<size_t>(0));

    MatchFixture diplo_fx;
    diplo_fx.ctx.diplomacyMatrix[0][1] = TradeBalance::kDiplomacyThreshold - 1.0;
    diplo_fx.ctx.diplomacyMatrix[1][0] = TradeBalance::kDiplomacyThreshold - 1.0;
    update_trade(diplo_fx.ctx, diplo_fx.kingdoms, WorldData(), 5);
    CHECK_EQ(diplo_fx.ctx.trade.routes.size(), static_cast<size_t>(0));
}

TEST_CASE(trade_match_skips_identical_production) {
    MatchFixture fx;
    fx.ctx.trade.records[fx.b.id].production = fx.ctx.trade.records[fx.a.id].production;
    update_trade(fx.ctx, fx.kingdoms, WorldData(), 5);
    CHECK_EQ(fx.ctx.trade.routes.size(), static_cast<size_t>(0));
}

TEST_CASE(trade_war_interrupts_and_peace_resumes_same_route) {
    MatchFixture fx;
    CommandResult ok = establish_trade_route(fx.ctx, fx.a.id, fx.b.id, 3);
    CHECK(ok.success());
    CHECK(fx.ctx.trade.routes[0].status == RouteStatus::Active);
    const int route_id = fx.ctx.trade.routes[0].id;
    const double gold0 = fx.kingdoms[0].economy.gold;
    const double gold1 = fx.kingdoms[1].economy.gold;
    const std::mt19937 rng_before = fx.ctx.global_rng;

    fx.ctx.warMatrix[0][1] = 1;
    fx.ctx.warMatrix[1][0] = 1;
    update_trade(fx.ctx, fx.kingdoms, WorldData(), 6);
    CHECK_EQ(fx.ctx.trade.routes.size(), static_cast<size_t>(1));
    CHECK_EQ(fx.ctx.trade.routes[0].id, route_id);
    CHECK(fx.ctx.trade.routes[0].status == RouteStatus::Interrupted);
    CHECK(fx.ctx.trade.routes[0].reason == InterruptReason::War);
    CHECK_EQ(fx.ctx.trade.routes[0].interrupted_turn, 6);
    CHECK(fx.ctx.trade.events.back().type == TradeEventType::Interrupted);
    CHECK(fx.ctx.trade.events.back().reason == InterruptReason::War);
    CHECK_EQ(fx.kingdoms[0].economy.gold, gold0);
    CHECK_EQ(fx.kingdoms[1].economy.gold, gold1);

    fx.ctx.warMatrix[0][1] = 0;
    fx.ctx.warMatrix[1][0] = 0;
    fx.ctx.trade.records[fx.a.id].production.food = 10.0;
    fx.ctx.trade.records[fx.a.id].production.metal = 0.0;
    fx.ctx.trade.records[fx.b.id].production.food = 0.0;
    fx.ctx.trade.records[fx.b.id].production.metal = 8.0;
    fx.ctx.trade.records[fx.a.id].last_calc_turn = 6;
    fx.ctx.trade.records[fx.b.id].last_calc_turn = 6;
    update_trade(fx.ctx, fx.kingdoms, WorldData(), 8);
    CHECK_EQ(fx.ctx.trade.routes.size(), static_cast<size_t>(1));
    CHECK_EQ(fx.ctx.trade.routes[0].id, route_id);
    CHECK(fx.ctx.trade.routes[0].status == RouteStatus::Active);
    CHECK(fx.ctx.trade.routes[0].reason == InterruptReason::None);
    CHECK_EQ(fx.ctx.trade.routes[0].interrupted_turn, -1);
    CHECK_EQ(fx.ctx.trade.routes[0].last_active_turn, 8);
    CHECK(fx.ctx.trade.events.back().type == TradeEventType::Resumed);
    CHECK(fx.ctx.global_rng == rng_before);
    CHECK(fx.kingdoms[0].economy.gold > gold0);
    CHECK(fx.kingdoms[1].economy.gold > gold1);
}

TEST_CASE(trade_active_route_adds_gold) {
    MatchFixture fx;
    CHECK(establish_trade_route(fx.ctx, fx.a.id, fx.b.id, 3).success());
    const double gold0 = fx.kingdoms[0].economy.gold;
    const double gold1 = fx.kingdoms[1].economy.gold;
    const std::mt19937 rng_before = fx.ctx.global_rng;

    update_trade(fx.ctx, fx.kingdoms, WorldData(), 4);

    CHECK(fx.ctx.trade.routes[0].status == RouteStatus::Active);
    CHECK(fx.kingdoms[0].economy.gold > gold0);
    CHECK(fx.kingdoms[1].economy.gold > gold1);
    CHECK(std::abs((fx.kingdoms[0].economy.gold - gold0) - (fx.kingdoms[1].economy.gold - gold1)) < 1e-12);
    CHECK(fx.kingdoms[0].economy.gold - gold0 <= TradeBalance::kMaxProfitPerRoute + 1e-12);
    CHECK(fx.ctx.global_rng == rng_before);
}

TEST_CASE(trade_snapshot_emits_sre_rows) {
    MatchFixture fx;
    CHECK(establish_trade_route(fx.ctx, fx.a.id, fx.b.id, 3).success());
    update_trade(fx.ctx, fx.kingdoms, WorldData(), 4);

    std::ostringstream out;
    write_trade_snapshot(out, fx.ctx.trade);
    const std::string text = out.str();
    CHECK(text.find("TRADE v1\n") == 0);
    CHECK(text.find("\nM ") != std::string::npos);
    CHECK(text.find("\nS ") != std::string::npos);
    CHECK(text.find("\nR ") != std::string::npos);
    CHECK(text.find("\nE ") != std::string::npos);
}

TEST_CASE(trade_diplomacy_drop_interrupts_route) {
    MatchFixture fx;
    CHECK(establish_trade_route(fx.ctx, fx.a.id, fx.b.id, 3).success());
    fx.ctx.diplomacyMatrix[0][1] = TradeBalance::kDiplomacyThreshold - 1.0;
    fx.ctx.diplomacyMatrix[1][0] = TradeBalance::kDiplomacyThreshold - 1.0;
    update_trade(fx.ctx, fx.kingdoms, WorldData(), 4);
    CHECK(fx.ctx.trade.routes[0].status == RouteStatus::Interrupted);
    CHECK(fx.ctx.trade.routes[0].reason == InterruptReason::Diplomacy);
    CHECK(fx.ctx.trade.events.back().type == TradeEventType::Interrupted);

    fx.ctx.diplomacyMatrix[0][1] = TradeBalance::kDiplomacyThreshold;
    fx.ctx.diplomacyMatrix[1][0] = TradeBalance::kDiplomacyThreshold;
    update_trade(fx.ctx, fx.kingdoms, WorldData(), 7);
    CHECK(fx.ctx.trade.routes[0].status == RouteStatus::Active);
    CHECK(fx.ctx.trade.events.back().type == TradeEventType::Resumed);
}

TEST_CASE(trade_query_adapter_reads_routes) {
    MatchFixture fx;
    CommandResult ok = establish_trade_route(fx.ctx, fx.a.id, fx.b.id, 3);
    CHECK(ok.success());
    TradeQueryAdapter q(fx.ctx);
    CHECK_EQ(q.route_count(), 1);
    CHECK_EQ(q.settlement_count(), 2);
    CHECK(q.route_between(fx.a.id, fx.b.id) != nullptr);
    CHECK(q.settlement(fx.a.id) != nullptr);
    CHECK(q.settlement(99) == nullptr);
}

TEST_CASE(test_route_limit) {
    GameContext ctx;
    ctx.resize_matrices(2);
    std::vector<Kingdom> kingdoms(2);
    kingdoms[0].id = 0;
    kingdoms[0].alive = true;
    kingdoms[1].id = 1;
    kingdoms[1].alive = true;

    Settlement a(1, 1, 10, true, "Farm", 1.0, 1.0);
    Settlement b(8, 8, 10, false, "Mine", 0.3, 0.4);
    found_settlement(ctx, a, 0, 0);
    found_settlement(ctx, b, 1, 0);
    kingdoms[0].territory.settlements.push_back(a);
    kingdoms[1].territory.settlements.push_back(b);
    ctx.trade.records[a.id].production.food = 5.0;
    ctx.trade.records[b.id].production.metal = 5.0;
    ctx.trade.records[a.id].last_calc_turn = 1;
    ctx.trade.records[b.id].last_calc_turn = 1;

    for (int i = 0; i < TradeBalance::kMaxActiveRoutesPerSettlement; ++i) {
        Settlement extra(10 + i, 10, 10, false, "X", 0.3, 0.4);
        found_settlement(ctx, extra, 0, 0);
        kingdoms[0].territory.settlements.push_back(extra);
        ctx.trade.records[extra.id].production.wood = 4.0;
        ctx.trade.records[extra.id].last_calc_turn = 1;
        CHECK(establish_trade_route(ctx, a.id, extra.id, 1).success());
        CHECK(establish_trade_route(ctx, b.id, extra.id, 1).success());
    }
    CHECK_EQ(ctx.trade.routes.size(), static_cast<size_t>(10));
    CHECK(find_trade_route(ctx.trade, a.id, b.id) == nullptr);

    const std::mt19937 rng_before = ctx.global_rng;
    update_trade(ctx, kingdoms, WorldData(), 5);
    CHECK(find_trade_route(ctx.trade, a.id, b.id) == nullptr);
    CHECK(ctx.global_rng == rng_before);
}

TEST_CASE(test_market_price_dynamic) {
    GameContext glut_ctx;
    Kingdom glut_k;
    glut_k.id = 0;
    glut_k.alive = true;
    Settlement glut_s(1, 1, 1, true, "Farm", 1.0, 1.0);
    found_settlement(glut_ctx, glut_s, 0, 0);
    glut_k.territory.settlements.push_back(glut_s);
    glut_ctx.trade.records[glut_s.id].production.food = 100.0;
    std::vector<Kingdom> glut_ks;
    glut_ks.push_back(glut_k);
    const double glut_start = glut_ctx.trade.price_food;
    const double glut_floor = TradeBalance::kFoodBasePrice * TradeBalance::kPriceFloorMul;
    update_market_prices(glut_ctx, glut_ks, 0);
    CHECK(glut_ctx.trade.price_food < glut_start);
    CHECK(glut_ctx.trade.price_food > glut_floor);

    GameContext famine_ctx;
    Kingdom famine_k;
    famine_k.id = 0;
    famine_k.alive = true;
    Settlement famine_s(1, 1, 10000, true, "City", 1.0, 1.0);
    found_settlement(famine_ctx, famine_s, 0, 0);
    famine_k.territory.settlements.push_back(famine_s);
    famine_ctx.trade.records[famine_s.id].production.food = 0.0;
    std::vector<Kingdom> famine_ks;
    famine_ks.push_back(famine_k);
    const double famine_start = famine_ctx.trade.price_food;
    const double famine_ceil = TradeBalance::kFoodBasePrice * TradeBalance::kPriceCeilMul;
    update_market_prices(famine_ctx, famine_ks, 0);
    CHECK(famine_ctx.trade.price_food > famine_start);
    CHECK(famine_ctx.trade.price_food < famine_ceil);
}

TEST_CASE(test_market_price_changes_route_profit) {
    MatchFixture cheap;
    CHECK(establish_trade_route(cheap.ctx, cheap.a.id, cheap.b.id, 3).success());
    const double gold0 = cheap.kingdoms[0].economy.gold;
    update_trade(cheap.ctx, cheap.kingdoms, WorldData(), 4);
    const double cheap_gain = cheap.kingdoms[0].economy.gold - gold0;

    MatchFixture dear;
    dear.kingdoms[0].territory.settlements[0].population = 10000;
    dear.kingdoms[1].territory.settlements[0].population = 10000;
    CHECK(establish_trade_route(dear.ctx, dear.a.id, dear.b.id, 3).success());
    const double gold1 = dear.kingdoms[0].economy.gold;
    update_trade(dear.ctx, dear.kingdoms, WorldData(), 4);
    const double dear_gain = dear.kingdoms[0].economy.gold - gold1;

    CHECK(cheap_gain > 0.0);
    CHECK(dear_gain > cheap_gain + 1e-12);
    CHECK(dear_gain <= TradeBalance::kMaxProfitPerRoute + 1e-12);
}

TEST_CASE(test_market_price_smooth) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.alive = true;
    Settlement s(1, 1, 25, true, "Farm", 1.0, 1.0);
    found_settlement(ctx, s, 0, 0);
    k.territory.settlements.push_back(s);
    ctx.trade.records[s.id].production.food = 10.0;
    ctx.trade.price_food = 1.0;
    std::vector<Kingdom> ks;
    ks.push_back(k);

    update_market_prices(ctx, ks, 0);
    double expected = 1.0 + (5.0 - 1.0) * TradeBalance::kPriceSmooth;
    expected += (TradeBalance::kFoodBasePrice - expected) * TradeBalance::kPriceMeanReversion;
    CHECK(std::abs(ctx.trade.price_food - expected) < 1e-12);
    CHECK(ctx.trade.price_food < 5.0);

    double prev = ctx.trade.price_food;
    for (int i = 0; i < 10; ++i) {
        update_market_prices(ctx, ks, 0);
        CHECK(ctx.trade.price_food + 1e-12 >= prev);
        CHECK(ctx.trade.price_food < 5.0);
        prev = ctx.trade.price_food;
    }
    CHECK(ctx.trade.price_food > expected + 1e-12);
}
