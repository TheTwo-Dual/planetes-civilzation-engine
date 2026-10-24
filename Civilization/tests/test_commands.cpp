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
    CHECK(cmd.declare_war(0, 9).status == CommandStatus::UnknownKingdom);
    CHECK(cmd.make_peace(9, 0).status == CommandStatus::UnknownKingdom);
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
    CHECK(std::abs(fx.kingdoms[0].military.army) < 1e-12);

    fx.kingdoms[0].economy.gold = 100.0;
    double stability_before = fx.kingdoms[0].politics.stability;
    CommandResult ok = cmd.recruit(0, 10);
    CHECK(ok.success());
    CHECK(std::abs(fx.kingdoms[0].economy.gold - 80.0) < 1e-12);
    CHECK(std::abs(fx.kingdoms[0].military.army - 10.0) < 1e-12);
    CHECK(std::abs(fx.kingdoms[0].politics.stability -
                   (stability_before - Balance::RECRUIT_STABILITY_PENALTY)) < 1e-12);

    CommandResult zero = cmd.recruit(0, 0);
    CHECK(zero.status == CommandStatus::InvalidArgument);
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
    CommandResult first = cmd.research(0, valid);
    CHECK(first.success());
    CHECK_EQ(fx.kingdoms[0].tech.owned.size(), static_cast<size_t>(1));

    CommandResult duplicate = cmd.research(0, valid);
    CHECK(duplicate.status == CommandStatus::Rejected);
    CHECK_EQ(fx.kingdoms[0].tech.owned.size(), static_cast<size_t>(1));
}

TEST_CASE(command_declare_war_and_make_peace) {
    CommandFixture fx(2);
    GameCommandAdapter cmd(fx.ctx, fx.kingdoms);

    CommandResult self = cmd.declare_war(0, 0);
    CHECK(self.status == CommandStatus::InvalidArgument);

    CommandResult war = cmd.declare_war(0, 1);
    CHECK(war.success());
    CHECK_EQ(fx.ctx.warMatrix[0][1], 1);
    CHECK_EQ(fx.ctx.warMatrix[1][0], 1);
    CHECK_EQ(fx.kingdoms[0].war.total_wars, 1);

    CommandResult again = cmd.declare_war(0, 1);
    CHECK(again.status == CommandStatus::Rejected);

    CommandResult peace = cmd.make_peace(0, 1);
    CHECK(peace.success());
    CHECK_EQ(fx.ctx.warMatrix[0][1], 0);
    CHECK_EQ(fx.ctx.warMatrix[1][0], 0);
    CHECK_EQ(fx.ctx.warStateMatrix[0][1].start_turn, -1);

    CommandResult peace_again = cmd.make_peace(0, 1);
    CHECK(peace_again.status == CommandStatus::Rejected);
}
