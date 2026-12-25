// ============================================================
// Common.h - Common
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_COMMON_H
#define CIVILIZATION_COMMON_H

#include <array>
#include <string>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "GameContext.h"

int linear_index(int x, int y, int width);
std::pair<int, int> unlinear_index(int idx, int width);
double cosine_similarity(const std::array<double, CULTURE_DIM>& a,
                         const std::array<double, CULTURE_DIM>& b);
bool apply_one_effect(Kingdom& k, const Effect& eff);
void apply_effects(GameContext& ctx, Kingdom& k, const std::vector<Effect>& effects,
                   const std::string& target_override = "");
bool evaluate_condition(const Kingdom& k, const Condition& cond, int turn = -1,
                        const GameContext* ctx = nullptr);
std::string format_time(int turn);
std::string building_name(BuildingType type);
bool optional_feature_enabled(const char* name);
std::string executable_directory();

#endif // CIVILIZATION_COMMON_H

