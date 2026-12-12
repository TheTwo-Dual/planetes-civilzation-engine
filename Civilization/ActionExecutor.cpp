#include "ActionExecutor.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <utility>

#include "Common.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "PersonSystem.h"
#include "PoliticsSystem.h"
#include "WarSystem.h"
#include "WorldData.h"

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
    std::string narrative = NarrativeTranslator::get_narrative_random(
        result.narrative_key, seed, result.context);
    if (narrative.empty()) {
        narrative = "【" + action.id + "】" + actor_name + " 对 " + target_name +
                    " 采取行动。";
    }

    EventRecord event(turn, format_time(turn), event_type_for(action.id),
                      actor_kingdom_id, narrative, international);
    event.involved_kingdom_ids.push_back(actor_kingdom_id);
    if (target_kingdom_id >= 0 && target_kingdom_id != actor_kingdom_id) {
        event.involved_kingdom_ids.push_back(target_kingdom_id);
    }
    event.x = -1;
    event.y = -1;
    const int event_id = ctx.push_global_event(event);
    result.context["event_id"] = std::to_string(event_id);
    result.executed = true;
    return result;
}

int result_event_id(const ActionResult& result) {
    auto it = result.context.find("event_id");
    if (it == result.context.end()) return -1;
    try {
        return std::stoi(it->second);
    } catch (...) {
        return -1;
    }
}

Person* random_living_person(GameContext& ctx, int kingdom_id) {
    std::vector<Person*> candidates;
    for (Person& person : ctx.persons) {
        if (person.is_alive && person.kingdom_id == kingdom_id) {
            candidates.push_back(&person);
        }
    }
    if (candidates.empty()) return nullptr;
    std::uniform_int_distribution<size_t> pick(0, candidates.size() - 1);
    return candidates[pick(ctx.global_rng)];
}

}  // namespace

void ActionExecutor::set_effect_callback(EffectCallback callback) {
    effect_callback_ = std::move(callback);
}

ActionResult ActionExecutor::execute_vassalize(Kingdom& actor, Kingdom& target,
                                               GameContext& ctx, int turn,
                                               std::vector<Kingdom>* kingdoms) const {
    // 防止“附庸的附庸”和反向附庸：一个附庸不能继续扩张，也不能附庸自己的宗主。
    if (actor.id == target.id || actor.is_vassal || target.is_vassal ||
        target.overlord_kingdom_id >= 0 ||
        actor.overlord_kingdom_id == target.id ||
        target.overlord_kingdom_id == actor.id) {
        return ActionResult{};
    }
    if (kingdoms != nullptr) {
        for (const Kingdom& kingdom : *kingdoms) {
            if (!kingdom.is_vassal) continue;
            if (kingdom.overlord_kingdom_id == actor.id ||
                kingdom.overlord_kingdom_id == target.id) {
                return ActionResult{};
            }
        }
    }

    ActionDescriptor action;
    action.id = "vassalize";
    std::map<std::string, std::string> extra;
    extra["actor_id"] = std::to_string(actor.id);
    extra["target_id"] = std::to_string(target.id);
    extra["target_treasury"] = std::to_string(target.economy.treasury);
    extra["target_military"] = std::to_string(target.military.army());
    ActionResult result = push_event(ctx, action, actor.name, target.name,
                                     actor.id, target.id, turn, extra, true);
    if (!result.executed) return result;

    target.is_vassal = true;
    target.overlord_kingdom_id = actor.id;
    target.vassalized_by_event_id = result_event_id(result);
    result.context["vassalized"] = "1";
    return result;
}

ActionResult ActionExecutor::execute_marry(Kingdom& actor, Kingdom& target,
                                           GameContext& ctx, int turn) const {
    const int cooldown = 20;
    if (turn - actor.last_marriage_turn < cooldown ||
        turn - target.last_marriage_turn < cooldown) {
        return ActionResult{};
    }

    ActionDescriptor action;
    action.id = "marry";
    std::map<std::string, std::string> extra;
    extra["actor_id"] = std::to_string(actor.id);
    extra["target_id"] = std::to_string(target.id);
    extra["actor_religion"] = std::to_string(static_cast<int>(actor.politics.religion_type));
    extra["target_religion"] = std::to_string(static_cast<int>(target.politics.religion_type));
    ActionResult result = push_event(ctx, action, actor.name, target.name,
                                     actor.id, target.id, turn, extra, true);
    if (!result.executed) return result;

    if (actor.id < static_cast<int>(ctx.diplomacyMatrix.size()) &&
        target.id < static_cast<int>(ctx.diplomacyMatrix.size())) {
        double& forward = ctx.diplomacyMatrix[actor.id][target.id];
        double& reverse = ctx.diplomacyMatrix[target.id][actor.id];
        forward = std::min(100.0, forward + 20.0);
        reverse = std::min(100.0, reverse + 20.0);
    }
    actor.last_marriage_turn = turn;
    target.last_marriage_turn = turn;

    const int event_id = result_event_id(result);
    Person* actor_person = random_living_person(ctx, actor.id);
    Person* target_person = random_living_person(ctx, target.id);
    if (actor_person != nullptr && event_id >= 0) {
        PersonSystem::remember_event(ctx, actor_person->id, event_id);
        PersonSystem::append_life_event(ctx, actor_person->id,
            "与 " + target.name + " 的贵族缔结婚约。");
    }
    if (target_person != nullptr && event_id >= 0) {
        PersonSystem::remember_event(ctx, target_person->id, event_id);
        PersonSystem::append_life_event(ctx, target_person->id,
            "与 " + actor.name + " 的贵族缔结婚约。");
    }
    result.context["married"] = "1";
    return result;
}

ActionResult ActionExecutor::execute_declare_war(Kingdom& actor, Kingdom& target,
                                                 GameContext& ctx, int turn) const {
    if (actor.id < static_cast<int>(ctx.warMatrix.size()) &&
        target.id < static_cast<int>(ctx.warMatrix.size()) &&
        ctx.warMatrix[actor.id][target.id] != 0) {
        return ActionResult{};
    }

    ActionDescriptor action;
    action.id = "declare_war";
    std::map<std::string, std::string> extra;
    extra["actor_id"] = std::to_string(actor.id);
    extra["target_id"] = std::to_string(target.id);
    extra["actor_military"] = std::to_string(actor.military.army());
    extra["target_military"] = std::to_string(target.military.army());
    ActionResult result = push_event(ctx, action, actor.name, target.name,
                                     actor.id, target.id, turn, extra, true);
    if (!result.executed) return result;

    declare_war(ctx, actor, target, turn, result_event_id(result));
    result.context["war_declared"] = "1";
    return result;
}

ActionResult ActionExecutor::execute_assassinate(Person& actor, Person& target,
                                                 GameContext& ctx, int turn,
                                                 std::vector<Kingdom>* kingdoms) const {
    if (actor.id == target.id || !target.is_alive) return ActionResult{};

    ActionDescriptor action;
    action.id = "assassinate";
    std::map<std::string, std::string> extra;
    extra["actor_id"] = std::to_string(actor.id);
    extra["target_id"] = std::to_string(target.id);
    extra["actor_kingdom_id"] = std::to_string(actor.kingdom_id);
    extra["target_kingdom_id"] = std::to_string(target.kingdom_id);
    ActionResult result = push_event(ctx, action, actor.name, target.name,
                                     actor.kingdom_id, target.kingdom_id, turn,
                                     extra, false);
    if (!result.executed) return result;

    const int event_id = result_event_id(result);
    const int target_kingdom_id = target.kingdom_id;
    PersonSystem::mark_person_dead(ctx, target.id, turn, "被暗杀。");
    result.context["target_dead"] = "1";

    if (kingdoms != nullptr) {
        for (Kingdom& kingdom : *kingdoms) {
            if (!kingdom.alive || kingdom.ruler.person_id != target.id) continue;
            const int old_parent = ctx.current_causal_parent_event_id;
            ctx.current_causal_parent_event_id = event_id;
            WorldData world(WORLD_WIDTH, WORLD_HEIGHT);
            apply_king_death(ctx, kingdom, *kingdoms, world, turn);
            ctx.current_causal_parent_event_id = old_parent;
            result.context["succession_crisis"] = "1";
            result.context["target_kingdom_id"] = std::to_string(target_kingdom_id);
            break;
        }
    }
    return result;
}

ActionResult ActionExecutor::execute(const ActionDescriptor& action,
                                     Kingdom& actor,
                                     Kingdom& target,
                                     GameContext& ctx,
                                     int turn,
                                     std::vector<Kingdom>* kingdoms) const {
    (void)kingdoms;
    ActionResult result;
    if (action.id == "vassalize") result = execute_vassalize(actor, target, ctx, turn, kingdoms);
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
                                     Person& actor,
                                     Person& target,
                                     GameContext& ctx,
                                     int turn,
                                     std::vector<Kingdom>* kingdoms) const {
    ActionResult result;
    if (action.id == "assassinate") {
        result = execute_assassinate(actor, target, ctx, turn, kingdoms);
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
    if (action.actor_scope != ActionScope::PERSON) return ActionResult{};
    Person* actor = ctx.find_person(actor_id);
    Person* target = ctx.find_person(target_id);
    if (actor == nullptr || target == nullptr) return ActionResult{};
    return execute(action, *actor, *target, ctx, turn, nullptr);
}
