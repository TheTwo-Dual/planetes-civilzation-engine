#include "ActionCompositor.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace {

bool candidate_better(const ActionCandidate& a, const ActionCandidate& b) {
    if (a.utility > b.utility + 1e-9) return true;
    if (std::abs(a.utility - b.utility) <= 1e-9) {
        if (a.action.id != b.action.id) return a.action.id < b.action.id;
        return a.target_id < b.target_id;
    }
    return false;
}

}  // namespace

ActionPlan ActionCompositor::select(std::vector<ActionCandidate> candidates,
                                    double secondary_threshold) {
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
