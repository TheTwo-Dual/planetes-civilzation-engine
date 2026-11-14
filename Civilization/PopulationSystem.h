// ============================================================
// PopulationSystem.h - PopulationSystem
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_POPULATIONSYSTEM_H
#define CIVILIZATION_POPULATIONSYSTEM_H

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

void distribute_garrison(Kingdom& k);
void grow_population(GameContext& ctx, Kingdom& k, int turn);
void remove_deserted_settlements(GameContext& ctx, Kingdom& k);
void manage_settlements(GameContext& ctx, Kingdom& k, const WorldData& world, int turn);

#endif // CIVILIZATION_POPULATIONSYSTEM_H

