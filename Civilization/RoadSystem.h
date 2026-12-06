// ============================================================
// RoadSystem.h - RoadSystem
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_ROADSYSTEM_H
#define CIVILIZATION_ROADSYSTEM_H

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

double heuristic(int x1, int y1, int x2, int y2);
bool astar_find_path(GameContext& ctx, int start_x, int start_y, int goal_x, int goal_y,
                     const WorldData& world, std::vector<Position>& path);
void build_roads(GameContext& ctx, Kingdom& k, const WorldData& world, int turn);
void maintain_roads(GameContext& ctx, Kingdom& k, int turn);
bool is_settlement_connected_to_capital(GameContext& ctx, const Kingdom& k, const Settlement& s);
double get_nearest_supply_station_distance(const Kingdom& k, int x, int y);
bool build_supply_station(GameContext& ctx, Kingdom& k, const WorldData& world, int x, int y, int turn);
void destroy_supply_station_if_occupied(GameContext& ctx, Kingdom& k, const WorldData& world,
                                        int x, int y, int turn);
void maintain_supply_stations(GameContext& ctx, Kingdom& k, int turn);
void ai_build_supply_stations(GameContext& ctx, Kingdom& k, const WorldData& world, int turn);

#endif // CIVILIZATION_ROADSYSTEM_H

