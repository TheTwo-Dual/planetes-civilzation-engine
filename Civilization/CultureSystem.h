// ============================================================
// CultureSystem.h - CultureSystem
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_CULTURESYSTEM_H
#define CIVILIZATION_CULTURESYSTEM_H

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

void spread_culture(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);
void process_culture_tension(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);
void recover_control(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

#endif // CIVILIZATION_CULTURESYSTEM_H

