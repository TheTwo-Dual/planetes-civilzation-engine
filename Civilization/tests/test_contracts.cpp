// ============================================================
// test_contracts.cpp - contract layer tests
//
// Verifies that the read-only contract adapters return exactly the
// values held in the underlying storage for in-range indices, and
// neutral values for out-of-range indices.
// ============================================================
#include "test_framework.h"

#include <cmath>
#include <string>

#include "Constants.h"
#include "Common.h"
#include "Types.h"
#include "Kingdom.h"
#include "GameContext.h"
#include "contracts/ContractAdapters.h"

TEST_CASE(contracts_world_query_adapter) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    WorldQueryAdapter world(ctx);

    CHECK_EQ(world.width(), WORLD_WIDTH);
    CHECK_EQ(world.height(), WORLD_HEIGHT);
    CHECK(world.inside(0, 0));
    CHECK(!world.inside(-1, 0));
    CHECK(!world.inside(WORLD_WIDTH, 0));

    ctx.ownerMap[3][4] = 7;
    ctx.controlMap[3][4] = 0.5;
    ctx.roadMap[3][4] = 1;
    ctx.cultureMap[3][4] = {{1.0, 2.0, 3.0, 4.0}};

    CHECK_EQ(world.owner_at(4, 3), 7);
    CHECK(std::abs(world.control_at(4, 3) - 0.5) < 1e-12);
    CHECK_EQ(world.road_at(4, 3), 1);
    CHECK(std::abs(world.culture_at(4, 3)[2] - 3.0) < 1e-12);

    CHECK_EQ(world.owner_at(-1, 0), -1);
    CHECK(std::abs(world.control_at(0, -1)) < 1e-12);
    CHECK_EQ(world.owner_at(WORLD_WIDTH, 0), -1);
}

TEST_CASE(contracts_war_query_adapter) {
    GameContext ctx;
    ctx.resize_matrices(3);
    WarQueryAdapter war(ctx);

    CHECK(!war.is_at_war(0, 1));
    CHECK_EQ(war.war_count(0), 0);
    CHECK_EQ(war.kingdom_count(), 3);

    ctx.warMatrix[0][1] = 1;
    CHECK(war.is_at_war(0, 1));
    CHECK(war.is_at_war(1, 0));
    CHECK_EQ(war.war_count(0), 1);

    // A stray self-entry must never be counted as a war.
    ctx.warMatrix[0][0] = 1;
    CHECK_EQ(war.war_count(0), 1);
    ctx.warMatrix[0][0] = 0;

    ctx.warStateMatrix[0][1].exhaustion = 0.25;
    CHECK(std::abs(war.war_state(0, 1).exhaustion - 0.25) < 1e-12);

    CHECK(!war.is_at_war(-1, 0));
    CHECK_EQ(war.war_count(99), 0);
    CHECK(std::abs(war.war_state(99, 99).exhaustion) < 1e-12);
}

TEST_CASE(contracts_diplomacy_query_adapter) {
    GameContext ctx;
    ctx.resize_matrices(3);
    DiplomacyQueryAdapter diplo(ctx);

    CHECK(std::abs(diplo.relation(0, 1) - Balance::DEFAULT_DIPLOMACY) < 1e-12);
    CHECK(!diplo.allied(0, 1));

    ctx.diplomacyMatrix[0][1] = 0.42;
    ctx.allianceMatrix[0][1] = true;
    CHECK(std::abs(diplo.relation(0, 1) - 0.42) < 1e-12);
    CHECK(diplo.allied(0, 1));
    CHECK(!diplo.allied(2, 0));

    CHECK(std::abs(diplo.relation(99, 0) - Balance::DEFAULT_DIPLOMACY) < 1e-12);
    CHECK(!diplo.allied(99, 0));
}

TEST_CASE(contracts_kingdom_query_adapter) {
    Kingdom k;
    k.id = 5;
    k.name = "Testia";
    k.alive = true;
    k.military.infantry = 12.0;
    k.population.food = 34.0;
    k.economy.gold = 56.0;
    k.politics.stability = 78.0;
    k.tech.level = 1.5;
    k.territory.settlements.push_back(Settlement(1, 2, 10, true, "Cap", 1.0, 1.0));
    k.territory.tiles.insert(linear_index(2, 3, WORLD_WIDTH));

    KingdomQueryAdapter self(k);
    CHECK_EQ(self.id(), 5);
    CHECK(self.name() == "Testia");
    CHECK(self.alive());
    CHECK_EQ(self.total_population(), 10);
    CHECK(std::abs(self.army() - 12.0) < 1e-12);
    CHECK(std::abs(self.food() - 34.0) < 1e-12);
    CHECK(std::abs(self.gold() - 56.0) < 1e-12);
    CHECK(std::abs(self.stability() - 78.0) < 1e-12);
    CHECK(std::abs(self.tech_level() - 1.5) < 1e-12);
    CHECK_EQ(static_cast<int>(self.territory().size()), 1);
    CHECK_EQ(static_cast<int>(self.settlements().size()), 1);
}

TEST_CASE(contracts_adapters_match_direct_access) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(3);
    ctx.ownerMap[10][11] = 3;
    ctx.controlMap[10][11] = 0.75;
    ctx.warMatrix[1][2] = 1;
    ctx.diplomacyMatrix[1][2] = 0.3;

    WorldQueryAdapter world(ctx);
    WarQueryAdapter war(ctx);
    DiplomacyQueryAdapter diplo(ctx);

    for (int y = 0; y < WORLD_HEIGHT; y += 137) {
        for (int x = 0; x < WORLD_WIDTH; x += 149) {
            CHECK_EQ(world.owner_at(x, y), ctx.ownerMap[y][x]);
        }
    }
    CHECK_EQ(world.control_at(11, 10), ctx.controlMap[10][11]);
    CHECK_EQ(war.is_at_war(1, 2), ctx.warMatrix[1][2] != 0);
    CHECK_EQ(war.war_count(1), 1);
    CHECK(std::abs(diplo.relation(1, 2) - ctx.diplomacyMatrix[1][2]) < 1e-12);
}

TEST_CASE(contracts_trade_query_adapter) {
    GameContext ctx;
    TradeQueryAdapter q(ctx);
    CHECK_EQ(q.route_count(), 0);
    CHECK_EQ(q.settlement_count(), 0);
    CHECK(q.route_between(1, 2) == nullptr);
    CHECK(q.settlement(1) == nullptr);

    SettlementRecord rec;
    rec.id = 7;
    rec.name = "Hub";
    ctx.trade.records[7] = rec;
    TradeRoute r;
    r.id = 1;
    r.from_id = 7;
    r.to_id = 8;
    r.status = RouteStatus::Active;
    ctx.trade.routes.push_back(r);

    CHECK_EQ(q.settlement_count(), 1);
    CHECK_EQ(q.route_count(), 1);
    CHECK(q.settlement(7) != nullptr);
    CHECK(q.route_between(7, 8) != nullptr);
    CHECK(q.route_between(8, 7) != nullptr);
}
