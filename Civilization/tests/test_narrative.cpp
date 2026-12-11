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
}
