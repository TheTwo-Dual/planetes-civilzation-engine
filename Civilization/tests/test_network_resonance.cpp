#include "test_framework.h"

#include <cmath>
#include <string>
#include <vector>

#include "GameContext.h"
#include "Kingdom.h"
#include "NetworkSystem.h"
#include "Types.h"

namespace {

Person make_person(const std::string& name, int kingdom_id, int settlement_id,
                   double wealth, ReligionType religion) {
    Person p;
    p.name = name;
    p.kingdom_id = kingdom_id;
    p.settlement_id = settlement_id;
    p.religion_type = religion;
    p.satisfaction[NeedType::WEALTH] = wealth;
    p.pressure = 2.0;
    p.inertia = 1.0;
    p.martial = 50.0;
    return p;
}

}  // namespace

TEST_CASE(network_distance_combines_physical_social_and_cultural_terms) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.alive = true;
    const int a = ctx.add_person(make_person("A", 0, 1, 10.0, ReligionType::PAGAN));
    const int b = ctx.add_person(make_person("B", 0, 1, 40.0, ReligionType::MONOTHEIST));
    const int c = ctx.add_person(make_person("C", 0, 2, 10.0, ReligionType::PAGAN));
    const int d = ctx.add_person(make_person("D", 1, 1, 10.0, ReligionType::PAGAN));

    NetworkSystem::update_distances(ctx, {k}, 0);

    CHECK(std::abs(NetworkSystem::physical_distance(*ctx.find_person(a),
                                                     *ctx.find_person(b)) - 1.0) < 1e-9);
    CHECK(std::abs(NetworkSystem::physical_distance(*ctx.find_person(a),
                                                     *ctx.find_person(c)) - 5.0) < 1e-9);
    CHECK(std::isinf(NetworkSystem::physical_distance(*ctx.find_person(a),
                                                       *ctx.find_person(d))));
    CHECK(std::abs(NetworkSystem::social_distance(*ctx.find_person(a),
                                                   *ctx.find_person(b)) - 3.0) < 1e-9);
    CHECK(std::abs(NetworkSystem::cultural_distance(*ctx.find_person(a),
                                                     *ctx.find_person(b)) - 6.0) < 1e-9);
    CHECK(std::abs(NetworkSystem::total_distance(ctx, a, b) - 10.0) < 1e-9);
    CHECK(std::abs(NetworkSystem::total_distance(ctx, a, c) - 5.0) < 1e-9);
    CHECK(std::isinf(NetworkSystem::total_distance(ctx, a, d)));
}

TEST_CASE(network_pressure_resonance_transfers_between_dangerous_people) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.alive = true;
    const int a = ctx.add_person(make_person("A", 0, 1, 50.0, ReligionType::PAGAN));
    const int b = ctx.add_person(make_person("B", 0, 1, 50.0, ReligionType::PAGAN));
    ctx.find_person(a)->pressure = 10.0;
    ctx.find_person(b)->pressure = 5.0;

    NetworkSystem::update_distances(ctx, {k}, 0);
    NetworkSystem::apply_pressure_resonance(ctx, {k}, 0);

    CHECK(std::abs(ctx.find_person(a)->pressure - 11.0) < 1e-9);
    CHECK(std::abs(ctx.find_person(b)->pressure - 7.0) < 1e-9);
}

TEST_CASE(network_three_person_group_qualifies_for_collective_rebellion) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.alive = true;
    const int a = ctx.add_person(make_person("A", 0, 1, 50.0, ReligionType::PAGAN));
    const int b = ctx.add_person(make_person("B", 0, 1, 50.0, ReligionType::PAGAN));
    const int c = ctx.add_person(make_person("C", 0, 1, 50.0, ReligionType::PAGAN));
    ctx.find_person(a)->pressure = 2.0;
    ctx.find_person(b)->pressure = 2.0;
    ctx.find_person(c)->pressure = 2.0;

    NetworkSystem::update_distances(ctx, {k}, 0);
    std::vector<int> members;
    CHECK(NetworkSystem::find_resonance_group(ctx, k, members));
    CHECK_EQ(members.size(), static_cast<size_t>(3));
}

TEST_CASE(network_two_person_group_needs_high_average_pressure) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.alive = true;
    const int a = ctx.add_person(make_person("A", 0, 1, 50.0, ReligionType::PAGAN));
    const int b = ctx.add_person(make_person("B", 0, 1, 50.0, ReligionType::PAGAN));
    ctx.find_person(a)->pressure = 2.0;
    ctx.find_person(b)->pressure = 2.0;

    NetworkSystem::update_distances(ctx, {k}, 0);
    std::vector<int> members;
    CHECK(!NetworkSystem::find_resonance_group(ctx, k, members));

    ctx.find_person(a)->pressure = 8.0;
    ctx.find_person(b)->pressure = 8.0;
    CHECK(NetworkSystem::find_resonance_group(ctx, k, members));
    CHECK_EQ(members.size(), static_cast<size_t>(2));
}

TEST_CASE(network_resonance_cause_uses_shared_tax_grievance) {
    GameContext ctx;
    Kingdom k;
    k.id = 0;
    k.alive = true;
    k.politics.tax_rate = 0.4;
    const int a = ctx.add_person(make_person("A", 0, 1, 50.0, ReligionType::PAGAN));
    const int b = ctx.add_person(make_person("B", 0, 1, 50.0, ReligionType::PAGAN));

    CHECK(NetworkSystem::resonance_cause(ctx, k, {a, b}) == "苛捐杂税与贫困");
}
