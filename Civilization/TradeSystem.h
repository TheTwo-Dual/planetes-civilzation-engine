#ifndef CIVILIZATION_TRADESYSTEM_H
#define CIVILIZATION_TRADESYSTEM_H

#include <iosfwd>
#include <vector>

#include "GameContext.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "TradeState.h"
#include "contracts/IGameCommand.h"

int allocate_settlement_id(GameContext& ctx);
void register_settlement(GameContext& ctx, const Settlement& s, int kingdom_id, int turn);
void found_settlement(GameContext& ctx, Settlement& s, int kingdom_id, int turn);
void record_trade_event(TradeState& trade, int route_id, int turn,
                        TradeEventType type, InterruptReason reason);
void reconcile_settlements(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn);
void update_trade(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                  const WorldData& world, int turn);
void update_market_prices(GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                          int turn = 0);
Goods compute_settlement_production(const SettlementRecord& rec,
                                    const WorldData& world,
                                    const GameContext& ctx);
bool goods_are_complementary(const Goods& a, const Goods& b);
const TradeLane* find_trade_route(const TradeState& trade, int a, int b);
CommandResult establish_trade_route(GameContext& ctx, int from_id, int to_id, int turn);

Settlement* find_settlement_by_id(Kingdom& k, int id);
const Settlement* find_settlement_by_id(const Kingdom& k, int id);

void write_trade_snapshot(std::ostream& out, const TradeState& trade);
void write_trade_file(const GameContext& ctx, const std::string& dir);

#endif
