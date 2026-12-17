#include "test_framework.h"

#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "ActionExecutor.h"
#include "ActionRegistry.h"
#include "CulturalWorkSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "PropertyResolver.h"
#include "UtilityEvaluator.h"
#include "contracts/MemorySnapshot.h"
#include "contracts/StateSerializers.h"

namespace {

Kingdom make_work_kingdom(int id, const std::string& name,
                          ReligionType religion = ReligionType::MONOTHEIST) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = name;
    kingdom.alive = true;
    kingdom.economy.treasury = 1000.0;
    kingdom.politics.stability = 70.0;
    kingdom.politics.religion_type = religion;
    kingdom.population.literacy = 0.5;
    return kingdom;
}

Settlement make_work_city(int id, const std::string& name, bool capital) {
    Settlement city;
    city.id = id;
    city.name = name;
    city.pos = Position(id, id);
    city.population = 1200;
    city.tier = 3;
    city.is_capital = capital;
    city.local_treasury = 300.0;
    return city;
}

const ActionDescriptor& require_action(ActionRegistry& registry, const std::string& id) {
    const ActionDescriptor* action = registry.find_action(id);
    static ActionDescriptor fallback;
    return action != nullptr ? *action : fallback;
}

}  // namespace

TEST_CASE(cr6_trauma_scholar_creates_named_epic_through_action_bus) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(4, 4);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(make_work_kingdom(0, "黑沼王国"));
    kingdoms[0].territory.settlements.push_back(
        make_work_city(1, "黑沼城", true));

    Person creator;
    creator.name = "史官阿岚";
    creator.kingdom_id = 0;
    creator.settlement_id = 1;
    creator.is_alive = true;
    creator.is_scholar = true;
    creator.education = 0.82;
    creator.research_skill = 62.0;
    creator.mood = 8;
    creator.pressure = 90.0;
    creator.traumas = {"目睹屠城", "极度血腥"};
    const int creator_id = ctx.add_person(creator);
    Person* actor = ctx.find_person(creator_id);
    CHECK(actor != nullptr);

    ActionRegistry registry;
    const ActionDescriptor& action = require_action(registry, "create_art");
    CHECK_EQ(action.id, std::string("create_art"));
    UtilityEvaluator evaluator;
    const double utility = evaluator.evaluate(
        action, *actor, kingdoms[0].territory.settlements[0], &ctx, &kingdoms[0]);
    CHECK(utility >= 60.0);

    const double treasury_before = kingdoms[0].economy.treasury;
    ActionExecutor executor;
    const ActionResult result = executor.execute(
        action, *actor, kingdoms[0].territory.settlements[0], ctx, 12, &kingdoms);
    CHECK(result.executed);
    CHECK_EQ(ctx.cultural_works.size(), static_cast<size_t>(1));
    if (!ctx.cultural_works.empty()) {
        const CulturalWork& work = ctx.cultural_works.front();
        CHECK_EQ(work.creator_id, creator_id);
        CHECK_EQ(work.origin_kingdom_id, 0);
        CHECK_EQ(work.city_id, 1);
        CHECK(work.type == WorkType::EPIC);
        CHECK(work.title.find("黑沼城") != std::string::npos);
        CHECK(work.title.find("挽歌") != std::string::npos);
        CHECK(work.cultural_weight >= 40.0);
        CHECK(!work.is_destroyed);
        CHECK_EQ(work.known_kingdom_ids.size(), static_cast<size_t>(1));
    }
    CHECK(kingdoms[0].economy.treasury < treasury_before);
    CHECK(ctx.find_event(0) != nullptr);
}

TEST_CASE(cr6_massacre_burns_city_works_and_records_loss) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(4, 4);
    ctx.resize_matrices(2);
    ctx.warMatrix[0][1] = 1;
    ctx.warMatrix[1][0] = 1;

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(make_work_kingdom(0, "焚城者"));
    kingdoms.push_back(make_work_kingdom(1, "藏书国"));
    kingdoms[1].territory.settlements.push_back(
        make_work_city(7, "灰烬城", true));

    CulturalWork work;
    work.type = WorkType::EPIC;
    work.title = "灰烬城大屠杀挽歌";
    work.origin_kingdom_id = 1;
    work.city_id = 7;
    work.owner_kingdom_id = 1;
    work.cultural_weight = 88.0;
    work.known_kingdom_ids = {1};
    const int work_id = ctx.add_cultural_work(work);

    ActionExecutor executor;
    ActionDescriptor massacre;
    massacre.id = "massacre";
    massacre.actor_scope = ActionScope::KINGDOM;
    massacre.target_scope = ActionTargetScope::SETTLEMENT;
    const ActionResult result = executor.execute(
        massacre, kingdoms[0], kingdoms[1].territory.settlements[0],
        ctx, 30, &kingdoms);
    CHECK(result.executed);
    const CulturalWork* stored = ctx.find_cultural_work(work_id);
    CHECK(stored != nullptr);
    if (stored != nullptr) {
        CHECK(stored->is_destroyed);
        CHECK(!stored->destruction_reason.empty());
    }
    bool loss_recorded = false;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.description.find("【焚书】") != std::string::npos &&
            event.description.find("从此失传") != std::string::npos) {
            loss_recorded = true;
            break;
        }
    }
    CHECK(loss_recorded);
}

TEST_CASE(cr6_raid_can_carry_work_to_winner_capital) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    GameContext ctx;
    ctx.init_maps(4, 4);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(make_work_kingdom(0, "掠夺国"));
    kingdoms.push_back(make_work_kingdom(1, "失书国"));
    kingdoms[0].territory.settlements.push_back(
        make_work_city(1, "掠夺国都", true));
    kingdoms[1].territory.settlements.push_back(
        make_work_city(2, "藏书城", false));

    CulturalWork work;
    work.type = WorkType::POEM;
    work.title = "藏书城长诗";
    work.origin_kingdom_id = 1;
    work.city_id = 2;
    work.owner_kingdom_id = 1;
    work.cultural_weight = 55.0;
    work.known_kingdom_ids = {1};
    const int work_id = ctx.add_cultural_work(work);

    int transferred = 0;
    for (int turn = 1; turn <= 100 && transferred == 0; ++turn) {
        transferred = CulturalWorkSystem::transfer_works(
            ctx, 2, kingdoms[0], turn);
    }
    CHECK_EQ(transferred, 1);
    const CulturalWork* stored = ctx.find_cultural_work(work_id);
    CHECK(stored != nullptr);
    if (stored != nullptr) {
        CHECK_EQ(stored->city_id, 1);
        CHECK_EQ(stored->owner_kingdom_id, 0);
        CHECK(!stored->known_kingdom_ids.empty());
    }
}

TEST_CASE(cr6_epic_resonance_lifts_diplomacy_and_blends_culture) {
    GameContext ctx;
    ctx.init_maps(4, 4);
    ctx.resize_matrices(2);
    ctx.diplomacyMatrix[0][1] = 10.0;
    ctx.diplomacyMatrix[1][0] = 10.0;

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(make_work_kingdom(0, "甲国"));
    kingdoms.push_back(make_work_kingdom(1, "乙国"));
    kingdoms[0].culture.values = {0.1, 0.2, 0.3, 0.4};
    kingdoms[1].culture.values = {0.9, 0.8, 0.7, 0.6};
    kingdoms[0].territory.settlements.push_back(make_work_city(1, "甲城", true));
    kingdoms[1].territory.settlements.push_back(make_work_city(2, "乙城", true));

    CulturalWork work;
    work.type = WorkType::EPIC;
    work.title = "双城挽歌";
    work.origin_kingdom_id = 0;
    work.city_id = 1;
    work.owner_kingdom_id = 0;
    work.cultural_weight = 90.0;
    work.known_kingdom_ids = {0, 1};
    ctx.add_cultural_work(work);

    CulturalWorkSystem::process_turn(ctx, kingdoms, 10);
    CHECK(ctx.diplomacyMatrix[0][1] > 10.0);
    CHECK(std::abs(kingdoms[0].culture.values[0] - 0.1) > 1e-9);
    CHECK(std::abs(kingdoms[1].culture.values[0] - 0.9) > 1e-9);
}

TEST_CASE(cr6_foreign_scripture_raises_heresy_pressure) {
    GameContext ctx;
    ctx.init_maps(4, 4);
    ctx.resize_matrices(2);

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(make_work_kingdom(0, "经书原乡", ReligionType::MONOTHEIST));
    kingdoms.push_back(make_work_kingdom(1, "多神之国", ReligionType::POLYTHEIST));
    kingdoms[0].territory.settlements.push_back(make_work_city(1, "原乡", true));
    kingdoms[1].territory.settlements.push_back(make_work_city(2, "异邦城", true));

    Person reader;
    reader.name = "异邦祭司";
    reader.kingdom_id = 1;
    reader.settlement_id = 2;
    reader.is_alive = true;
    reader.pressure = 10.0;
    const int reader_id = ctx.add_person(reader);

    CulturalWork work;
    work.type = WorkType::SCRIPTURE;
    work.title = "原乡圣典";
    work.origin_kingdom_id = 0;
    work.city_id = 1;
    work.owner_kingdom_id = 0;
    work.origin_religion = ReligionType::MONOTHEIST;
    work.cultural_weight = 70.0;
    work.known_kingdom_ids = {0, 1};
    ctx.add_cultural_work(work);

    CulturalWorkSystem::process_turn(ctx, kingdoms, 10);
    CHECK(kingdoms[1].politics.has_heresy);
    const Person* stored = ctx.find_person(reader_id);
    CHECK(stored != nullptr);
    if (stored != nullptr) {
        CHECK(stored->pressure > 10.0);
    }
}

TEST_CASE(cr6_cultural_work_serialization_roundtrip) {
    CulturalWork source;
    source.id = 9;
    source.type = WorkType::SCRIPTURE;
    source.title = "灰烬圣典";
    source.creator_id = 4;
    source.origin_kingdom_id = 2;
    source.city_id = 7;
    source.turn_created = 88;
    source.cultural_weight = 73.5;
    source.is_destroyed = true;
    source.owner_kingdom_id = 3;
    source.origin_religion = ReligionType::MONOTHEIST;
    source.origin_culture_key = "river_valley";
    source.known_kingdom_ids = {2, 3, 5};
    source.destruction_reason = "灰烬城陷落";
    source.city_name = "灰烬城";

    MemorySnapshotWriter writer;
    CulturalWorkSerializer out(source);
    CHECK_EQ(out.schema_version(), kSnapshotSchemaVersion);
    out.serialize_into(writer);

    CulturalWork restored;
    MemorySnapshotReader reader(writer.bytes());
    CulturalWorkSerializer in(restored);
    in.deserialize_from(reader);
    CHECK_EQ(restored.id, source.id);
    CHECK(restored.type == source.type);
    CHECK_EQ(restored.title, source.title);
    CHECK_EQ(restored.creator_id, source.creator_id);
    CHECK_EQ(restored.origin_kingdom_id, source.origin_kingdom_id);
    CHECK_EQ(restored.city_id, source.city_id);
    CHECK_EQ(restored.turn_created, source.turn_created);
    CHECK(std::abs(restored.cultural_weight - source.cultural_weight) < 1e-12);
    CHECK_EQ(restored.is_destroyed, source.is_destroyed);
    CHECK_EQ(restored.owner_kingdom_id, source.owner_kingdom_id);
    CHECK(restored.origin_religion == source.origin_religion);
    CHECK_EQ(restored.origin_culture_key, source.origin_culture_key);
    CHECK_EQ(restored.known_kingdom_ids.size(), source.known_kingdom_ids.size());
    CHECK_EQ(restored.destruction_reason, source.destruction_reason);
    CHECK_EQ(restored.city_name, source.city_name);
    CHECK(reader.eof());
}

TEST_CASE(cr6_script_properties_expose_work_state_and_kingdom_count) {
    GameContext ctx;
    ctx.init_maps(4, 4);
    Kingdom kingdom = make_work_kingdom(0, "计数国");
    kingdom.territory.settlements.push_back(make_work_city(1, "计数城", true));

    CulturalWork work;
    work.type = WorkType::EPIC;
    work.title = "计数城挽歌";
    work.origin_kingdom_id = 0;
    work.city_id = 1;
    work.owner_kingdom_id = 0;
    work.cultural_weight = 66.0;
    const int work_id = ctx.add_cultural_work(work);

    PropertyResolver resolver;
    resolver.set_context(&ctx);
    ctx.active_cultural_work_id = work_id;
    CHECK_EQ(resolver.resolve_property("kingdom.cultural_works_count", nullptr, &kingdom),
             1.0);
    CHECK_EQ(resolver.resolve_property("work.is_destroyed", nullptr, &kingdom), 0.0);
    CHECK(std::abs(resolver.resolve_property("work.cultural_weight", nullptr, &kingdom) -
                   66.0) < 1e-12);

    ctx.find_cultural_work(work_id)->is_destroyed = true;
    CHECK_EQ(resolver.resolve_property("work.is_destroyed", nullptr, &kingdom), 1.0);
    CHECK_EQ(resolver.resolve_property("kingdom.cultural_works_count", nullptr, &kingdom),
             0.0);
    ctx.active_cultural_work_id = -1;
}

TEST_CASE(cr6_expanded_corpus_resolves_work_narratives) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    const std::map<std::string, std::string> args = {
        {"person", "史官阿岚"}, {"kingdom", "黑沼王国"},
        {"settlement", "黑沼城"}, {"city", "黑沼城"},
        {"title", "黑沼城大屠杀挽歌"},
        {"work_title", "黑沼城大屠杀挽歌"},
        {"turn", "120"}, {"dead", "300"}, {"cost", "45"}, {"weight", "88"},
        {"type", "史诗悲歌"}};
    const char* grammar_keys[] = {
        "grammar.cultural_work.epic", "grammar.cultural_work.scripture",
        "grammar.cultural_work.poem", "grammar.cultural_work.sculpture",
        "grammar.culture.burn_book", "grammar.culture.lost_forever",
        "grammar.culture.heresy_scroll", "grammar.culture.religious_war",
        "grammar.culture.spread_epic"};
    for (const char* key : grammar_keys) {
        const std::string text = NarrativeTranslator::get_narrative_random(key, 123, args);
        CHECK(text != "An event happened.");
        CHECK(text.find('{') == std::string::npos);
    }
    const char* tpl_keys[] = {
        "tpl.cultural_work_created", "tpl.knowledge_destruction",
        "tpl.religious_war_caused_by_book"};
    for (const char* key : tpl_keys) {
        const std::string text = NarrativeTranslator::get_narrative_random(key, 321, args);
        CHECK(text != "An event happened.");
        CHECK(text.find('{') == std::string::npos);
    }
}
