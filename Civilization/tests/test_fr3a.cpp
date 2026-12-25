#include "test_framework.h"

#include <cmath>
#include <string>
#include <vector>

#include "ActionSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "Types.h"
#include "contracts/MemorySnapshot.h"
#include "contracts/StateSerializers.h"

TEST_CASE(fr3a_action_score_hook_script_var_persists) {
    use_example_hooks_for_test();
    GameContext ctx;
    ctx.init_maps(8, 8);

    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.name = "测试国";

    Person aggressive;
    aggressive.name = "好战者";
    aggressive.preference[NeedType::POWER] = 2.0;
    const int person_id = ctx.add_person(aggressive);

    ActionDescriptor action;
    action.id = "declare_war";

    const double first = ActionSystem::apply_script_interventions(
        ctx, action, 10.0, ctx.find_person(person_id), &kingdom, nullptr);
    CHECK(std::abs(first - 60.0) < 1e-9);
    const auto first_it = ctx.script_vars.find("hook_action_score:counter");
    CHECK(first_it != ctx.script_vars.end());
    if (first_it != ctx.script_vars.end()) {
        CHECK(std::abs(first_it->second - 1.0) < 1e-9);
    }

    const double second = ActionSystem::apply_script_interventions(
        ctx, action, 10.0, ctx.find_person(person_id), &kingdom, nullptr);
    CHECK(std::abs(second - 60.0) < 1e-9);
    const auto second_it = ctx.script_vars.find("hook_action_score:counter");
    CHECK(second_it != ctx.script_vars.end());
    if (second_it != ctx.script_vars.end()) {
        CHECK(std::abs(second_it->second - 2.0) < 1e-9);
    }
}

TEST_CASE(fr3a_snapshot_preserves_person_is_commoner) {
    Person source;
    source.name = "平民代表";
    source.is_commoner = true;
    source.is_commoner_representative = true;
    source.occupation = "农夫领袖";
    source.family_size = 20;

    MemorySnapshotWriter writer;
    PersonSerializer out(source);
    out.serialize_into(writer);

    Person restored;
    MemorySnapshotReader reader(writer.bytes());
    PersonSerializer in(restored);
    in.deserialize_from(reader);

    CHECK(restored.is_commoner);
    CHECK(restored.is_commoner_representative);
    CHECK_EQ(restored.occupation, source.occupation);
    CHECK_EQ(restored.family_size, source.family_size);
    CHECK(reader.eof());
}

TEST_CASE(fr3a_snapshot_preserves_commander_is_commoner) {
    MilitaryState source;
    Commander commander;
    commander.name = "平民将领";
    commander.is_commoner = true;
    source.commanders.push_back(commander);

    MemorySnapshotWriter writer;
    MilitaryStateSerializer out(source);
    out.serialize_into(writer);

    MilitaryState restored;
    MemorySnapshotReader reader(writer.bytes());
    MilitaryStateSerializer in(restored);
    in.deserialize_from(reader);

    CHECK_EQ(restored.commanders.size(), static_cast<size_t>(1));
    if (!restored.commanders.empty()) {
        CHECK(restored.commanders[0].is_commoner);
        CHECK_EQ(restored.commanders[0].name, commander.name);
    }
    CHECK(reader.eof());
}

TEST_CASE(fr3a_init_maps_resets_all_mutable_state) {
    GameContext ctx;

    auto check_clean = [&ctx]() {
        CHECK(ctx.ownerMap.size() == static_cast<size_t>(4));
        CHECK(ctx.controlMap.size() == static_cast<size_t>(4));
        CHECK(ctx.cultureMap.size() == static_cast<size_t>(4));
        CHECK(ctx.roadMap.size() == static_cast<size_t>(4));
        if (!ctx.ownerMap.empty() && !ctx.ownerMap[0].empty()) {
            CHECK_EQ(ctx.ownerMap[0][0], -1);
            CHECK(std::abs(ctx.controlMap[0][0]) < 1e-12);
            CHECK_EQ(ctx.roadMap[0][0], 0);
        }

        CHECK(ctx.warMatrix.empty());
        CHECK(ctx.warStateMatrix.empty());
        CHECK(ctx.allianceMatrix.empty());
        CHECK(ctx.diplomacyMatrix.empty());
        CHECK(ctx.globalEventLog.empty());
        CHECK(ctx.eventQueue.empty());
        CHECK_EQ(ctx.next_global_event_id, 0);
        CHECK_EQ(ctx.next_event_id, 0);
        CHECK_EQ(ctx.current_causal_parent_event_id, -1);

        CHECK(ctx.active_treaties.empty());
        CHECK_EQ(ctx.next_treaty_id, 0);
        CHECK(ctx.trade.records.empty());
        CHECK(ctx.trade.routes.empty());
        CHECK(ctx.trade.events.empty());
        CHECK_EQ(ctx.trade.next_settlement_id, 1);
        CHECK_EQ(ctx.trade.next_route_id, 1);
        CHECK(std::abs(ctx.trade.price_food - 1.0) < 1e-12);
        CHECK(ctx.trade_routes.empty());
        CHECK_EQ(ctx.next_trade_route_id, 0);
        CHECK(ctx.active_caravans.empty());
        CHECK_EQ(ctx.next_caravan_id, 0);

        CHECK(ctx.persons.empty());
        CHECK(ctx.person_index.empty());
        CHECK(ctx.person_pressure_by_city.empty());
        CHECK(!ctx.person_pressure_cache_valid);
        CHECK_EQ(ctx.next_person_id, 0);

        CHECK(ctx.artifacts.empty());
        CHECK_EQ(ctx.next_artifact_id, 0);
        CHECK(ctx.cultural_works.empty());
        CHECK_EQ(ctx.next_cultural_work_id, 0);
        CHECK_EQ(ctx.active_cultural_work_id, -1);
        CHECK(ctx.network_distance.empty());
        CHECK(ctx.script_vars.empty());
        CHECK(ctx.kingdom_policies.empty());

        CHECK(ctx.climate_epoch == ClimateEpoch::NORMAL);
        CHECK(ctx.market_cycle == MarketCycle::BALANCED);
        CHECK_EQ(ctx.next_policy_turn, 20);
        CHECK_EQ(ctx.next_market_cycle_turn, 50);
        CHECK_EQ(ctx.current_turn, 0);
        CHECK(ctx.current_season == Season::SPRING);
    };

    ctx.init_maps(4, 4);
    check_clean();

    Person person;
    person.name = "残留人物";
    ctx.add_person(person);
    EventRecord event(1, "时间", EventType::POLITICAL, 0, "残留事件", false);
    ctx.globalEventLog.push_back(event);
    GameContext::InternalEvent internal;
    internal.type = InternalEventType::REBELLION;
    internal.kingdom_id = 0;
    internal.target_id = 0;
    internal.value = 1.0;
    internal.turn = 1;
    internal.sub_type = 0;
    ctx.eventQueue.push(internal);
    ctx.next_event_id = 9;
    ctx.next_global_event_id = 9;
    ctx.current_causal_parent_event_id = 3;

    ctx.active_treaties.push_back(Treaty());
    ctx.next_treaty_id = 4;
    ctx.trade.records[1] = SettlementRecord();
    ctx.trade.routes.push_back(TradeLane());
    ctx.trade.events.push_back(TradeEvent());
    ctx.trade.price_food = 9.0;
    ctx.trade_routes.push_back(TradeRoute());
    ctx.next_trade_route_id = 5;
    ctx.active_caravans.push_back(Caravan());
    ctx.next_caravan_id = 6;

    ctx.person_pressure_by_city[1] = std::make_pair(3.0, 1);
    ctx.person_pressure_cache_valid = true;
    ctx.next_person_id = 7;
    ctx.artifacts.push_back(Artifact());
    ctx.next_artifact_id = 8;
    ctx.cultural_works.push_back(CulturalWork());
    ctx.next_cultural_work_id = 9;
    ctx.active_cultural_work_id = 2;
    ctx.network_distance[1] = 3.0;
    ctx.script_vars["残留:变量"] = 1.0;
    ctx.kingdom_policies[1] = Policy::MERCHANT;

    ctx.climate_epoch = ClimateEpoch::GLOBAL_WARMING;
    ctx.market_cycle = MarketCycle::SELLERS;
    ctx.next_policy_turn = 1;
    ctx.next_market_cycle_turn = 1;
    ctx.current_turn = 12;
    ctx.current_season = Season::WINTER;

    ctx.init_maps(4, 4);
    check_clean();
    ctx.init_maps(4, 4);
    check_clean();
}

TEST_CASE(fr3a_default_constructors_initialize_fields) {
    Settlement settlement;
    CHECK_EQ(settlement.population, 0);
    CHECK(!settlement.is_capital);
    CHECK(std::abs(settlement.political_weight) < 1e-12);
    CHECK(std::abs(settlement.military_weight) < 1e-12);

    Commander commander;
    CHECK(std::abs(commander.aggression - 0.5) < 1e-12);
    CHECK(std::abs(commander.caution - 0.5) < 1e-12);

    KingRecord king;
    CHECK_EQ(king.reign_start_turn, 0);
    CHECK_EQ(king.reign_end_turn, -1);

    Ruin ruin;
    CHECK_EQ(ruin.x, 0);
    CHECK_EQ(ruin.y, 0);
    CHECK(std::abs(ruin.danger) < 1e-12);
    CHECK(std::abs(ruin.wealth) < 1e-12);

    Effect effect;
    CHECK(effect.stat == EffectStat::FOOD);
    CHECK(std::abs(effect.value) < 1e-12);
    Condition condition;
    CHECK(condition.stat == ConditionStat::FOOD);

    Artifact artifact;
    CHECK_EQ(artifact.id, -1);
    CHECK_EQ(artifact.current_owner_id, -1);
    CulturalWork work;
    CHECK_EQ(work.id, -1);
    CHECK(!work.is_destroyed);
    TradeRoute route;
    CHECK_EQ(route.id, -1);
    CHECK(route.is_active);
    Caravan caravan;
    CHECK_EQ(caravan.id, -1);
    CHECK_EQ(caravan.progress, 0);
}