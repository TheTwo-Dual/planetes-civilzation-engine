#ifndef CIVILIZATION_ACTION_EXECUTOR_H
#define CIVILIZATION_ACTION_EXECUTOR_H

#include <functional>
#include <string>

#include "Types.h"

struct GameContext;
struct Kingdom;
struct Person;

// MA1: 动作执行器。第一版只负责叙事与事件记录，不修改底层状态。
// apply_effect 回调留给后续版本真正落地附庸、联姻、战争或暗杀效果。
class ActionExecutor {
public:
    using EffectCallback = std::function<void(const ActionDescriptor&, GameContext&,
                                               int actor_id, int target_id, int turn)>;

    ActionExecutor() = default;

    void set_effect_callback(EffectCallback callback);

    ActionResult execute(const ActionDescriptor& action,
                         const Kingdom& actor,
                         const Kingdom& target,
                         GameContext& ctx,
                         int turn) const;
    ActionResult execute(const ActionDescriptor& action,
                         const Person& actor,
                         const Person& target,
                         GameContext& ctx,
                         int turn) const;

    // 按 scope 从 ctx 中查找实体；actor_scope 决定 actor_id 的解释。
    ActionResult execute(const ActionDescriptor& action,
                         GameContext& ctx,
                         int actor_id,
                         int target_id,
                         int turn) const;

private:
    ActionResult execute_vassalize(const Kingdom& actor, const Kingdom& target,
                                   GameContext& ctx, int turn) const;
    ActionResult execute_marry(const Kingdom& actor, const Kingdom& target,
                               GameContext& ctx, int turn) const;
    ActionResult execute_declare_war(const Kingdom& actor, const Kingdom& target,
                                     GameContext& ctx, int turn) const;
    ActionResult execute_assassinate(const Person& actor, const Person& target,
                                     GameContext& ctx, int turn) const;

    EffectCallback effect_callback_;
};

#endif  // CIVILIZATION_ACTION_EXECUTOR_H
