#ifndef CIVILIZATION_ACTION_SYSTEM_H
#define CIVILIZATION_ACTION_SYSTEM_H

#include <vector>

#include "ActionExecutor.h"
#include "ActionRegistry.h"
#include "UtilityEvaluator.h"

struct GameContext;
struct Kingdom;

// MA1: 动作总线总编排。它只做“枚举 -> 打分 -> 选最高 -> 执行”，
// 不直接修改 DiplomacySystem / WarSystem 的既有决策路径。
class ActionSystem {
public:
    ActionSystem();
    ActionSystem(ActionRegistry& registry,
                 UtilityEvaluator& evaluator,
                 ActionExecutor& executor);

    // 返回本回合是否至少执行了一个动作。threshold 默认 50。
    bool tick(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn,
              double threshold = 50.0);
    bool run(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn,
             double threshold = 50.0) {
        return tick(ctx, kingdoms, turn, threshold);
    }

    // 使用默认注册表、评估器与执行器跑一回合。
    static bool run_action_tick(GameContext& ctx,
                                std::vector<Kingdom>& kingdoms,
                                int turn,
                                double threshold = 50.0);

    ActionRegistry& registry() { return *registry_; }
    const ActionRegistry& registry() const { return *registry_; }
    UtilityEvaluator& evaluator() { return *evaluator_; }
    const UtilityEvaluator& evaluator() const { return *evaluator_; }
    ActionExecutor& executor() { return *executor_; }
    const ActionExecutor& executor() const { return *executor_; }

private:
    ActionRegistry owned_registry_;
    UtilityEvaluator owned_evaluator_;
    ActionExecutor owned_executor_;
    ActionRegistry* registry_;
    UtilityEvaluator* evaluator_;
    ActionExecutor* executor_;
};

#endif  // CIVILIZATION_ACTION_SYSTEM_H
