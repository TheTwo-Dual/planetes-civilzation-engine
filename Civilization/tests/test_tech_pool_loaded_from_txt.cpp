#include "test_framework.h"

#include <string>
#include <vector>

#include "DataRegistry.h"

namespace {

const TechNode* find_tech(const std::vector<TechNode>& data, TechID id) {
    for (const TechNode& tech : data) {
        if (tech.id == id) return &tech;
    }
    return nullptr;
}

void check_same_tech(const TechNode& a, const TechNode& b) {
    CHECK(a.id == b.id);
    CHECK(a.name == b.name);
    CHECK(a.domain == b.domain);
    CHECK(a.era == b.era);
    CHECK_EQ(a.weight, b.weight);
    CHECK(a.prerequisites == b.prerequisites);
    CHECK(a.conflicts == b.conflicts);
    CHECK(a.required_flags == b.required_flags);
    CHECK_EQ(a.effects.size(), b.effects.size());
    for (size_t i = 0; i < a.effects.size() && i < b.effects.size(); ++i) {
        CHECK(a.effects[i].stat == b.effects[i].stat);
        CHECK_EQ(a.effects[i].value, b.effects[i].value);
        CHECK_EQ(a.effects[i].duration, b.effects[i].duration);
        CHECK(a.effects[i].target == b.effects[i].target);
        CHECK_EQ(a.effects[i].chance, b.effects[i].chance);
        CHECK(a.effects[i].tag == b.effects[i].tag);
    }
    CHECK(!a.globally_discovered);
    CHECK_EQ(a.first_discovered_kingdom, -1);
}

} // namespace

TEST_CASE(test_tech_pool_loaded_from_txt) {
    std::vector<TechNode> loaded;
    CHECK(load_techs_from_txt("data/techs.txt", loaded));
    CHECK_EQ(loaded.size(), static_cast<size_t>(77));
    CHECK(loaded.front().id == TechID::ORAL_TRADITION);

    const TechNode* gunpowder = find_tech(loaded, TechID::GUNPOWDER);
    CHECK(gunpowder != nullptr);
    CHECK_EQ(gunpowder->effects.size(), static_cast<size_t>(2));
    CHECK(gunpowder->effects[0].stat == EffectStat::ATTACK_BONUS);
    CHECK_EQ(gunpowder->effects[0].value, 0.25);
    CHECK(gunpowder->required_flags.size() == 1 && gunpowder->required_flags[0] == "alchemy");

    const TechNode* professional = find_tech(loaded, TechID::PROFESSIONAL_ARMY);
    CHECK(professional != nullptr);
    CHECK_EQ(professional->prerequisites.size(), static_cast<size_t>(2));
    CHECK(professional->prerequisites[0] == TechID::GUNPOWDER);
    CHECK(professional->prerequisites[1] == TechID::CENTRALIZATION);
    CHECK(professional->conflicts.size() == 1 && professional->conflicts[0] == TechID::FEUDALISM);
    CHECK(professional->required_flags.size() == 1 && professional->required_flags[0] == "drilled");
    CHECK_EQ(professional->effects.size(), static_cast<size_t>(3));

    init_data_registry();
    CHECK_EQ(globalTechPool.size(), loaded.size());
    for (size_t i = 0; i < loaded.size() && i < globalTechPool.size(); ++i) {
        check_same_tech(loaded[i], globalTechPool[i]);
    }
}
