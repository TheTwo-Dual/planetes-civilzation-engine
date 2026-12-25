// Z25-C script hook integration tests.
#include "test_framework.h"

#include <cmath>

#include "Common.h"
#include "DataRegistry.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PoliticsSystem.h"
#include "WorldData.h"
#include "ScriptHooks.h"
#include "Types.h"

TEST_CASE(script_hooks_missing_file_is_safe_noop) {
    use_example_hooks_for_test();
    GameContext context;
    Person person;
    Kingdom kingdom;

    ScriptHooks::trigger_hook("hook_does_not_exist", context, &person, &kingdom);

    CHECK(context.globalEventLog.empty());
}

TEST_CASE(script_hooks_examples_are_opt_in) {
    unsetenv("CIV_HOOKS_PATH");
    GameContext context;
    Person person;
    Kingdom kingdom;
    ScriptHooks::trigger_hook("hook_king_death", context, &person, &kingdom);
    CHECK(context.globalEventLog.empty());
}

TEST_CASE(script_hooks_king_death_loads_external_script) {
    use_example_hooks_for_test();
    GameContext context;
    context.current_turn = 42;

    Person person;
    person.kingdom_id = 1;

    Kingdom kingdom;
    kingdom.id = 1;
    kingdom.politics.stability = 20.0;

    ScriptHooks::trigger_hook("hook_king_death", context, &person, &kingdom);

    CHECK_EQ(context.globalEventLog.size(), static_cast<size_t>(1));
    CHECK(context.globalEventLog.back().description ==
          "老国王的驾崩让本就动荡的局势彻底失控，城头变换大王旗。");
    CHECK_EQ(context.globalEventLog.back().primary_kingdom_id, 1);
    CHECK_EQ(context.globalEventLog.back().turn, 42);
}

TEST_CASE(script_hooks_battle_end_writes_pressure_and_event) {
    use_example_hooks_for_test();
    GameContext context;
    Person person;
    person.martial = 90.0;
    person.pressure = 95.0;

    Kingdom kingdom;
    kingdom.id = 2;

    ScriptHooks::trigger_hook("hook_battle_end", context, &person, &kingdom);

    CHECK(std::fabs(person.pressure - 100.0) < 1e-12);
    CHECK_EQ(context.globalEventLog.size(), static_cast<size_t>(1));
    CHECK(context.globalEventLog.back().description ==
          "战后的血腥味让将领陷入了对杀戮的渴望。");
}

TEST_CASE(script_hooks_king_death_system_flow) {
    use_example_hooks_for_test();
    init_data_registry();
    GameContext context;
    context.init_maps(WORLD_WIDTH, WORLD_HEIGHT);

    std::vector<Kingdom> kingdoms(1);
    kingdoms[0].id = 0;
    kingdoms[0].alive = true;
    kingdoms[0].ruler.name = "老王";
    kingdoms[0].ruler.age = 200;
    kingdoms[0].ruler.history.push_back(KingRecord("老王", 0));
    kingdoms[0].politics.stability = 20.0;
    kingdoms[0].territory.tiles.insert(linear_index(5, 5, WORLD_WIDTH));

    WorldData world(WORLD_WIDTH, WORLD_HEIGHT);
    apply_king_death(context, kingdoms[0], kingdoms, world, 50);

    bool found = false;
    for (const EventRecord& event : context.globalEventLog) {
        if (event.description ==
            "老国王的驾崩让本就动荡的局势彻底失控，城头变换大王旗。") {
            found = true;
        }
    }
    CHECK(found);
}
