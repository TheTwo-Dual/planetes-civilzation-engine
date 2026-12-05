#include "test_framework.h"

#include <cmath>
#include <string>

#include "Kingdom.h"
#include "Types.h"
#include "PoliticsSystem.h"
#include "AIDecision.h"

TEST_CASE(test_update_factions_warhawks) {
    Kingdom k;
    k.id = 0;
    for (int i = 0; i < 3; ++i) {
        Commander c("hawk_" + std::to_string(i), 0.6, 0.4);
        c.memories.push_back(MemoryEvent(0, 5, "attack", -35.0));
        c.memories.push_back(MemoryEvent(1, 5, "attack", -35.0));
        k.military.commanders.push_back(c);
    }
    update_factions(k);
    CHECK(k.has_flag("faction_war_hawks"));
    CHECK(!k.has_flag("faction_doves"));
}

TEST_CASE(test_update_factions_clears_stale_flag) {
    Kingdom k;
    k.id = 0;
    k.unlocked_flags.insert("faction_war_hawks");
    Commander c("hawk", 0.6, 0.4);
    c.memories.push_back(MemoryEvent(0, 5, "attack", -35.0));
    k.military.commanders.push_back(c);
    update_factions(k);
    CHECK(!k.has_flag("faction_war_hawks"));
}

TEST_CASE(test_two_commanders_sufficient_for_warhawks) {
    Kingdom k;
    k.id = 0;
    for (int i = 0; i < 2; ++i) {
        Commander c("hawk_" + std::to_string(i), 0.6, 0.4);
        c.memories.push_back(MemoryEvent(0, 5, "attack", -60.0));
        k.military.commanders.push_back(c);
    }
    update_factions(k);
    CHECK(k.has_flag("faction_war_hawks"));
}

TEST_CASE(test_two_conquests_trigger_warhawks) {
    Kingdom k;
    k.id = 0;
    for (int i = 0; i < 3; ++i) {
        Commander c("hawk_" + std::to_string(i), 0.6, 0.4);
        // two consecutive captures by kingdom 5 accumulate -20 + -20 = -40 < -30
        c.memories.push_back(MemoryEvent(0, 5, "capture", Balance::MEMORY_HATRED_CONQUEST));
        c.memories.push_back(MemoryEvent(1, 5, "capture", Balance::MEMORY_HATRED_CONQUEST));
        k.military.commanders.push_back(c);
    }
    update_factions(k);
    CHECK(k.has_flag("faction_war_hawks"));
}

TEST_CASE(test_multi_source_hatred_accumulates_to_warhawks) {
    Kingdom k;
    k.id = 0;
    for (int i = 0; i < 3; ++i) {
        Commander c("hawk_" + std::to_string(i), 0.6, 0.4);
        // 被宣战 -10，两次边境摩擦 -2 -2，一次征服 -20 == -34 < -30
        c.memories.push_back(MemoryEvent(0, 7, "declared", Balance::MEMORY_HATRED_DECLARED));
        c.memories.push_back(MemoryEvent(1, 7, "border", Balance::MEMORY_HATRED_BORDER_TILE));
        c.memories.push_back(MemoryEvent(2, 7, "border", Balance::MEMORY_HATRED_BORDER_TILE));
        c.memories.push_back(MemoryEvent(3, 7, "capture", Balance::MEMORY_HATRED_CONQUEST));
        k.military.commanders.push_back(c);
    }
    update_factions(k);
    CHECK(k.has_flag("faction_war_hawks"));
}

TEST_CASE(test_update_factions_doves) {
    Kingdom k;
    k.id = 0;
    k.politics.merchant_power = 60.0;
    k.ruler.memories.push_back(MemoryEvent(0, 3, "trade", 25.0));
    update_factions(k);
    CHECK(k.has_flag("faction_doves"));
    CHECK(!k.has_flag("faction_war_hawks"));
}

TEST_CASE(test_faction_war_hawk_leader) {
    Kingdom k;
    k.id = 0;
    Commander a("leader_A", 0.6, 0.4);
    a.memories.push_back(MemoryEvent(0, 5, "attack", -60.0));
    Commander b("leader_B", 0.6, 0.4);
    b.memories.push_back(MemoryEvent(0, 5, "attack", -20.0));
    k.military.commanders.push_back(a);
    k.military.commanders.push_back(b);
    CHECK_EQ(AIDecision::faction_war_hawk_leader(k, 5), std::string("leader_A"));
}

TEST_CASE(test_war_utility_faction_modifiers) {
    AIDecision::Assessment ai;
    Kingdom attacker;
    Kingdom defender;
    attacker.id = 0;
    defender.id = 1;

    double base = AIDecision::war_utility(ai, attacker, defender);
    attacker.unlocked_flags.insert("faction_war_hawks");
    double hawk = AIDecision::war_utility(ai, attacker, defender);
    attacker.unlocked_flags.erase("faction_war_hawks");
    attacker.unlocked_flags.insert("faction_doves");
    double dove = AIDecision::war_utility(ai, attacker, defender);

    CHECK(hawk > base);
    CHECK(dove < base);
    CHECK(hawk > dove);
}

TEST_CASE(test_king_memory_hatred_sums_target) {
    Kingdom k;
    k.ruler.memories.push_back(MemoryEvent(0, 2, "attack", -20.0));
    k.ruler.memories.push_back(MemoryEvent(1, 2, "attack", -30.0));
    k.ruler.memories.push_back(MemoryEvent(2, 3, "attack", -100.0));
    CHECK(std::abs(AIDecision::king_memory_hatred(k, 2) - (-50.0)) < 1e-12);
}