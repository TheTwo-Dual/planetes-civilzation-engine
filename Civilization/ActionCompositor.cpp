#include "ActionCompositor.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <string>
#include <utility>

#include "ActionCombo.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PropertyResolver.h"
#include "ScriptExpression.h"

namespace {

bool candidate_better(const ActionCandidate& a, const ActionCandidate& b) {
    if (a.utility > b.utility + 1e-9) return true;
    if (std::abs(a.utility - b.utility) <= 1e-9) {
        if (a.action.id != b.action.id) return a.action.id < b.action.id;
        return a.target_id < b.target_id;
    }
    return false;
}

bool find_candidate(const std::vector<ActionCandidate>& group,
                    const std::string& action_id, ActionCandidate& result) {
    for (const ActionCandidate& candidate : group) {
        if (candidate.action.id == action_id) {
            result = candidate;
            return true;
        }
    }
    return false;
}

bool parse_treaty_type(const std::string& text, TreatyType& type) {
    std::string lower = text;
    for (char& c : lower) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (lower == "peace") { type = TreatyType::PEACE; return true; }
    if (lower == "alliance") { type = TreatyType::ALLIANCE; return true; }
    if (lower == "trade") { type = TreatyType::TRADE; return true; }
    if (lower == "non_aggression" || lower == "non-aggression") {
        type = TreatyType::NON_AGGRESSION;
        return true;
    }
    return false;
}

bool conditions_hold(const ActionComboRule& rule, const GameContext* context,
                     const Kingdom* actor) {
    if (rule.conditions.empty()) return true;
    if (context == nullptr || actor == nullptr) return false;
    PropertyResolver resolver;
    resolver.set_context(const_cast<GameContext*>(context));
    resolver.set_treaty_query([context](const Kingdom* kingdom,
                                        const std::string& type) {
        if (kingdom == nullptr) return false;
        TreatyType wanted = TreatyType::PEACE;
        if (!parse_treaty_type(type, wanted)) return false;
        for (const Treaty& treaty : context->active_treaties) {
            if (treaty.type != wanted || treaty.breaker_id >= 0) continue;
            if (treaty.party_a == kingdom->id || treaty.party_b == kingdom->id) {
                return true;
            }
        }
        return false;
    });
    for (const std::string& condition : rule.conditions) {
        bool ok = false;
        try {
            if (!ScriptExpression::evaluate_condition(condition, resolver, nullptr,
                                                      actor, nullptr, &ok) ||
                !ok) {
                return false;
            }
        } catch (...) {
            return false;
        }
    }
    return true;
}

}  // namespace

ActionPlan ActionCompositor::select(std::vector<ActionCandidate> candidates,
                                    double secondary_threshold) {
    return select(std::move(candidates), secondary_threshold,
                  &ActionComboRegistry::instance(), nullptr, nullptr);
}

ActionPlan ActionCompositor::select(std::vector<ActionCandidate> candidates,
                                    double secondary_threshold,
                                    ActionComboRegistry& combos,
                                    const GameContext& context,
                                    const Kingdom& actor) {
    return select(std::move(candidates), secondary_threshold, &combos, &context,
                  &actor);
}

ActionPlan ActionCompositor::select(std::vector<ActionCandidate> candidates,
                                    double secondary_threshold,
                                    const GameContext* context,
                                    const Kingdom* actor) {
    return select(std::move(candidates), secondary_threshold,
                  &ActionComboRegistry::instance(), context, actor);
}

ActionPlan ActionCompositor::select(std::vector<ActionCandidate> candidates,
                                    double secondary_threshold,
                                    const GameContext& context,
                                    const Kingdom& actor) {
    return select(std::move(candidates), secondary_threshold,
                  &ActionComboRegistry::instance(), &context, &actor);
}

ActionPlan ActionCompositor::select(std::vector<ActionCandidate> candidates,
                                    double secondary_threshold,
                                    ActionComboRegistry* combos,
                                    const GameContext* context,
                                    const Kingdom* actor) {
    ActionPlan plan;
    candidates.erase(
        std::remove_if(candidates.begin(), candidates.end(),
                       [](const ActionCandidate& candidate) {
                           return candidate.action.id.empty();
                       }),
        candidates.end());
    if (candidates.empty()) return plan;

    std::map<int, std::vector<ActionCandidate>> groups;
    for (const ActionCandidate& candidate : candidates) {
        groups[candidate.target_group_id].push_back(candidate);
    }

    if (combos != nullptr) {
        for (auto& entry : groups) {
            std::sort(entry.second.begin(), entry.second.end(), candidate_better);
        }
        for (const ActionComboRule& rule : combos->rules()) {
            if (rule.mode != "sequential") continue;
            for (auto& entry : groups) {
                ActionCandidate first;
                ActionCandidate second;
                if (!find_candidate(entry.second, rule.action_a, first)) continue;
                if (!find_candidate(entry.second, rule.action_b, second)) continue;
                if (!conditions_hold(rule, context, actor)) continue;
                plan.primary = first;
                plan.secondary = second;
                plan.has_secondary = true;
                plan.external_combo = true;
                plan.combo_id = rule.id;
                plan.combo_narrative_key = rule.narrative_key;
                plan.allow_war_combo = rule.allow_war_combo;
                return plan;
            }
        }
    }

    bool have_plan = false;
    for (auto& entry : groups) {
        std::vector<ActionCandidate>& group = entry.second;
        std::sort(group.begin(), group.end(), candidate_better);
        ActionPlan group_plan;
        group_plan.primary = group.front();
        for (size_t i = 1; i < group.size(); ++i) {
            if (group[i].action.id == group_plan.primary.action.id) continue;
            if (group[i].utility <= secondary_threshold + 1e-9) continue;
            group_plan.secondary = group[i];
            group_plan.has_secondary = true;
            break;
        }
        if (!have_plan || candidate_better(group_plan.primary, plan.primary)) {
            plan = group_plan;
            have_plan = true;
        }
    }
    return plan;
}
