#include "test_framework.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "Constants.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "contracts/MemorySnapshot.h"
#include "ReligionData.h"
#include "ReligionNameGenerator.h"
#include "ReligionRng.h"
#include "ReligionSystem.h"
#include "contracts/StateSerializers.h"

namespace {

struct ScopedEnv {
    explicit ScopedEnv(const char* key) : key_(key) {
        const char* old = std::getenv(key);
        if (old != nullptr) {
            had_old_ = true;
            old_ = old;
        }
    }
    ~ScopedEnv() {
        if (had_old_) {
            setenv(key_.c_str(), old_.c_str(), 1);
        } else {
            unsetenv(key_.c_str());
        }
    }
    void set(const char* value) { setenv(key_.c_str(), value, 1); }

private:
    std::string key_;
    std::string old_;
    bool had_old_ = false;
};

ReligionInstance make_instance(int id, ReligionType family, double base) {
    ReligionInstance instance;
    instance.id = id;
    instance.family = family;
    instance.name = "测试信仰" + std::to_string(id);
    instance.archetype_id = "test";
    for (int i = 0; i < RELIGION_DOCTRINE_DIM; ++i) {
        instance.doctrine[i] = base + i * 0.01;
        instance.birth_doctrine[i] = instance.doctrine[i];
    }
    instance.parent_id = -1;
    instance.born_turn = 3;
    instance.founder_person_id = 7;
    instance.origin_city_id = 11;
    instance.origin_kingdom_id = 2;
    instance.is_heresy = true;
    instance.is_reform = false;
    instance.schism_pressure = 4;
    return instance;
}

}  // namespace

TEST_CASE(a3_religion_rng_is_deterministic_splitmix64) {
    ReligionRng a(12345);
    ReligionRng b(12345);
    CHECK_EQ(a.next_u64(), b.next_u64());
    CHECK_EQ(a.next_u64(), b.next_u64());
    CHECK_EQ(a.next_u64(), b.next_u64());

    ReligionRng zero(0);
    CHECK_EQ(zero.next_u64(), 0xE220A8397B1DCDAFULL);
}

TEST_CASE(a3_religion_rng_seed_isolated_from_global_rng) {
    GameContext ctx;
    ctx.global_rng.seed(12345);
    const unsigned int before = ctx.global_rng();
    ctx.global_rng.seed(12345);

    ReligionRng rng(religion_seed(ctx.simulation_seed, 10, 3, 0x53434849ULL));
    (void)rng.next_u64();
    (void)rng.next_u64();
    (void)rng.next_u64();

    CHECK_EQ(ctx.global_rng(), before);
}

TEST_CASE(a3_default_off_leaves_religion_state_empty) {
    ScopedEnv flag("CIV_EMERGENT_RELIGIONS");
    unsetenv("CIV_EMERGENT_RELIGIONS");

    GameContext ctx;
    std::vector<Kingdom> kingdoms;
    ReligionSystem::process_turn(ctx, kingdoms, 10);

    CHECK(!ReligionSystem::enabled());
    CHECK(ctx.religion_instances.empty());
    CHECK_EQ(ctx.next_religion_id, 1);
}

TEST_CASE(a3_initialize_creates_five_archetype_instances) {
    ScopedEnv flag("CIV_EMERGENT_RELIGIONS");
    flag.set("1");
    ReligionData::reset_for_tests();
    ReligionNameGenerator::reset_for_tests();

    GameContext ctx;
    std::vector<Kingdom> kingdoms;
    ReligionSystem::initialize(ctx, kingdoms, 0);

    CHECK_EQ(ctx.religion_instances.size(), static_cast<size_t>(5));
    CHECK_EQ(ctx.next_religion_id, 6);
    for (size_t i = 0; i < ctx.religion_instances.size(); ++i) {
        CHECK_EQ(ctx.religion_instances[i].id, static_cast<int>(i) + 1);
        CHECK(!ctx.religion_instances[i].name.empty());
        CHECK(!ctx.religion_instances[i].archetype_id.empty());
        for (double value : ctx.religion_instances[i].doctrine) {
            CHECK(value >= 0.1 && value <= 0.9);
        }
    }
}

TEST_CASE(a3_religion_id_allocator_is_monotonic) {
    ScopedEnv flag("CIV_EMERGENT_RELIGIONS");
    flag.set("1");
    ReligionData::reset_for_tests();
    ReligionNameGenerator::reset_for_tests();

    GameContext ctx;
    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.name = "测试国";
    kingdom.alive = true;
    Settlement city;
    city.id = 0;
    city.name = "测试城";
    city.population = 1000;
    city.is_capital = true;
    kingdom.territory.settlements.push_back(city);

    const int first = ReligionSystem::create_independent_religion(
        ctx, kingdom, &kingdom.territory.settlements.front(), 5,
        ReligionType::PAGAN);
    const int second = ReligionSystem::create_independent_religion(
        ctx, kingdom, &kingdom.territory.settlements.front(), 5,
        ReligionType::POLYTHEIST);

    CHECK(first >= 0);
    CHECK(second > first);
    CHECK_EQ(ctx.next_religion_id, second + 1);
}

TEST_CASE(a3_religion_context_serializer_roundtrip) {
    GameContext source;
    source.next_religion_id = 9;
    source.religion_instances.push_back(
        make_instance(3, ReligionType::MONOTHEIST, 0.4));
    source.religion_instances.push_back(
        make_instance(7, ReligionType::HUMANIST, 0.2));

    MemorySnapshotWriter writer;
    ReligionContextSerializer out(source);
    out.serialize_into(writer);

    GameContext restored;
    MemorySnapshotReader reader(writer.bytes());
    ReligionContextSerializer in(restored);
    in.deserialize_from(reader);

    CHECK_EQ(restored.next_religion_id, 9);
    CHECK_EQ(restored.religion_instances.size(), static_cast<size_t>(2));
    CHECK_EQ(restored.religion_instances[0].id, 3);
    CHECK_EQ(restored.religion_instances[0].name, "测试信仰3");
    CHECK_EQ(restored.religion_instances[0].archetype_id, "test");
    CHECK(restored.religion_instances[0].is_heresy);
    CHECK_EQ(restored.religion_instances[0].schism_pressure, 4);
    CHECK_EQ(restored.religion_instances[1].id, 7);
    CHECK(restored.religion_instances[1].family == ReligionType::HUMANIST);
}

TEST_CASE(a3_schism_creates_child_and_transfers_city) {
    ScopedEnv flag("CIV_EMERGENT_RELIGIONS");
    flag.set("1");
    ReligionData::reset_for_tests();
    ReligionNameGenerator::reset_for_tests();

    GameContext ctx;
    ctx.simulation_seed = 12345;
    ReligionInstance parent = make_instance(0, ReligionType::MONOTHEIST, 0.7);
    parent.name = "母教";
    parent.origin_city_id = 1;
    parent.origin_kingdom_id = 0;
    ctx.religion_instances.push_back(parent);
    ctx.next_religion_id = 1;

    Kingdom kingdom;
    kingdom.id = 0;
    kingdom.name = "测试国";
    kingdom.alive = true;
    Settlement city;
    city.id = 1;
    city.name = "圣城";
    city.population = 5000;
    city.dominant_religion_id = 0;
    kingdom.territory.settlements.push_back(city);
    std::vector<Kingdom> kingdoms = {kingdom};

    const int child_id = ReligionSystem::spawn_schism(
        ctx, kingdoms, ctx.religion_instances.front(), 40);

    CHECK_EQ(child_id, 1);
    CHECK_EQ(ctx.religion_instances.size(), static_cast<size_t>(2));
    CHECK_EQ(ctx.religion_instances[1].parent_id, 0);
    CHECK(ctx.religion_instances[1].family == ReligionType::MONOTHEIST);
    CHECK(ctx.religion_instances[1].is_heresy);
    CHECK(ctx.religion_instances[1].name.find("母教") == 0);
    CHECK_EQ(kingdoms[0].territory.settlements[0].dominant_religion_id, 1);
}

TEST_CASE(a3_opinion_penalty_prefers_heresy_over_heathenry) {
    GameContext ctx;
    ctx.religion_instances.push_back(
        make_instance(0, ReligionType::MONOTHEIST, 0.7));
    ReligionInstance sibling = make_instance(1, ReligionType::MONOTHEIST, 0.6);
    ctx.religion_instances.push_back(sibling);
    ctx.religion_instances.push_back(
        make_instance(2, ReligionType::PAGAN, 0.2));

    CHECK_EQ(ReligionSystem::opinion_penalty(ctx, 0, 0), 0.0);
    const double heresy = ReligionSystem::opinion_penalty(ctx, 0, 1);
    const double heathen = ReligionSystem::opinion_penalty(ctx, 0, 2);
    CHECK(heresy < 0.0);
    CHECK(heathen < 0.0);
    CHECK(heresy < heathen);
    CHECK(ReligionSystem::is_sectarian(ctx, 0, 1));
    CHECK(!ReligionSystem::is_sectarian(ctx, 0, 2));
}

TEST_CASE(a3_settlement_heresy_rate_uses_instance_identity) {
    GameContext ctx;
    ctx.religion_instances.push_back(
        make_instance(0, ReligionType::MONOTHEIST, 0.7));
    ctx.religion_instances.push_back(
        make_instance(1, ReligionType::MONOTHEIST, 0.6));

    Settlement city;
    city.population = 1000;
    city.local_religions[ReligionType::MONOTHEIST] = 0.4;
    city.local_religions[ReligionType::PAGAN] = 0.6;
    city.dominant_religion_id = 1;

    CHECK(ReligionSystem::settlement_heresy_rate(ctx, city, 0) > 0.5);
    CHECK(ReligionSystem::settlement_is_heresy(ctx, city, 0));
}

TEST_CASE(a3_doctrine_distance_is_symmetric_and_bounded) {
    GameContext ctx;
    ctx.religion_instances.push_back(
        make_instance(0, ReligionType::MONOTHEIST, 0.2));
    ctx.religion_instances.push_back(
        make_instance(1, ReligionType::HUMANIST, 0.8));

    const double ab = ReligionSystem::doctrine_distance(ctx, 0, 1);
    const double ba = ReligionSystem::doctrine_distance(ctx, 1, 0);
    CHECK(std::abs(ab - ba) < 1e-12);
    CHECK(ab >= 0.0);
    CHECK(ab <= 1.0);
}

TEST_CASE(a3_doctrine_modifiers_do_not_clamp_existing_mods) {
    ScopedEnv flag("CIV_EMERGENT_RELIGIONS");
    flag.set("1");
    ScopedEnv tax("CIV_RELIGION_MOD_TAX");
    unsetenv("CIV_RELIGION_MOD_TAX");
    ScopedEnv military("CIV_RELIGION_MOD_MILITARY");
    unsetenv("CIV_RELIGION_MOD_MILITARY");

    GameContext ctx;
    ReligionInstance instance =
        make_instance(5, ReligionType::MONOTHEIST, 0.5);
    instance.doctrine = {0.9, 0.8, 0.5, 0.5, 0.9, 0.9};
    ctx.religion_instances.push_back(instance);

    Kingdom kingdom;
    kingdom.alive = true;
    kingdom.official_religion_id = 5;
    kingdom.mods.tax_mod = 1.5;
    kingdom.mods.gold_mod = 1.2;
    kingdom.mods.military_mod = 1.3;
    kingdom.mods.research_mod = 1.5;
    kingdom.mods.culture_change_mod = 0.0;

    ReligionSystem::apply_doctrine_modifiers(ctx, kingdom);

    CHECK(kingdom.mods.research_mod > 1.5);
    CHECK(kingdom.mods.culture_change_mod > 0.0);
    CHECK_EQ(kingdom.mods.tax_mod, 1.5);
    CHECK_EQ(kingdom.mods.gold_mod, 1.2);
    CHECK_EQ(kingdom.mods.military_mod, 1.3);
}

TEST_CASE(a3_opt_in_economy_modifiers_scale_existing_values) {
    ScopedEnv flag("CIV_EMERGENT_RELIGIONS");
    flag.set("1");
    ScopedEnv tax("CIV_RELIGION_MOD_TAX");
    tax.set("1");
    ScopedEnv military("CIV_RELIGION_MOD_MILITARY");
    military.set("1");

    GameContext ctx;
    ReligionInstance instance =
        make_instance(6, ReligionType::POLYTHEIST, 0.5);
    instance.doctrine = {0.5, 0.5, 0.9, 0.9, 0.5, 0.5};
    ctx.religion_instances.push_back(instance);

    Kingdom kingdom;
    kingdom.alive = true;
    kingdom.official_religion_id = 6;
    kingdom.mods.tax_mod = 1.5;
    kingdom.mods.gold_mod = 1.2;
    kingdom.mods.military_mod = 1.3;

    ReligionSystem::apply_doctrine_modifiers(ctx, kingdom);

    CHECK(kingdom.mods.tax_mod > 1.5);
    CHECK(kingdom.mods.gold_mod < 1.2);
    CHECK(kingdom.mods.military_mod > 1.3);
}

TEST_CASE(a3_modifiers_disabled_leaves_mods_untouched) {
    ScopedEnv flag("CIV_EMERGENT_RELIGIONS");
    flag.set("1");
    ScopedEnv modifiers("CIV_RELIGION_MODIFIERS");
    modifiers.set("0");

    GameContext ctx;
    ctx.religion_instances.push_back(
        make_instance(7, ReligionType::MONOTHEIST, 0.9));

    Kingdom kingdom;
    kingdom.alive = true;
    kingdom.official_religion_id = 7;
    kingdom.mods.tax_mod = 1.5;
    kingdom.mods.gold_mod = 1.2;
    kingdom.mods.military_mod = 1.3;
    kingdom.mods.research_mod = 1.5;
    kingdom.mods.culture_change_mod = 0.25;

    ReligionSystem::apply_doctrine_modifiers(ctx, kingdom);

    CHECK_EQ(kingdom.mods.tax_mod, 1.5);
    CHECK_EQ(kingdom.mods.gold_mod, 1.2);
    CHECK_EQ(kingdom.mods.military_mod, 1.3);
    CHECK_EQ(kingdom.mods.research_mod, 1.5);
    CHECK_EQ(kingdom.mods.culture_change_mod, 0.25);
}
