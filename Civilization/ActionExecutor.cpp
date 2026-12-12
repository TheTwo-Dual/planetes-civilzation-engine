#include "ActionExecutor.h"

#include <cstdint>
#include <map>
#include <utility>

#include "Common.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"

namespace {

std::uint64_t stable_hash(const std::string& value) {
    std::uint64_t hash = 1469598103934665603ULL;
    for (unsigned char c : value) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

EventType event_type_for(const std::string& action_id) {
    if (action_id == "declare_war") return EventType::WAR;
    if (action_id == "assassinate") return EventType::POLITICAL;
    return EventType::INTERNATIONAL;
}

std::string narrative_key_for(const std::string& action_id) {
    return "ma." + action_id;
}

void fill_common_context(ActionResult& result, const ActionDescriptor& action,
                         const std::string& actor_name,
                         const std::string& target_name, int turn) {
    result.narrative_key = narrative_key_for(action.id);
    result.context["action"] = action.id;
    result.context["actor"] = actor_name;
    result.context["target"] = target_name;
    result.context["turn"] = std::to_string(turn);
}

ActionResult push_event(GameContext& ctx, const ActionDescriptor& action,
                        const std::string& actor_name, const std::string& target_name,
                        int actor_kingdom_id, int target_kingdom_id, int turn,
                        const std::map<std::string, std::string>& extra_context,
                        bool international) {
    ActionResult result;
    fill_common_context(result, action, actor_name, target_name, turn);
    for (const auto& entry : extra_context) result.context[entry.first] = entry.second;

    const std::uint64_t seed = stable_hash(action.id + "|" + actor_name + "|" +
                                           target_name + "|" + std::to_string(turn));
    const std::string narrative = NarrativeTranslator::get_narrative_random(
        result.narrative_key, seed, result.context);
    if (narrative.empty()) return result;

    EventRecord event(turn, format_time(turn), event_type_for(action.id),
                      actor_kingdom_id, narrative, international);
    event.involved_kingdom_ids.push_back(actor_kingdom_id);
    if (target_kingdom_id >= 0 && target_kingdom_id != actor_kingdom_id) {
        event.involved_kingdom_ids.push_back(target_kingdom_id);
    }
    event.x = -1;
    event.y = -1;
    ctx.register_global_event(event);
    ctx.globalEventLog.push_back(event);
    result.executed = true;
    return result;
}

}  // namespace

void ActionExecutor::set_effect_callback(EffectCallback callback) {
    effect_callback_ = std::move(callback);
}

ActionResult ActionExecutor::execute_vassalize(const Kingdom& actor,
                                                   const Kingdom& target,
                                                   GameContext& ctx,
                                                   int turn) const {
    ActionDescriptor action;
    action.id = "vassalize";
    std::map<std::string, std::string> extra;
    extra["actor_id"] = std::to_string(actor.id);
    extra["target_id"] = std::to_string(target.id);
    extra["target_treasury"] = std::to_string(target.economy.treasury);
    extra["target_military"] = std::to_string(target.military.army());
    return push_event(ctx, action, actor.name, target.name, actor.id, target.id,
                      turn, extra, true);
}

ActionResult ActionExecutor::execute_marry(const Kingdom& actor,
                                           const Kingdom& target,
                                           GameContext& ctx,
                                           int turn) const {
    ActionDescriptor action;
    action.id = "marry";
    std::map<std::string, std::string> extra;
    extra["actor_id"] = std::to_string(actor.id);
    extra["target_id"] = std::to_string(target.id);
    extra["actor_religion"] = std::to_string(static_cast<int>(actor.politics.religion_type));
    extra["target_religion"] = std::to_string(static_cast<int>(target.politics.religion_type));
    return push_event(ctx, action, actor.name, target.name, actor.id, target.id,
                      turn, extra, true);
}

ActionResult ActionExecutor::execute_declare_war(const Kingdom& actor,
                                                 const Kingdom& target,
                                                 GameContext& ctx,
                                                 int turn) const {
    ActionDescriptor action;
    action.id = "declare_war";
    std::map<std::string, std::string> extra;
    extra["actor_id"] = std::to_string(actor.id);
    extra["target_id"] = std::to_string(target.id);
    extra["actor_military"] = std::to_string(actor.military.army());
    extra["target_military"] = std::to_string(target.military.army());
    return push_event(ctx, action, actor.name, target.name, actor.id, target.id,
                      turn, extra, true);
}

ActionResult ActionExecutor::execute_assassinate(const Person& actor,
                                                 const Person& target,
                                                 GameContext& ctx,
                                                 int turn) const {
    ActionDescriptor action;
    action.id = "assassinate";
    std::map<std::string, std::string> extra;
    extra["actor_id"] = std::to_string(actor.id);
    extra["target_id"] = std::to_string(target.id);
    extra["actor_kingdom_id"] = std::to_string(actor.kingdom_id);
    extra["target_kingdom_id"] = std::to_string(target.kingdom_id);
    return push_event(ctx, action, actor.name, target.name, actor.kingdom_id,
                      target.kingdom_id, turn, extra, false);
}

ActionResult ActionExecutor::execute(const ActionDescriptor& action,
                                     const Kingdom& actor,
                                     const Kingdom& target,
                                     GameContext& ctx,
                                     int turn) const {
    ActionResult result;
    if (action.id == "vassalize") result = execute_vassalize(actor, target, ctx, turn);
    else if (action.id == "marry") result = execute_marry(actor, target, ctx, turn);
    else if (action.id == "declare_war") result = execute_declare_war(actor, target, ctx, turn);
    else {
        std::map<std::string, std::string> extra;
        extra["actor_id"] = std::to_string(actor.id);
        extra["target_id"] = std::to_string(target.id);
        result = push_event(ctx, action, actor.name, target.name, actor.id,
                            target.id, turn, extra, true);
    }
    if (result.executed && effect_callback_) {
        effect_callback_(action, ctx, actor.id, target.id, turn);
    }
    return result;
}

ActionResult ActionExecutor::execute(const ActionDescriptor& action,
                                     const Person& actor,
                                     const Person& target,
                                     GameContext& ctx,
                                     int turn) const {
    ActionResult result;
    if (action.id == "assassinate") {
        result = execute_assassinate(actor, target, ctx, turn);
    } else {
        std::map<std::string, std::string> extra;
        extra["actor_id"] = std::to_string(actor.id);
        extra["target_id"] = std::to_string(target.id);
        result = push_event(ctx, action, actor.name, target.name, actor.kingdom_id,
                            target.kingdom_id, turn, extra, false);
    }
    if (result.executed && effect_callback_) {
        effect_callback_(action, ctx, actor.id, target.id, turn);
    }
    return result;
}

ActionResult ActionExecutor::execute(const ActionDescriptor& action,
                                     GameContext& ctx,
                                     int actor_id,
                                     int target_id,
                                     int turn) const {
    if (action.actor_scope == ActionScope::PERSON) {
        const Person* actor = ctx.find_person(actor_id);
        const Person* target = ctx.find_person(target_id);
        if (actor == nullptr || target == nullptr) return ActionResult{};
        return execute(action, *actor, *target, ctx, turn);
    }
    return ActionResult{};
}
