#include "test_framework.h"

#include <cmath>
#include <queue>

#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PoliticsSystem.h"

TEST_CASE(test_government_skips_without_gold) {
    GameContext ctx;
    Kingdom k;
    k.tech.owned.push_back(TechID::FEUDALISM);
    k.economy.gold = 499.0;
    k.politics.stability = 80.0;
    update_government(ctx, k, 1);
    CHECK(k.politics.gov_type == GovernmentType::TRIBAL);
    CHECK(std::abs(k.economy.gold - 499.0) < 1e-12);
    CHECK(ctx.eventQueue.empty());
}

TEST_CASE(test_government_smooth_transition) {
    GameContext ctx;
    Kingdom k;
    k.tech.owned.push_back(TechID::FEUDALISM);
    k.economy.gold = 500.0;
    k.politics.stability = 60.0;
    update_government(ctx, k, 1);
    CHECK(k.politics.gov_type == GovernmentType::FEUDAL);
    CHECK(std::abs(k.economy.gold) < 1e-12);
    CHECK(std::abs(k.politics.stability - 60.0) < 1e-12);
    CHECK(ctx.eventQueue.empty());
}

TEST_CASE(test_government_picks_highest_available) {
    GameContext ctx;
    Kingdom k;
    k.tech.owned.push_back(TechID::DEMOCRACY);
    k.tech.owned.push_back(TechID::FEUDALISM);
    k.economy.gold = 500.0;
    k.politics.stability = 80.0;
    update_government(ctx, k, 1);
    CHECK(k.politics.gov_type == GovernmentType::DEMOCRACY);
}

TEST_CASE(test_government_forced_transition_triggers_revolution) {
    Kingdom proto;
    proto.id = 0;
    proto.tech.owned.push_back(TechID::FEUDALISM);
    proto.economy.gold = 500.0;
    proto.politics.stability = 59.0;

    bool found = false;
    for (unsigned seed = 1; seed < 4000; ++seed) {
        GameContext ctx;
        ctx.global_rng.seed(seed);
        Kingdom k = proto;
        update_government(ctx, k, 7);
        if (k.politics.gov_type != GovernmentType::FEUDAL) continue;
        CHECK(std::abs(k.economy.gold) < 1e-12);
        CHECK(std::abs(k.politics.stability - 39.0) < 1e-12);
        CHECK(!ctx.eventQueue.empty());
        GameContext::InternalEvent ev = ctx.eventQueue.front();
        CHECK(ev.type == InternalEventType::REVOLUTION);
        CHECK_EQ(ev.kingdom_id, 0);
        found = true;
        break;
    }
    CHECK(found);
}

TEST_CASE(test_government_forced_transition_can_fail) {
    Kingdom proto;
    proto.tech.owned.push_back(TechID::FEUDALISM);
    proto.economy.gold = 500.0;
    proto.politics.stability = 59.0;

    bool found = false;
    for (unsigned seed = 1; seed < 4000; ++seed) {
        GameContext ctx;
        ctx.global_rng.seed(seed);
        Kingdom k = proto;
        update_government(ctx, k, 7);
        if (k.politics.gov_type != GovernmentType::TRIBAL) continue;
        CHECK(std::abs(k.economy.gold - 500.0) < 1e-12);
        CHECK(std::abs(k.politics.stability - 59.0) < 1e-12);
        CHECK(ctx.eventQueue.empty());
        found = true;
        break;
    }
    CHECK(found);
}

TEST_CASE(test_democracy_boosts_research_mod) {
    GameContext ctx;
    Kingdom tribal;
    tribal.civilization.effect_mod = 1.0;
    tribal.politics.gov_type = GovernmentType::TRIBAL;
    tribal.update_cached_effects(ctx);

    Kingdom demo;
    demo.civilization.effect_mod = 1.0;
    demo.politics.gov_type = GovernmentType::DEMOCRACY;
    demo.update_cached_effects(ctx);

    CHECK(std::abs(demo.mods.research_mod - (tribal.mods.research_mod + 0.15)) < 1e-12);
    CHECK(std::abs(demo.mods.growth_mod - (tribal.mods.growth_mod + 0.10)) < 1e-12);
}
