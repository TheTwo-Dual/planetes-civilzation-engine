#include <cmath>
#include <cstdlib>

#include "test_framework.h"
#include "CultureData.h"
#include "GameContext.h"
#include "Kingdom.h"

TEST_CASE(culture_registry_loads_core_definitions) {
    CultureData::reset();
    CultureData::load();
    CHECK(!CultureData::all().empty());

    const CultureDefinition* river = CultureData::find("river_valley");
    CHECK(river != nullptr);
    CHECK(river->name == "河谷农耕");
    CHECK(river->values[0] > 0.4);
    CHECK(river->food_mod > 1.0);
    CHECK(!river->traits.empty());
    CHECK(CultureData::display_name("river_valley") == "河谷农耕");
    CHECK(CultureData::trait_line("river_valley").find("水利") != std::string::npos);
    CultureData::reset();
}

TEST_CASE(culture_registry_loads_custom_mod_file) {
    CultureData::reset();
    CultureData::load("../mods/custom_culture/data/cultures.txt");
    const CultureDefinition* ember = CultureData::find("ember_compact");
    CHECK(ember != nullptr);
    CHECK(ember->name == "余烬契约团");
    CHECK(std::abs(ember->gold_mod - 1.10) < 1e-12);
    CHECK(std::abs(ember->culture_change_mod - 0.08) < 1e-12);
    CHECK(ember->values[0] > 0.7);
    CultureData::reset();
}

TEST_CASE(named_culture_assignment_is_deterministic) {
    setenv("CIV_NAMED_CULTURES", "1", 1);
    CultureData::reset();
    CultureData::load();

    Kingdom first;
    first.id = 7;
    first.name = "测试王国";
    CHECK(CultureData::assign_initial_culture(first));
    CHECK(!first.culture.key.empty());

    Kingdom second;
    second.id = 7;
    second.name = "测试王国";
    CHECK(CultureData::assign_initial_culture(second));
    CHECK(first.culture.key == second.culture.key);

    const CultureDefinition* def = CultureData::find(first.culture.key);
    CHECK(def != nullptr);
    for (int i = 0; i < CULTURE_DIM; ++i) {
        CHECK(std::abs(first.culture.values[i] - def->values[i]) < 1e-12);
    }

    unsetenv("CIV_NAMED_CULTURES");
    CultureData::reset();
}

TEST_CASE(culture_modifiers_apply_in_cached_effects) {
    CultureData::reset();
    CultureData::load();

    GameContext ctx;
    Kingdom kingdom;
    kingdom.culture.key = "river_valley";
    kingdom.update_cached_effects(ctx);
    CHECK(kingdom.mods.food_mod > 1.0);
    CHECK(kingdom.mods.gold_mod < 1.0);
    CHECK(kingdom.mods.culture_change_mod >= 0.02);

    kingdom.culture.key.clear();
    kingdom.update_cached_effects(ctx);
    CHECK(std::abs(kingdom.mods.food_mod - 1.0) < 1e-12);
    CHECK(std::abs(kingdom.mods.gold_mod - 1.0) < 1e-12);
    CHECK(std::abs(kingdom.mods.culture_change_mod) < 1e-12);
    CultureData::reset();
}

TEST_CASE(missing_culture_file_is_tolerated) {
    CultureData::reset();
    CultureData::load("data/definitely_missing_cultures.txt");
    CHECK(CultureData::all().empty());
    CHECK(CultureData::find("river_valley") == nullptr);
    CHECK(CultureData::display_name("unknown") == "unknown");
}
