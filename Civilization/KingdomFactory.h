// ============================================================
// KingdomFactory.h - KingdomFactory
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_KINGDOMFACTORY_H
#define CIVILIZATION_KINGDOMFACTORY_H

#include <array>
#include <string>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

std::string generate_settlement_name(GameContext& ctx, bool is_capital);
std::string generate_noble_name(GameContext& ctx);
std::string generate_king_name(GameContext& ctx);
std::string generate_commoner_name(GameContext& ctx);
std::string generate_commander_name(GameContext& ctx, bool commoner = false);
std::array<double, CULTURE_DIM> generate_initial_culture(GameContext& ctx);
std::array<double, 5> generate_personality(GameContext& ctx);
void generate_new_king(GameContext& ctx, Kingdom& k, const std::array<double, 5>& old_personality,
                       bool is_initial);
void add_initial_commander(GameContext& ctx, Kingdom& k);
int active_kingdom_count(const std::vector<Kingdom>& kingdoms);
int create_kingdom(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world,
                   int capital_x, int capital_y, int turn);
// FR-3D: 从现有城市与现有人物建立叛军政权；不生成临时首都/国王，不消耗 RNG。
int create_kingdom_from_rebellion(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                                  const WorldData& world, Kingdom& original,
                                  int rebel_city_id, int rebel_leader_id, int turn);
void initialize_first_kingdom(GameContext& ctx, const WorldData& world, std::vector<Kingdom>& kingdoms);
void check_for_new_kingdoms(GameContext& ctx, int turn, const WorldData& world,
                            std::vector<Kingdom>& kingdoms);

#endif // CIVILIZATION_KINGDOMFACTORY_H

