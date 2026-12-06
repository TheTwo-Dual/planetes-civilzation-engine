#include "test_framework.h"

#include <cmath>

#include "Constants.h"
#include "Common.h"
#include "Types.h"
#include "Kingdom.h"
#include "GameContext.h"
#include "AIDecision.h"

static Kingdom make_kingdom(int id) {
    Kingdom k;
    k.id = id;
    k.culture.values = {{0.5, 0.5, 0.5, 0.5}};
    return k;
}

// assess 是纯函数：同一输入必得同一输出，且人均回退值正确
TEST_CASE(aidecision_assess_is_deterministic) {
    GameContext ctx;
    ctx.init_maps(WORLD_WIDTH, WORLD_HEIGHT);
    ctx.resize_matrices(2);

    Kingdom k = make_kingdom(0);
    k.population.food = 100.0;
    k.economy.gold = 200.0;
    k.military.infantry = 10.0;
    k.politics.stability = 80.0;
    k.tech.level = 2.0;

    AIDecision::Assessment a = AIDecision::assess(ctx, k);
    AIDecision::Assessment b = AIDecision::assess(ctx, k);
    CHECK_EQ(a.at_war, b.at_war);
    CHECK_EQ(a.war_count, b.war_count);
    CHECK_EQ(a.threat, b.threat);
    CHECK_EQ(a.security_need, b.security_need);
    CHECK_EQ(a.sustenance_need, b.sustenance_need);
    CHECK_EQ(a.expansion_need, b.expansion_need);
    CHECK_EQ(a.knowledge_need, b.knowledge_need);

    // 无人口时人均资源回退到默认值
    CHECK(std::abs(a.food_per_pop - Balance::DEFAULT_FOOD_PER_POP) < 1e-12);
    CHECK(std::abs(a.gold_per_pop - Balance::DEFAULT_GOLD_PER_POP) < 1e-12);
    CHECK(std::abs(a.stability_norm - 0.8) < 1e-12);
}

// 战争与勤勉性格都会提高动员意愿，且结果始终落在 [0,1]
TEST_CASE(aidecision_mobilization_war_and_industry) {
    Kingdom k = make_kingdom(0);
    k.personality.industriousness = 0.5;

    AIDecision::Assessment peace;
    peace.security_need = 0.0;
    peace.at_war = false;
    AIDecision::Assessment war;
    war.security_need = 0.0;
    war.at_war = true;

    double m_peace = AIDecision::mobilization_ratio(peace, k);
    double m_war = AIDecision::mobilization_ratio(war, k);
    CHECK(m_war > m_peace);
    CHECK(m_peace >= 0.0 && m_peace <= 1.0);
    CHECK(m_war >= 0.0 && m_war <= 1.0);

    Kingdom lazy = k;
    lazy.personality.industriousness = 0.0;
    CHECK(AIDecision::mobilization_ratio(peace, lazy) <= m_peace + 1e-12);
}

// 侵略性提高宣战效用，自身受威胁时效用下降，结果落在 [0,1]
TEST_CASE(aidecision_war_utility_bounds_and_drivers) {
    AIDecision::Assessment calm;

    Kingdom atk_low = make_kingdom(0);
    Kingdom atk_high = make_kingdom(0);
    atk_low.personality.aggression = 0.1;
    atk_high.personality.aggression = 0.9;
    Kingdom def = make_kingdom(1);

    double u_low = AIDecision::war_utility(calm, atk_low, def);
    double u_high = AIDecision::war_utility(calm, atk_high, def);
    CHECK(u_low >= 0.0 && u_low <= 1.0);
    CHECK(u_high >= 0.0 && u_high <= 1.0);
    CHECK(u_high > u_low);

    AIDecision::Assessment threatened;
    threatened.threat = 1.0;
    CHECK(AIDecision::war_utility(threatened, atk_high, def) < u_high);
}

// 厌战度提高和平意愿，军力劣势一方更渴望和平
TEST_CASE(aidecision_peace_willingness_drivers) {
    Kingdom a = make_kingdom(0);
    Kingdom b = make_kingdom(1);

    double w0 = AIDecision::peace_willingness(a, b, 0.0);
    double w1 = AIDecision::peace_willingness(a, b, 100.0);
    CHECK(w0 >= 0.0 && w0 <= 1.0);
    CHECK(w1 > w0);

    Kingdom strong = make_kingdom(0);
    strong.military.infantry = 1000.0;
    Kingdom weak = make_kingdom(1);
    weak.military.infantry = 1.0;
    CHECK(AIDecision::peace_willingness(weak, strong, 0.0) >
          AIDecision::peace_willingness(strong, weak, 0.0));
}

// 补给站价值随安全需求上升，结果落在 [0,1]
TEST_CASE(aidecision_supply_value_follows_security) {
    Kingdom k = make_kingdom(0);
    AIDecision::Assessment calm;
    AIDecision::Assessment tense;
    tense.security_need = 1.0;

    double v0 = AIDecision::supply_station_value(calm, k);
    double v1 = AIDecision::supply_station_value(tense, k);
    CHECK(v0 >= 0.0 && v0 <= 1.0);
    CHECK(v1 >= 0.0 && v1 <= 1.0);
    CHECK(v1 > v0);
}
