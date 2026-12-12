#include "ActionSystem.h"

#include <cmath>
#include <string>

#include "GameContext.h"
#include "Kingdom.h"

namespace {

struct BestAction {
    const ActionDescriptor* action = nullptr;
    int target_id = -1;
    double utility = 0.0;
};

bool better(const BestAction& candidate, const BestAction& current) {
    if (current.action == nullptr) return true;
    if (candidate.utility > current.utility + 1e-9) return true;
    if (std::abs(candidate.utility - current.utility) <= 1e-9) {
        if (candidate.action->id != current.action->id) {
            return candidate.action->id < current.action->id;
        }
        return candidate.target_id < current.target_id;
    }
    return false;
}

}  // namespace

ActionSystem::ActionSystem()
    : owned_registry_(),
      owned_evaluator_(),
      owned_executor_(),
      registry_(&owned_registry_),
      evaluator_(&owned_evaluator_),
      executor_(&owned_executor_) {}

ActionSystem::ActionSystem(ActionRegistry& registry,
                           UtilityEvaluator& evaluator,
                           ActionExecutor& executor)
    : owned_registry_(),
      owned_evaluator_(),
      owned_executor_(),
      registry_(&registry),
      evaluator_(&evaluator),
      executor_(&executor) {}

bool ActionSystem::tick(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn,
                        double threshold) {
    bool executed_any = false;
    const std::vector<ActionDescriptor> kingdom_actions =
        registry_->get_actions(ActionScope::KINGDOM);

    for (Kingdom& actor : kingdoms) {
        if (!actor.alive) continue;
        BestAction best;
        for (const ActionDescriptor& action : kingdom_actions) {
            if (action.target_scope != ActionTargetScope::KINGDOM) continue;
            for (const Kingdom& target : kingdoms) {
                if (!target.alive || target.id == actor.id) continue;
                const double utility = evaluator_->evaluate(action, actor, target, &ctx);
                BestAction candidate;
                candidate.action = &action;
                candidate.target_id = target.id;
                candidate.utility = utility;
                if (better(candidate, best)) best = candidate;
            }
        }
        if (best.action == nullptr || best.utility < threshold) continue;

        Kingdom* target = nullptr;
        for (Kingdom& candidate : kingdoms) {
            if (candidate.alive && candidate.id == best.target_id) {
                target = &candidate;
                break;
            }
        }
        if (target == nullptr) continue;
        const ActionResult result =
            executor_->execute(*best.action, actor, *target, ctx, turn);
        if (result.executed) executed_any = true;
    }
    return executed_any;
}

bool ActionSystem::run_action_tick(GameContext& ctx,
                                   std::vector<Kingdom>& kingdoms,
                                   int turn,
                                   double threshold) {
    ActionSystem system;
    return system.tick(ctx, kingdoms, turn, threshold);
}
