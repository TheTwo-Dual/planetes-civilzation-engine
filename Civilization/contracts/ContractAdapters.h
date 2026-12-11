// ============================================================
// ContractAdapters.h - read-only adapters implementing the query
// contracts on top of the current GameContext / Kingdom storage.
//
// Adapters are deliberately separate from the systems: a system does
// not inherit the contract, it receives one. This keeps the systems
// free of contract coupling and makes query semantics read-only.
// ============================================================
#ifndef CIVILIZATION_CONTRACTADAPTERS_H
#define CIVILIZATION_CONTRACTADAPTERS_H

#include <array>
#include <string>
#include <unordered_set>
#include <vector>

#include "contracts/IDiplomacyQuery.h"
#include "contracts/IKingdomQuery.h"
#include "contracts/ITradeQuery.h"
#include "contracts/IWarQuery.h"
#include "contracts/IWorldQuery.h"
#include "GameContext.h"
#include "Kingdom.h"

class WorldQueryAdapter : public IWorldQuery {
public:
    explicit WorldQueryAdapter(const GameContext& ctx) : ctx_(ctx) {}

    int width() const override;
    int height() const override;
    bool inside(int x, int y) const override;
    int owner_at(int x, int y) const override;
    double control_at(int x, int y) const override;
    int road_at(int x, int y) const override;
    std::array<double, CULTURE_DIM> culture_at(int x, int y) const override;

private:
    const GameContext& ctx_;
};

class KingdomQueryAdapter : public IKingdomQuery {
public:
    explicit KingdomQueryAdapter(const Kingdom& k) : k_(k) {}

    int id() const override { return k_.id; }
    const std::string& name() const override { return k_.name; }
    bool alive() const override { return k_.alive; }
    const std::unordered_set<int>& territory() const override { return k_.territory.tiles; }
    const std::vector<Settlement>& settlements() const override { return k_.territory.settlements; }
    int total_population() const override { return k_.total_population(); }
    double army() const override { return k_.military.army(); }
    double food() const override { return k_.population.food; }
    double gold() const override { return k_.economy.treasury; }
    double stability() const override { return k_.politics.stability; }
    double tech_level() const override { return k_.tech.level; }

private:
    const Kingdom& k_;
};

class WarQueryAdapter : public IWarQuery {
public:
    explicit WarQueryAdapter(const GameContext& ctx) : ctx_(ctx) {}

    bool is_at_war(int kingdom_a, int kingdom_b) const override;
    int war_count(int kingdom_id) const override;
    int kingdom_count() const override;
    const WarState& war_state(int kingdom_a, int kingdom_b) const override;

private:
    const GameContext& ctx_;
};

class DiplomacyQueryAdapter : public IDiplomacyQuery {
public:
    explicit DiplomacyQueryAdapter(const GameContext& ctx) : ctx_(ctx) {}

    double relation(int kingdom_a, int kingdom_b) const override;
    bool allied(int kingdom_a, int kingdom_b) const override;

private:
    const GameContext& ctx_;
};

class TradeQueryAdapter : public ITradeQuery {
public:
    explicit TradeQueryAdapter(const GameContext& ctx) : ctx_(ctx) {}

    int route_count() const override;
    int settlement_count() const override;
    const TradeLane* route_between(int from_id, int to_id) const override;
    const SettlementRecord* settlement(int id) const override;

private:
    const GameContext& ctx_;
};

#endif // CIVILIZATION_CONTRACTADAPTERS_H
