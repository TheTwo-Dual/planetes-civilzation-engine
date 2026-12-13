#ifndef CIVILIZATION_ACTION_REGISTRY_H
#define CIVILIZATION_ACTION_REGISTRY_H

#include <string>
#include <vector>

#include "Types.h"

// MA1: 动作注册中心。与 PropertyResolver 一样，动作由外部模块注册；
// 第一批内置动作只描述“谁能对谁做什么”，具体效果由 ActionExecutor 负责。
class ActionRegistry {
public:
    ActionRegistry();

    // 注册或更新一个动作。空 id 返回 false；同 id + actor_scope + target_scope
    // 重复注册会覆盖描述，不同 target_scope 可共存。
    bool register_action(const ActionDescriptor& descriptor);
    bool register_action(const std::string& id,
                         ActionScope actor_scope,
                         ActionTargetScope target_scope,
                         double base_utility = 0.0);

    // 外部脚本/扩展模块的入口；默认动作可重复调用而不会产生重复项。
    void register_default_actions();

    const ActionDescriptor* find_action(const std::string& id) const;
    const ActionDescriptor* find_action(const std::string& id,
                                        ActionScope actor_scope) const;
    const ActionDescriptor* find_action(const std::string& id,
                                        ActionScope actor_scope,
                                        ActionTargetScope target_scope) const;
    std::vector<ActionDescriptor> get_actions(ActionScope actor_scope) const;
    std::vector<ActionDescriptor> all_actions() const;

private:
    std::vector<ActionDescriptor> actions_;
};

#endif  // CIVILIZATION_ACTION_REGISTRY_H
