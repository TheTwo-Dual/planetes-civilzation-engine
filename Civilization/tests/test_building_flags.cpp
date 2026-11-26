#include "test_framework.h"

#include <set>
#include <string>
#include <vector>

#include "DataRegistry.h"
#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PopulationSystem.h"
#include "WorldData.h"

namespace {

bool g_inited = false;

void ensure_data() {
    if (!g_inited) {
        init_data_registry();
        g_inited = true;
    }
}

const BuildingData* building_of(BuildingType type) {
    for (const BuildingData& bd : globalBuildingData) {
        if (bd.type == type) return &bd;
    }
    return nullptr;
}

bool eligible_for_settlement(const Kingdom& k, const Settlement& s, const BuildingData& bd) {
    int existing_count = 0;
    for (BuildingType bt : s.buildings) {
        if (bt == bd.type) existing_count++;
    }
    if (bd.max_per_settlement > 0 && existing_count >= bd.max_per_settlement) return false;
    if (k.economy.gold < bd.cost * k.mods.building_cost_mod) return false;
    for (const auto& flag : bd.required_flags) {
        if (!k.has_flag(flag)) return false;
    }
    return true;
}

bool university_in_candidates(const Kingdom& k) {
    if (k.territory.settlements.empty()) return false;
    const Settlement& s = k.territory.settlements[0];
    for (const BuildingData& bd : globalBuildingData) {
        if (bd.type != BuildingType::UNIVERSITY) continue;
        return eligible_for_settlement(k, s, bd);
    }
    return false;
}

struct BuildFlagFixture {
    GameContext ctx;
    Kingdom k;
    std::vector<Kingdom> kingdoms;
    WorldData world;

    BuildFlagFixture() : world(8, 8) {
        ensure_data();
        k.id = 0;
        k.alive = true;
        k.economy.gold = 10000.0;
        k.population.food = 10000.0;
        k.tech.level = 0.0;
        k.politics.stability = 80.0;
        k.personality.industriousness = 1.0;
        k.mods.building_cost_mod = 1.0;

        Settlement s(3, 3, 200, true, "Keep", 1.0, 1.0);
        k.territory.settlements.push_back(s);
        kingdoms.push_back(k);
    }
};

} // namespace

TEST_CASE(test_building_requires_flag) {
    BuildFlagFixture fx;
    CHECK(fx.k.unlocked_flags.empty());
    CHECK(!university_in_candidates(fx.k));
    manage_settlements(fx.ctx, fx.k, fx.kingdoms, fx.world, 1);
    CHECK(!university_in_candidates(fx.k));
    for (BuildingType bt : fx.k.territory.settlements[0].construction_queue) {
        CHECK(bt != BuildingType::UNIVERSITY);
    }
}

TEST_CASE(test_building_unlocked_by_flag) {
    BuildFlagFixture fx;
    fx.k.unlocked_flags.insert("printing");
    CHECK(university_in_candidates(fx.k));
}

TEST_CASE(test_flag_typo_checker) {
    ensure_data();
    CHECK(!globalTechPool.empty());
    CHECK(!globalBuildingData.empty());

    std::set<std::string> produced;
    for (const TechNode& tech : globalTechPool) {
        for (const Effect& eff : tech.effects) {
            if (eff.stat == EffectStat::UNLOCK_FLAG && !eff.tag.empty()) {
                produced.insert(eff.tag);
            }
        }
    }

    const BuildingData* university = building_of(BuildingType::UNIVERSITY);
    const BuildingData* observatory = building_of(BuildingType::OBSERVATORY);
    const BuildingData* siege = building_of(BuildingType::SIEGE_WORKSHOP);
    const BuildingData* mint = building_of(BuildingType::MINT);
    const BuildingData* guild = building_of(BuildingType::GUILD_HALL);
    const BuildingData* aqueduct = building_of(BuildingType::AQUEDUCT);
    CHECK(university != nullptr && observatory != nullptr && siege != nullptr);
    CHECK(mint != nullptr && guild != nullptr && aqueduct != nullptr);
    CHECK_EQ(university->required_flags.size(), static_cast<size_t>(1));
    CHECK(university->required_flags[0] == "printing");
    CHECK_EQ(observatory->required_flags.size(), static_cast<size_t>(1));
    CHECK(observatory->required_flags[0] == "astronomy");
    CHECK_EQ(siege->required_flags.size(), static_cast<size_t>(1));
    CHECK(siege->required_flags[0] == "gunpowder");
    CHECK_EQ(mint->required_flags.size(), static_cast<size_t>(1));
    CHECK(mint->required_flags[0] == "banking");
    CHECK_EQ(guild->required_flags.size(), static_cast<size_t>(1));
    CHECK(guild->required_flags[0] == "banking");
    CHECK_EQ(aqueduct->required_flags.size(), static_cast<size_t>(1));
    CHECK(aqueduct->required_flags[0] == "sanitation");

    for (const BuildingData& bd : globalBuildingData) {
        for (const std::string& flag : bd.required_flags) {
            CHECK(produced.count(flag) == 1);
        }
    }
}
