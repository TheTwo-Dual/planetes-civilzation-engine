// ============================================================
// AIDecision.h - 王国 AI 效用决策模型
// 文明模拟程序 v2.0.0（C++14）
//
// 用确定性的效用函数替代“启发式 + 随机抖动”：
//   - assess() 从王国与全局状态评估六类需求（安全/温饱/财富/秩序/扩张/知识）
//   - 各效用均为纯函数：相同输入必得相同输出，便于单元测试与解释
//   - 随机性只保留在结果本就不确定的世界过程（天气/探索/战斗迷雾）中
// ============================================================
#ifndef CIVILIZATION_AIDECISION_H
#define CIVILIZATION_AIDECISION_H

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "GameContext.h"

namespace AIDecision {

// 王国处境评估：所有字段均为确定性纯函数结果
struct Assessment {
    bool   at_war = false;          // 是否处于战争
    int    war_count = 0;           // 交战方数量
    int    neighbor_count = 0;      // 陆地接壤的邻国数量
    double threat = 0.0;            // 感知威胁（0~1）
    double hostility = 0.0;         // 边境平均敌意（0~1）
    double food_per_pop = 0.0;      // 人均粮食
    double gold_per_pop = 0.0;      // 人均金币
    double army_per_pop = 0.0;      // 兵力/人口
    double stability_norm = 0.0;    // 稳定度归一化（0~1）

    double security_need = 0.0;     // 安全需求（0~1）
    double sustenance_need = 0.0;   // 温饱需求（0~1）
    double wealth_need = 0.0;       // 财富需求（0~1）
    double order_need = 0.0;        // 秩序需求（0~1）
    double expansion_need = 0.0;    // 扩张需求（0~1）
    double knowledge_need = 0.0;    // 知识需求（0~1）
};

// 评估王国处境（纯函数）
Assessment assess(const GameContext& ctx, const Kingdom& k);

// 军队动员意愿（0~1）：由安全需求与勤勉性格决定
double mobilization_ratio(const Assessment& a, const Kingdom& k);

// 补给站战略价值（0~1）：安全、扩张与兵力共同决定
double supply_station_value(const Assessment& a, const Kingdom& k);

// 宣战效用（0~1）：侵略性、军力优势、文化差异与自身处境共同决定
double war_utility(const Assessment& attacker_ai, const Kingdom& attacker,
                   const Kingdom& defender);
// U1: sum of king memory emotion against a target kingdom
double king_memory_hatred(const Kingdom& king, int target_kingdom_id);
// U1: causal narrative for a revenge-driven declaration
std::string revenge_war_narrative(const Kingdom& attacker, const Kingdom& defender);
// U2: war-hawk commander with deepest hatred toward a target
std::string faction_war_hawk_leader(const Kingdom& k, int target_kingdom_id);
// U2: causal narrative for a war instigated by a war-hawk faction
std::string faction_war_narrative(const Kingdom& attacker, const Kingdom& defender);

// 接受和平的意愿（0~1）：军力劣势、稳定度、厌战与双方性格共同决定
double peace_willingness(const Kingdom& a_k, const Kingdom& b_k, double exhaustion_avg);

} // namespace AIDecision

#endif // CIVILIZATION_AIDECISION_H
