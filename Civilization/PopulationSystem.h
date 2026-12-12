// ============================================================
// PopulationSystem.h - PopulationSystem
// ============================================================
#ifndef CIVILIZATION_POPULATIONSYSTEM_H
#define CIVILIZATION_POPULATIONSYSTEM_H

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

void distribute_garrison(GameContext& ctx, Kingdom& k);
void sync_military_from_garrisons(GameContext& ctx, Kingdom& k);
void update_sanitation(Kingdom& k);
void update_literacy(GameContext& ctx, Kingdom& k);
void update_settlement_tiers(Kingdom& k);
void grow_population(GameContext& ctx, Kingdom& k, int turn);
void remove_deserted_settlements(GameContext& ctx, Kingdom& k);
void manage_settlements(GameContext& ctx, Kingdom& k, const std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);

#endif // CIVILIZATION_POPULATIONSYSTEM_H

