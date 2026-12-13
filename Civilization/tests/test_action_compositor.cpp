#include "test_framework.h"

#include <string>
#include <vector>

#include "ActionCompositor.h"
#include "ActionExecutor.h"
#include "ActionRegistry.h"
#include "ActionSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "Types.h"
#include "UtilityEvaluator.h"

namespace {

Kingdom make_combo_kingdom(int id, const std::string& name, double army,
                           double treasury = 1000.0) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = name;
    kingdom.alive = true;
    kingdom.military.infantry = army;
    kingdom.politics.stability = 60.0;
    kingdom.politics.legitimacy = 40.0;
    kingdom.economy.treasury = treasury;
    return kingdom;
}

Settlement make_combo_city(int id, const std::string& name, int population,
                           double treasury) {
    Settlement city(2, 2, population, false, name, 0.8, 0.5);
    city.id = id;
    city.local_treasury = treasury;
    city.garrison = 10.0;
    city.happiness = 50.0;
    return city;
}

ActionCandidate candidate(const std::string& id, int target_id,
                          ActionTargetScope scope, double utility) {
    ActionCandidate result;
    result.action.id = id;
    result.action.actor_scope = ActionScope::KINGDOM;
    result.action.target_scope = scope;
    result.target_id = target_id;
    result.target_scope = scope;
    result.utility = utility;
    return result;
}

bool has_event_name(const GameContext& ctx, const std::string& name) {
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.name == name) return true;
    }
    return false;
}

}  // namespace

TEST_CASE(cr3_compositor_selects_top_two_distinct_actions) {
    const std::vector<ActionCandidate> candidates = {
        candidate("declare_war", 1, ActionTargetScope::KINGDOM, 80.0),
        candidate("massacre", 10, ActionTargetScope::SETTLEMENT, 70.0),
        candidate("marry", 1, ActionTargetScope::KINGDOM, 55.0),
        candidate("raid", 10, ActionTargetScope::SETTLEMENT, 30.0)};

    const ActionPlan plan = ActionCompositor::select(candidates, 40.0);
    CHECK(plan.has_primary());
    CHECK_EQ(plan.primary.action.id, std::string("declare_war"));
    CHECK(plan.has_secondary);
    CHECK_EQ(plan.secondary.action.id, std::string("massacre"));
    CHECK(plan.primary.action.id != plan.secondary.action.id);

    const ActionPlan no_secondary = ActionCompositor::select(candidates, 75.0);
    CHECK(no_secondary.has_primary());
    CHECK(!no_secondary.has_secondary);

    const std::vector<ActionCandidate> duplicate = {
        candidate("declare_war", 1, ActionTargetScope::KINGDOM, 80.0),
        candidate("declare_war", 2, ActionTargetScope::KINGDOM, 70.0)};
    const ActionPlan only_one = ActionCompositor::select(duplicate, 40.0);
    CHECK(only_one.has_primary());
    CHECK(!only_one.has_secondary);

    std::vector<ActionCandidate> grouped = {
        candidate("declare_war", 1, ActionTargetScope::KINGDOM, 80.0),
        candidate("massacre", 10, ActionTargetScope::SETTLEMENT, 75.0),
        candidate("marry", 1, ActionTargetScope::KINGDOM, 55.0)};
    grouped[0].target_group_id = 1;
    grouped[1].target_group_id = 2;
    grouped[2].target_group_id = 1;
    const ActionPlan same_target = ActionCompositor::select(grouped, 40.0);
    CHECK_EQ(same_target.primary.action.id, std::string("declare_war"));
    CHECK_EQ(same_target.secondary.action.id, std::string("marry"));
}

TEST_CASE(cr3_executor_runs_declare_war_and_massacre_combo) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_combo_kingdom(0, "甲国", 300.0);
    Kingdom target = make_combo_kingdom(1, "乙国", 50.0, 100.0);
    target.territory.settlements.push_back(make_combo_city(10, "血城", 500, 250.0));
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    ActionExecutor executor;
    const ActionCandidate war =
        candidate("declare_war", 1, ActionTargetScope::KINGDOM, 90.0);
    const ActionCandidate massacre =
        candidate("massacre", 10, ActionTargetScope::SETTLEMENT, 80.0);
    const ActionResult result = executor.execute_combo(
        war, massacre, kingdoms[0], ctx, 60, &kingdoms);
    CHECK(result.executed);
    CHECK_EQ(result.context.at("combo"),
             std::string("combo_declare_war_and_massacre"));
    CHECK_EQ(ctx.warMatrix[0][1], 1);
    CHECK_EQ(kingdoms[1].territory.settlements[0].population, 0);
    CHECK(has_event_name(ctx, "combo_declare_war_and_massacre"));
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.name != "combo_declare_war_and_massacre") continue;
        CHECK(!event.description.empty());
        CHECK(event.description.find('{') == std::string::npos);
    }
}

TEST_CASE(cr3_action_system_forces_top_two_into_combo) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_combo_kingdom(0, "进攻国", 300.0);
    Kingdom target = make_combo_kingdom(1, "防守国", 50.0, 100.0);
    target.territory.settlements.push_back(make_combo_city(10, "边城", 500, 250.0));
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    ActionRegistry registry;
    registry.register_action("declare_war", ActionScope::KINGDOM,
                             ActionTargetScope::KINGDOM, 90.0);
    registry.register_action("massacre", ActionScope::KINGDOM,
                             ActionTargetScope::SETTLEMENT, 80.0);
    UtilityEvaluator evaluator;
    ActionExecutor executor;
    ActionSystem system(registry, evaluator, executor);

    CHECK(system.tick(ctx, kingdoms, 70, 0.0));
    CHECK_EQ(ctx.warMatrix[0][1], 1);
    CHECK_EQ(kingdoms[1].territory.settlements[0].population, 0);
    CHECK(has_event_name(ctx, "combo_declare_war_and_massacre"));
}

TEST_CASE(cr3_executor_runs_remaining_combo_mappings) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");

    {
        GameContext ctx;
        ctx.init_maps(8, 8);
        ctx.resize_matrices(2);
        std::vector<Kingdom> kingdoms;
        kingdoms.push_back(make_combo_kingdom(0, "甲国", 300.0));
        kingdoms.push_back(make_combo_kingdom(1, "乙国", 50.0, 100.0));
        ActionExecutor executor;
        const ActionResult result = executor.execute_combo(
            candidate("declare_war", 1, ActionTargetScope::KINGDOM, 90.0),
            candidate("vassalize", 1, ActionTargetScope::KINGDOM, 80.0),
            kingdoms[0], ctx, 80, &kingdoms);
        CHECK(result.executed);
        CHECK(kingdoms[1].is_vassal);
        CHECK_EQ(ctx.warMatrix[0][1], 1);
        CHECK(has_event_name(ctx, "combo_declare_war_and_vassalize"));
    }

    {
        GameContext ctx;
        ctx.init_maps(8, 8);
        ctx.resize_matrices(2);
        std::vector<Kingdom> kingdoms;
        kingdoms.push_back(make_combo_kingdom(0, "甲国", 200.0, 1000.0));
        kingdoms.push_back(make_combo_kingdom(1, "乙国", 200.0, 100.0));
        ActionExecutor executor;
        const double before = kingdoms[0].economy.treasury;
        const ActionResult result = executor.execute_combo(
            candidate("marry", 1, ActionTargetScope::KINGDOM, 80.0),
            candidate("vassalize", 1, ActionTargetScope::KINGDOM, 70.0),
            kingdoms[0], ctx, 90, &kingdoms);
        CHECK(result.executed);
        CHECK(kingdoms[1].is_vassal);
        CHECK_EQ(kingdoms[1].overlord_kingdom_id, 0);
        CHECK(kingdoms[0].last_marriage_turn == 90);
        CHECK(kingdoms[0].economy.treasury < before);
        CHECK(has_event_name(ctx, "combo_marry_and_vassalize"));
    }

    {
        GameContext ctx;
        ctx.init_maps(8, 8);
        ctx.resize_matrices(2);
        std::vector<Kingdom> kingdoms;
        kingdoms.push_back(make_combo_kingdom(0, "甲国", 300.0, 1000.0));
        kingdoms.push_back(make_combo_kingdom(1, "乙国", 50.0, 100.0));
        kingdoms[1].territory.settlements.push_back(
            make_combo_city(10, "边城", 500, 250.0));
        ActionExecutor executor;
        const double before = kingdoms[0].economy.treasury;
        const ActionResult result = executor.execute_combo(
            candidate("raid", 10, ActionTargetScope::SETTLEMENT, 80.0),
            candidate("marry", 1, ActionTargetScope::KINGDOM, 70.0),
            kingdoms[0], ctx, 100, &kingdoms);
        CHECK(result.executed);
        CHECK(kingdoms[0].economy.treasury > before);
        CHECK(kingdoms[1].territory.settlements[0].local_treasury < 250.0);
        CHECK(kingdoms[1].last_marriage_turn == 100);
        CHECK(has_event_name(ctx, "combo_raid_and_marry"));
    }
}
