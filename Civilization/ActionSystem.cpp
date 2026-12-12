#include "ActionSystem.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>

#include "Common.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"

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

Kingdom* find_kingdom(std::vector<Kingdom>& kingdoms, int id) {
    for (Kingdom& kingdom : kingdoms) {
        if (kingdom.alive && kingdom.id == id) return &kingdom;
    }
    return nullptr;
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
            if (action.id == "marry" && turn - actor.last_marriage_turn < 20) continue;
            if (action.id == "vassalize" && actor.is_vassal) continue;
            for (Kingdom& target : kingdoms) {
                if (!target.alive || target.id == actor.id) continue;
                if (action.id == "vassalize" &&
                    (target.is_vassal || target.overlord_kingdom_id >= 0)) {
                    continue;
                }
                const double utility = evaluator_->evaluate(action, actor, target, &ctx);
                BestAction candidate;
                candidate.action = &action;
                candidate.target_id = target.id;
                candidate.utility = utility;
                if (better(candidate, best)) best = candidate;
            }
        }
        if (best.action == nullptr || best.utility < threshold) continue;

        Kingdom* target = find_kingdom(kingdoms, best.target_id);
        if (target == nullptr) continue;
        const ActionResult result =
            executor_->execute(*best.action, actor, *target, ctx, turn, &kingdoms);
        if (result.executed) executed_any = true;
    }

    std::set<int> eligible_agents;
    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        if (kingdom.ruler.person_id >= 0) eligible_agents.insert(kingdom.ruler.person_id);
        for (const Commander& commander : kingdom.military.commanders) {
            if (commander.active && commander.person_id >= 0) {
                eligible_agents.insert(commander.person_id);
            }
        }
    }

    const std::vector<ActionDescriptor> person_actions =
        registry_->get_actions(ActionScope::PERSON);
    for (size_t ai = 0; ai < ctx.persons.size(); ++ai) {
        Person& actor = ctx.persons[ai];
        if (!actor.is_alive || actor.is_commoner) continue;
        if (eligible_agents.find(actor.id) == eligible_agents.end()) continue;
        if (turn - actor.last_action_turn < 20) continue;
        Kingdom* actor_kingdom = find_kingdom(kingdoms, actor.kingdom_id);
        if (actor_kingdom == nullptr ||
            turn - actor_kingdom->last_person_action_turn < 10) {
            continue;
        }
        BestAction best;
        for (const ActionDescriptor& action : person_actions) {
            if (action.target_scope != ActionTargetScope::PERSON) continue;
            for (size_t ti = 0; ti < ctx.persons.size(); ++ti) {
                Person& target = ctx.persons[ti];
                if (!target.is_alive || target.id == actor.id) continue;
                if (target.kingdom_id == actor.kingdom_id) continue;
                const double utility = evaluator_->evaluate(action, actor, target, &ctx);
                BestAction candidate;
                candidate.action = &action;
                candidate.target_id = target.id;
                candidate.utility = utility;
                if (better(candidate, best)) best = candidate;
            }
        }
        if (best.action == nullptr || best.utility < threshold) continue;
        Person* target = ctx.find_person(best.target_id);
        if (target == nullptr || !target->is_alive) continue;
        actor.last_action_turn = turn;
        if (actor_kingdom != nullptr) actor_kingdom->last_person_action_turn = turn;
        const ActionResult result =
            executor_->execute(*best.action, actor, *target, ctx, turn, &kingdoms);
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

void ActionSystem::process_vassal_tribute(GameContext& ctx,
                                          std::vector<Kingdom>& kingdoms,
                                          int turn) {
    for (Kingdom& vassal : kingdoms) {
        if (!vassal.alive || !vassal.is_vassal) continue;
        Kingdom* overlord = find_kingdom(kingdoms, vassal.overlord_kingdom_id);
        if (overlord == nullptr || overlord == &vassal) {
            vassal.is_vassal = false;
            vassal.overlord_kingdom_id = -1;
            vassal.vassalized_by_event_id = -1;
            continue;
        }

        double due = 0.0;
        for (Settlement& settlement : vassal.territory.settlements) {
            const double tribute = std::max(0.0, settlement.local_treasury) * 0.2;
            settlement.local_treasury = std::max(0.0, settlement.local_treasury - tribute);
            due += tribute;
        }
        if (due <= 1e-9) continue;
        vassal.economy.treasury -= due;
        overlord->economy.treasury += due;

        std::map<std::string, std::string> args = {
            {"vassal", vassal.name},
            {"overlord", overlord->name},
            {"amount", std::to_string(static_cast<int>(due + 0.5))}
        };
        const std::string text = NarrativeTranslator::get_narrative_random(
            "ma.effect.vassal_tribute",
            static_cast<std::uint64_t>(turn * 131 + vassal.id * 17 + overlord->id),
            args);
        EventRecord event(turn, format_time(turn), EventType::ECONOMIC,
                          overlord->id, text, true);
        event.involved_kingdom_ids = {overlord->id, vassal.id};
        event.parent_event_id = vassal.vassalized_by_event_id;
        ctx.push_global_event(event);
    }
}
