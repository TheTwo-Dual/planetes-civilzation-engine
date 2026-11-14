#include "test_framework.h"

#include <cmath>
#include <queue>

#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PoliticsSystem.h"

TEST_CASE(test_absolutism_raises_noble_power) {
    GameContext ctx;
    Kingdom k;
    k.politics.gov_type = GovernmentType::ABSOLUTISM;
    double noble0 = k.politics.noble_power;
    double merchant0 = k.politics.merchant_power;
    update_classes(ctx, k, 1);
    CHECK(k.politics.noble_power > noble0);
    CHECK(k.politics.noble_power > k.politics.merchant_power);
    CHECK(k.politics.merchant_power > merchant0 - 1e-12);
}

TEST_CASE(test_merchant_overreach_triggers_rebellion) {
    GameContext ctx;
    ctx.global_rng.seed(1);
    Kingdom k;
    k.id = 0;
    k.politics.gov_type = GovernmentType::ABSOLUTISM;
    k.politics.merchant_power = 81.0;
    k.politics.stability = 70.0;
    update_classes(ctx, k, 4);
    CHECK(!ctx.eventQueue.empty());
    GameContext::InternalEvent ev = ctx.eventQueue.front();
    CHECK(ev.type == InternalEventType::REBELLION);
    CHECK_EQ(ev.kingdom_id, 0);
    CHECK(std::abs(k.politics.merchant_power - 50.0) < 1e-12);
    CHECK(k.politics.stability < 70.0);
    CHECK(k.politics.stability >= 60.0);
    CHECK(!ctx.globalEventLog.empty());
    CHECK(ctx.globalEventLog.back().type == EventType::POLITICAL);
}

TEST_CASE(test_clergy_power_cuts_research_mod) {
    GameContext ctx;
    Kingdom base;
    base.civilization.effect_mod = 1.0;
    base.update_cached_effects(ctx);

    Kingdom clergy;
    clergy.civilization.effect_mod = 1.0;
    clergy.politics.clergy_power = 61.0;
    clergy.update_cached_effects(ctx);

    CHECK(std::abs(clergy.mods.research_mod - (base.mods.research_mod - 0.15)) < 1e-12);
    CHECK(std::abs(clergy.mods.stability_regen_mod - (base.mods.stability_regen_mod + 0.1)) < 1e-12);
}
