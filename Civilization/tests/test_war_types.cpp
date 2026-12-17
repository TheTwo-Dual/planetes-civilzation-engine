#include "test_framework.h"

#include <cstdlib>
#include <string>

#include "Types.h"
#include "Enums.h"
#include "Kingdom.h"
#include "GameContext.h"
#include "EventSystem.h"
#include "NarrativeSystem.h"
#include "PersonSystem.h"
#include "WarSystem.h"

namespace {

Settlement city_with_population(int population, int tier = 1) {
    Settlement city;
    city.population = population;
    city.tier = tier;
    return city;
}

Kingdom war_test_kingdom(int id, ReligionType religion, double legitimacy = 100.0,
                         double merchant_power = 0.0, double treasury = 100.0,
                         double army = 10.0, int population = 100,
                         int settlements = 1) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.alive = true;
    kingdom.name = "测试王国" + std::to_string(id);
    kingdom.politics.religion_type = religion;
    kingdom.politics.legitimacy = legitimacy;
    kingdom.politics.merchant_power = merchant_power;
    kingdom.economy.treasury = treasury;
    kingdom.military.infantry = army;
    kingdom.tech.level = 1.2;
    kingdom.politics.stability = 50.0;
    kingdom.culture.values = {{0.1, 0.2, 0.3, 0.4}};
    for (int i = 0; i < settlements; ++i) {
        kingdom.territory.settlements.push_back(city_with_population(population));
    }
    return kingdom;
}

void add_active_route(GameContext& ctx, int id) {
    TradeRoute route;
    route.id = id;
    route.is_active = true;
    ctx.trade_routes.push_back(route);
}

}  // namespace

TEST_CASE(war_type_classifier_distinguishes_causes) {
    GameContext ctx;
    const Kingdom vassal = war_test_kingdom(0, ReligionType::PAGAN);
    const Kingdom overlord = war_test_kingdom(1, ReligionType::PAGAN);
    Kingdom vassal_state = vassal;
    vassal_state.is_vassal = true;
    vassal_state.overlord_kingdom_id = overlord.id;
    CHECK(classify_war_type(ctx, vassal_state, overlord) == WarType::INDEPENDENCE);

    Kingdom strong = war_test_kingdom(2, ReligionType::PAGAN, 100.0, 0.0, 100.0, 100.0);
    Kingdom weak = war_test_kingdom(3, ReligionType::PAGAN, 100.0, 0.0, 100.0, 1.0, 10);
    CHECK(classify_war_type(ctx, strong, weak) == WarType::EXTINCTION);

    Kingdom heretic = war_test_kingdom(4, ReligionType::PAGAN);
    heretic.politics.has_heresy = true;
    const Kingdom faithful = war_test_kingdom(5, ReligionType::MONOTHEIST);
    CHECK(classify_war_type(ctx, heretic, faithful) == WarType::RELIGIOUS);

    for (int i = 0; i < 5; ++i) add_active_route(ctx, i);
    Kingdom merchant_a = war_test_kingdom(6, ReligionType::PAGAN, 100.0, 40.0, 1000.0);
    Kingdom merchant_b = war_test_kingdom(7, ReligionType::PAGAN, 100.0, 40.0, 1000.0);
    merchant_a.territory.settlements.push_back(city_with_population(100));
    merchant_b.territory.settlements.push_back(city_with_population(100));
    CHECK(classify_war_type(ctx, merchant_a, merchant_b) == WarType::TRADE);

    Kingdom kin_a = war_test_kingdom(8, ReligionType::PAGAN, 100.0, 0.0, 100.0, 10.0, 200);
    Kingdom kin_b = war_test_kingdom(9, ReligionType::PAGAN, 100.0, 0.0, 100.0, 10.0, 200);
    kin_a.culture.values = {{0.5, 0.5, 0.5, 0.5}};
    kin_b.culture.values = {{0.5, 0.5, 0.5, 0.5}};
    CHECK(classify_war_type(ctx, kin_a, kin_b) == WarType::UNIFICATION);

    Kingdom claimant = war_test_kingdom(10, ReligionType::PAGAN);
    Kingdom weak_crown = war_test_kingdom(11, ReligionType::PAGAN, 20.0, 0.0, 100.0, 10.0, 100, 2);
    weak_crown.culture.values = {{0.9, 0.1, 0.9, 0.1}};
    CHECK(classify_war_type(ctx, claimant, weak_crown) == WarType::SUCCESSION);

    Kingdom plain_a = war_test_kingdom(12, ReligionType::PAGAN);
    Kingdom plain_b = war_test_kingdom(13, ReligionType::PAGAN);
    plain_b.culture.values = {{0.9, 0.1, 0.9, 0.1}};
    CHECK(classify_war_type(ctx, plain_a, plain_b) == WarType::CONQUEST);
}

TEST_CASE(typed_war_declaration_uses_type_narrative) {
    setenv("CIV_WAR_TYPES", "1", 1);
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    Kingdom aggressor = war_test_kingdom(0, ReligionType::PAGAN);
    Kingdom target = war_test_kingdom(1, ReligionType::MONOTHEIST);
    aggressor.ruler.name = "测试国王";
    target.ruler.name = "敌国国王";
    PersonSystem::WarLeader leader;
    leader.name = "测试将军";
    const std::string text = PersonSystem::war_declaration_text(
        aggressor, target, leader, WarType::RELIGIOUS);
    CHECK(text.find("【宗教战争】") != std::string::npos);
    unsetenv("CIV_WAR_TYPES");
}

TEST_CASE(world_eras_emit_war_type_milestones) {
    setenv("CIV_EPIC_WORLD_RECORDS", "1", 1);
    GameContext ctx;
    ctx.world_chronicle.total_pop_last_year = 10000;
    ctx.world_chronicle.total_treasury_last_year = 10000.0;
    ctx.world_chronicle.alive_kingdoms_last_year = 12;
    ctx.world_chronicle.max_tech_last_year = 1.0;

    std::vector<Kingdom> kingdoms;
    for (int i = 0; i < 12; ++i) {
        kingdoms.push_back(war_test_kingdom(i, ReligionType::PAGAN));
    }
    kingdoms[0].is_vassal = true;
    kingdoms[0].overlord_kingdom_id = 1;
    kingdoms[2].military.infantry = 100.0;
    kingdoms[3].military.infantry = 1.0;
    kingdoms[3].territory.settlements.clear();
    kingdoms[3].territory.settlements.push_back(city_with_population(10));
    kingdoms[4].politics.has_heresy = true;
    kingdoms[5].politics.religion_type = ReligionType::MONOTHEIST;
    for (int id : {6, 7}) {
        kingdoms[id].politics.merchant_power = 40.0;
        kingdoms[id].economy.treasury = 1000.0;
        kingdoms[id].territory.settlements.push_back(city_with_population(100));
    }
    for (int i = 0; i < 5; ++i) add_active_route(ctx, i);
    for (int id : {8, 9}) {
        kingdoms[id].territory.settlements.clear();
        kingdoms[id].territory.settlements.push_back(city_with_population(200));
        kingdoms[id].culture.values = {{0.5, 0.5, 0.5, 0.5}};
    }
    kingdoms[11].politics.legitimacy = 20.0;
    kingdoms[11].culture.values = {{0.9, 0.1, 0.9, 0.1}};
    kingdoms[11].territory.settlements.push_back(city_with_population(100));

    ctx.resize_matrices(kingdoms.size());
    for (int pair = 0; pair < 6; ++pair) {
        const int a = pair * 2;
        const int b = a + 1;
        ctx.warMatrix[a][b] = 1;
        ctx.warMatrix[b][a] = 1;
    }

    check_world_milestones(ctx, kingdoms, 100);

    bool religious = false;
    bool succession = false;
    bool trade = false;
    bool independence = false;
    bool extinction = false;
    bool unification = false;
    for (const EventRecord& ev : ctx.globalEventLog) {
        if (ev.description.find("【宗教战争时代】") != std::string::npos) religious = true;
        if (ev.description.find("【继承战争时代】") != std::string::npos) succession = true;
        if (ev.description.find("【商业战争时代】") != std::string::npos) trade = true;
        if (ev.description.find("【独立战争时代】") != std::string::npos) independence = true;
        if (ev.description.find("【灭绝战争时代】") != std::string::npos) extinction = true;
        if (ev.description.find("【统一战争时代】") != std::string::npos) unification = true;
    }
    CHECK(religious);
    CHECK(succession);
    CHECK(trade);
    CHECK(independence);
    CHECK(extinction);
    CHECK(unification);
    unsetenv("CIV_EPIC_WORLD_RECORDS");
}
