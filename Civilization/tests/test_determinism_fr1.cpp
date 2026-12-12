#include "test_framework.h"

#include <cmath>
#include <sstream>
#include <string>

#include "CultureWeight.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "SystemCalc.h"
#include "TradeState.h"
#include "TradeSystem.h"
#include "Types.h"
#include "UtilityEvaluator.h"

namespace {

Settlement make_city(int id, const std::string& name) {
    Settlement city(10 + id, 10, 100, false, name, 1.0, 1.0);
    city.id = id;
    city.tier = 2;
    return city;
}

SettlementRecord make_record(int id, int kingdom_id) {
    SettlementRecord record;
    record.id = id;
    record.kingdom_id = kingdom_id;
    record.name = "city-" + std::to_string(id);
    record.pos = Position(id, id);
    record.founded_turn = 1;
    record.last_seen_turn = 2;
    record.production.food = static_cast<double>(id);
    return record;
}

}  // namespace

TEST_CASE(fr1_ordered_containers_are_insertion_order_independent) {
    // Religion maps: same contents, opposite insertion order.
    Settlement a = make_city(1, "a");
    Settlement b = make_city(2, "b");
    a.local_religions[ReligionType::PAGAN] = 0.4;
    a.local_religions[ReligionType::MONOTHEIST] = 0.6;
    b.local_religions[ReligionType::MONOTHEIST] = 0.6;
    b.local_religions[ReligionType::PAGAN] = 0.4;

    CHECK(CultureWeightSystem::dominant_local_religion(
              a, ReligionType::PAGAN) ==
          CultureWeightSystem::dominant_local_religion(
              b, ReligionType::PAGAN));
    CHECK(std::abs(CultureWeightSystem::dominant_local_religion_share(a) -
                   CultureWeightSystem::dominant_local_religion_share(b)) < 1e-12);
    CHECK(std::abs(CultureWeightSystem::heresy_rate(a, ReligionType::PAGAN) -
                   CultureWeightSystem::heresy_rate(b, ReligionType::PAGAN)) < 1e-12);

    // Trade records: snapshot output must not depend on insertion order.
    TradeState t1;
    TradeState t2;
    t1.records[2] = make_record(2, 0);
    t1.records[1] = make_record(1, 1);
    t2.records[1] = make_record(1, 1);
    t2.records[2] = make_record(2, 0);
    std::ostringstream out1;
    std::ostringstream out2;
    write_trade_snapshot(out1, t1);
    write_trade_snapshot(out2, t2);
    CHECK(out1.str() == out2.str());

    // Territory sets: border detection must not depend on insertion order.
    GameContext ctx1;
    GameContext ctx2;
    ctx1.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx2.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    const int left = 5 * WORLD_WIDTH + 5;
    const int right = 5 * WORLD_WIDTH + 6;
    ctx1.ownerMap[5][5] = 0;
    ctx1.ownerMap[5][6] = 1;
    ctx2.ownerMap[5][5] = 0;
    ctx2.ownerMap[5][6] = 1;

    Kingdom a1;
    Kingdom b1;
    a1.id = 0;
    b1.id = 1;
    a1.territory.tiles.insert(left);
    b1.territory.tiles.insert(right);
    Kingdom a2 = a1;
    Kingdom b2 = b1;
    a2.territory.tiles.clear();
    b2.territory.tiles.clear();
    a2.territory.tiles.insert(left);
    b2.territory.tiles.insert(right);

    CHECK(SystemCalc::kingdoms_share_border(ctx1, a1, b1));
    CHECK(SystemCalc::kingdoms_share_border(ctx2, a2, b2));
    CHECK(SystemCalc::kingdoms_share_border(ctx1, a1, b1) ==
          SystemCalc::kingdoms_share_border(ctx2, a2, b2));
}

TEST_CASE(fr2_person_index_tracks_add_remove_and_reallocation) {
    GameContext ctx;
    for (int i = 0; i < 128; ++i) {
        Person person;
        person.name = "person-" + std::to_string(i);
        CHECK_EQ(ctx.add_person(person), i);
    }
    CHECK(ctx.find_person(0) != nullptr);
    CHECK(ctx.find_person(127) != nullptr);
    CHECK_EQ(ctx.find_person(0)->name, std::string("person-0"));
    ctx.remove_person(64);
    CHECK(ctx.find_person(64) == nullptr);
    CHECK(ctx.find_person(63) != nullptr);
    CHECK(ctx.find_person(65) != nullptr);
    CHECK_EQ(ctx.find_person(127)->name, std::string("person-127"));
}

TEST_CASE(fr2_person_pressure_cache_invalidates_on_person_changes) {
    GameContext ctx;
    Settlement city = make_city(7, "cache-city");
    city.happiness = 100.0;
    city.local_issues.clear();

    Person first;
    first.kingdom_id = 0;
    first.settlement_id = city.id;
    first.pressure = 0.0;
    ctx.add_person(first);
    CHECK(std::abs(UtilityEvaluator::settlement_pressure(city, &ctx)) < 1e-12);

    Person second;
    second.kingdom_id = 0;
    second.settlement_id = city.id;
    second.pressure = 100.0;
    const int second_id = ctx.add_person(second);
    CHECK(std::abs(UtilityEvaluator::settlement_pressure(city, &ctx) - 50.0) < 1e-12);

    ctx.remove_person(second_id);
    CHECK(std::abs(UtilityEvaluator::settlement_pressure(city, &ctx)) < 1e-12);
}
