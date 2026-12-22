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
// FR-5A2a: after a capital is lost, keep the kingdom alive by promoting its
// largest remaining settlement. If none remain, run the normal extinction path.
void ensure_capital_after_loss(GameContext& ctx, Kingdom& loser,
                               std::vector<Kingdom>* kingdoms, int turn);
// 按参战双方的政治、宗教、贸易与领土状态给出战争类型；只读，不消耗 RNG。
WarType classify_war_type(const GameContext& ctx, const Kingdom& aggressor,
                          const Kingdom& target);
const char* war_type_key(WarType type);
const char* war_type_label(WarType type);
// MA2: 真正的宣战入口。写入战争矩阵、战争状态，并生成带父事件的宣战事件。
bool declare_war(GameContext& ctx, Kingdom& aggressor, Kingdom& target, int turn,
                 int parent_event_id = -1);
// 统一宣战输出：可选地把同一王国同回合的多个宣战合并成一句。
void record_war_declaration(GameContext& ctx, int aggressor_id,
                            const std::string& aggressor_name,
                            const std::string& target_name,
                            const std::string& text, int turn);
void flush_war_declarations(GameContext& ctx, int turn);
void process_wars(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);
void process_sieges(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);
// CR-5: 每回合士气结算与溃逃判定；公开给测试。
void update_army_morale(GameContext& ctx, Kingdom& kingdom, int turn);
bool should_rout(double army_before, double losses, double morale);
bool should_last_stand(double defender_morale, double attacker_army,
                       double defender_army);
// CR-8: 冬季行军与战争进度；不消耗 RNG。
double season_march_speed(Season season);
double war_progress_step(Season season, double base_step);
void process_support_arrivals(GameContext& ctx, Kingdom& k, int turn);
void check_surrender(GameContext& ctx, Kingdom& a, Kingdom& b, int turn,
                     std::vector<Kingdom>* kingdoms = nullptr);
void apply_surrender(GameContext& ctx, Kingdom& loser, Kingdom& winner, int turn,
                     std::vector<Kingdom>* kingdoms = nullptr);
// FR-3D: 每回合推进占领期反抗，到期后把城市恢复为普通城市。
void process_occupations(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);
std::string apply_surrender_diplomatic_penalty(GameContext& ctx, Kingdom& loser, Kingdom& winner, int turn);
void ally_join_wars(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);
// Normal war-entry path used by faction common-defense rolls. It records the
// declaration event and war state exactly like an alliance join.
bool join_war_with_person(GameContext& ctx, Kingdom& ally, Kingdom& target,
                          int turn, int related_kingdom_id = -1);
void check_world_war(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

#endif // CIVILIZATION_WARSYSTEM_H

