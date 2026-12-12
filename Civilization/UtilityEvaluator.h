#ifndef CIVILIZATION_UTILITY_EVALUATOR_H
#define CIVILIZATION_UTILITY_EVALUATOR_H

#include <vector>

#include "Types.h"

struct GameContext;
struct Kingdom;
struct Person;

// MA1: 效用评估器。只读取现有状态，不修改任何系统。
class UtilityEvaluator {
public:
    double evaluate(const ActionDescriptor& action,
                    const Kingdom& actor,
                    const Kingdom& target,
                    const GameContext* ctx = nullptr) const;
    double evaluate(const ActionDescriptor& action,
                    const Person& actor,
                    const Person& target,
                    const GameContext* ctx = nullptr) const;

    // 便于测试与调用方按“actor, target, action”顺序调用。
    double evaluate(const Kingdom& actor,
                    const Kingdom& target,
                    const ActionDescriptor& action,
                    const GameContext* ctx = nullptr) const {
        return evaluate(action, actor, target, ctx);
    }
    double evaluate(const Person& actor,
                    const Person& target,
                    const ActionDescriptor& action,
                    const GameContext* ctx = nullptr) const {
        return evaluate(action, actor, target, ctx);
    }

    double evaluate_kingdom(const ActionDescriptor& action,
                            const Kingdom& actor,
                            const Kingdom& target,
                            const GameContext* ctx = nullptr) const {
        return evaluate(action, actor, target, ctx);
    }
    double evaluate_person(const ActionDescriptor& action,
                           const Person& actor,
                           const Person& target,
                           const GameContext* ctx = nullptr) const {
        return evaluate(action, actor, target, ctx);
    }

    static double clamp_utility(double value);
    static int shared_memory_count(const Person& a, const Person& b);
    static int shared_memory_count(const std::vector<int>& a,
                                   const std::vector<int>& b);
    static bool has_high_weight_heretic_city(const Kingdom& kingdom);

private:
    static double max_commander_aggression(const Kingdom& kingdom);
    static bool economy_collapsed(const Kingdom& kingdom);
    static bool religion_differs(const Kingdom& actor, const Kingdom& target);
};

#endif  // CIVILIZATION_UTILITY_EVALUATOR_H
