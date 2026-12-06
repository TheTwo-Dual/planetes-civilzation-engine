// ============================================================
// Simulation.h - Simulation
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_SIMULATION_H
#define CIVILIZATION_SIMULATION_H

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "WorldData.h"
#include "Kingdom.h"
#include "EventSystem.h"
#include "Common.h"
#include "KingdomFactory.h"
#include "EconomySystem.h"
#include "PopulationSystem.h"
#include "TerritorySystem.h"
#include "TechSystem.h"
#include "PoliticsSystem.h"
#include "WarSystem.h"
#include "DiplomacySystem.h"
#include "RoadSystem.h"
#include "CultureSystem.h"
#include "OutputSystem.h"
#include "GameContext.h"

std::vector<int> shuffle_kingdoms(GameContext& ctx, const std::vector<Kingdom>& kingdoms);
void run_simulation(GameContext& ctx, const std::string& world_file, const std::string& output_dir, int max_turns);

#endif // CIVILIZATION_SIMULATION_H

