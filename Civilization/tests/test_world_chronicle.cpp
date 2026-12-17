#include "test_framework.h"

#include <cstdlib>
#include <set>
#include <string>

#include "Common.h"
#include "EventSystem.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NameGenerator.h"
#include "Types.h"

TEST_CASE(world_epic_names_do_not_leak_placeholders_or_underscores) {
    NameGenerator::reset();
    for (const char* type : {"world_famine", "world_plague", "golden", "faith",
                             "extinction", "collapse", "migration", "tech",
                             "peace", "boom", "depression", "renaissance",
                             "schism", "unification", "warlord", "population_boom",
                             "population_collapse", "urban", "stagnation",
                             "mercenary", "climate", "aftermath",
                             "war_religious", "war_succession", "war_trade",
                             "war_independence", "war_extinction", "war_unification"}) {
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

TEST_CASE(world_eras_emit_expanded_milestones) {
    setenv("CIV_EPIC_WORLD_RECORDS", "1", 1);
    GameContext ctx;
    ctx.world_chronicle.total_pop_last_year = 200;
    ctx.world_chronicle.total_treasury_last_year = 1000.0;
    ctx.world_chronicle.alive_kingdoms_last_year = 4;
    ctx.world_chronicle.max_tech_last_year = 1.0;

    for (int i = 0; i < 10; ++i) {
        TradeRoute route;
        route.id = i;
        route.is_active = true;
        ctx.trade_routes.push_back(route);
    }
    for (int i = 0; i < 3; ++i) {
        CulturalWork work;
        work.id = i;
        ctx.add_cultural_work(work);
    }

    std::vector<Kingdom> kingdoms(4);
    for (size_t i = 0; i < kingdoms.size(); ++i) {
        kingdoms[i].id = static_cast<int>(i);
        kingdoms[i].alive = true;
        kingdoms[i].name = "测试王国" + std::to_string(i);
        kingdoms[i].politics.stability = 50.0;
        kingdoms[i].tech.level = 1.2;
        kingdoms[i].economy.treasury = 1000.0;
    }
    for (int i = 0; i < 2; ++i) {
        Settlement city;
        city.population = i == 0 ? 150 : 30;
        city.tier = 2;
        kingdoms[0].territory.settlements.push_back(city);
    }
    for (int i = 1; i < 4; ++i) {
        Settlement city;
        city.population = 30;
        city.tier = 1;
        kingdoms[i].territory.settlements.push_back(city);
    }
    kingdoms[1].is_vassal = true;
    kingdoms[2].is_vassal = true;
    kingdoms[1].politics.has_heresy = true;
    kingdoms[2].politics.has_heresy = true;

    check_world_milestones(ctx, kingdoms, 100);

    std::set<std::string> tags;
    for (const EventRecord& ev : ctx.globalEventLog) {
        for (const char* tag : {"【商业繁荣】", "【文化复兴】", "【宗教分裂】",
                                "【帝国统一】", "【军阀时代】", "【人口爆炸】",
                                "【城市革命】"}) {
            if (ev.description.find(tag) != std::string::npos) tags.insert(tag);
        }
    }
    for (const char* tag : {"【商业繁荣】", "【文化复兴】", "【宗教分裂】",
                            "【帝国统一】", "【军阀时代】", "【人口爆炸】",
                            "【城市革命】"}) {
        CHECK(tags.count(tag) == 1);
    }
    unsetenv("CIV_EPIC_WORLD_RECORDS");
}

