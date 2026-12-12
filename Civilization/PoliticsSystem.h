// ============================================================
// PoliticsSystem.h - PoliticsSystem
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_POLITICSSYSTEM_H
#define CIVILIZATION_POLITICSSYSTEM_H

#include "Constants.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

void update_government(GameContext& ctx, Kingdom& k, int turn);
void update_religion(GameContext& ctx, Kingdom& k, int turn);
void update_classes(GameContext& ctx, Kingdom& k, int turn);
void update_stability(GameContext& ctx, Kingdom& k, const WorldData& world, int turn);
void update_person_satisfaction(GameContext& ctx, Kingdom& k);
void update_personality_dynamics(GameContext& ctx, Kingdom& k);
void update_cohesion(GameContext& ctx, Kingdom& k, const std::vector<Kingdom>& kingdoms);
void handle_rebellion(GameContext& ctx, Kingdom& k, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);
void process_garrison_mutiny(GameContext& ctx, Kingdom& k, int turn);
void check_revolution(GameContext& ctx, Kingdom& k, int turn, bool forced = false);
void check_king_death(GameContext& ctx, Kingdom& k, int turn);
void check_king_death(GameContext& ctx, Kingdom& k, std::vector<Kingdom>& kingdoms,
                      const WorldData& world, int turn);
void install_claimant_as_ruler(GameContext& ctx, Kingdom& k, int person_id, int turn);
void apply_king_death(GameContext& ctx, Kingdom& k, int turn);
void apply_king_death(GameContext& ctx, Kingdom& k, std::vector<Kingdom>& kingdoms,
                      const WorldData& world, int turn);
void update_civilization_level(GameContext& ctx, Kingdom& k, int turn);
void check_extinction(GameContext& ctx, Kingdom& k, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);
void apply_civilization_upgrade(GameContext& ctx, Kingdom& k, int turn);
void apply_civilization_downgrade(GameContext& ctx, Kingdom& k, int turn);

#endif // CIVILIZATION_POLITICSSYSTEM_H

