#include "test_framework.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "ActionExecutor.h"
#include "ActionRegistry.h"
#include "ActionSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "Types.h"
#include "UtilityEvaluator.h"

namespace {

Kingdom make_cr4_kingdom(int id, const std::string& name, double army,
                         double treasury) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = name;
    kingdom.alive = true;
    kingdom.military.infantry = army;
    kingdom.politics.stability = 60.0;
    kingdom.politics.legitimacy = 60.0;
    kingdom.economy.treasury = treasury;
    return kingdom;
}

Settlement make_cr4_city(int id, const std::string& name, int population,
                         double local_treasury) {
    Settlement city(2, 2, population, false, name, 0.8, 0.5);
    city.id = id;
    city.local_treasury = local_treasury;
    city.garrison = 10.0;
    city.happiness = 50.0;
    return city;
}

const ActionDescriptor& require_action(ActionRegistry& registry,
                                       const std::string& id) {
    const ActionDescriptor* action = registry.find_action(id);
    static ActionDescriptor fallback;
    return action != nullptr ? *action : fallback;
}

bool has_trauma(const Person& person, const std::string& tag) {
    return std::find(person.traumas.begin(), person.traumas.end(), tag) !=
           person.traumas.end();
}

}  // namespace

TEST_CASE(cr4_massacre_razes_city_and_marks_it_as_ruin) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    ctx.warMatrix[0][1] = 1;
    ctx.warMatrix[1][0] = 1;
    ctx.diplomacyMatrix[0][1] = 50.0;
    ctx.diplomacyMatrix[1][0] = 50.0;

    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_cr4_kingdom(0, "屠城国", 300.0, 1000.0);
    Kingdom target = make_cr4_kingdom(1, "受害国", 50.0, 100.0);
    Settlement city = make_cr4_city(10, "血城", 500, 250.0);
    city.buildings.push_back(BuildingType::FARM);
    city.buildings.push_back(BuildingType::MARKET);
    target.territory.settlements.push_back(city);
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    Person commander;
    commander.id = 100;
    commander.name = "铁手将军";
    commander.kingdom_id = actor.id;
    commander.is_alive = true;
    const int commander_id = ctx.add_person(commander);
    Commander record("铁手将军", 0.8, 0.2);
    record.person_id = commander_id;
    kingdoms[0].military.commanders.push_back(record);

    SettlementRecord trade;
    trade.id = city.id;
    trade.kingdom_id = target.id;
    trade.production.food = 5.0;
    ctx.trade.records[city.id] = trade;

    ActionRegistry registry;
    ActionExecutor executor;
    const ActionResult result = executor.execute(
        require_action(registry, "massacre"), kingdoms[0],
        kingdoms[1].territory.settlements[0], ctx, 60, &kingdoms);

    CHECK(result.executed);
    const Settlement& razed = kingdoms[1].territory.settlements[0];
    CHECK_EQ(razed.population, 0);
    CHECK(razed.ruined);
    CHECK(razed.rebuild_cost >= Balance::MASSACRE_REBUILD_MIN);
    CHECK(razed.buildings.empty());
    CHECK(razed.assigned_workers.empty());
    CHECK_EQ(razed.total_workers, 0);
    CHECK_EQ(razed.last_action_turn, -999);
    CHECK_EQ(kingdoms[0].massacre_notoriety_until, 80);
    CHECK(ctx.diplomacyMatrix[0][1] <= 0.0);
    CHECK(ctx.diplomacyMatrix[1][0] <= 0.0);
    const auto trade_it = ctx.trade.records.find(city.id);
    CHECK(trade_it != ctx.trade.records.end());
    if (trade_it != ctx.trade.records.end()) {
        CHECK(trade_it->second.ruined);
        CHECK(std::abs(trade_it->second.production.food) < 1e-12);
    }
    const Person* general = ctx.find_person(commander_id);
    CHECK(general != nullptr);
    if (general != nullptr) CHECK(has_trauma(*general, "极度血腥"));
}

TEST_CASE(cr4_massacre_notoriety_raises_neighbor_war_utility) {
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    ctx.current_turn = 40;
    ctx.ownerMap[0][0] = 0;
    ctx.ownerMap[0][1] = 1;

    Kingdom neighbor = make_cr4_kingdom(0, "邻国", 300.0, 1000.0);
    neighbor.territory.tiles.insert(0);
    Kingdom butcher = make_cr4_kingdom(1, "屠城国", 100.0, 1000.0);
    butcher.territory.tiles.insert(1);

    ActionRegistry registry;
    UtilityEvaluator evaluator;
    const ActionDescriptor& war = require_action(registry, "declare_war");
    const double normal = evaluator.evaluate(war, neighbor, butcher, &ctx);
    butcher.massacre_notoriety_until = 60;
    const double hostile = evaluator.evaluate(war, neighbor, butcher, &ctx);
    CHECK(hostile >= normal + 45.0);
}

TEST_CASE(cr4_vassalize_charges_upkeep_and_starts_revanchism) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(4, 4);
    ctx.resize_matrices(2);

    Person noble;
    noble.id = 7;
    noble.name = "旧贵族";
    noble.kingdom_id = 1;
    noble.is_commoner = false;
    noble.is_alive = true;
    const int noble_id = ctx.add_person(noble);

    Kingdom overlord = make_cr4_kingdom(0, "宗主国", 200.0, 100.0);
    Kingdom vassal = make_cr4_kingdom(1, "附庸国", 100.0, 50.0);
    ActionRegistry registry;
    ActionExecutor executor;
    const ActionResult result = executor.execute(
        require_action(registry, "vassalize"), overlord, vassal, ctx, 12);

    CHECK(result.executed);
    CHECK(vassal.is_vassal);
    CHECK(std::abs(overlord.economy.treasury - 80.0) < 1e-9);
    const Person* stored = ctx.find_person(noble_id);
    CHECK(stored != nullptr);
    if (stored != nullptr) {
        CHECK(stored->revanchism >= Balance::VASSAL_REVANCHISM_GAIN);
        CHECK(stored->pressure >= 10.0);
    }
}

TEST_CASE(cr4_vassal_revolts_when_overlord_cannot_afford_garrison) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(4, 4);
    ctx.resize_matrices(2);

    std::vector<Kingdom> kingdoms;
    Kingdom overlord = make_cr4_kingdom(0, "破产宗主", 100.0, 0.0);
    Kingdom vassal = make_cr4_kingdom(1, "附庸国", 100.0, 50.0);
    vassal.is_vassal = true;
    vassal.overlord_kingdom_id = overlord.id;
    vassal.vassalized_by_event_id = -1;
    vassal.territory.settlements.push_back(make_cr4_city(10, "附庸城", 500, 0.0));
    kingdoms.push_back(overlord);
    kingdoms.push_back(vassal);

    ActionSystem::process_vassal_obedience(ctx, kingdoms, 50);
    CHECK(!kingdoms[1].is_vassal);
    CHECK_EQ(kingdoms[1].overlord_kingdom_id, -1);
    CHECK_EQ(ctx.warMatrix[0][1], 1);
    CHECK_EQ(ctx.warMatrix[1][0], 1);
    bool independence_event = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find("附庸独立") != std::string::npos) {
            independence_event = true;
        }
    }
    CHECK(independence_event);
}

TEST_CASE(cr4_vassal_revolts_when_overlord_army_is_too_small) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(4, 4);
    ctx.resize_matrices(2);

    std::vector<Kingdom> kingdoms;
    Kingdom overlord = make_cr4_kingdom(0, "弱宗主", 10.0, 100.0);
    Kingdom vassal = make_cr4_kingdom(1, "强附庸", 200.0, 50.0);
    vassal.is_vassal = true;
    vassal.overlord_kingdom_id = overlord.id;
    vassal.territory.settlements.push_back(make_cr4_city(10, "附庸城", 500, 0.0));
    kingdoms.push_back(overlord);
    kingdoms.push_back(vassal);

    ActionSystem::process_vassal_obedience(ctx, kingdoms, 50);
    CHECK(!kingdoms[1].is_vassal);
    CHECK_EQ(ctx.warMatrix[0][1], 1);
}

TEST_CASE(cr4_ruined_city_only_rebuilds_after_paying_cost) {
    GameContext ctx;
    ctx.init_maps(4, 4);
    std::vector<Kingdom> kingdoms;
    Kingdom kingdom = make_cr4_kingdom(0, "重建国", 100.0, 100.0);
    Settlement city = make_cr4_city(10, "废墟", 0, 0.0);
    city.ruined = true;
    city.rebuild_cost = 200.0;
    kingdom.territory.settlements.push_back(city);
    kingdoms.push_back(kingdom);

    ActionSystem::process_ruined_settlements(ctx, kingdoms, 10);
    CHECK(kingdoms[0].territory.settlements[0].ruined);
    CHECK(std::abs(kingdoms[0].economy.treasury - 100.0) < 1e-9);

    kingdoms[0].economy.treasury = 300.0;
    ActionSystem::process_ruined_settlements(ctx, kingdoms, 11);
    CHECK(!kingdoms[0].territory.settlements[0].ruined);
    CHECK(std::abs(kingdoms[0].economy.treasury - 100.0) < 1e-9);
    CHECK(kingdoms[0].territory.settlements[0].population >= 20);
}

TEST_CASE(cr4_massacre_utility_requires_rebuild_reserve) {
    GameContext ctx;
    ctx.init_maps(4, 4);
    Kingdom poor = make_cr4_kingdom(0, "穷国", 300.0, 100.0);
    Kingdom rich = make_cr4_kingdom(1, "富国", 300.0, 1000.0);
    Settlement city = make_cr4_city(10, "血城", 500, 0.0);

    ActionRegistry registry;
    UtilityEvaluator evaluator;
    const ActionDescriptor& massacre = require_action(registry, "massacre");
    CHECK(std::abs(evaluator.evaluate(massacre, poor, city, &ctx)) < 1e-9);
    CHECK(evaluator.evaluate(massacre, rich, city, &ctx) > 0.0);
}

TEST_CASE(cr4_vassalize_utility_requires_treasury_and_army) {
    GameContext ctx;
    ctx.init_maps(4, 4);
    Kingdom weak = make_cr4_kingdom(0, "弱国", 10.0, 100.0);
    Kingdom strong = make_cr4_kingdom(1, "强国", 300.0, 1000.0);
    Kingdom target = make_cr4_kingdom(2, "目标", 200.0, 0.0);

    ActionRegistry registry;
    UtilityEvaluator evaluator;
    const ActionDescriptor& vassalize = require_action(registry, "vassalize");
    CHECK(std::abs(evaluator.evaluate(vassalize, weak, target, &ctx)) < 1e-9);
    CHECK(evaluator.evaluate(vassalize, strong, target, &ctx) > 0.0);
}
