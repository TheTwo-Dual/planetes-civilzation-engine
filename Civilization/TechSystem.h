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

// OS4: 全国存活学者的科研产出；受围城、饥荒、瘟疫、高压力、战争、财政与宗教影响。
double scholar_research_points(const GameContext& ctx, const Kingdom& k, int turn);
void update_technology(GameContext& ctx, Kingdom& k, const WorldData& world, int turn);
void transfer_tech(GameContext& ctx, Kingdom& from, Kingdom& to, int turn);
void propagate_tech_globally(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

#endif // CIVILIZATION_TECHSYSTEM_H

