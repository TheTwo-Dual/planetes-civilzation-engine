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
#include "UtilityEvaluator.h"

namespace {

Kingdom make_kingdom(int id, const std::string& name, double army,
                     double stability, double treasury) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = name;
    kingdom.alive = true;
    kingdom.military.infantry = army;
    kingdom.politics.stability = stability;
    kingdom.economy.treasury = treasury;
    return kingdom;
}

}  // namespace

TEST_CASE(ma1_action_registry_registers_and_queries_actions) {
    ActionRegistry registry;
    CHECK_EQ(registry.get_actions(ActionScope::KINGDOM).size(), static_cast<size_t>(7));
    CHECK_EQ(registry.get_actions(ActionScope::PERSON).size(), static_cast<size_t>(10));

    const ActionDescriptor* vassalize = registry.find_action("vassalize");
    CHECK(vassalize != nullptr);
    if (vassalize != nullptr) {
        CHECK_EQ(static_cast<int>(vassalize->actor_scope), static_cast<int>(ActionScope::KINGDOM));
        CHECK_EQ(static_cast<int>(vassalize->target_scope),
                 static_cast<int>(ActionTargetScope::KINGDOM));
    }

    CHECK(registry.register_action("gift", ActionScope::KINGDOM,
                                   ActionTargetScope::KINGDOM, 12.0));
    CHECK_EQ(registry.get_actions(ActionScope::KINGDOM).size(), static_cast<size_t>(8));
    CHECK(registry.find_action("gift") != nullptr);
    CHECK(!registry.register_action("", ActionScope::KINGDOM,
                                    ActionTargetScope::KINGDOM, 1.0));
}

TEST_CASE(ma1_vassalize_utility_beats_declare_war_for_weak_collapsed_target) {
    ActionRegistry registry;
    const ActionDescriptor* vassalize = registry.find_action("vassalize");
    const ActionDescriptor* declare_war = registry.find_action("declare_war");
    CHECK(vassalize != nullptr);
    CHECK(declare_war != nullptr);
    if (vassalize == nullptr || declare_war == nullptr) return;

    Kingdom actor = make_kingdom(0, "强国", 200.0, 70.0, 1000.0);
    actor.military.commanders.push_back(Commander("将军", 0.8, 0.2));
    Kingdom target = make_kingdom(1, "破产国", 200.0, 30.0, -50.0);

    UtilityEvaluator evaluator;
    const double vassalize_score = evaluator.evaluate(*vassalize, actor, target);
    const double war_score = evaluator.evaluate(*declare_war, actor, target);
    CHECK(vassalize_score > war_score);
    CHECK(vassalize_score >= 0.0);
    CHECK(vassalize_score <= 100.0);
    CHECK(war_score >= 0.0);
    CHECK(war_score <= 100.0);
}

TEST_CASE(ma1_action_system_emits_narrative_for_best_action) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_kingdom(0, "强国", 200.0, 70.0, 1000.0);
    actor.military.commanders.push_back(Commander("将军", 0.8, 0.2));
    Kingdom target = make_kingdom(1, "破产国", 200.0, 30.0, -50.0);
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    ActionSystem system;
    const bool executed = system.tick(ctx, kingdoms, 7);
    CHECK(executed);
    CHECK(ctx.globalEventLog.size() >= static_cast<size_t>(3));
    bool combo_event = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        CHECK(!event.description.empty());
        CHECK(event.description.find('{') == std::string::npos);
        CHECK_EQ(event.turn, 7);
        if (event.name == "combo_marry_and_vassalize") combo_event = true;
    }
    // CR-3: vassalize + marry 由组合器下发，附庸状态仍会真实落地。
    CHECK(kingdoms[1].is_vassal);
    CHECK(kingdoms[1].politics.stability >= 60.0);
    CHECK(combo_event);
    CHECK(kingdoms[0].military.commanders.size() == static_cast<size_t>(1));
}

TEST_CASE(ma1_action_system_respects_threshold) {
    GameContext ctx;
    std::vector<Kingdom> kingdoms;
    Kingdom actor = make_kingdom(0, "强国", 200.0, 70.0, 1000.0);
    actor.military.commanders.push_back(Commander("将军", 0.8, 0.2));
    Kingdom target = make_kingdom(1, "破产国", 200.0, 30.0, -50.0);
    kingdoms.push_back(actor);
    kingdoms.push_back(target);

    ActionSystem system;
    CHECK(!system.tick(ctx, kingdoms, 8, 101.0));
    CHECK(ctx.globalEventLog.empty());
}
