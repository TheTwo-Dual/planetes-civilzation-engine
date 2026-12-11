#include "test_framework.h"

#include <cmath>
#include <string>

#include "Common.h"
#include "CultureSystem.h"
#include "DataRegistry.h"
#include "CultureWeight.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PoliticsSystem.h"
#include "PropertyResolver.h"
#include "Types.h"
#include "WorldData.h"
#include "contracts/MemorySnapshot.h"
#include "contracts/StateSerializers.h"

namespace {

Settlement make_city(int id, int population, int tier, bool capital,
                     const std::string& name) {
    Settlement settlement(10 + id, 10, population, capital, name, 1.0, 1.0);
    settlement.id = id;
    settlement.tier = tier;
    return settlement;
}

}  // namespace

TEST_CASE(os2_settlement_weight_uses_population_and_tier) {
    Settlement village = make_city(0, 100, 1, false, "村");
    Settlement city = make_city(1, 1000, 3, false, "城");
    CHECK(std::abs(CultureWeightSystem::settlement_weight(village) - 150.0) < 1e-12);
    CHECK(std::abs(CultureWeightSystem::settlement_weight(city) - 2500.0) < 1e-12);
    CHECK(CultureWeightSystem::settlement_weight(city) >
          CultureWeightSystem::settlement_weight(village));
}

TEST_CASE(os2_official_culture_and_religion_are_weighted_aggregates) {
    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.alive = true;
    kingdom.culture.values = {{0.5, 0.5, 0.5, 0.5}};
    kingdom.politics.religion_type = ReligionType::PAGAN;

    Settlement capital = make_city(0, 1000, 2, true, "首都");
    capital.local_culture = {{0.2, 0.2, 0.2, 0.2}};
    capital.local_religions[ReligionType::PAGAN] = 1.0;
    Settlement commercial = make_city(1, 10000, 4, false, "商业巨城");
    commercial.local_culture = {{0.9, 0.9, 0.9, 0.9}};
    commercial.local_religions[ReligionType::MONOTHEIST] = 0.9;
    commercial.local_religions[ReligionType::PAGAN] = 0.1;
    kingdom.territory.settlements = {capital, commercial};

    CultureWeightSystem::recompute_official(kingdom);

    CHECK(kingdom.culture.values[0] > 0.8);
    CHECK(kingdom.politics.religion_type == ReligionType::MONOTHEIST);
    CHECK(CultureWeightSystem::heresy_rate(
              kingdom.territory.settlements[1], kingdom.politics.religion_type) < 0.2);
    CHECK(CultureWeightSystem::heresy_rate(
              kingdom.territory.settlements[0], kingdom.politics.religion_type) > 0.9);
    CHECK(CultureWeightSystem::culture_diff_to_capital(
              kingdom, kingdom.territory.settlements[1]) > 0.2);
}

TEST_CASE(os2_script_properties_expose_heresy_and_weights) {
    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.alive = true;
    kingdom.politics.religion_type = ReligionType::PAGAN;

    Settlement capital = make_city(0, 1000, 2, true, "首都");
    capital.local_culture = {{0.1, 0.1, 0.1, 0.1}};
    capital.local_religions[ReligionType::PAGAN] = 1.0;
    Settlement border = make_city(1, 5000, 4, false, "边疆大城");
    border.local_culture = {{0.8, 0.8, 0.8, 0.8}};
    border.local_religions[ReligionType::MONOTHEIST] = 0.7;
    border.local_religions[ReligionType::PAGAN] = 0.3;
    kingdom.territory.settlements = {capital, border};

    Person person;
    person.id = 7;
    person.kingdom_id = 0;
    person.settlement_id = border.id;
    person.is_alive = true;

    PropertyResolver resolver;
    CHECK(std::abs(resolver.resolve_property("settlement.heresy_rate", &person,
                                             &kingdom) - 0.7) < 1e-12);
    CHECK(resolver.resolve_property("settlement.culture_diff_to_capital", &person,
                                    &kingdom) > 0.0);
    CHECK(std::abs(resolver.resolve_property("settlement.culture_weight", &person,
                                             &kingdom) -
                   CultureWeightSystem::settlement_weight(border)) < 1e-12);
    CHECK(std::abs(resolver.resolve_property("kingdom.official_religion", &person,
                                             &kingdom) -
                   static_cast<double>(ReligionType::PAGAN)) < 1e-12);
    CHECK(resolver.is_writable("settlement.culture_clash_pressure"));
}

TEST_CASE(os2_small_heretic_village_stays_local_but_big_city_clashes) {
    GameContext ctx;
    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.alive = true;
    kingdom.politics.religion_type = ReligionType::PAGAN;

    Settlement capital = make_city(0, 5000, 2, true, "首都");
    capital.local_culture = {{0.1, 0.1, 0.1, 0.1}};
    capital.local_religions[ReligionType::PAGAN] = 1.0;
    Settlement loyal = make_city(1, 10000, 4, false, "忠城");
    loyal.local_culture = {{0.1, 0.1, 0.1, 0.1}};
    loyal.local_religions[ReligionType::PAGAN] = 1.0;
    Settlement big_heretic = make_city(2, 10000, 4, false, "异端巨城");
    big_heretic.local_culture = {{0.8, 0.8, 0.8, 0.8}};
    big_heretic.local_religions[ReligionType::MONOTHEIST] = 0.6;
    big_heretic.local_religions[ReligionType::PAGAN] = 0.4;
    Settlement small_heretic = make_city(3, 100, 1, false, "异端小村");
    small_heretic.local_culture = {{0.8, 0.8, 0.8, 0.8}};
    small_heretic.local_religions[ReligionType::MONOTHEIST] = 0.9;
    small_heretic.local_religions[ReligionType::PAGAN] = 0.1;
    kingdom.territory.settlements = {capital, loyal, big_heretic, small_heretic};

    std::vector<Kingdom> kingdoms = {kingdom};
    process_culture_tension(ctx, kingdoms, 10);

    CHECK(!kingdoms[0].territory.settlements[3].local_issues.empty());
    CHECK(kingdoms[0].territory.settlements[2].culture_clash_cooldown_until > 10);
    bool found_clash = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find("【文化冲突】") != std::string::npos) {
            found_clash = true;
            break;
        }
    }
    CHECK(found_clash);
}

TEST_CASE(os2_local_culture_and_religion_survive_snapshot) {
    Settlement city = make_city(3, 800, 3, false, "SnapshotCity");
    city.local_culture = {{0.11, 0.22, 0.33, 0.44}};
    city.local_religions[ReligionType::MONOTHEIST] = 0.65;
    city.local_religions[ReligionType::PAGAN] = 0.35;
    city.culture_clash_cooldown_until = 77;

    MemorySnapshotWriter writer;
    snapshot_detail::write_settlement(writer, city);
    MemorySnapshotReader reader(writer.bytes());
    Settlement restored = snapshot_detail::read_settlement(reader);

    for (int i = 0; i < CULTURE_DIM; ++i) {
        CHECK(std::abs(restored.local_culture[i] - city.local_culture[i]) < 1e-12);
    }
    CHECK(std::abs(CultureWeightSystem::religion_share(
                       restored, ReligionType::MONOTHEIST) - 0.65) < 1e-12);
    CHECK_EQ(restored.culture_clash_cooldown_until, 77);
    CHECK(reader.eof());
}

TEST_CASE(os2_heresy_rebellion_prefers_large_heretic_city_and_inherits_it) {
    init_data_registry();
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    WorldData world(WORLD_WIDTH, WORLD_HEIGHT);
    for (int y = 0; y < WORLD_HEIGHT; ++y) {
        for (int x = 0; x < WORLD_WIDTH; ++x) {
            world.set(LAYER_ELEVATION, x, y, 1.0);
        }
    }

    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.name = "旧国";
    kingdom.alive = true;
    kingdom.politics.religion_type = ReligionType::PAGAN;
    Settlement capital = make_city(0, 5000, 2, true, "首都");
    capital.pos = Position(10, 10);
    capital.local_culture = {{0.1, 0.1, 0.1, 0.1}};
    capital.local_religions[ReligionType::PAGAN] = 1.0;
    Settlement heretic = make_city(1, 10000, 4, false, "异端巨城");
    heretic.pos = Position(20, 20);
    heretic.local_culture = {{0.9, 0.8, 0.7, 0.6}};
    heretic.local_religions[ReligionType::MONOTHEIST] = 0.7;
    heretic.local_religions[ReligionType::PAGAN] = 0.3;
    kingdom.territory.settlements = {capital, heretic};
    kingdom.territory.tiles.insert(linear_index(10, 10, WORLD_WIDTH));
    kingdom.territory.tiles.insert(linear_index(20, 20, WORLD_WIDTH));
    ctx.ownerMap[10][10] = 0;
    ctx.ownerMap[20][20] = 0;

    Person leader;
    leader.id = 0;
    leader.name = "异端领袖";
    leader.kingdom_id = 0;
    leader.settlement_id = heretic.id;
    leader.is_alive = true;
    leader.pressure = 90.0;
    leader.is_commoner = false;
    ctx.add_person(leader);

    std::vector<Kingdom> kingdoms = {kingdom};
    handle_rebellion(ctx, kingdoms[0], kingdoms, world, 50);

    CHECK_EQ(kingdoms.size(), static_cast<size_t>(2));
    if (kingdoms.size() < 2) return;
    const Kingdom& rebel = kingdoms[1];
    CHECK(!rebel.territory.settlements.empty());
    if (rebel.territory.settlements.empty()) return;
    const Settlement& rebel_city = rebel.territory.settlements.front();
    CHECK(rebel_city.local_religions.find(ReligionType::MONOTHEIST) !=
          rebel_city.local_religions.end());
    CHECK(CultureWeightSystem::religion_share(
              rebel_city, ReligionType::MONOTHEIST) > 0.5);
    CHECK(std::abs(rebel_city.local_culture[0] - 0.9) < 1e-9);
    CHECK(rebel.politics.religion_type == ReligionType::MONOTHEIST);
}
