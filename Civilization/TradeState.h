#ifndef CIVILIZATION_TRADESTATE_H
#define CIVILIZATION_TRADESTATE_H

#include <string>
#include <map>
#include <vector>

#include "Types.h"

enum class TradeGood { Food, Metal, Wood };

enum class RouteStatus { Active, Interrupted, Closed };

enum class InterruptReason { None, War, Diplomacy, RoadBroken, SettlementFallen };

enum class TradeEventType { Established, Interrupted, Resumed, Closed };

namespace TradeBalance {
    constexpr int kProdRadius = 2;
    constexpr int kProdInterval = 5;
    constexpr int kMatchInterval = 5;
    constexpr double kFoodPerPlainTile = 1.0;
    constexpr double kMetalPerMineralUnit = 1.0;
    constexpr double kWoodPerForestTile = 1.0;
    constexpr double kDiplomacyThreshold = Balance::DEFAULT_DIPLOMACY;
    constexpr double kBaseValue = 0.5;
    constexpr double kValuePerUnit = 0.05;
    constexpr double kMaxProfitPerRoute = 2.0;
    constexpr double kMaxProfitPerKingdomTurn = 8.0;
    constexpr int kMaxActiveRoutesPerSettlement = 5;
    constexpr double kFoodBasePrice = 2.0;
    constexpr double kMetalBasePrice = 4.0;
    constexpr double kWoodBasePrice = 1.5;
    constexpr double kPriceScale = 0.01;
    constexpr double kPriceFloorMul = 0.2;
    constexpr double kPriceCeilMul = 5.0;
    constexpr double kPriceSmooth = 0.2;
    constexpr double kPriceMeanReversion = 0.05;
    constexpr double kFoodPriceFarmBoost = 3.0;
    constexpr double kFoodPriceWarn = 4.0;
    constexpr double kWoodPriceWarn = 4.0;
}

struct Goods {
    double food = 0.0;
    double metal = 0.0;
    double wood = 0.0;
};

struct SettlementRecord {
    int id = -1;
    int kingdom_id = -1;
    std::string name;
    Position pos;
    int founded_turn = 0;
    int last_seen_turn = 0;
    int fallen_turn = -1;
    bool is_hub = false;
    bool ruined = false;
    Goods production;
    int last_calc_turn = -1;
};

struct TradeLane {
    int id = -1;
    int from_id = -1;
    int to_id = -1;
    int from_kingdom = -1;
    int to_kingdom = -1;
    int established_turn = 0;
    int last_active_turn = 0;
    int interrupted_turn = -1;
    RouteStatus status = RouteStatus::Active;
    InterruptReason reason = InterruptReason::None;
    Goods last_flow;
    double profit_multiplier = 1.0;
};

struct TradeEvent {
    int route_id = -1;
    int turn = 0;
    TradeEventType type = TradeEventType::Established;
    InterruptReason reason = InterruptReason::None;
};

struct TradeState {
    static constexpr size_t kMaxEvents = 1000;

    int next_settlement_id = 1;
    int next_route_id = 1;
    std::map<int, SettlementRecord> records;
    std::vector<TradeLane> routes;
    std::vector<TradeEvent> events;
    double price_food = 1.0;
    double price_metal = 1.0;
    double price_wood = 1.0;
};

#endif
