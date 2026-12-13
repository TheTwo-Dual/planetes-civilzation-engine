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

namespace {

Kingdom make_effect_kingdom(int id, const std::string& name) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = name;
    kingdom.alive = true;
    kingdom.military.infantry = 100.0;
    kingdom.politics.stability = 60.0;
    kingdom.economy.treasury = 100.0;
    return kingdom;
}

const ActionDescriptor& require_action(ActionRegistry& registry, const std::string& id) {
    const ActionDescriptor* action = registry.find_action(id);
    static ActionDescriptor fallback;
    return action != nullptr ? *action : fallback;
}

}  // namespace

TEST_CASE(ma2_event_ids_and_parent_chain) {
    GameContext ctx;
    NarrativeTranslator::load_narrative_file("data/narrative.txt");

    EventRecord parent(1, "第1年", EventType::POLITICAL, 0, "父事件", false);
    const int parent_id = ctx.push_global_event(parent);
    CHECK(parent_id >= 0);
    CHECK_EQ(parent.event_id, parent_id);
    CHECK_EQ(parent.parent_event_id, -1);

    ctx.current_causal_parent_event_id = parent_id;
    EventRecord child(2, "第2年", EventType::WAR, 0, "子事件", true);
    const int child_id = ctx.push_global_event(child);
    CHECK(child_id >= 0);
    CHECK_EQ(child.parent_event_id, parent_id);
    CHECK(ctx.find_event(parent_id) != nullptr);
    CHECK(ctx.find_event(child_id) != nullptr);

    ctx.current_causal_parent_event_id = -1;
    CHECK_EQ(ctx.next_event_id, child_id + 1);
}

TEST_CASE(ma2_vassalize_writes_real_vassal_state) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(4, 4);

    Kingdom actor = make_effect_kingdom(0, "宗主国");
    Kingdom target = make_effect_kingdom(1, "附庸国");
    ActionRegistry registry;
    ActionExecutor executor;
    const ActionResult result = executor.execute(
        require_action(registry, "vassalize"), actor, target, ctx, 12);
    CHECK(result.executed);
    CHECK(target.is_vassal);
    CHECK_EQ(target.overlord_kingdom_id, actor.id);
    CHECK(target.vassalized_by_event_id >= 0);
    CHECK(ctx.find_event(target.vassalized_by_event_id) != nullptr);

    // 附庸不能再被附庸，也不能反向附庸。
    Kingdom second = make_effect_kingdom(2, "第二附庸");
    const ActionResult nested = executor.execute(
        require_action(registry, "vassalize"), actor, target, ctx, 13);
    CHECK(!nested.executed);
    const ActionResult reverse = executor.execute(
        require_action(registry, "vassalize"), target, actor, ctx, 14);
    CHECK(!reverse.executed);
    (void)second;
}

TEST_CASE(ma2_declare_war_writes_matrices_and_parent) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(4, 4);
    ctx.resize_matrices(2);

    Kingdom actor = make_effect_kingdom(0, "进攻国");
    Kingdom target = make_effect_kingdom(1, "防守国");
    ActionRegistry registry;
    ActionExecutor executor;
    const ActionResult result = executor.execute(
        require_action(registry, "declare_war"), actor, target, ctx, 20);
    CHECK(result.executed);
    CHECK_EQ(ctx.warMatrix[0][1], 1);
    CHECK_EQ(ctx.warMatrix[1][0], 1);
    CHECK_EQ(ctx.warStateMatrix[0][1].parent_event_id,
             std::stoi(result.context.at("event_id")));

    const int action_event_id = std::stoi(result.context.at("event_id"));
    bool found_child = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.parent_event_id == action_event_id) {
            found_child = true;
            break;
        }
    }
    CHECK(found_child);
}

TEST_CASE(ma2_marry_improves_relations_and_records_memory) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(4, 4);
    ctx.resize_matrices(2);
    ctx.diplomacyMatrix[0][1] = 0.0;
    ctx.diplomacyMatrix[1][0] = 0.0;

    Person p0;
    p0.name = "甲国贵族";
    p0.kingdom_id = 0;
    ctx.add_person(p0);
    Person p1;
    p1.name = "乙国贵族";
    p1.kingdom_id = 1;
    ctx.add_person(p1);

    Kingdom actor = make_effect_kingdom(0, "甲国");
    Kingdom target = make_effect_kingdom(1, "乙国");
    ActionRegistry registry;
    ActionExecutor executor;
    const ActionResult result = executor.execute(
        require_action(registry, "marry"), actor, target, ctx, 30);
    CHECK(result.executed);
    CHECK(std::abs(ctx.diplomacyMatrix[0][1] - 20.0) < 1e-9);
    CHECK(std::abs(ctx.diplomacyMatrix[1][0] - 20.0) < 1e-9);
    const int event_id = std::stoi(result.context.at("event_id"));
    bool remembered = false;
    for (const Person& person : ctx.persons) {
        for (int id : person.memory_event_ids) {
            if (id == event_id) remembered = true;
        }
    }
    CHECK(remembered);
}

TEST_CASE(ma2_assassination_kills_target_and_can_trigger_succession) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(4, 4);
    ctx.resize_matrices(2);

    Person target;
    target.name = "被刺君主";
    target.kingdom_id = 0;
    target.martial = 60.0;
    const int target_id = ctx.add_person(target);
    Person actor;
    actor.name = "刺客";
    actor.kingdom_id = 1;
    actor.martial = 80.0;
    ctx.add_person(actor);

    std::vector<Kingdom> kingdoms;
    Kingdom kingdom = make_effect_kingdom(0, "遇刺国");
    kingdom.ruler.person_id = target_id;
    kingdom.ruler.name = "被刺君主";
    kingdoms.push_back(kingdom);

    ActionRegistry registry;
    ActionExecutor executor;
    Person* actor_ptr = ctx.find_person(1);
    Person* target_ptr = ctx.find_person(target_id);
    CHECK(actor_ptr != nullptr);
    CHECK(target_ptr != nullptr);
    if (actor_ptr == nullptr || target_ptr == nullptr) return;
    const ActionResult result = executor.execute(
        require_action(registry, "assassinate"), *actor_ptr, *target_ptr,
        ctx, 40, &kingdoms);
    CHECK(result.executed);
    CHECK(!ctx.find_person(target_id)->is_alive);
    CHECK(kingdoms[0].ruler.person_id != target_id);
    CHECK(result.context.find("succession_crisis") != result.context.end());
}

TEST_CASE(ma2_vassal_tribute_transfers_local_treasury) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(4, 4);

    std::vector<Kingdom> kingdoms;
    Kingdom overlord = make_effect_kingdom(0, "宗主国");
    overlord.economy.treasury = 100.0;
    Kingdom vassal = make_effect_kingdom(1, "附庸国");
    vassal.is_vassal = true;
    vassal.overlord_kingdom_id = overlord.id;
    vassal.vassalized_by_event_id = 7;
    vassal.economy.treasury = 100.0;
    Settlement city;
    city.id = 0;
    city.name = "附庸城";
    city.local_treasury = 50.0;
    vassal.territory.settlements.push_back(city);
    kingdoms.push_back(overlord);
    kingdoms.push_back(vassal);

    ActionSystem::process_vassal_tribute(ctx, kingdoms, 50);
    CHECK(std::abs(kingdoms[1].economy.treasury - 90.0) < 1e-9);
    CHECK(std::abs(kingdoms[0].economy.treasury - 110.0) < 1e-9);
    CHECK(std::abs(kingdoms[1].territory.settlements[0].local_treasury - 40.0) < 1e-9);
    CHECK_EQ(ctx.globalEventLog.size(), static_cast<size_t>(1));
    if (!ctx.globalEventLog.empty()) {
        CHECK_EQ(ctx.globalEventLog[0].parent_event_id, 7);
    }
}
