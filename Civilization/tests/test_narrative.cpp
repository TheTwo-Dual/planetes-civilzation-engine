#include "test_framework.h"

#include <cstdio>
#include <fstream>
#include <string>

#include "NarrativeSystem.h"

TEST_CASE(narrative_template_replaces_placeholders_and_falls_back) {
    const char* path = "narrative_test.txt";
    {
        std::ofstream out(path);
        out << "# comment\n";
        out << "greet=Hello {name}, meet {other}.\n";
        out << "empty=plain text\n";
    }

    NarrativeTranslator::load_narrative_file(path);
    CHECK(NarrativeTranslator::get_narrative(
              "greet", {{"name", "Alice"}, {"other", "Bob"}}) ==
          "Hello Alice, meet Bob.");
    CHECK(NarrativeTranslator::get_narrative("empty") == "plain text");
    CHECK(NarrativeTranslator::get_narrative("missing.key") == "An event happened.");

    std::remove(path);
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
}

TEST_CASE(narrative_missing_file_uses_fallback) {
    NarrativeTranslator::load_narrative_file("narrative_file_that_does_not_exist.txt");
    CHECK(NarrativeTranslator::get_narrative("rebellion.low_wealth",
                                             {{"name", "Nobody"}}) ==
          "An event happened.");
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
}

TEST_CASE(narrative_chronicle_templates_are_loadable) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    const std::string success = NarrativeTranslator::get_narrative(
        "chronicle.coup_success",
        {{"person", "A"}, {"allies_count", "2"}, {"kingdom", "B"},
         {"cause", "C"}, {"new_kingdom", "D"}});
    CHECK(success.find("【顺应天命】") != std::string::npos);
    CHECK(success.find("A") != std::string::npos);
    CHECK(NarrativeTranslator::get_narrative("chronicle.coup_fail").find("【犯上作乱】") !=
          std::string::npos);
    CHECK(NarrativeTranslator::get_narrative("chronicle.plague_chaos").find("【天灾人祸】") !=
          std::string::npos);
    CHECK(NarrativeTranslator::get_narrative("chronicle.plague_resisted").find("【众志成城】") !=
          std::string::npos);

    const std::map<std::string, std::string> args = {
        {"person", "A"}, {"kingdom", "B"}, {"P", "7.0"}, {"I", "2.0"},
        {"ally_count", "2"}, {"turn", "50"}, {"dead", "已死"},
        {"cause", "财富分配失衡"}, {"new_kingdom", "C"},
        {"sat_survival", "0.8"}, {"population_loss", "12"}, {"place", "P"}};
    CHECK(NarrativeTranslator::get_narrative_random("event.coup_success", 0, args).find("A") !=
          std::string::npos);
    CHECK(NarrativeTranslator::get_narrative_random("event.coup_fail", 0, args).find("A") !=
          std::string::npos);
    CHECK(NarrativeTranslator::get_narrative_random("motive.wealth", 0, args).find("A") !=
          std::string::npos);
    CHECK(NarrativeTranslator::get_narrative_random("person.fate_battle", 0, args).find("A") !=
          std::string::npos);
    CHECK(NarrativeTranslator::get_narrative_random("world.plague_chaos", 0, args).find("B") !=
          std::string::npos);
    CHECK(NarrativeTranslator::get_narrative_random("world.plague_resisted", 0, args).find("B") !=
          std::string::npos);
    CHECK(NarrativeTranslator::get_narrative_random("grammar.sub.rebel", 0, args).find("A") !=
          std::string::npos);
    CHECK(NarrativeTranslator::get_narrative_random("grammar.sub.hero", 0, args).find("A") !=
          std::string::npos);
    CHECK(!NarrativeTranslator::get_narrative_random("grammar.action.coup", 0, args).empty());
    CHECK(!NarrativeTranslator::get_narrative_random("grammar.act.battle", 0, args).empty());
    CHECK(!NarrativeTranslator::get_narrative_random("grammar.res.fail", 0, args).empty());
    CHECK(!NarrativeTranslator::get_narrative_random("grammar.res.success", 0, args).empty());
    CHECK(NarrativeTranslator::get_narrative_random("grammar.conj.then", 0, args).empty() == false);
    CHECK(NarrativeTranslator::get_narrative_random("grammar.conj.but", 0, args).empty() == false);
}

TEST_CASE(narrative_duplicate_keys_select_deterministically) {
    const char* path = "narrative_duplicate_test.txt";
    {
        std::ofstream out(path);
        out << "dup=first {name}\n";
        out << "dup=second {name}\n";
        out << "dup=third {name}\n";
    }

    NarrativeTranslator::load_narrative_file(path);
    CHECK(NarrativeTranslator::get_narrative("dup", {{"name", "A"}}) == "first A");
    CHECK(NarrativeTranslator::get_narrative_random("dup", 0, {{"name", "A"}}) == "first A");
    CHECK(NarrativeTranslator::get_narrative_random("dup", 1, {{"name", "A"}}) == "second A");
    CHECK(NarrativeTranslator::get_narrative_random("dup", 2, {{"name", "A"}}) == "third A");
    CHECK(NarrativeTranslator::get_narrative_random("dup", 3, {{"name", "A"}}) == "first A");
    CHECK(NarrativeTranslator::get_narrative_random("dup", 1, {{"name", "A"}}) ==
          NarrativeTranslator::get_narrative_random("dup", 1, {{"name", "A"}}));
    CHECK(NarrativeTranslator::get_narrative_random("missing", 7) == "An event happened.");

    std::remove(path);
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
}

TEST_CASE(narrative_resolves_grammar_components_recursively) {
    const char* path = "narrative_grammar_test.txt";
    {
        std::ofstream out(path);
        out << "outer=prefix {grammar.a} suffix {name}\n";
        out << "grammar.a={grammar.b} + A\n";
        out << "grammar.b=B\n";
    }

    NarrativeTranslator::load_narrative_file(path);
    CHECK(NarrativeTranslator::get_narrative("outer", {{"name", "X"}}) ==
          "prefix B + A suffix X");
    CHECK(NarrativeTranslator::get_narrative_random("outer", 7, {{"name", "X"}}) ==
          "prefix B + A suffix X");
    CHECK(NarrativeTranslator::get_narrative_random("outer", 7, {{"name", "X"}}) ==
          NarrativeTranslator::get_narrative_random("outer", 7, {{"name", "X"}}));

    std::remove(path);
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
}

TEST_CASE(narrative_z17_coup_corpus_is_loadable_and_resolved) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    const std::map<std::string, std::string> args = {
        {"person", "A"}, {"kingdom", "B"}, {"target", "C"},
        {"P", "7.0"}, {"I", "2.0"}, {"turn", "50"},
        {"ally_count", "2"}, {"new_kingdom", "D"},
        {"place", "E"}, {"cause", "财富分配失衡"}};

    for (int seed = 0; seed < 32; ++seed) {
        for (const char* key : {"grammar.sub.rebel", "grammar.sub.hero",
                                "grammar.act.coup", "grammar.act.battle",
                                "grammar.res.fail", "grammar.res.success",
                                "grammar.motive.wealth", "grammar.motive.power",
                                "tpl.coup_fail", "tpl.coup_success"}) {
            const std::string text =
                NarrativeTranslator::get_narrative_random(key, seed, args);
            CHECK(!text.empty());
            CHECK(text.find('{') == std::string::npos);
        }
    }
}

TEST_CASE(narrative_cr2_psychology_and_commoner_corpus_is_resolved) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    const std::map<std::string, std::string> args = {
        {"person", "A"}, {"kingdom", "B"}, {"settlement", "C"},
        {"trauma", "D"}, {"cause", "E"}, {"P", "7.0"}, {"I", "2.0"},
        {"ally_count", "3"}, {"troops", "4"}, {"loot", "5"}};

    for (int seed = 0; seed < 32; ++seed) {
        for (const char* key : {"trauma.memory", "mood.collapse",
                                "value.shift_dark", "commoner.petition",
                                "commoner.riot_start", "commoner.riot_crush",
                                "madness.kill", "madness.war",
                                "tpl.commoner_riot", "tpl.trauma_effect",
                                "ma.desert_and_plunder"}) {
            const std::string text =
                NarrativeTranslator::get_narrative_random(key, seed, args);
            CHECK(!text.empty());
            CHECK(text.find('{') == std::string::npos);
        }
    }
}

TEST_CASE(narrative_action_verb_and_combo_corpus_is_resolved) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    const std::map<std::string, std::string> args = {
        {"attacker", "甲国"}, {"defender", "乙国"},
        {"settlement", "边城"}, {"person", "A"}, {"dead", "120"}};

    for (int seed = 0; seed < 32; ++seed) {
        for (const char* key : {"action.verb_declare_war",
                                "action.verb_massacre",
                                "action.verb_vassalize",
                                "action.verb_marry",
                                "action.verb_raid",
                                "tpl.combo_war_and_vassalize",
                                "tpl.combo_war_and_massacre",
                                "tpl.combo_marry_and_vassalize",
                                "tpl.combo_raid_and_marry"}) {
            const std::string text =
                NarrativeTranslator::get_narrative_random(key, seed, args);
            CHECK(!text.empty());
            CHECK(text.find('{') == std::string::npos);
            CHECK(text.find('}') == std::string::npos);
        }
    }

    const std::string nested = NarrativeTranslator::get_narrative(
        "tpl.combo_war_and_massacre", args);
    CHECK(nested.find("action.verb_") == std::string::npos);
    CHECK(nested.find('{') == std::string::npos);
}

TEST_CASE(narrative_z18_war_disaster_split_corpus_is_resolved) {
    NarrativeTranslator::load_narrative_file("data/narrative.txt");
    const std::map<std::string, std::string> args = {
        {"attacker", "甲国"}, {"defender", "乙国"}, {"kingdom", "乙国"},
        {"settlement", "边城"}, {"person", "A"}, {"dead", "120"},
        {"turn", "50"}, {"cause", "权力争夺"}, {"new_kingdom", "丙国"},
        {"target", "老王"}, {"ally_count", "120"},
        {"event", "黑沼要塞大屠杀"}, {"name", "黑沼要塞大屠杀"},
        {"kingdoms", "5"}, {"cities", "3"}, {"stability", "52"}, {"tech", "1.2"},
        {"years", "3"}, {"religion", "一神教"}, {"share", "61"},
        {"fallen", "3"}, {"alive", "8"}, {"refugees", "240"},
        {"routes", "12"}, {"treasury", "9000"}, {"works", "9"},
        {"heresies", "2"}, {"vassals", "3"}, {"growth", "12"},
        {"population", "1200"}, {"loss", "15"}, {"ratio", "31"},
        {"climate", "小冰期"}, {"food", "400"},
        {"king", "甲国国王"}, {"enemy", "乙国"}, {"count", "3"},
        {"pairs", "7"}};

    for (int seed = 0; seed < 32; ++seed) {
        for (const char* key : {"grammar.war.attacker", "grammar.war.defender",
                                "grammar.war.result", "grammar.disaster.plague",
                                "grammar.disaster.famine", "grammar.disaster.golden",
                                "grammar.split.cause", "grammar.split.action",
                                "grammar.extinction", "tpl.war_battle",
                                "tpl.disaster", "tpl.split",
                                "grammar.class.rich", "grammar.class.poor",
                                "grammar.class.revolt", "grammar.class.supply_cut",
                                "grammar.disaster.local_plague",
                                "grammar.disaster.local_famine",
                                "grammar.disaster.climate",
                                "grammar.inherit.cause", "grammar.inherit.claimant",
                                "grammar.inherit.split", "tpl.class_rebellion",
                                "tpl.inheritance_split", "tpl.local_disaster",
                                "memory.revenge", "memory.rebellion", "memory.war",
                                "epic.war", "epic.disaster", "epic.extinction",
                                "epic.world_famine", "epic.world_plague",
                                "epic.golden_age", "epic.world_religion",
                                "epic.mass_extinction", "epic.great_migration",
                                "epic.tech_revolution", "epic.world_peace",
                                "epic.economic_boom", "epic.depression",
                                "epic.renaissance", "epic.schism",
                                "epic.unification", "epic.warlord_age",
                                "epic.population_boom", "epic.population_collapse",
                                "epic.urban_revolution", "epic.tech_stagnation",
                                "epic.mercenary_age", "epic.climate_crisis",
                                "epic.famine_recovery", "epic.plague_recovery",
                                "epic.golden_twilight", "epic.faith_schism",
                                "epic.war_aftermath", "epic.tech_diffusion",
                                "epic.migration_settlement", "epic.dark_age",
                                "epic.religious_war_era", "epic.succession_war_era",
                                "epic.trade_war_era", "epic.independence_war_era",
                                "epic.extinction_war_era", "epic.unification_war_era",
                                "war.type_religious", "war.type_succession",
                                "war.type_trade", "war.type_independence",
                                "war.type_extinction", "war.type_unification"}) {
            const std::string text =
                NarrativeTranslator::get_narrative_random(key, seed, args);
            CHECK(!text.empty());
            CHECK(text.find('{') == std::string::npos);
        }
    }
}
