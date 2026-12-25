// CR-7B: persistent script variables and external action-combo rules.
#include "test_framework.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "ActionCombo.h"
#include "ActionCompositor.h"
#include "ActionExecutor.h"
#include "ActionRegistry.h"
#include "ActionSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "PropertyResolver.h"
#include "ScriptEngine.h"
#include "ScriptHooks.h"
#include "UtilityEvaluator.h"
#include "Types.h"

namespace {

Kingdom make_kingdom(int id, const std::string& name, double army = 300.0,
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

Settlement make_city(int id, const std::string& name, int population,
                     double treasury) {
    Settlement city(2, 2, population, false, name, 0.8, 0.5);
    city.id = id;
    city.local_treasury = treasury;
    city.garrison = 10.0;
    city.happiness = 50.0;
    return city;
}

ActionCandidate candidate(const std::string& id, int target_id,
                          ActionTargetScope scope, double utility,
                          int group_id) {
    ActionCandidate result;
    result.action.id = id;
    result.action.actor_scope = ActionScope::KINGDOM;
    result.action.target_scope = scope;
    result.target_id = target_id;
    result.target_scope = scope;
    result.target_group_id = group_id;
    result.utility = utility;
    return result;
}

const char* kComboPath = "build/cr7b_action_combos_test.txt";

void write_text(const std::string& path, const std::string& text) {
    std::ofstream out(path);
    out << text;
}

bool has_event_name(const GameContext& ctx, const std::string& name) {
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.name == name) return true;
    }
    return false;
}

}  // namespace

TEST_CASE(cr7b_script_var_persists_and_cooldown_hook) {
    use_example_hooks_for_test();
    GameContext ctx;
    ctx.current_turn = 3;
    Person person;
    person.kingdom_id = 1;
    Kingdom kingdom;
    kingdom.id = 1;

    ScriptHooks::trigger_hook("hook_script_var_cooldown", ctx, &person, &kingdom);
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(1));
    const auto found = ctx.script_vars.find("hook_script_var_cooldown:cooldown");
    CHECK(found != ctx.script_vars.end());
    if (found != ctx.script_vars.end()) {
        CHECK(std::fabs(found->second - 10.0) < 1e-12);
    }

    // No implicit decrement: the hook stays on cooldown until a script writes it.
    ScriptHooks::trigger_hook("hook_script_var_cooldown", ctx, &person, &kingdom);
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(1));
    CHECK(std::fabs(ctx.script_vars["hook_script_var_cooldown:cooldown"] - 10.0) <
          1e-12);
}

TEST_CASE(cr7b_script_var_is_isolated_per_script) {
    GameContext ctx;
    Person person;
    Kingdom kingdom;

    ScriptEngine writer(&ctx);
    CHECK(writer.run_text(
        "effect_all:\n"
        "    script_var.x = 5\n",
        "script_a", &person, &kingdom));

    ScriptEngine reader(&ctx);
    CHECK(reader.run_text(
        "trigger_all:\n"
        "    script_var.x == 0\n"
        "effect_all:\n"
        "    script_var.y = 1\n",
        "script_b", &person, &kingdom));

    CHECK(std::fabs(ctx.script_vars["script_a:x"] - 5.0) < 1e-12);
    CHECK(std::fabs(ctx.script_vars["script_b:y"] - 1.0) < 1e-12);
    CHECK(ctx.script_vars.find("script_b:x") == ctx.script_vars.end());
}

TEST_CASE(cr7b_script_var_limits_and_clamp) {
    GameContext ctx;
    PropertyResolver resolver;
    resolver.set_context(&ctx);
    resolver.set_script_id("limit");

    for (int i = 0; i < MAX_SCRIPT_VARS_PER_SCRIPT; ++i) {
        resolver.set_property("script_var.v" + std::to_string(i), nullptr, nullptr,
                              static_cast<double>(i));
    }
    CHECK_EQ(ctx.script_vars.size(),
             static_cast<size_t>(MAX_SCRIPT_VARS_PER_SCRIPT));

    resolver.set_property("script_var.overflow", nullptr, nullptr, 1.0);
    CHECK_EQ(ctx.script_vars.size(),
             static_cast<size_t>(MAX_SCRIPT_VARS_PER_SCRIPT));
    CHECK(ctx.script_vars.find("limit:overflow") == ctx.script_vars.end());

    resolver.set_property("script_var." + std::string(65, 'a'), nullptr, nullptr,
                          1.0);
    CHECK_EQ(ctx.script_vars.size(),
             static_cast<size_t>(MAX_SCRIPT_VARS_PER_SCRIPT));

    resolver.set_property("script_var.v0", nullptr, nullptr, 1.0e12);
    CHECK(std::fabs(ctx.script_vars["limit:v0"] - SCRIPT_VAR_MAX) < 1e-6);
    resolver.set_property("script_var.v0", nullptr, nullptr, -1.0e12);
    CHECK(std::fabs(ctx.script_vars["limit:v0"] - SCRIPT_VAR_MIN) < 1e-6);
}

TEST_CASE(cr7b_action_combo_rule_matches_before_builtin_fallback) {
    write_text(kComboPath,
               "[combo]\n"
               "id = zzz_raid_and_vassalize\n"
               "action_a = raid\n"
               "action_b = vassalize\n"
               "narrative_key = tpl.combo_raid_and_marry\n"
               "condition_all:\n"
               "    kingdom.official_religion == 2\n"
               "    kingdom.has_religion(MONOTHEIST)\n"
               "mode = sequential\n"
               "allow_war_combo = true\n"
               "\n"
               "[combo]\n"
               "id = aaa_raid_and_vassalize\n"
               "action_a = raid\n"
               "action_b = vassalize\n"
               "narrative_key = tpl.combo_raid_and_marry\n"
               "condition_all:\n"
               "    kingdom.official_religion == 2\n"
               "mode = sequential\n"
               "allow_war_combo = true\n");

    ActionComboRegistry registry;
    CHECK(registry.load_file(kComboPath));
    CHECK_EQ(registry.rules().size(), static_cast<size_t>(2));
    CHECK_EQ(registry.rules()[0].id, std::string("aaa_raid_and_vassalize"));
    CHECK_EQ(registry.rules()[1].id, std::string("zzz_raid_and_vassalize"));

    GameContext ctx;
    Kingdom actor = make_kingdom(0, "甲国");
    actor.politics.religion_type = ReligionType::MONOTHEIST;
    Kingdom target = make_kingdom(1, "乙国", 50.0, 100.0);
    target.territory.settlements.push_back(make_city(10, "边城", 500, 250.0));
    std::vector<Kingdom> kingdoms{actor, target};

    const std::vector<ActionCandidate> candidates = {
        candidate("raid", 10, ActionTargetScope::SETTLEMENT, 80.0, 1),
        candidate("vassalize", 1, ActionTargetScope::KINGDOM, 70.0, 1)};
    const ActionPlan plan = ActionCompositor::select(
        candidates, 40.0, &registry, &ctx, &kingdoms[0]);
    CHECK(plan.has_primary());
    CHECK(plan.has_secondary);
    CHECK(plan.external_combo);
    CHECK_EQ(plan.combo_id, std::string("aaa_raid_and_vassalize"));
    CHECK_EQ(plan.primary.action.id, std::string("raid"));
    CHECK_EQ(plan.secondary.action.id, std::string("vassalize"));

    kingdoms[0].politics.religion_type = ReligionType::PAGAN;
    const ActionPlan no_match = ActionCompositor::select(
        candidates, 40.0, &registry, &ctx, &kingdoms[0]);
    CHECK(!no_match.external_combo);
}

TEST_CASE(cr7b_action_combo_executes_parent_and_children) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    write_text(kComboPath,
               "[combo]\n"
               "id = raid_and_vassalize\n"
               "action_a = raid\n"
               "action_b = vassalize\n"
               "narrative_key = tpl.combo_raid_and_marry\n"
               "condition_all:\n"
               "    kingdom.has_religion(MONOTHEIST)\n"
               "mode = sequential\n"
               "allow_war_combo = true\n");

    ActionComboRegistry registry;
    CHECK(registry.load_file(kComboPath));

    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_kingdom(0, "甲国");
    actor.politics.religion_type = ReligionType::MONOTHEIST;
    Kingdom target = make_kingdom(1, "乙国", 50.0, 100.0);
    target.territory.settlements.push_back(make_city(10, "边城", 500, 250.0));
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    const std::vector<ActionCandidate> candidates = {
        candidate("raid", 10, ActionTargetScope::SETTLEMENT, 80.0, 1),
        candidate("vassalize", 1, ActionTargetScope::KINGDOM, 70.0, 1)};
    const ActionPlan plan = ActionCompositor::select(
        candidates, 40.0, &registry, &ctx, &kingdoms[0]);
    CHECK(plan.external_combo);

    ActionExecutor executor;
    const ActionResult result = execute_external_action_combo(
        plan, kingdoms[0], ctx, 60, &kingdoms, executor);
    CHECK(result.executed);
    CHECK_EQ(result.context.at("combo"), std::string("raid_and_vassalize"));
    CHECK_EQ(result.context.at("first_executed"), std::string("1"));
    CHECK_EQ(result.context.at("second_executed"), std::string("1"));
    CHECK(kingdoms[1].is_vassal);
    CHECK_EQ(kingdoms[1].territory.settlements[0].population, 460);

    int parent_id = -1;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.name == "raid_and_vassalize") {
            parent_id = event.event_id;
            CHECK(!event.description.empty());
            CHECK(event.description.find('{') == std::string::npos);
        }
    }
    CHECK(parent_id >= 0);
    int children = 0;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.parent_event_id == parent_id) ++children;
    }
    CHECK(children >= 2);
    CHECK_EQ(ctx.current_causal_parent_event_id, -1);
}

TEST_CASE(cr7b_action_system_uses_external_combo_rule) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    write_text(kComboPath,
               "[combo]\n"
               "id = war_and_vassalize_custom\n"
               "action_a = declare_war\n"
               "action_b = vassalize\n"
               "narrative_key = tpl.combo_war_and_vassalize\n"
               "condition_all:\n"
               "    kingdom.has_religion(MONOTHEIST)\n"
               "mode = sequential\n"
               "allow_war_combo = true\n");
    ActionComboRegistry::instance().set_path(kComboPath);

    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_kingdom(0, "甲国");
    actor.politics.religion_type = ReligionType::MONOTHEIST;
    Kingdom target = make_kingdom(1, "乙国", 50.0, 100.0);
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    ActionRegistry registry;
    registry.register_action("declare_war", ActionScope::KINGDOM,
                             ActionTargetScope::KINGDOM, 90.0);
    registry.register_action("vassalize", ActionScope::KINGDOM,
                             ActionTargetScope::KINGDOM, 80.0);
    UtilityEvaluator evaluator;
    ActionExecutor executor;
    ActionSystem system(registry, evaluator, executor);

    CHECK(system.tick(ctx, kingdoms, 70, 0.0));
    CHECK_EQ(ctx.warMatrix[0][1], 1);
    CHECK(kingdoms[1].is_vassal);
    CHECK(has_event_name(ctx, "war_and_vassalize_custom"));

    ActionComboRegistry::instance().clear();
}

TEST_CASE(cr7b_action_combo_war_protection_and_reload) {
    write_text(kComboPath,
               "[combo]\n"
               "id = raid_and_vassalize\n"
               "action_a = raid\n"
               "action_b = vassalize\n"
               "condition_all:\n"
               "    kingdom.has_religion(MONOTHEIST)\n"
               "mode = sequential\n"
               "allow_war_combo = false\n");

    ActionComboRegistry registry;
    CHECK(registry.load_file(kComboPath));
    CHECK_EQ(registry.rules().size(), static_cast<size_t>(1));
    CHECK(!registry.rules()[0].allow_war_combo);

    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_kingdom(0, "甲国");
    actor.politics.religion_type = ReligionType::MONOTHEIST;
    Kingdom target = make_kingdom(1, "乙国", 50.0, 100.0);
    target.territory.settlements.push_back(make_city(10, "边城", 500, 250.0));
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    const std::vector<ActionCandidate> candidates = {
        candidate("raid", 10, ActionTargetScope::SETTLEMENT, 80.0, 1),
        candidate("vassalize", 1, ActionTargetScope::KINGDOM, 70.0, 1)};
    const ActionPlan plan = ActionCompositor::select(
        candidates, 40.0, &registry, &ctx, &kingdoms[0]);
    CHECK(plan.external_combo);
    CHECK(!plan.allow_war_combo);

    ActionExecutor executor;
    const ActionResult result = execute_external_action_combo(
        plan, kingdoms[0], ctx, 61, &kingdoms, executor);
    CHECK(result.executed);
    CHECK_EQ(result.context.at("second_executed"), std::string("0"));
    CHECK_EQ(result.context.at("combo_fallback"), std::string("1"));
    CHECK(!kingdoms[1].is_vassal);
    CHECK_EQ(kingdoms[1].territory.settlements[0].population, 460);
    CHECK(!has_event_name(ctx, "raid_and_vassalize"));

    // Hot reload is size/mtime based: a rewritten file is observed by rules().
    write_text(kComboPath,
               "[combo]\n"
               "id = reloaded_rule\n"
               "action_a = raid\n"
               "action_b = vassalize\n"
               "condition_all:\n"
               "    kingdom.has_religion(MONOTHEIST)\n"
               "mode = sequential\n"
               "allow_war_combo = true\n");
    CHECK_EQ(registry.rules().size(), static_cast<size_t>(1));
    CHECK_EQ(registry.rules()[0].id, std::string("reloaded_rule"));
    CHECK(registry.rules()[0].allow_war_combo);
}

TEST_CASE(cr7b_action_combo_malformed_and_missing_are_safe) {
    write_text(kComboPath,
               "[combo]\n"
               "id = broken_rule\n"
               "action_a = raid\n"
               "mode = sequential\n"
               "\n"
               "[combo]\n"
               "id = good_rule\n"
               "action_a = raid\n"
               "action_b = vassalize\n"
               "condition_all:\n"
               "    kingdom.official_religion == 2\n");

    ActionComboRegistry registry;
    CHECK(registry.load_file(kComboPath));
    CHECK_EQ(registry.rules().size(), static_cast<size_t>(1));
    CHECK_EQ(registry.rules()[0].id, std::string("good_rule"));

    ActionComboRegistry missing;
    CHECK(!missing.load_file("build/cr7b_missing_combos.txt"));
    CHECK(missing.rules().empty());

    GameContext ctx;
    Kingdom actor = make_kingdom(0, "甲国");
    Kingdom target = make_kingdom(1, "乙国");
    std::vector<Kingdom> kingdoms{actor, target};
    const std::vector<ActionCandidate> candidates = {
        candidate("raid", 10, ActionTargetScope::SETTLEMENT, 80.0, 1),
        candidate("vassalize", 1, ActionTargetScope::KINGDOM, 70.0, 1)};
    const ActionPlan plan = ActionCompositor::select(
        candidates, 40.0, &missing, &ctx, &kingdoms[0]);
    CHECK(!plan.external_combo);
}
