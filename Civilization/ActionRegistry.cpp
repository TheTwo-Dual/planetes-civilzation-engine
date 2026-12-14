#include "ActionRegistry.h"

namespace {

const ActionDescriptor* find_in(const std::vector<ActionDescriptor>& actions,
                                const std::string& id) {
    for (const ActionDescriptor& action : actions) {
        if (action.id == id) return &action;
    }
    return nullptr;
}

}  // namespace

ActionRegistry::ActionRegistry() {
    register_default_actions();
}

void ActionRegistry::register_default_actions() {
    register_action("vassalize", ActionScope::KINGDOM, ActionTargetScope::KINGDOM, 30.0);
    register_action("marry", ActionScope::KINGDOM, ActionTargetScope::KINGDOM, 75.0);
    register_action("declare_war", ActionScope::KINGDOM, ActionTargetScope::KINGDOM, 5.0);
    // CR-3: 宏动作拆解为原子动作，组合由 ActionCompositor 生成。
    register_action("massacre", ActionScope::KINGDOM, ActionTargetScope::SETTLEMENT, 20.0);
    register_action("raid", ActionScope::KINGDOM, ActionTargetScope::SETTLEMENT, 35.0);
    register_action("incite_heresy", ActionScope::KINGDOM, ActionTargetScope::SETTLEMENT, 0.0);
    register_action("aid", ActionScope::KINGDOM, ActionTargetScope::SETTLEMENT, 30.0);
    register_action("secede", ActionScope::SETTLEMENT, ActionTargetScope::KINGDOM, 0.0);
    register_action("riot", ActionScope::SETTLEMENT, ActionTargetScope::SETTLEMENT, 0.0);
    register_action("assassinate", ActionScope::PERSON, ActionTargetScope::PERSON, 20.0);
    register_action("usurp", ActionScope::PERSON, ActionTargetScope::KINGDOM, 0.0);
    register_action("flee", ActionScope::PERSON, ActionTargetScope::KINGDOM, 0.0);
    // CR-1: 平民代表动作。与 SETTLEMENT 层的 riot 同名但 actor_scope 不同。
    register_action("riot", ActionScope::PERSON, ActionTargetScope::SETTLEMENT, 0.0);
    register_action("petition", ActionScope::PERSON, ActionTargetScope::KINGDOM, 0.0);
    register_action("join_rebellion", ActionScope::PERSON, ActionTargetScope::KINGDOM, 0.0);
    // CR-2: 非理性动作。madness_rampage 同时面向人物与城市。
    register_action("madness_rampage", ActionScope::PERSON,
                    ActionTargetScope::PERSON_OR_SETTLEMENT, 0.0);
    register_action("martyrdom", ActionScope::PERSON, ActionTargetScope::KINGDOM, 0.0);
    register_action("desert_and_plunder", ActionScope::PERSON, ActionTargetScope::KINGDOM, 0.0);
    // CR-6: 创作艺术。人物对所在城市创作实体文化产物。
    register_action("create_art", ActionScope::PERSON, ActionTargetScope::SETTLEMENT, 10.0);
}

bool ActionRegistry::register_action(const ActionDescriptor& descriptor) {
    if (descriptor.id.empty()) return false;
    for (ActionDescriptor& existing : actions_) {
        if (existing.id == descriptor.id &&
            existing.actor_scope == descriptor.actor_scope &&
            existing.target_scope == descriptor.target_scope) {
            existing = descriptor;
            return true;
        }
    }
    actions_.push_back(descriptor);
    return true;
}

bool ActionRegistry::register_action(const std::string& id,
                                     ActionScope actor_scope,
                                     ActionTargetScope target_scope,
                                     double base_utility) {
    ActionDescriptor descriptor;
    descriptor.id = id;
    descriptor.actor_scope = actor_scope;
    descriptor.target_scope = target_scope;
    descriptor.base_utility = base_utility;
    return register_action(descriptor);
}

const ActionDescriptor* ActionRegistry::find_action(const std::string& id) const {
    return find_in(actions_, id);
}

const ActionDescriptor* ActionRegistry::find_action(
    const std::string& id, ActionScope actor_scope) const {
    for (const ActionDescriptor& action : actions_) {
        if (action.id == id && action.actor_scope == actor_scope) return &action;
    }
    return nullptr;
}

const ActionDescriptor* ActionRegistry::find_action(
    const std::string& id, ActionScope actor_scope,
    ActionTargetScope target_scope) const {
    for (const ActionDescriptor& action : actions_) {
        if (action.id != id || action.actor_scope != actor_scope) continue;
        if (action.target_scope == target_scope) return &action;
        if (action.target_scope == ActionTargetScope::PERSON_OR_SETTLEMENT &&
            (target_scope == ActionTargetScope::PERSON ||
             target_scope == ActionTargetScope::SETTLEMENT)) {
            return &action;
        }
    }
    return nullptr;
}

std::vector<ActionDescriptor> ActionRegistry::get_actions(ActionScope actor_scope) const {
    std::vector<ActionDescriptor> result;
    for (const ActionDescriptor& action : actions_) {
        if (action.actor_scope == actor_scope) result.push_back(action);
    }
    return result;
}

std::vector<ActionDescriptor> ActionRegistry::all_actions() const {
    return actions_;
}
