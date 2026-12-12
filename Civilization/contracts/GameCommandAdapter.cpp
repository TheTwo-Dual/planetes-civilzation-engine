// ============================================================
// GameCommandAdapter.cpp - command validation and state mutation
// ============================================================
#include "contracts/GameCommandAdapter.h"

#include <algorithm>
#include <cmath>

#include "Common.h"
#include "Constants.h"
#include "DataRegistry.h"
#include "PoliticsSystem.h"
#include "PopulationSystem.h"
#include "TradeSystem.h"

Kingdom* GameCommandAdapter::find(int kingdom_id) {
    if (kingdom_id < 0 || kingdom_id >= static_cast<int>(kingdoms_.size()))
        return nullptr;
    Kingdom& k = kingdoms_[kingdom_id];
    if (!k.alive) return nullptr;
    return &k;
}

bool GameCommandAdapter::valid_pair(int a, int b) const {
    int size = static_cast<int>(kingdoms_.size());
    if (a < 0 || b < 0 || a >= size || b >= size) return false;
    if (a == b) return false;
    return ctx_.warMatrix.size() > static_cast<size_t>(std::max(a, b));
}

CommandResult GameCommandAdapter::set_tax_rate(int kingdom_id, double rate) {
    Kingdom* k = find(kingdom_id);
    if (k == nullptr) return CommandResult::unknown_kingdom();
    if (rate < Balance::TAX_MIN_RATE || rate > Balance::TAX_MAX_RATE)
        return CommandResult::invalid("tax rate out of range");
    k->politics.tax_rate = rate;
    return CommandResult::ok();
}

CommandResult GameCommandAdapter::recruit(int kingdom_id, int count, TroopType type) {
    Kingdom* k = find(kingdom_id);
    if (k == nullptr) return CommandResult::unknown_kingdom();
    if (count <= 0) return CommandResult::invalid("recruit count must be positive");

    double pop = static_cast<double>(k->total_population());
    double max_army = pop * ARMY_POP_RATIO_LIMIT + ARMY_BASE_LIMIT;
    if (k->military.army() + count > max_army)
        return CommandResult::rejected("army cap exceeded");

    double unit_cost = Balance::COST_INFANTRY;
    if (type == TroopType::CAVALRY) unit_cost = Balance::COST_CAVALRY;
    else if (type == TroopType::ARCHERS) unit_cost = Balance::COST_ARCHERS;
    double cost = static_cast<double>(count) * unit_cost;
    if (k->economy.treasury < cost)
        return CommandResult::rejected("insufficient gold");

    k->economy.treasury -= cost;
    if (type == TroopType::CAVALRY) k->military.cavalry += static_cast<double>(count);
    else if (type == TroopType::ARCHERS) k->military.archers += static_cast<double>(count);
    else k->military.infantry += static_cast<double>(count);

    if (!k->territory.settlements.empty()) {
        Settlement* city = &k->territory.settlements.front();
        for (Settlement& settlement : k->territory.settlements) {
            if (settlement.is_capital) {
                city = &settlement;
                break;
            }
        }
        city->garrison += static_cast<double>(count);
        city->population = std::max(Balance::MIN_SETTLEMENT_POP, city->population - count);
        city->update_total_workers();
        sync_military_from_garrisons(ctx_, *k);
    }

    k->politics.stability =
        std::max(MIN_STABILITY, k->politics.stability - Balance::RECRUIT_STABILITY_PENALTY);
    return CommandResult::ok();
}

CommandResult GameCommandAdapter::research(int kingdom_id, TechID tech_id) {
    Kingdom* k = find(kingdom_id);
    if (k == nullptr) return CommandResult::unknown_kingdom();

    const TechNode* node = nullptr;
    for (const TechNode& n : globalTechPool) {
        if (n.id == tech_id) { node = &n; break; }
    }
    if (node == nullptr) return CommandResult::invalid("unknown technology");

    for (TechID owned : k->tech.owned) {
        if (owned == tech_id) return CommandResult::rejected("already researched");
    }

    for (TechID pre : node->prerequisites) {
        bool has_pre = false;
        for (TechID owned : k->tech.owned) {
            if (owned == pre) { has_pre = true; break; }
        }
        if (!has_pre) return CommandResult::rejected("prerequisite not met");
    }

    for (const std::string& flag : node->required_flags) {
        if (!k->has_flag(flag)) return CommandResult::rejected("required flag missing");
    }

    for (TechID owned : k->tech.owned) {
        for (TechID conf : node->conflicts) {
            if (owned == conf) return CommandResult::rejected("conflicting technology owned");
        }
    }

    k->tech.owned.push_back(tech_id);
    apply_effects(ctx_, *k, node->effects);
    update_government(ctx_, *k, 0);
    update_religion(ctx_, *k, 0);
    k->update_cached_effects(ctx_);
    return CommandResult::ok();
}

CommandResult GameCommandAdapter::declare_war(int attacker_id, int defender_id, int turn) {
    if (find(attacker_id) == nullptr || find(defender_id) == nullptr)
        return CommandResult::unknown_kingdom();
    if (!valid_pair(attacker_id, defender_id))
        return CommandResult::invalid("invalid war pair");
    if (ctx_.warMatrix[attacker_id][defender_id] != 0)
        return CommandResult::rejected("already at war");

    ctx_.warMatrix[attacker_id][defender_id] = 1;
    ctx_.warMatrix[defender_id][attacker_id] = 1;

    WarState& forward = ctx_.warStateMatrix[attacker_id][defender_id];
    WarState& backward = ctx_.warStateMatrix[defender_id][attacker_id];
    forward.start_turn = turn;
    forward.exhaustion = 0.0;
    forward.offered_peace = false;
    forward.peace_offer_turn = -1;
    backward = forward;

    Kingdom& a = kingdoms_[attacker_id];
    Kingdom& b = kingdoms_[defender_id];
    a.war.timer = 0;
    b.war.timer = 0;
    a.war.peace_timer = 0;
    b.war.peace_timer = 0;
    a.war.total_wars++;
    b.war.total_wars++;
    return CommandResult::ok();
}

CommandResult GameCommandAdapter::make_peace(int kingdom_a, int kingdom_b, int turn) {
    if (find(kingdom_a) == nullptr || find(kingdom_b) == nullptr)
        return CommandResult::unknown_kingdom();
    if (!valid_pair(kingdom_a, kingdom_b))
        return CommandResult::invalid("invalid war pair");
    if (ctx_.warMatrix[kingdom_a][kingdom_b] == 0)
        return CommandResult::rejected("not at war");

    ctx_.warMatrix[kingdom_a][kingdom_b] = 0;
    ctx_.warMatrix[kingdom_b][kingdom_a] = 0;

    WarState& forward = ctx_.warStateMatrix[kingdom_a][kingdom_b];
    WarState& backward = ctx_.warStateMatrix[kingdom_b][kingdom_a];
    forward.start_turn = -1;
    forward.exhaustion = 0.0;
    forward.offered_peace = false;
    forward.peace_offer_turn = -1;
    backward = forward;
    return CommandResult::ok();
}

CommandResult GameCommandAdapter::establish_trade_route(int from_id, int to_id, int turn) {
    return ::establish_trade_route(ctx_, from_id, to_id, turn);
}
