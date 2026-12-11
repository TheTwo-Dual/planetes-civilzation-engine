#ifndef CIVILIZATION_CARAVANSYSTEM_H
#define CIVILIZATION_CARAVANSYSTEM_H

#include <string>
#include <vector>

#include "Types.h"

struct GameContext;
struct Kingdom;
struct WorldData;

namespace CaravanSystem {

constexpr int kRouteWealthThreshold = 1;
constexpr int kMaxPhysicalRoutes = 80;
constexpr int kCaravanDepartureInterval = 16;
constexpr int kCaravanSpeed = 25;
constexpr int kMaxCaravansPerRoute = 1;
constexpr int kMaxActiveCaravans = 160;

// 把 TradeState 中已建立的贸易线投影成地图上的实体商路。
void sync_trade_routes(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

// 生成、移动、结算和劫掠商队。
void update_caravans(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                     const WorldData& world, int turn);

// 对单个商队执行劫掠；返回 true 表示商队已被摧毁。
// attacker_kingdom < 0 表示劫掠者是本国叛军。
bool raid_caravan(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                  Caravan& caravan, TradeRoute& route, int attacker_kingdom,
                  const std::string& attacker_label, int turn);

Position caravan_position(const GameContext& ctx, const TradeRoute& route, int progress);
std::string route_location_name(const GameContext& ctx, const TradeRoute& route, int progress);

// 输出可被人类阅读的商路与商队档案。
void write_caravan_file(const GameContext& ctx, const std::string& dir);

}  // namespace CaravanSystem

#endif  // CIVILIZATION_CARAVANSYSTEM_H
