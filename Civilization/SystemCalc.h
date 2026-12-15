// ============================================================
// SystemCalc.h - 核心系统纯函数接口
// 文明模拟程序 v1.0.0.0（C++14）
// ============================================================
#ifndef CIVILIZATION_SYSTEMCALC_H
#define CIVILIZATION_SYSTEMCALC_H

#include <string>
#include <map>
#include <vector>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "TechData.h"
#include "Kingdom.h"
#include "GameContext.h"
#include "WorldData.h"

// ============================================================
// 系统间共享的纯函数接口：
//   - 不修改任何传入对象
//   - 不读取、不推进随机数（RNG 由调用方负责）
//   - 相同输入必得相同输出，便于单元测试与跨系统复用
// 把查询与决策数学从各系统的可变状态中剥离出来，降低系统间耦合。
// ============================================================
namespace SystemCalc {

// ---------- 通用查询（纯读，供多系统共享） ----------
bool at_war(const GameContext& ctx, const Kingdom& a, const Kingdom& b);
bool kingdom_at_war(const GameContext& ctx, const Kingdom& k);
bool kingdoms_share_border(const GameContext& ctx, const Kingdom& a, const Kingdom& b);

// ---------- 科技系统决策数学 ----------
double tech_research_points(const Kingdom& k, bool at_war = false);
double tech_threat(const GameContext& ctx, const Kingdom& k);
bool tech_is_expanding(const Kingdom& k, int turn);
std::map<std::string, double> tech_domain_urgency(
    const Kingdom& k, double threat, bool at_war, bool expanding, const WorldData& world);
double tech_era_factor(double tech_level, int tech_era);
double tech_candidate_score(double weight, double urgency, double era_factor);
double tech_discovery_probability(const TechNode& tech, double industriousness);
double tech_spread_probability(const Kingdom& from, double raw_diplomacy);

} // namespace SystemCalc

#endif // CIVILIZATION_SYSTEMCALC_H
