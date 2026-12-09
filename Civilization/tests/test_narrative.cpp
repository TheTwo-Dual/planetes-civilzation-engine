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
