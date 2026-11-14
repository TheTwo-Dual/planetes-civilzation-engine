#include "test_framework.h"

#include <string>
#include <vector>

#include "DiplomacySystem.h"
#include "Kingdom.h"

namespace {

bool pool_has(const std::vector<EventWeight>& pool, const std::string& type) {
    for (const auto& ew : pool) {
        if (ew.type == type) return true;
    }
    return false;
}

Kingdom bare_kingdom(int id) {
    Kingdom k;
    k.id = id;
    k.alive = true;
    return k;
}

} // namespace

TEST_CASE(test_event_pool_gated_by_flags) {
    Kingdom a = bare_kingdom(0);
    Kingdom b = bare_kingdom(1);
    CHECK(a.unlocked_flags.empty());
    CHECK(b.unlocked_flags.empty());

    std::vector<EventWeight> peace = build_event_pool(a, b, false);
    CHECK(!pool_has(peace, "cultural_exchange"));
    CHECK(!pool_has(peace, "trade_agreement"));
    CHECK(!pool_has(peace, "alliance_formation"));
    CHECK(!pool_has(peace, "diplomatic_marriage"));
    CHECK(pool_has(peace, "heqin"));
    CHECK(pool_has(peace, "spy"));

    std::vector<EventWeight> war = build_event_pool(a, b, true);
    CHECK(!pool_has(war, "alliance_formation"));
    CHECK(pool_has(war, "spy"));
    CHECK(pool_has(war, "border_friction"));

    a.unlocked_flags.insert("printing");
    a.unlocked_flags.insert("banking");
    peace = build_event_pool(a, b, false);
    CHECK(pool_has(peace, "cultural_exchange"));
    CHECK(pool_has(peace, "trade_agreement"));
    CHECK(!pool_has(peace, "alliance_formation"));
    CHECK(!pool_has(peace, "diplomatic_marriage"));

    a.unlocked_flags.insert("organized_religion");
    peace = build_event_pool(a, b, false);
    CHECK(pool_has(peace, "alliance_formation"));
    war = build_event_pool(a, b, true);
    CHECK(pool_has(war, "alliance_formation"));

    a.unlocked_flags.insert("scripture");
    peace = build_event_pool(a, b, false);
    CHECK(!pool_has(peace, "diplomatic_marriage"));
    b.unlocked_flags.insert("nationalism");
    peace = build_event_pool(a, b, false);
    CHECK(pool_has(peace, "diplomatic_marriage"));
}
