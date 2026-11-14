// ============================================================
// test_commands.cpp - IGameCommand contract tests
//
// Phase 4 exit criteria: contract tests. A rejected command must leave
// the state untouched; a valid command mutates only its target.
// ============================================================
#include "test_framework.h"

#include <cmath>
#include <vector>

#include "contracts/GameCommandAdapter.h"
#include "Constants.h"
#include "DataRegistry.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "TradeSystem.h"

namespace {

struct CommandFixture {
    GameContext ctx;
    std::vector<Kingdom> kingdoms;

    explicit CommandFixture(int count) : kingdoms(count) {
        ctx.resize_matrices(static_cast<size_t>(count));
        for (int i = 0; i < count; ++i) kingdoms[i].id = i;
    }
};

} // namespace

TEST_CASE(command_unknown_kingdom_is_rejected) {
    CommandFixture fx(2);
    GameCommandAdapter cmd(fx.ctx, fx.kingdoms);

    CHECK(cmd.set_tax_rate(5, 0.3).status == CommandStatus::UnknownKingdom);
    CHECK(cmd.recruit(-1, 1).status == CommandStatus::UnknownKingdom);
    CHECK(cmd.declare_war(0, 9, 0).status == CommandStatus::UnknownKingdom);
    CHECK(cmd.make_peace(9, 0, 0).status == CommandStatus::UnknownKingdom);
}

TEST_CASE(command_set_tax_rate_validates_range) {
    CommandFixture fx(1);
    GameCommandAdapter cmd(fx.ctx, fx.kingdoms);
    double original = fx.kingdoms[0].politics.tax_rate;

    CommandResult too_high = cmd.set_tax_rate(0, Balance::TAX_MAX_RATE + 0.1);
    CHECK(too_high.status == CommandStatus::InvalidArgument);
    CHECK(std::abs(fx.kingdoms[0].politics.tax_rate - original) < 1e-12);

    CommandResult too_low = cmd.set_tax_rate(0, Balance::TAX_MIN_RATE - 0.01);
    CHECK(too_low.status == CommandStatus::InvalidArgument);
    CHECK(std::abs(fx.kingdoms[0].politics.tax_rate - original) < 1e-12);

    CommandResult ok = cmd.set_tax_rate(0, 0.3);
    CHECK(ok.success());
    CHECK(std::abs(fx.kingdoms[0].politics.tax_rate - 0.3) < 1e-12);
}

TEST_CASE(command_recruit_requires_gold) {
    CommandFixture fx(1);
    GameCommandAdapter cmd(fx.ctx, fx.kingdoms);
    fx.kingdoms[0].economy.gold = 10.0;

    CommandResult poor = cmd.recruit(0, 10);
    CHECK(poor.status == CommandStatus::Rejected);
    CHECK(std::abs(fx.kingdoms[0].economy.gold - 10.0) < 1e-12);
    CHECK(std::abs(fx.kingdoms[0].military.army()) < 1e-12);

    fx.kingdoms[0].economy.gold = 100.0;
    double stability_before = fx.kingdoms[0].politics.stability;
    CommandResult ok = cmd.recruit(0, 10);
    CHECK(ok.success());
    CHECK(std::abs(fx.kingdoms[0].economy.gold - 80.0) < 1e-12);
    CHECK(std::abs(fx.kingdoms[0].military.army() - 10.0) < 1e-12);
    CHECK(std::abs(fx.kingdoms[0].politics.stability -
                   (stability_before - Balance::RECRUIT_STABILITY_PENALTY)) < 1e-12);

    CommandResult zero = cmd.recruit(0, 0);
    CHECK(zero.status == CommandStatus::InvalidArgument);

    fx.kingdoms[0].economy.gold = 40.0;
    CommandResult cav = cmd.recruit(0, 10, TroopType::CAVALRY);
    CHECK(cav.success());
    CHECK(std::abs(fx.kingdoms[0].economy.gold) < 1e-12);
    CHECK(std::abs(fx.kingdoms[0].military.cavalry - 10.0) < 1e-12);
    CHECK(std::abs(fx.kingdoms[0].military.army() - 20.0) < 1e-12);
}

TEST_CASE(command_research_rejects_unknown_and_duplicate) {
    init_data_registry();
    CHECK(!globalTechPool.empty());

    CommandFixture fx(1);
    GameCommandAdapter cmd(fx.ctx, fx.kingdoms);

    CommandResult unknown = cmd.research(0, static_cast<TechID>(-9999));
    CHECK(unknown.status == CommandStatus::InvalidArgument);
    CHECK(fx.kingdoms[0].tech.owned.empty());

    TechID valid = globalTechPool.front().id;
    double expected_stability = fx.kingdoms[0].politics.stability;
    for (const Effect& eff : globalTechPool.front().effects) {
        if (eff.stat == EffectStat::STABILITY) expected_stability += eff.value;
    }
    CommandResult first = cmd.research(0, valid);
    CHECK(first.success());
    CHECK_EQ(fx.kingdoms[0].tech.owned.size(), static_cast<size_t>(1));
    CHECK(std::abs(fx.kingdoms[0].politics.stability - expected_stability) < 1e-12);

    CommandResult duplicate = cmd.research(0, valid);
    CHECK(duplicate.status == CommandStatus::Rejected);
    CHECK_EQ(fx.kingdoms[0].tech.owned.size(), static_cast<size_t>(1));
}

TEST_CASE(command_research_refreshes_cached_effects) {
    init_data_registry();
    CommandFixture fx(1);
    GameCommandAdapter cmd(fx.ctx, fx.kingdoms);
    Kingdom& k = fx.kingdoms[0];
    k.civilization.effect_mod = 1.5;
    k.update_cached_effects(fx.ctx);
    CHECK(std::abs(k.mods.tax_mod - 1.5) < 1e-12);

    CommandResult r = cmd.research(0, TechID::PRIMITIVE_COUNTING);
    CHECK(r.success());
    CHECK(k.has_flag("counting"));
    CHECK(std::abs(k.mods.tax_mod - 1.53) < 1e-12);
}

TEST_CASE(command_research_advances_government) {
    init_data_registry();
    CommandFixture fx(1);
    GameCommandAdapter cmd(fx.ctx, fx.kingdoms);
    Kingdom& k = fx.kingdoms[0];
    CHECK(k.politics.gov_type == GovernmentType::TRIBAL);
    k.tech.owned.push_back(TechID::CAVALRY_TAMING);
    k.tech.owned.push_back(TechID::CUSTOMARY_LAW);
    k.economy.gold = 500.0;
    k.politics.stability = 80.0;

    CommandResult r = cmd.research(0, TechID::FEUDALISM);
    CHECK(r.success());
    CHECK(k.politics.gov_type == GovernmentType::FEUDAL);
    CHECK(std::abs(k.economy.gold) < 1e-12);
}

TEST_CASE(command_declare_war_and_make_peace) {
    CommandFixture fx(2);
    GameCommandAdapter cmd(fx.ctx, fx.kingdoms);

    CommandResult self = cmd.declare_war(0, 0, 12);
    CHECK(self.status == CommandStatus::InvalidArgument);

    CommandResult war = cmd.declare_war(0, 1, 12);
    CHECK(war.success());
    CHECK_EQ(fx.ctx.warMatrix[0][1], 1);
    CHECK_EQ(fx.ctx.warMatrix[1][0], 1);
    CHECK_EQ(fx.ctx.warStateMatrix[0][1].start_turn, 12);
    CHECK_EQ(fx.ctx.warStateMatrix[1][0].start_turn, 12);
    CHECK_EQ(fx.kingdoms[0].war.total_wars, 1);

    CommandResult again = cmd.declare_war(0, 1, 12);
    CHECK(again.status == CommandStatus::Rejected);

    CommandResult peace = cmd.make_peace(0, 1, 20);
    CHECK(peace.success());
    CHECK_EQ(fx.ctx.warMatrix[0][1], 0);
    CHECK_EQ(fx.ctx.warMatrix[1][0], 0);
    CHECK_EQ(fx.ctx.warStateMatrix[0][1].start_turn, -1);

    CommandResult peace_again = cmd.make_peace(0, 1, 20);
    CHECK(peace_again.status == CommandStatus::Rejected);
}

TEST_CASE(command_establish_trade_route_validates) {
    CommandFixture fx(2);
    GameCommandAdapter cmd(fx.ctx, fx.kingdoms);
    fx.kingdoms[0].economy.gold = 40.0;
    fx.kingdoms[1].economy.gold = 40.0;

    Settlement farm(1, 1, 10, true, "Farm", 1.0, 1.0);
    Settlement mine(8, 8, 10, false, "Mine", 0.3, 0.4);
    found_settlement(fx.ctx, farm, 0, 0);
    found_settlement(fx.ctx, mine, 1, 0);
    fx.ctx.trade.records[farm.id].production.food = 5.0;
    fx.ctx.trade.records[mine.id].production.metal = 5.0;

    CommandResult unknown = cmd.establish_trade_route(99, mine.id, 4);
    CHECK(unknown.status == CommandStatus::InvalidArgument);
    CHECK(fx.ctx.trade.routes.empty());

    CommandResult self = cmd.establish_trade_route(farm.id, farm.id, 4);
    CHECK(self.status == CommandStatus::InvalidArgument);

    CommandResult ok = cmd.establish_trade_route(farm.id, mine.id, 4);
    CHECK(ok.success());
    CHECK_EQ(fx.ctx.trade.routes.size(), static_cast<size_t>(1));
    CHECK(fx.ctx.trade.routes[0].status == RouteStatus::Active);
    CHECK_EQ(fx.kingdoms[0].economy.gold, 40.0);
    CHECK_EQ(fx.kingdoms[1].economy.gold, 40.0);

    CommandResult dup = cmd.establish_trade_route(mine.id, farm.id, 5);
    CHECK(dup.status == CommandStatus::Rejected);
    CHECK_EQ(fx.ctx.trade.routes.size(), static_cast<size_t>(1));

    Settlement other(3, 3, 10, false, "Other", 0.3, 0.4);
    found_settlement(fx.ctx, other, 1, 0);
    fx.ctx.trade.records[other.id].production.wood = 4.0;
    fx.ctx.warMatrix[0][1] = 1;
    fx.ctx.warMatrix[1][0] = 1;
    CommandResult war = cmd.establish_trade_route(farm.id, other.id, 6);
    CHECK(war.status == CommandStatus::Rejected);
}
