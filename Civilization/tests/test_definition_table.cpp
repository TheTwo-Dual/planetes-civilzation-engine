#include "test_framework.h"

#include "Constants.h"
#include "contracts/BalanceTable.h"

TEST_CASE(balance_table_is_complete) {
    for (int i = 0; i < static_cast<int>(BalanceKey::COUNT); ++i) {
        BalanceKey key = static_cast<BalanceKey>(i);
        CHECK(kBalanceDefinitions.contains(key));
    }
    CHECK_EQ(kBalanceDefinitions.size(), static_cast<std::size_t>(BalanceKey::COUNT));
    CHECK(!kBalanceDefinitions.contains(static_cast<BalanceKey>(9999)));
}

TEST_CASE(balance_count_table_is_complete) {
    for (int i = 0; i < static_cast<int>(BalanceCountKey::COUNT); ++i) {
        BalanceCountKey key = static_cast<BalanceCountKey>(i);
        CHECK(kBalanceCounts.contains(key));
    }
    CHECK_EQ(kBalanceCounts.size(), static_cast<std::size_t>(BalanceCountKey::COUNT));
    CHECK(!kBalanceCounts.contains(static_cast<BalanceCountKey>(9999)));
}

TEST_CASE(balance_table_matches_constants) {
    CHECK_EQ(kBalanceDefinitions.at(BalanceKey::ATTACK_DEPLOYMENT_RATIO),
             Balance::ATTACK_DEPLOYMENT_RATIO);
    CHECK_EQ(kBalanceDefinitions.at(BalanceKey::GARRISON_DEFENSE_BONUS),
             Balance::GARRISON_DEFENSE_BONUS);
    CHECK_EQ(kBalanceDefinitions.at(BalanceKey::RECRUIT_STABILITY_PENALTY),
             Balance::RECRUIT_STABILITY_PENALTY);
    CHECK_EQ(kBalanceDefinitions.at(BalanceKey::COST_INFANTRY), Balance::COST_INFANTRY);
    CHECK_EQ(kBalanceDefinitions.at(BalanceKey::COST_CAVALRY), Balance::COST_CAVALRY);
    CHECK_EQ(kBalanceDefinitions.at(BalanceKey::COST_ARCHERS), Balance::COST_ARCHERS);
    CHECK_EQ(kBalanceDefinitions.at(BalanceKey::TROOP_COUNTER_INF_VS_ARC),
             Balance::TROOP_COUNTER_INF_VS_ARC);
    CHECK_EQ(kBalanceDefinitions.at(BalanceKey::TROOP_COUNTER_CAV_VS_INF),
             Balance::TROOP_COUNTER_CAV_VS_INF);
    CHECK_EQ(kBalanceDefinitions.at(BalanceKey::TROOP_COUNTER_ARC_VS_CAV),
             Balance::TROOP_COUNTER_ARC_VS_CAV);
    CHECK_EQ(kBalanceDefinitions.at(BalanceKey::REBELLION_PROB), Balance::REBELLION_PROB);
    CHECK_EQ(kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP),
             Balance::MIN_SETTLEMENT_POP);
    CHECK_EQ(kBalanceCounts.at(BalanceCountKey::AGE_GROUP_COUNT), Balance::AGE_GROUP_COUNT);
}

TEST_CASE(age_mortality_table_matches_curve) {
    for (int g = 0; g < Balance::AGE_GROUP_COUNT; ++g) {
        CHECK(kAgeMortality.contains(g));
        CHECK_EQ(kAgeMortality.at(g), Balance::BASE_MORTALITY[g]);
    }
    CHECK_EQ(kAgeMortality.size(), static_cast<std::size_t>(Balance::AGE_GROUP_COUNT));
    CHECK(!kAgeMortality.contains(Balance::AGE_GROUP_COUNT));
}

TEST_CASE(definition_table_iteration_walks_entries) {
    CHECK(kBalanceDefinitions.key_at(0) == static_cast<BalanceKey>(0));
    CHECK_EQ(kBalanceDefinitions.value_at(0), Balance::ADMIN_COST_PER_TILE);
}

TEST_CASE(definition_table_dense_enum_guard) {
    // If a key is inserted mid-enum without re-ordering the entry array,
    // entries_are_dense returns false and the static_assert in BalanceTable.h
    // fails the build. This test marks the same contract at runtime.
    CHECK(entries_are_dense(kBalanceEntries));
    CHECK(entries_are_dense(kBalanceCountEntries));
}
