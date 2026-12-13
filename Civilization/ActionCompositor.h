#ifndef CIVILIZATION_ACTION_COMPOSITOR_H
#define CIVILIZATION_ACTION_COMPOSITOR_H

#include <vector>

#include "Types.h"

// CR-3: 按 target_group_id 分组，每组选出 Top 1，再选出不同动作 id 的 Top 2。
// 第二名必须严格高于阈值才会进入组合；组间取 Top 1 最高的计划。
class ActionCompositor {
public:
    static ActionPlan select(std::vector<ActionCandidate> candidates,
                             double secondary_threshold = 40.0);
};

#endif  // CIVILIZATION_ACTION_COMPOSITOR_H
