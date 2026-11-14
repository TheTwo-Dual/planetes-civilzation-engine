// ============================================================
// ContractAdapters.cpp - implementations for the read-only query
// adapters declared in ContractAdapters.h.
//
// Bounds handling: every accessor tolerates out-of-range indices and
// returns a neutral value (empty owner, zero control, neutral
// relation) instead of reading out of bounds. Values for in-range
// indices are identical to reading the underlying storage directly.
// ============================================================
#include "contracts/ContractAdapters.h"
#include "TradeSystem.h"

// Explicit dependencies for the symbols used below: WORLD_WIDTH/WORLD_HEIGHT
// come from Constants.h, CULTURE_DIM and WarState from Types.h. Relying on
// ContractAdapters.h to pull these in transitively made the header order
// fragile, so include them directly.
#include "Constants.h"
#include "Types.h"

// ---------- WorldQueryAdapter ----------

int WorldQueryAdapter::width() const { return WORLD_WIDTH; }
int WorldQueryAdapter::height() const { return WORLD_HEIGHT; }

bool WorldQueryAdapter::inside(int x, int y) const {
    return x >= 0 && x < WORLD_WIDTH && y >= 0 && y < WORLD_HEIGHT;
}

int WorldQueryAdapter::owner_at(int x, int y) const {
    if (!inside(x, y)) return -1;
    if (y >= static_cast<int>(ctx_.ownerMap.size())) return -1;
    if (x >= static_cast<int>(ctx_.ownerMap[y].size())) return -1;
    return ctx_.ownerMap[y][x];
}

double WorldQueryAdapter::control_at(int x, int y) const {
    if (!inside(x, y)) return 0.0;
    if (y >= static_cast<int>(ctx_.controlMap.size())) return 0.0;
    if (x >= static_cast<int>(ctx_.controlMap[y].size())) return 0.0;
    return ctx_.controlMap[y][x];
}

int WorldQueryAdapter::road_at(int x, int y) const {
    if (!inside(x, y)) return 0;
    if (y >= static_cast<int>(ctx_.roadMap.size())) return 0;
    if (x >= static_cast<int>(ctx_.roadMap[y].size())) return 0;
    return ctx_.roadMap[y][x];
}

std::array<double, CULTURE_DIM> WorldQueryAdapter::culture_at(int x, int y) const {
    std::array<double, CULTURE_DIM> neutral = {{0.0, 0.0, 0.0, 0.0}};
    if (!inside(x, y)) return neutral;
    if (y >= static_cast<int>(ctx_.cultureMap.size())) return neutral;
    if (x >= static_cast<int>(ctx_.cultureMap[y].size())) return neutral;
    return ctx_.cultureMap[y][x];
}

// ---------- WarQueryAdapter ----------

bool WarQueryAdapter::is_at_war(int kingdom_a, int kingdom_b) const {
    if (kingdom_a < 0 || kingdom_b < 0) return false;
    if (static_cast<size_t>(kingdom_a) >= ctx_.warMatrix.size()) return false;
    if (static_cast<size_t>(kingdom_b) >= ctx_.warMatrix[kingdom_a].size()) return false;
    if (ctx_.warMatrix[kingdom_a][kingdom_b] != 0) return true;
    if (static_cast<size_t>(kingdom_b) >= ctx_.warMatrix.size()) return false;
    if (static_cast<size_t>(kingdom_a) >= ctx_.warMatrix[kingdom_b].size()) return false;
    return ctx_.warMatrix[kingdom_b][kingdom_a] != 0;
}

int WarQueryAdapter::war_count(int kingdom_id) const {
    if (kingdom_id < 0 || static_cast<size_t>(kingdom_id) >= ctx_.warMatrix.size()) return 0;
    int count = 0;
    const std::vector<int>& row = ctx_.warMatrix[kingdom_id];
    for (size_t i = 0; i < row.size(); ++i) {
        // Never count a stray self-entry as a war.
        if (static_cast<int>(i) == kingdom_id) continue;
        if (row[i] != 0) ++count;
    }
    return count;
}

int WarQueryAdapter::kingdom_count() const {
    return static_cast<int>(ctx_.warMatrix.size());
}

const WarState& WarQueryAdapter::war_state(int kingdom_a, int kingdom_b) const {
    static const WarState neutral;
    if (kingdom_a < 0 || kingdom_b < 0) return neutral;
    if (static_cast<size_t>(kingdom_a) >= ctx_.warStateMatrix.size()) return neutral;
    if (static_cast<size_t>(kingdom_b) >= ctx_.warStateMatrix[kingdom_a].size()) return neutral;
    return ctx_.warStateMatrix[kingdom_a][kingdom_b];
}

// ---------- DiplomacyQueryAdapter ----------

double DiplomacyQueryAdapter::relation(int kingdom_a, int kingdom_b) const {
    if (kingdom_a < 0 || kingdom_b < 0) return Balance::DEFAULT_DIPLOMACY;
    if (static_cast<size_t>(kingdom_a) >= ctx_.diplomacyMatrix.size()) return Balance::DEFAULT_DIPLOMACY;
    if (static_cast<size_t>(kingdom_b) >= ctx_.diplomacyMatrix[kingdom_a].size()) return Balance::DEFAULT_DIPLOMACY;
    return ctx_.diplomacyMatrix[kingdom_a][kingdom_b];
}

bool DiplomacyQueryAdapter::allied(int kingdom_a, int kingdom_b) const {
    if (kingdom_a < 0 || kingdom_b < 0) return false;
    if (static_cast<size_t>(kingdom_a) >= ctx_.allianceMatrix.size()) return false;
    if (static_cast<size_t>(kingdom_b) >= ctx_.allianceMatrix[kingdom_a].size()) return false;
    return ctx_.allianceMatrix[kingdom_a][kingdom_b];
}

// ---------- TradeQueryAdapter ----------

int TradeQueryAdapter::route_count() const {
    return static_cast<int>(ctx_.trade.routes.size());
}

int TradeQueryAdapter::settlement_count() const {
    return static_cast<int>(ctx_.trade.records.size());
}

const TradeRoute* TradeQueryAdapter::route_between(int from_id, int to_id) const {
    return find_trade_route(ctx_.trade, from_id, to_id);
}

const SettlementRecord* TradeQueryAdapter::settlement(int id) const {
    auto it = ctx_.trade.records.find(id);
    if (it == ctx_.trade.records.end()) return nullptr;
    return &it->second;
}
