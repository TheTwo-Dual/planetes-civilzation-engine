#ifndef CIVILIZATION_ACTION_SYSTEM_H
#define CIVILIZATION_ACTION_SYSTEM_H

#include <vector>

#include "ActionExecutor.h"
#include "ActionRegistry.h"
#include "UtilityEvaluator.h"

struct GameContext;
struct Kingdom;

// MA2: 动作总线总编排。Kingdom 动作与 Person 动作都通过同一套效用评分。
class ActionSystem {
public:
    ActionSystem();
    ActionSystem(ActionRegistry& registry,
                 UtilityEvaluator& evaluator,
                 ActionExecutor& executor);

    bool tick(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn,
              double threshold = 60.0);
    bool run(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn,
             double threshold = 60.0) {
        return tick(ctx, kingdoms, turn, threshold);
    }

    static bool run_action_tick(GameContext& ctx,
                                std::vector<Kingdom>& kingdoms,
                                int turn,
                                double threshold = 60.0);

    // MA4: 外部脚本干预动作最终得分；无 Hook 文件时保持原分。
    static double apply_script_interventions(GameContext& ctx,
                                             const ActionDescriptor& action,
                                             double score,
                                             const Person* person,
                                             const Kingdom* kingdom,
                                             const Settlement* settlement);
    static double apply_script_interventions(const ActionDescriptor& action,
                                             double score,
                                             const Person* person,
                                             const Kingdom* kingdom,
                                             const Settlement* settlement) {
        (void)action; (void)person; (void)kingdom; (void)settlement;
        return score;
    }

    // 每年一月：附庸向宗主上缴 20% local_treasury；宗主死亡则解除附庸关系。
    static void process_vassal_tribute(GameContext& ctx,
                                       std::vector<Kingdom>& kingdoms,
                                       int turn);
    // CR-4: 附庸维持费与复国主义检查；无法支付或驻军不足时立刻独立。
    static void process_vassal_obedience(GameContext& ctx,
                                         std::vector<Kingdom>& kingdoms,
                                         int turn);
    // CR-4: 废墟城市只有在拥有者付清 rebuild_cost 后才会恢复。
    static void process_ruined_settlements(GameContext& ctx,
                                           std::vector<Kingdom>& kingdoms,
                                           int turn);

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
