#ifndef CIVILIZATION_ACTION_EXECUTOR_H
#define CIVILIZATION_ACTION_EXECUTOR_H

#include <functional>
#include <string>
#include <vector>

#include "Types.h"

struct GameContext;
struct Kingdom;
struct Person;

// MA2: 动作执行器。动作会真正改变底层状态；EffectCallback 仍保留给外部脚本扩展。
class ActionExecutor {
public:
    using EffectCallback = std::function<void(const ActionDescriptor&, GameContext&,
                                               int actor_id, int target_id, int turn)>;

    ActionExecutor() = default;

    void set_effect_callback(EffectCallback callback);

    ActionResult execute(const ActionDescriptor& action,
                         Kingdom& actor,
                         Kingdom& target,
                         GameContext& ctx,
                         int turn,
                         std::vector<Kingdom>* kingdoms = nullptr) const;
    ActionResult execute(const ActionDescriptor& action,
                         Person& actor,
                         Person& target,
                         GameContext& ctx,
                         int turn,
                         std::vector<Kingdom>* kingdoms = nullptr) const;
    ActionResult execute(const ActionDescriptor& action,
                         Settlement& actor,
                         Kingdom& target,
                         GameContext& ctx,
                         int turn,
                         std::vector<Kingdom>* kingdoms = nullptr) const;
    ActionResult execute(const ActionDescriptor& action,
                         Settlement& actor,
                         Settlement& target,
                         GameContext& ctx,
                         int turn,
                         std::vector<Kingdom>* kingdoms = nullptr) const;
    ActionResult execute(const ActionDescriptor& action,
                         Person& actor,
                         Kingdom& target,
                         GameContext& ctx,
                         int turn,
                         std::vector<Kingdom>* kingdoms = nullptr) const;
    ActionResult execute(const ActionDescriptor& action,
                         Person& actor,
                         Settlement& target,
                         GameContext& ctx,
                         int turn,
                         std::vector<Kingdom>* kingdoms = nullptr) const;
    ActionResult execute(const ActionDescriptor& action,
                         Kingdom& actor,
                         Settlement& target,
                         GameContext& ctx,
                         int turn,
                         std::vector<Kingdom>* kingdoms = nullptr) const;

    // CR-3: 执行单个已解析的王国候选动作，以及 A+B 组合动作。
    ActionResult execute_kingdom_action(const ActionCandidate& candidate,
                                        Kingdom& actor,
                                        GameContext& ctx,
                                        int turn,
                                        std::vector<Kingdom>* kingdoms = nullptr) const;
    ActionResult execute_combo(const ActionCandidate& first,
                               const ActionCandidate& second,
                               Kingdom& actor,
                               GameContext& ctx,
                               int turn,
                               std::vector<Kingdom>* kingdoms = nullptr) const;

    // 按 scope 从 ctx 中查找人物；王国动作需要调用方直接传入 Kingdom 引用。
    ActionResult execute(const ActionDescriptor& action,
                         GameContext& ctx,
                         int actor_id,
                         int target_id,
                         int turn) const;

private:
    ActionResult execute_vassalize(Kingdom& actor, Kingdom& target,
                                   GameContext& ctx, int turn,
                                   std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_marry(Kingdom& actor, Kingdom& target,
                               GameContext& ctx, int turn) const;
    ActionResult execute_declare_war(Kingdom& actor, Kingdom& target,
                                     GameContext& ctx, int turn) const;
    ActionResult execute_assassinate(Person& actor, Person& target,
                                     GameContext& ctx, int turn,
                                     std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_secede(Settlement& city, Kingdom& parent,
                                GameContext& ctx, int turn,
                                std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_riot(Settlement& city, Settlement& target,
                              GameContext& ctx, int turn,
                              std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_usurp(Person& actor, Kingdom& kingdom,
                               GameContext& ctx, int turn,
                               std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_flee(Person& actor, Kingdom& target,
                              GameContext& ctx, int turn,
                              std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_commoner_riot(Person& actor, Settlement& city,
                                       GameContext& ctx, int turn,
                                       std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_petition(Person& actor, Kingdom& kingdom,
                                  GameContext& ctx, int turn) const;
    ActionResult execute_join_rebellion(Person& actor, Kingdom& target,
                                        GameContext& ctx, int turn,
                                        std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_madness_rampage(Person& actor, Person& target,
                                         GameContext& ctx, int turn,
                                         std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_madness_rampage(Person& actor, Settlement& target,
                                         GameContext& ctx, int turn,
                                         std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_martyrdom(Person& actor, Kingdom& target,
                                   GameContext& ctx, int turn,
                                   std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_desert_and_plunder(Person& actor, Kingdom& target,
                                            GameContext& ctx, int turn,
                                            std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_aid(Kingdom& actor, Settlement& city,
                             GameContext& ctx, int turn) const;
    ActionResult execute_massacre(Kingdom& actor, Settlement& city,
                                  GameContext& ctx, int turn,
                                  std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_raid(Kingdom& actor, Settlement& city,
                              GameContext& ctx, int turn,
                              std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_incite_heresy(Kingdom& actor, Settlement& city,
                                       GameContext& ctx, int turn,
                                       std::vector<Kingdom>* kingdoms) const;
    ActionResult execute_create_art(Person& actor, Settlement& city,
                                    GameContext& ctx, int turn,
                                    std::vector<Kingdom>* kingdoms) const;

    EffectCallback effect_callback_;
};

#endif  // CIVILIZATION_ACTION_EXECUTOR_H
