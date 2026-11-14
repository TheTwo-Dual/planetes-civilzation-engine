#include "test_framework.h"

#include <cmath>
#include <vector>

#include "EspionageSystem.h"
#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"

TEST_CASE(test_espionage_points_grow_and_cap) {
    Kingdom k;
    CHECK(std::abs(k.diplomacy.espionage_points) < 1e-12);
    gain_espionage_points(k);
    CHECK(std::abs(k.diplomacy.espionage_points - 2.0) < 1e-12);
    k.tech.owned.push_back(TechID::WRITING);
    gain_espionage_points(k);
    CHECK(std::abs(k.diplomacy.espionage_points - 5.0) < 1e-12);
    k.diplomacy.espionage_points = 49.0;
    gain_espionage_points(k);
    CHECK(std::abs(k.diplomacy.espionage_points - 50.0) < 1e-12);
}

TEST_CASE(test_counter_intel_from_tech_and_gov) {
    Kingdom k;
    refresh_counter_intel(k);
    CHECK(std::abs(k.politics.counter_intel - 20.0) < 1e-12);

    k.tech.owned.push_back(TechID::BUREAUCRACY);
    refresh_counter_intel(k);
    CHECK(std::abs(k.politics.counter_intel - 30.0) < 1e-12);

    k.politics.gov_type = GovernmentType::ABSOLUTISM;
    refresh_counter_intel(k);
    CHECK(std::abs(k.politics.counter_intel - 30.0) < 1e-12);

    Kingdom open;
    open.politics.gov_type = GovernmentType::DEMOCRACY;
    open.politics.religion_type = ReligionType::HUMANIST;
    refresh_counter_intel(open);
    CHECK(std::abs(open.politics.counter_intel - 15.0) < 1e-12);
}

TEST_CASE(test_espionage_success_sabotages_logistics) {
    Kingdom proto_src;
    proto_src.id = 0;
    proto_src.name = "A";
    proto_src.diplomacy.espionage_points = 20.0;
    Kingdom proto_dst;
    proto_dst.id = 1;
    proto_dst.name = "B";
    proto_dst.politics.counter_intel = 0.0;
    proto_dst.population.food = 200.0;
    proto_dst.economy.gold = 80.0;

    bool found = false;
    for (unsigned seed = 1; seed < 4000; ++seed) {
        GameContext ctx;
        ctx.resize_matrices(2);
        ctx.global_rng.seed(seed);
        Kingdom source = proto_src;
        Kingdom target = proto_dst;
        if (!attempt_espionage_mission(ctx, source, target, 3, 2, true)) continue;
        CHECK(std::abs(source.diplomacy.espionage_points) < 1e-12);
        CHECK(std::abs(target.population.food - 100.0) < 1e-12);
        CHECK(std::abs(target.economy.gold - 30.0) < 1e-12);
        found = true;
        break;
    }
    CHECK(found);
}

TEST_CASE(test_espionage_failure_worsens_diplomacy) {
    Kingdom proto_src;
    proto_src.id = 0;
    proto_src.name = "A";
    proto_src.diplomacy.espionage_points = 20.0;
    Kingdom proto_dst;
    proto_dst.id = 1;
    proto_dst.name = "B";
    proto_dst.politics.counter_intel = 100.0;

    bool found = false;
    for (unsigned seed = 1; seed < 4000; ++seed) {
        GameContext ctx;
        ctx.resize_matrices(2);
        ctx.global_rng.seed(seed);
        Kingdom source = proto_src;
        Kingdom target = proto_dst;
        if (attempt_espionage_mission(ctx, source, target, 3, 2, true)) continue;
        CHECK(std::abs(source.diplomacy.espionage_points) < 1e-12);
        CHECK(std::abs(target.population.food) < 1e-12);
        CHECK(std::abs(ctx.diplomacyMatrix[0][1] - 40.0) < 1e-12);
        CHECK(std::abs(ctx.diplomacyMatrix[1][0] - 40.0) < 1e-12);
        found = true;
        break;
    }
    CHECK(found);
}
