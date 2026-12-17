#include "test_framework.h"

#include <cstdlib>
#include <string>

#include "Common.h"
#include "EventSystem.h"
#include "NameGenerator.h"

TEST_CASE(world_epic_names_do_not_leak_placeholders_or_underscores) {
    NameGenerator::reset();
    for (const char* type : {"world_famine", "world_plague", "golden", "faith",
                             "extinction", "collapse", "migration", "tech"}) {
        const std::string name = NameGenerator::generate_epic_event_name("", "", type);
        CHECK(!name.empty());
        CHECK(name.find('_') == std::string::npos);
        CHECK(name.find('{') == std::string::npos);
    }
}

TEST_CASE(world_milestones_are_gated_by_optional_feature_flag) {
    std::vector<Kingdom> kingdoms(5);
    for (size_t i = 0; i < kingdoms.size(); ++i) {
        kingdoms[i].id = static_cast<int>(i);
        kingdoms[i].alive = true;
        kingdoms[i].politics.stability = 50.0;
        kingdoms[i].tech.level = 1.2;
    }

    unsetenv("CIV_EPIC_WORLD_RECORDS");
    GameContext off_ctx;
    off_ctx.world_chronicle.alive_kingdoms_last_year = 8;
    check_world_milestones(off_ctx, kingdoms, 100);
    CHECK(off_ctx.globalEventLog.empty());

    setenv("CIV_EPIC_WORLD_RECORDS", "1", 1);
    GameContext on_ctx;
    on_ctx.world_chronicle.alive_kingdoms_last_year = 8;
    check_world_milestones(on_ctx, kingdoms, 100);
    bool found_collapse = false;
    for (const EventRecord& ev : on_ctx.globalEventLog) {
        if (ev.type == EventType::EXTINCTION) found_collapse = true;
    }
    CHECK(found_collapse);
    unsetenv("CIV_EPIC_WORLD_RECORDS");
}

TEST_CASE(optional_feature_flag_treats_unset_empty_and_zero_as_off) {
    unsetenv("CIV_TEST_OPTIONAL_FLAG");
    CHECK(!optional_feature_enabled("CIV_TEST_OPTIONAL_FLAG"));
    setenv("CIV_TEST_OPTIONAL_FLAG", "", 1);
    CHECK(!optional_feature_enabled("CIV_TEST_OPTIONAL_FLAG"));
    setenv("CIV_TEST_OPTIONAL_FLAG", "0", 1);
    CHECK(!optional_feature_enabled("CIV_TEST_OPTIONAL_FLAG"));
    setenv("CIV_TEST_OPTIONAL_FLAG", "1", 1);
    CHECK(optional_feature_enabled("CIV_TEST_OPTIONAL_FLAG"));
    unsetenv("CIV_TEST_OPTIONAL_FLAG");
}
