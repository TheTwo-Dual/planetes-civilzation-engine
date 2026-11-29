#include "test_framework.h"

#include <cmath>
#include <vector>

#include "Common.h"
#include "Constants.h"
#include "DiplomacySystem.h"
#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PoliticsSystem.h"

TEST_CASE(test_religion_advances_by_tech) {
    GameContext ctx;
    Kingdom k;
    CHECK(k.politics.religion_type == ReligionType::PAGAN);

    k.tech.owned.push_back(TechID::POLYTHEISM);
    update_religion(ctx, k, 1);
    CHECK(k.politics.religion_type == ReligionType::POLYTHEIST);

    k.tech.owned.push_back(TechID::MONOTHEISM);
    update_religion(ctx, k, 1);
    CHECK(k.politics.religion_type == ReligionType::MONOTHEIST);

    k.politics.gov_type = GovernmentType::REPUBLICAN;
    k.tech.owned.push_back(TechID::RENAISSANCE_HUMANISM);
    update_religion(ctx, k, 1);
    CHECK(k.politics.religion_type == ReligionType::HUMANIST);
    CHECK(!k.politics.has_heresy);
}

TEST_CASE(test_religion_picks_highest_available) {
    GameContext ctx;
    Kingdom k;
    k.politics.gov_type = GovernmentType::DEMOCRACY;
    k.tech.owned.push_back(TechID::RENAISSANCE_HUMANISM);
    k.tech.owned.push_back(TechID::POLYTHEISM);
    update_religion(ctx, k, 1);
    CHECK(k.politics.religion_type == ReligionType::HUMANIST);
}

TEST_CASE(test_humanism_clears_heresy) {
    GameContext ctx;
    Kingdom k;
    k.politics.religion_type = ReligionType::MONOTHEIST;
    k.politics.has_heresy = true;
    k.politics.gov_type = GovernmentType::REPUBLICAN;
    k.tech.owned.push_back(TechID::RENAISSANCE_HUMANISM);
    update_religion(ctx, k, 1);
    CHECK(k.politics.religion_type == ReligionType::HUMANIST);
    CHECK(!k.politics.has_heresy);
}

TEST_CASE(test_monotheist_boosts_military_mod) {
    GameContext ctx;
    Kingdom pagan;
    pagan.civilization.effect_mod = 1.0;
    pagan.politics.religion_type = ReligionType::PAGAN;
    pagan.update_cached_effects(ctx);

    Kingdom mono;
    mono.civilization.effect_mod = 1.0;
    mono.politics.religion_type = ReligionType::MONOTHEIST;
    mono.update_cached_effects(ctx);

    CHECK(std::abs(mono.mods.military_mod - (pagan.mods.military_mod + 0.1)) < 1e-12);
    CHECK(std::abs(mono.mods.research_mod - (pagan.mods.research_mod - 0.05)) < 1e-12);
}

TEST_CASE(test_humanist_boosts_research_mod) {
    GameContext ctx;
    Kingdom pagan;
    pagan.civilization.effect_mod = 1.0;
    pagan.politics.religion_type = ReligionType::PAGAN;
    pagan.update_cached_effects(ctx);

    Kingdom humanist;
    humanist.civilization.effect_mod = 1.0;
    humanist.politics.religion_type = ReligionType::HUMANIST;
    humanist.update_cached_effects(ctx);

    CHECK(std::abs(humanist.mods.research_mod - (pagan.mods.research_mod + 0.1)) < 1e-12);
    CHECK(std::abs(humanist.mods.rebellion_risk_mod - (pagan.mods.rebellion_risk_mod - 0.05)) < 1e-12);
}

TEST_CASE(test_same_religion_improves_diplomacy) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(2);

    Kingdom a;
    Kingdom b;
    a.id = 0;
    b.id = 1;
    a.alive = true;
    b.alive = true;
    a.politics.religion_type = ReligionType::POLYTHEIST;
    b.politics.religion_type = ReligionType::POLYTHEIST;
    a.territory.tiles.insert(linear_index(5, 5, WORLD_WIDTH));
    b.territory.tiles.insert(linear_index(6, 5, WORLD_WIDTH));
    ctx.ownerMap[5][6] = b.id;
    ctx.diplomacyMatrix[0][1] = Balance::DEFAULT_DIPLOMACY;
    ctx.diplomacyMatrix[1][0] = Balance::DEFAULT_DIPLOMACY;

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(a);
    kingdoms.push_back(b);
    update_diplomacy_values(ctx, kingdoms, 0);

    double expected = Balance::DEFAULT_DIPLOMACY + Balance::DIPLOMACY_NEUTRAL_CHANGE + 0.5;
    CHECK(std::abs(ctx.diplomacyMatrix[0][1] - expected) < 1e-12);
    CHECK(std::abs(ctx.diplomacyMatrix[1][0] - expected) < 1e-12);
}

TEST_CASE(test_heresy_hurts_orthodox_diplomacy) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(2);

    Kingdom a;
    Kingdom b;
    a.id = 0;
    b.id = 1;
    a.alive = true;
    b.alive = true;
    a.politics.religion_type = ReligionType::MONOTHEIST;
    b.politics.religion_type = ReligionType::MONOTHEIST;
    a.politics.has_heresy = false;
    b.politics.has_heresy = true;
    a.territory.tiles.insert(linear_index(5, 5, WORLD_WIDTH));
    b.territory.tiles.insert(linear_index(6, 5, WORLD_WIDTH));
    ctx.ownerMap[5][6] = b.id;
    ctx.diplomacyMatrix[0][1] = Balance::DEFAULT_DIPLOMACY;
    ctx.diplomacyMatrix[1][0] = Balance::DEFAULT_DIPLOMACY;

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(a);
    kingdoms.push_back(b);
    update_diplomacy_values(ctx, kingdoms, 0);

    double expected = Balance::DEFAULT_DIPLOMACY + Balance::DIPLOMACY_NEUTRAL_CHANGE + 0.5 - 2.0;
    CHECK(std::abs(ctx.diplomacyMatrix[0][1] - expected) < 1e-12);
    CHECK(std::abs(ctx.diplomacyMatrix[1][0] - expected) < 1e-12);
}

TEST_CASE(test_humanism_gated_by_government) {
    GameContext ctx;
    Kingdom feudal;
    feudal.politics.gov_type = GovernmentType::FEUDAL;
    feudal.politics.has_heresy = true;
    feudal.tech.owned.push_back(TechID::RENAISSANCE_HUMANISM);
    update_religion(ctx, feudal, 1);
    CHECK(feudal.politics.religion_type == ReligionType::MONOTHEIST);

    Kingdom absolutism;
    absolutism.politics.gov_type = GovernmentType::ABSOLUTISM;
    absolutism.tech.owned.push_back(TechID::MONOTHEISM);
    absolutism.tech.owned.push_back(TechID::RENAISSANCE_HUMANISM);
    update_religion(ctx, absolutism, 1);
    CHECK(absolutism.politics.religion_type == ReligionType::MONOTHEIST);

    Kingdom republic;
    republic.politics.gov_type = GovernmentType::REPUBLICAN;
    republic.tech.owned.push_back(TechID::MONOTHEISM);
    republic.tech.owned.push_back(TechID::RENAISSANCE_HUMANISM);
    update_religion(ctx, republic, 1);
    CHECK(republic.politics.religion_type == ReligionType::HUMANIST);
    CHECK(!republic.politics.has_heresy);
}
