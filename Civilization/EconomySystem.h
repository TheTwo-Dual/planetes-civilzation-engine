// ============================================================
// EconomySystem.h - EconomySystem
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_ECONOMYSYSTEM_H
#define CIVILIZATION_ECONOMYSYSTEM_H

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

void collect_resources(GameContext& ctx, Kingdom& k, WorldData& world, int turn);
void apply_resource_degradation(GameContext& ctx, Kingdom& k, WorldData& world, int turn);
void recruit_army(GameContext& ctx, Kingdom& k, int turn);
void update_cooldowns(Kingdom& k);

#endif // CIVILIZATION_ECONOMYSYSTEM_H

