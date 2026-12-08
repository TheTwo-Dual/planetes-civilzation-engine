// ============================================================
// PersonDecisionSystem.h - 人物需求效用与行为选择
//
// 每个人物根据自己的需求满足度、偏好和关系网计算：
//   - 继续效忠（LOYAL）
//   - 发动叛乱（REBEL）
//   - 叛逃敌国（DEFECT）
// 行为选择只读状态，不消耗 RNG。
// ============================================================
#ifndef CIVILIZATION_PERSONDECISIONSYSTEM_H
#define CIVILIZATION_PERSONDECISIONSYSTEM_H

#include <string>
#include <vector>

#include "Types.h"

struct Kingdom;

namespace PersonDecision {

constexpr double kActionThreshold = 0.75;
constexpr double kThetaMeta = 1.0;

enum class Action { LOYAL, REBEL, DEFECT };

struct Evaluation {
    double loyal = 0.0;
    double rebellion = 0.0;
    double defect = 0.0;
    int defect_target = -1;
    Action best = Action::LOYAL;
};

double need_value(const std::unordered_map<NeedType, double>& values,
                  NeedType type, double fallback);

double preference_value(const Person& person, NeedType type);

const char* need_name(NeedType type);

double utility_loyal(const Person& person, const Kingdom& kingdom);

double utility_rebellion(const Person& person, const Kingdom& kingdom);

int best_defect_target(const Person& person, const Kingdom& current,
                       const std::vector<Kingdom>& kingdoms);

double utility_defect(const Person& person, const Kingdom& current,
                      const Kingdom& target);

Evaluation evaluate(const Person& person, const Kingdom& current,
                    const std::vector<Kingdom>& kingdoms);

std::string rebellion_reason(const Person& person);

// 把人物缺钱/缺权的微状态翻译成可用于 history.bin 与 life_events 的叙事。
std::string rebellion_narrative(const Person& person);

std::string defect_reason(const Person& person, const Kingdom& target);

}  // namespace PersonDecision

#endif  // CIVILIZATION_PERSONDECISIONSYSTEM_H
