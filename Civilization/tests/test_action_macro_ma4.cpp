#include "test_framework.h"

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

Kingdom make_atomic_kingdom(int id, const std::string& name, double army,
                            double treasury = 1000.0) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = name;
    kingdom.alive = true;
    kingdom.military.infantry = army;
    kingdom.politics.stability = 60.0;
    kingdom.politics.legitimacy = 30.0;
    kingdom.economy.treasury = treasury;
    kingdom.politics.religion_type = ReligionType::PAGAN;
    return kingdom;
}

Settlement make_atomic_city(int id, const std::string& name, int population,
                            double treasury = 100.0) {
    Settlement city(2, 2, population, false, name, 0.8, 0.5);
    city.id = id;
    city.local_treasury = treasury;
    city.garrison = 10.0;
    city.local_religions[ReligionType::PAGAN] = 1.0;
    return city;
}

const ActionDescriptor& action_of(ActionRegistry& registry,
                                  const std::string& id) {
    const ActionDescriptor* action = registry.find_action(id);
    static ActionDescriptor fallback;
    return action != nullptr ? *action : fallback;
}

bool has_text(const GameContext& ctx, const std::string& text) {
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find(text) != std::string::npos) return true;
    }
    return false;
}

}  // namespace

TEST_CASE(ma4_registry_replaces_macros_with_atomic_actions) {
    ActionRegistry registry;
    CHECK(registry.find_action("subjugate_and_marry") == nullptr);
    CHECK(registry.find_action("siege_and_massacre") == nullptr);
    CHECK(registry.find_action("massacre") != nullptr);
    CHECK(registry.find_action("raid") != nullptr);
    CHECK(registry.find_action("incite_heresy") != nullptr);
    CHECK_EQ(registry.get_actions(ActionScope::KINGDOM).size(), static_cast<size_t>(7));
}

TEST_CASE(ma4_script_hook_injects_declare_war_score) {
    use_example_hooks_for_test();
    GameContext ctx;
    ctx.init_maps(8, 8);
    Kingdom kingdom = make_atomic_kingdom(0, "好战国", 100.0);
    Person aggressive;
    aggressive.name = "好战君主";
    aggressive.preference[NeedType::POWER] = 2.0;
    const int aggressive_id = ctx.add_person(aggressive);
    kingdom.ruler.person_id = aggressive_id;

    ActionDescriptor action;
    action.id = "declare_war";
    action.base_utility = 10.0;
    const double boosted = ActionSystem::apply_script_interventions(
        ctx, action, 10.0, ctx.find_person(aggressive_id), &kingdom, nullptr);
    CHECK(std::abs(boosted - 60.0) < 1e-9);

    Person cautious;
    cautious.name = "谨慎君主";
    cautious.preference[NeedType::POWER] = 0.2;
    const int cautious_id = ctx.add_person(cautious);
    const double unchanged = ActionSystem::apply_script_interventions(
        ctx, action, 10.0, ctx.find_person(cautious_id), &kingdom, nullptr);
    CHECK(std::abs(unchanged - 10.0) < 1e-9);
}

TEST_CASE(ma4_massacre_requires_war_and_razes_enemy_city) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_atomic_kingdom(0, "攻方", 300.0, 1000.0);
    Kingdom target = make_atomic_kingdom(1, "守方", 50.0, 100.0);
    target.territory.settlements.push_back(make_atomic_city(10, "血城", 500, 250.0));
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    ActionRegistry registry;
    ActionExecutor executor;
    const ActionResult peacetime = executor.execute(
        action_of(registry, "massacre"), kingdoms[0],
        kingdoms[1].territory.settlements[0], ctx, 59, &kingdoms);
    CHECK(!peacetime.executed);
    CHECK_EQ(kingdoms[1].territory.settlements[0].population, 500);

    const ActionResult war = executor.execute(
        action_of(registry, "declare_war"), kingdoms[0], kingdoms[1], ctx, 60,
        &kingdoms);
    CHECK(war.executed);
    const double before_gold = kingdoms[0].economy.treasury;
    const ActionResult result = executor.execute(
        action_of(registry, "massacre"), kingdoms[0],
        kingdoms[1].territory.settlements[0], ctx, 60, &kingdoms);
    CHECK(result.executed);
    CHECK_EQ(kingdoms[1].territory.settlements[0].population, 0);
    CHECK(kingdoms[0].economy.treasury > before_gold);
    CHECK_EQ(ctx.warMatrix[0][1], 1);
    CHECK(!ctx.globalEventLog.empty());
    CHECK(ctx.globalEventLog.back().description.find('{') == std::string::npos);
}

TEST_CASE(ma4_raid_transfers_loot_without_war) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_atomic_kingdom(0, "劫掠国", 300.0, 1000.0);
    Kingdom target = make_atomic_kingdom(1, "受害国", 50.0, 100.0);
    target.territory.settlements.push_back(make_atomic_city(20, "商镇", 500, 250.0));
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    ActionRegistry registry;
    ActionExecutor executor;
    const double before_gold = kingdoms[0].economy.treasury;
    const ActionResult result = executor.execute(
        action_of(registry, "raid"), kingdoms[0],
        kingdoms[1].territory.settlements[0], ctx, 61, &kingdoms);
    CHECK(result.executed);
    CHECK(kingdoms[0].economy.treasury > before_gold);
    CHECK(kingdoms[1].territory.settlements[0].local_treasury < 250.0);
    CHECK(kingdoms[1].territory.settlements[0].population < 500);
    CHECK_EQ(ctx.warMatrix[0][1], 0);
}

TEST_CASE(ma4_incite_heresy_raises_local_religious_pressure) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(8, 8);
    ctx.resize_matrices(2);
    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_atomic_kingdom(0, "资助国", 100.0, 1000.0);
    Kingdom target = make_atomic_kingdom(1, "目标国", 100.0, 100.0);
    target.territory.settlements.push_back(make_atomic_city(20, "异端城", 500, 50.0));
    target.territory.settlements[0].local_religions[ReligionType::PAGAN] = 1.0;
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    ActionRegistry registry;
    ActionExecutor executor;
    const ActionResult result = executor.execute(
        action_of(registry, "incite_heresy"), kingdoms[0],
        kingdoms[1].territory.settlements[0], ctx, 70, &kingdoms);
    CHECK(result.executed);
    CHECK(kingdoms[0].economy.treasury < 1000.0);
    CHECK(kingdoms[1].territory.settlements[0].local_religions[ReligionType::PAGAN] < 1.0);
    CHECK(!kingdoms[1].territory.settlements[0].local_issues.empty());
    CHECK(has_text(ctx, "【煽动异端】") || has_text(ctx, "【异端之火】"));
}

TEST_CASE(ma4_atomic_utility_gates_massacre_and_raid) {
    ActionRegistry registry;
    UtilityEvaluator evaluator;
    Kingdom actor = make_atomic_kingdom(0, "强军", 300.0);
    Kingdom target = make_atomic_kingdom(1, "弱国", 50.0);
    target.territory.settlements.push_back(make_atomic_city(30, "边城", 500, 100.0));

    CHECK(evaluator.evaluate(action_of(registry, "massacre"), actor,
                             target.territory.settlements[0]) > 40.0);
    CHECK(evaluator.evaluate(action_of(registry, "raid"), actor,
                             target.territory.settlements[0]) > 40.0);

    Kingdom weak = make_atomic_kingdom(2, "弱军", 1.0);
    CHECK(evaluator.evaluate(action_of(registry, "massacre"), weak,
                             target.territory.settlements[0]) == 0.0);
    CHECK(evaluator.evaluate(action_of(registry, "raid"), weak,
                             target.territory.settlements[0]) == 0.0);
}
