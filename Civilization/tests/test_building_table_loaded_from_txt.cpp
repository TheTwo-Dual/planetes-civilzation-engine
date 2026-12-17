#include "test_framework.h"

#include <string>
#include <vector>

#include "DataRegistry.h"

namespace {

const BuildingData* find_building(const std::vector<BuildingData>& data, BuildingType type) {
    for (const BuildingData& bd : data) {
        if (bd.type == type) return &bd;
    }
    return nullptr;
}

void check_same_building(const BuildingData& a, const BuildingData& b) {
    CHECK(a.type == b.type);
    CHECK(a.name == b.name);
    CHECK(a.category == b.category);
    CHECK_EQ(a.cost, b.cost);
    CHECK_EQ(a.maintenance, b.maintenance);
    CHECK_EQ(a.max_per_settlement, b.max_per_settlement);
    CHECK_EQ(a.effects.size(), b.effects.size());
    for (size_t i = 0; i < a.effects.size() && i < b.effects.size(); ++i) {
        CHECK(a.effects[i].stat == b.effects[i].stat);
        CHECK_EQ(a.effects[i].value, b.effects[i].value);
        CHECK_EQ(a.effects[i].duration, b.effects[i].duration);
        CHECK(a.effects[i].target == b.effects[i].target);
        CHECK_EQ(a.effects[i].chance, b.effects[i].chance);
        CHECK(a.effects[i].tag == b.effects[i].tag);
    }
    CHECK(a.required_flags == b.required_flags);
    CHECK(a.is_wonder == b.is_wonder);
}

} // namespace

TEST_CASE(test_building_table_loaded_from_txt) {
    std::vector<BuildingData> loaded;
    CHECK(load_buildings_from_txt("data/buildings.txt", loaded));
    CHECK_EQ(loaded.size(), static_cast<size_t>(45));

    CHECK(loaded[0].type == BuildingType::FARM);
    CHECK_EQ(loaded[0].cost, 30.0);
    CHECK_EQ(loaded[0].effects.size(), static_cast<size_t>(1));
    CHECK(loaded[0].effects[0].stat == EffectStat::FOOD);
    CHECK_EQ(loaded[0].effects[0].value, 4.0);

    const BuildingData* granary = find_building(loaded, BuildingType::GRANARY);
    CHECK(granary != nullptr);
    CHECK_EQ(granary->effects.size(), static_cast<size_t>(2));
    CHECK(granary->effects[1].stat == EffectStat::FOOD_MOD);

    const BuildingData* barracks = find_building(loaded, BuildingType::BARRACKS);
    CHECK(barracks != nullptr);
    CHECK_EQ(barracks->effects.size(), static_cast<size_t>(2));
    CHECK(barracks->effects[0].stat == EffectStat::MILITARY_POWER_MOD);
    CHECK(barracks->effects[1].stat == EffectStat::ARMY_MAINTENANCE_MOD);

    const BuildingData* pyramid = find_building(loaded, BuildingType::GREAT_PYRAMID);
    CHECK(pyramid != nullptr && pyramid->is_wonder);
    CHECK(pyramid->required_flags.size() == 1 && pyramid->required_flags[0] == "geometry");

    init_data_registry();
    CHECK_EQ(globalBuildingData.size(), loaded.size());
    for (size_t i = 0; i < loaded.size() && i < globalBuildingData.size(); ++i) {
        check_same_building(loaded[i], globalBuildingData[i]);
    }
}
