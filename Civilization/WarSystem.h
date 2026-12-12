// ============================================================
// WarSystem.h - WarSystem
// ============================================================
#ifndef CIVILIZATION_WARSYSTEM_H
#define CIVILIZATION_WARSYSTEM_H

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

std::vector<int> get_enemy_border_tiles(GameContext& ctx, const Kingdom& attacker, const Kingdom& defender);
void process_wars(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);
void process_sieges(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);
void process_support_arrivals(GameContext& ctx, Kingdom& k, int turn);
void check_surrender(GameContext& ctx, Kingdom& a, Kingdom& b, int turn);
void apply_surrender(GameContext& ctx, Kingdom& loser, Kingdom& winner, int turn);
std::string apply_surrender_diplomatic_penalty(GameContext& ctx, Kingdom& loser, Kingdom& winner, int turn);
void ally_join_wars(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);
void check_world_war(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

#endif // CIVILIZATION_WARSYSTEM_H

