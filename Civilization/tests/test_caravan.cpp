#include "test_framework.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "CaravanSystem.h"
#include "DiplomacySystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NameGenerator.h"
#include "TradeSystem.h"
#include "WorldData.h"
#include "contracts/MemorySnapshot.h"
#include "contracts/StateSerializers.h"

namespace {

Kingdom make_kingdom(int id, const std::string& name) {
    Kingdom k;
    k.id = id;
    k.name = name;
    k.alive = true;
    k.economy.gold = 200.0;
    k.ruler.name = name + "王";
    return k;
}

Settlement make_settlement(GameContext& ctx, Kingdom& k, int x, int y,
                           const std::string& name, double food, double metal,
                           double wood) {
    Settlement s(x, y, 100, false, name, 1.0, 1.0);
    found_settlement(ctx, s, k.id, 0);
    k.territory.settlements.push_back(s);
    ctx.trade.records[s.id].production.food = food;
    ctx.trade.records[s.id].production.metal = metal;
    ctx.trade.records[s.id].production.wood = wood;
    return s;
}

TradeLane make_lane(int id, const Settlement& a, const Settlement& b,
                    int kingdom_a, int kingdom_b) {
    TradeLane lane;
    lane.id = id;
    lane.from_id = a.id;
    lane.to_id = b.id;
    lane.from_kingdom = kingdom_a;
    lane.to_kingdom = kingdom_b;
    lane.status = RouteStatus::Active;
    lane.last_flow.food = 4.0;
    lane.last_flow.metal = 2.0;
    lane.last_flow.wood = 1.0;
    return lane;
}

TradeRoute make_route(int id, const Settlement& a, const Settlement& b,
                      const std::string& name) {
    TradeRoute route;
    route.id = id;
    route.city_a = a.id;
    route.city_b = b.id;
    route.name = name;
    route.wealth = 8.0;
    route.is_active = true;
    return route;
}

}  // namespace

TEST_CASE(caravan_sync_creates_named_geographic_trade_route) {
    NameGenerator::reset();
    GameContext ctx;
    ctx.resize_matrices(2);
    Kingdom a = make_kingdom(0, "甲国");
    Kingdom b = make_kingdom(1, "乙国");
    Settlement city_a = make_settlement(ctx, a, 10, 10, "铁锤高地", 10.0, 0.0, 1.0);
    Settlement city_b = make_settlement(ctx, b, 30, 30, "王都", 0.0, 8.0, 0.0);
    std::vector<Kingdom> kingdoms = {a, b};
    ctx.trade.routes.push_back(make_lane(1, city_a, city_b, 0, 1));

    CaravanSystem::sync_trade_routes(ctx, kingdoms, 4);

    CHECK_EQ(ctx.trade_routes.size(), static_cast<size_t>(1));
    if (!ctx.trade_routes.empty()) {
        const TradeRoute& route = ctx.trade_routes.front();
        CHECK(route.city_a == city_a.id || route.city_a == city_b.id);
        CHECK(route.city_b == city_a.id || route.city_b == city_b.id);
        CHECK(route.is_active);
        CHECK(route.wealth > 0.0);
        CHECK(route.name.find("铁锤高地") != std::string::npos);
        CHECK(route.name.find("王都") != std::string::npos);
    }
}

TEST_CASE(caravan_reaches_destination_and_pays_cargo_profit) {
    GameContext ctx;
    ctx.resize_matrices(2);
    Kingdom a = make_kingdom(0, "甲国");
    Kingdom b = make_kingdom(1, "乙国");
    Settlement city_a = make_settlement(ctx, a, 10, 10, "甲城", 10.0, 0.0, 0.0);
    Settlement city_b = make_settlement(ctx, b, 20, 20, "乙城", 0.0, 8.0, 0.0);
    std::vector<Kingdom> kingdoms = {a, b};
    ctx.trade.routes.push_back(make_lane(1, city_a, city_b, 0, 1));
    ctx.trade_routes.push_back(make_route(1, city_a, city_b, "甲城-乙城贸易线"));

    Caravan caravan;
    caravan.id = 1;
    caravan.route_id = 1;
    caravan.owner_kingdom = 0;
    caravan.cargo_value = 20.0;
    caravan.progress = 80;
    ctx.active_caravans.push_back(caravan);

    const double before = kingdoms[0].economy.gold;
    CaravanSystem::update_caravans(ctx, kingdoms, WorldData(), 1);

    CHECK(ctx.active_caravans.empty());
    CHECK(kingdoms[0].economy.gold > before);
}

TEST_CASE(caravan_raid_breaks_trade_treaty_starts_war_and_poisons_memory) {
    NameGenerator::reset();
    GameContext ctx;
    ctx.resize_matrices(2);
    ctx.current_turn = 20;
    ctx.diplomacyMatrix[0][1] = 60.0;
    ctx.diplomacyMatrix[1][0] = 60.0;

    Kingdom a = make_kingdom(0, "甲国");
    Kingdom b = make_kingdom(1, "乙国");
    Person ruler;
    ruler.id = ctx.add_person(Person());
    ruler.kingdom_id = 0;
    ruler.name = "甲王";
    ruler.is_alive = true;
    ctx.persons.back() = ruler;
    a.ruler.person_id = ruler.id;

    Settlement city_a = make_settlement(ctx, a, 10, 10, "铁锤高地", 10.0, 0.0, 0.0);
    Settlement city_b = make_settlement(ctx, b, 20, 20, "王都", 0.0, 8.0, 0.0);
    std::vector<Kingdom> kingdoms = {a, b};
    ctx.trade.routes.push_back(make_lane(1, city_a, city_b, 0, 1));
    TradeRoute route = make_route(1, city_a, city_b, "铁锤高地-王都贸易线");
    ctx.trade_routes.push_back(route);

    const int treaty_id = sign_treaty(ctx, kingdoms[0], kingdoms[1],
                                      TreatyType::TRADE, 20, 36);
    CHECK(treaty_id >= 0);
    CHECK(ctx.find_active_treaty(0, 1) != nullptr);

    Caravan caravan;
    caravan.id = 7;
    caravan.route_id = 1;
    caravan.owner_kingdom = 0;
    caravan.cargo_value = 25.0;
    caravan.progress = 40;
    const double gold_before = kingdoms[0].economy.gold;
    const double attacker_gold_before = kingdoms[1].economy.gold;
    const double pressure_before = ctx.persons.back().pressure;
    const size_t events_before = ctx.globalEventLog.size();

    const bool raided = CaravanSystem::raid_caravan(
        ctx, kingdoms, caravan, ctx.trade_routes.front(), 1, "乙国", 20);

    CHECK(raided);
    CHECK(ctx.globalEventLog.size() > events_before);
    CHECK(ctx.find_active_treaty(0, 1) == nullptr);
    CHECK(ctx.warMatrix[0][1] == 1);
    CHECK(kingdoms[0].economy.gold < gold_before);
    CHECK(kingdoms[1].economy.gold > attacker_gold_before);
    CHECK(ctx.persons.back().pressure > pressure_before);
    CHECK(ctx.persons.back().kingdom_relations[1] <= -100.0);
    CHECK(!ctx.persons.back().memory_event_ids.empty());

    const EventRecord& raid = ctx.globalEventLog[events_before];
    CHECK(raid.description.find("【商路被劫】") != std::string::npos);
    CHECK(raid.description.find("价值连城的货物化为灰烬") != std::string::npos);
    CHECK(raid.name.find("大劫案") != std::string::npos);
}

TEST_CASE(caravan_entities_roundtrip_through_snapshot) {
    TradeRoute route;
    route.id = 9;
    route.city_a = 3;
    route.city_b = 7;
    route.name = "铁锤高地-王都贸易线";
    route.wealth = 12.5;
    route.is_active = false;

    Caravan caravan;
    caravan.id = 4;
    caravan.route_id = 9;
    caravan.owner_kingdom = 2;
    caravan.cargo_value = 33.0;
    caravan.progress = 60;

    MemorySnapshotWriter writer;
    snapshot_detail::write_trade_route(writer, route);
    snapshot_detail::write_caravan(writer, caravan);
    MemorySnapshotReader reader(writer.bytes());
    const TradeRoute restored_route = snapshot_detail::read_trade_route(reader);
    const Caravan restored_caravan = snapshot_detail::read_caravan(reader);

    CHECK_EQ(restored_route.id, 9);
    CHECK_EQ(restored_route.city_a, 3);
    CHECK_EQ(restored_route.city_b, 7);
    CHECK(restored_route.name == route.name);
    CHECK(std::abs(restored_route.wealth - 12.5) < 1e-12);
    CHECK(!restored_route.is_active);
    CHECK_EQ(restored_caravan.id, 4);
    CHECK_EQ(restored_caravan.route_id, 9);
    CHECK_EQ(restored_caravan.owner_kingdom, 2);
    CHECK(std::abs(restored_caravan.cargo_value - 33.0) < 1e-12);
    CHECK_EQ(restored_caravan.progress, 60);
}
