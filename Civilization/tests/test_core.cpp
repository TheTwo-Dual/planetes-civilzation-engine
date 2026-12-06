#include "test_framework.h"

#include <array>
#include <cmath>
#include <string>

#include "Common.h"
#include "Enums.h"
#include "Types.h"
#include "WorldData.h"

TEST_CASE(format_time_basic) {
    CHECK_EQ(format_time(0), std::string("第1年1月1日"));
    CHECK_EQ(format_time(1), std::string("第1年4月1日"));
    CHECK_EQ(format_time(4), std::string("第2年1月1日"));
    CHECK_EQ(format_time(5), std::string("第2年4月1日"));
}

TEST_CASE(linear_index_roundtrip) {
    const int widths[] = {1, 37, WORLD_WIDTH};
    const int xs[] = {0, 1, 36};
    const int ys[] = {0, 5, 11};
    for (int w : widths) {
        for (int x : xs) {
            if (x >= w) continue;
            for (int y : ys) {
                int idx = linear_index(x, y, w);
                std::pair<int, int> pr = unlinear_index(idx, w);
                CHECK_EQ(pr.first, x);
                CHECK_EQ(pr.second, y);
            }
        }
    }
}

TEST_CASE(cosine_similarity_basic) {
    std::array<double, CULTURE_DIM> a = {{1.0, 0.0, 0.0, 0.0}};
    std::array<double, CULTURE_DIM> b = {{1.0, 0.0, 0.0, 0.0}};
    std::array<double, CULTURE_DIM> c = {{0.0, 1.0, 0.0, 0.0}};
    CHECK(std::abs(cosine_similarity(a, b) - 1.0) < 1e-9);
    CHECK(std::abs(cosine_similarity(a, c) - 0.0) < 1e-9);
}

TEST_CASE(worlddata_flat_storage) {
    WorldData w(8, 4);
    CHECK(w.inside(0, 0));
    CHECK(w.inside(7, 3));
    CHECK(!w.inside(8, 0));
    CHECK(!w.inside(0, 4));
    CHECK(!w.inside(-1, 0));
    CHECK(std::abs(w.get(0, 0, 0) - 0.0) < 1e-9);
    w.set(0, 3, 1, 0.5);
    CHECK(std::abs(w.get(0, 3, 1) - 0.5) < 1e-6);
    w.set(2, 7, 3, 123.0);
    CHECK(std::abs(w.get(2, 7, 3) - 123.0) < 1e-3);
}

TEST_CASE(apply_one_effect_mods) {
    Kingdom k;
    k.mods.food_mod = 1.0;
    Effect mod(EffectStat::FOOD_MOD, 0.25);
    CHECK(apply_one_effect(k, mod));
    CHECK(std::abs(k.mods.food_mod - 1.25) < 1e-9);

    k.mods.military_mod = 1.0;
    Effect loot(EffectStat::WAR_LOOT_MOD, 0.4);
    CHECK(apply_one_effect(k, loot));
    CHECK(std::abs(k.mods.military_mod - 1.2) < 1e-9);

    Effect direct(EffectStat::GOLD, 50.0);
    CHECK(!apply_one_effect(k, direct));
}

TEST_CASE(evaluate_condition_stat_and_turn) {
    Kingdom k;
    k.population.food = 100.0;

    Condition food_gt(ConditionStat::FOOD, ">", 50.0);
    CHECK(evaluate_condition(k, food_gt));
    Condition food_gt_high(ConditionStat::FOOD, ">", 150.0);
    CHECK(!evaluate_condition(k, food_gt_high));

    Condition turn_ge(ConditionStat::TURN, ">=", 3.0);
    CHECK(evaluate_condition(k, turn_ge, 5));
    CHECK(!evaluate_condition(k, turn_ge, 1));
}

TEST_CASE(evaluate_condition_has_tech_numeric) {
    Kingdom k;
    k.tech.owned.push_back(TechID::ORAL_TRADITION);

    Condition has(ConditionStat::HAS_TECH, "==",
                  static_cast<double>(static_cast<int>(TechID::ORAL_TRADITION)));
    CHECK(evaluate_condition(k, has));

    Condition missing(ConditionStat::HAS_TECH, "==",
                      static_cast<double>(static_cast<int>(TechID::STONEWORKING)));
    CHECK(!evaluate_condition(k, missing));
}
