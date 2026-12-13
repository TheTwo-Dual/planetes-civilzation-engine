// ============================================================
// test_seasons_cr8.cpp - seasons, winter modifiers and progress
// ============================================================
#include "test_framework.h"

#include <cmath>
#include <map>
#include <string>

#include "CaravanSystem.h"
#include "Constants.h"
#include "DiplomacySystem.h"
#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "Types.h"
#include "WarSystem.h"
#include "contracts/MemorySnapshot.h"
#include "contracts/StateSerializers.h"

TEST_CASE(cr8_season_cycle_and_food_multipliers) {
    GameContext ctx;
    CHECK(ctx.current_season == Season::SPRING);
    ctx.current_season = static_cast<Season>(0);
    CHECK(std::string(season_name(ctx.current_season)) == "春");
    ctx.current_season = static_cast<Season>(1);
    CHECK(std::string(season_name(ctx.current_season)) == "夏");
    ctx.current_season = static_cast<Season>(2);
    CHECK(std::string(season_name(ctx.current_season)) == "秋");
    ctx.current_season = static_cast<Season>(3);
    CHECK(std::string(season_name(ctx.current_season)) == "冬");

    CHECK(std::abs(season_food_multiplier(Season::SPRING) - 0.3) < 1e-12);
    CHECK(std::abs(season_food_multiplier(Season::SUMMER) - 0.3) < 1e-12);
    CHECK(std::abs(season_food_multiplier(Season::AUTUMN) - 2.0) < 1e-12);
    CHECK(std::abs(season_food_multiplier(Season::WINTER)) < 1e-12);
}

TEST_CASE(cr8_winter_halves_war_progress) {
    CHECK(std::abs(season_march_speed(Season::SPRING) - 1.0) < 1e-12);
    CHECK(std::abs(season_march_speed(Season::WINTER) - 0.5) < 1e-12);
    CHECK(std::abs(war_progress_step(Season::SPRING, 50.0) - 50.0) < 1e-12);
    CHECK(std::abs(war_progress_step(Season::WINTER, 50.0) - 25.0) < 1e-12);
    CHECK(std::abs(war_progress_step(Season::SPRING, 100.0) - 100.0) < 1e-12);
    CHECK(std::abs(war_progress_step(Season::WINTER, 100.0) - 50.0) < 1e-12);
    WarState state;
    CHECK(std::abs(state.campaign_progress) < 1e-12);
}

TEST_CASE(cr8_caravan_winter_speed_and_blizzard) {
    CHECK_EQ(CaravanSystem::caravan_speed_for_season(Season::SPRING), CaravanSystem::kCaravanSpeed);
    CHECK_EQ(CaravanSystem::caravan_speed_for_season(Season::AUTUMN), CaravanSystem::kCaravanSpeed);
    CHECK_EQ(CaravanSystem::caravan_speed_for_season(Season::WINTER), CaravanSystem::kCaravanWinterSpeed);
    CHECK(CaravanSystem::kCaravanWinterSpeed * 2 == CaravanSystem::kCaravanSpeed);
    CHECK(!CaravanSystem::caravan_blizzard_lost(Season::SPRING, 7, 1, 1, 0));

    int lost = 0;
    int safe = 0;
    for (int id = 0; id < 128; ++id) {
        if (CaravanSystem::caravan_blizzard_lost(Season::WINTER, 7, id, 1, 0)) ++lost;
        else ++safe;
    }
    CHECK(lost > 0);
    CHECK(safe > 0);
}

TEST_CASE(cr8_winter_construction_stalls) {
    Settlement s(10, 10, 100, true, "test", 1.0, 1.0);
    s.construction_queue.push_back(BuildingType::FARM);
    s.construction_progress.push_back(0);
    s.advance_construction(false);
    CHECK_EQ(s.construction_progress[0], 0);
    s.advance_construction(true);
    CHECK_EQ(s.construction_progress[0], 1);
}

TEST_CASE(cr8_tax_reform_progress_fields) {
    GameContext ctx;
    ctx.current_turn = 6;
    Kingdom k;
    k.id = 0;
    k.economy.treasury = 0.0;
    k.politics.tax_rate = 0.2;
    k.politics.stability = 80.0;
    k.politics.cohesion = 80.0;

    adjust_tax_rate(ctx, k);

    CHECK(k.politics.tax_rate > 0.2);
    CHECK(std::abs(k.politics.pending_tax_old_rate - 0.2) < 1e-12);
    CHECK(k.politics.pending_tax_required >= Balance::DECREE_MIN_TURNS);
    CHECK(k.politics.pending_tax_required <= Balance::DECREE_MAX_TURNS);
    CHECK_EQ(k.politics.pending_tax_turns, k.politics.pending_tax_required);
    CHECK(std::abs(k.politics.pending_tax_rate - k.politics.tax_rate) < 1e-12);
}

TEST_CASE(cr8_politics_serializer_roundtrip_pending_reforms) {
    PoliticsState source;
    source.pending_tax_rate = 0.37;
    source.pending_tax_old_rate = 0.25;
    source.pending_tax_turns = 2;
    source.pending_tax_required = 3;
    source.pending_policy = static_cast<int>(Policy::ENLIGHTENED);
    source.pending_policy_old = static_cast<int>(Policy::MERCHANT);
    source.pending_policy_turns = 1;
    source.pending_policy_required = 2;

    MemorySnapshotWriter writer;
    PoliticsStateSerializer out(source);
    out.serialize_into(writer);

    PoliticsState restored;
    MemorySnapshotReader reader(writer.bytes());
    PoliticsStateSerializer in(restored);
    in.deserialize_from(reader);

    CHECK(std::abs(restored.pending_tax_rate - 0.37) < 1e-12);
    CHECK(std::abs(restored.pending_tax_old_rate - 0.25) < 1e-12);
    CHECK_EQ(restored.pending_tax_turns, 2);
    CHECK_EQ(restored.pending_tax_required, 3);
    CHECK_EQ(restored.pending_policy, static_cast<int>(Policy::ENLIGHTENED));
    CHECK_EQ(restored.pending_policy_old, static_cast<int>(Policy::MERCHANT));
    CHECK_EQ(restored.pending_policy_turns, 1);
    CHECK_EQ(restored.pending_policy_required, 2);
    CHECK(reader.eof());
}

TEST_CASE(cr8_narrative_corpus_is_loadable) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    const std::map<std::string, std::string> args = {
        {"person", "A"}, {"kingdom", "B"}, {"settlement", "C"},
        {"cause", "D"}, {"turn", "50"}, {"dead", "12"}};
    for (const char* key : {
             "grammar.season.spring_famine", "grammar.season.autumn_harvest",
             "grammar.season.winter_freeze", "grammar.war.winter_march",
             "grammar.war.winter_siege", "grammar.war.winter_attrition",
             "grammar.caravan.blizzard", "grammar.construction.winter_stall",
             "grammar.decree.enactment", "grammar.decree.revoked",
             "tpl.winter_campaign", "tpl.seasonal_cycle",
             "tpl.bureaucracy_fail"}) {
        for (std::uint64_t seed = 0; seed < 16; ++seed) {
            const std::string text =
                NarrativeTranslator::get_narrative_random(key, seed, args);
            CHECK(text != "An event happened.");
            CHECK(text.find('{') == std::string::npos);
        }
    }
}
