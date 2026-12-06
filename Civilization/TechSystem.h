// ============================================================
// TechSystem.h - TechSystem
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_TECHSYSTEM_H
#define CIVILIZATION_TECHSYSTEM_H

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

void update_technology(GameContext& ctx, Kingdom& k, const WorldData& world, int turn);
void transfer_tech(GameContext& ctx, Kingdom& from, Kingdom& to, int turn);
void propagate_tech_globally(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

#endif // CIVILIZATION_TECHSYSTEM_H

