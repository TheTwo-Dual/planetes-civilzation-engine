// ============================================================
// TerritorySystem.h - TerritorySystem
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_TERRITORYSYSTEM_H
#define CIVILIZATION_TERRITORYSYSTEM_H

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

void expand_territory(GameContext& ctx, Kingdom& k, const WorldData& world, int turn);
void build_new_settlement(GameContext& ctx, Kingdom& k, const WorldData& world, int turn);
void generate_ruins(GameContext& ctx, const WorldData& world, int count);
void explore_ruins(GameContext& ctx, Kingdom& k, int turn);

#endif // CIVILIZATION_TERRITORYSYSTEM_H

