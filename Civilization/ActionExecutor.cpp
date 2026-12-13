#include "ActionExecutor.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <utility>

#include "ArtifactSystem.h"
#include "Common.h"
#include "CultureWeight.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "KingdomFactory.h"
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
    if (action_id == "aid") return EventType::ECONOMIC;
    if (action_id == "siege_and_massacre") return EventType::WAR;
    if (action_id == "flee" || action_id == "secede" || action_id == "riot" ||
        action_id == "usurp" || action_id == "assassinate" ||
        action_id == "incite_heresy" || action_id == "petition" ||
        action_id == "join_rebellion") {
        return EventType::POLITICAL;
    }
    return EventType::INTERNATIONAL;
}

std::string narrative_key_for(const ActionDescriptor& action) {
    if (action.id == "riot" && action.actor_scope == ActionScope::PERSON) {
        return "ma.commoner_riot";
    }
    return "ma." + action.id;
}

void fill_common_context(ActionResult& result, const ActionDescriptor& action,
                         const std::string& actor_name,
                         const std::string& target_name, int turn) {
    result.narrative_key = narrative_key_for(action);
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

int push_structural_cause(GameContext& ctx, int kingdom_id, int turn,
                          const std::string& text) {
    EventRecord cause(turn, format_time(turn), EventType::POLITICAL,
                      kingdom_id, text, false);
    return ctx.push_global_event(cause);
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

Kingdom* find_kingdom_in(std::vector<Kingdom>* kingdoms, int id) {
    if (kingdoms == nullptr) return nullptr;
    for (Kingdom& kingdom : *kingdoms) {
        if (kingdom.alive && kingdom.id == id) return &kingdom;
    }
    return nullptr;
}

Settlement* find_city(Kingdom& kingdom, int id) {
    for (Settlement& city : kingdom.territory.settlements) {
        if (city.id == id) return &city;
    }
    return nullptr;
}

const Settlement* find_city(const Kingdom& kingdom, int id) {
    for (const Settlement& city : kingdom.territory.settlements) {
        if (city.id == id) return &city;
    }
    return nullptr;
}

Kingdom* find_kingdom_for_city(std::vector<Kingdom>* kingdoms, int city_id,
                               int exclude_id = -1) {
    if (kingdoms == nullptr) return nullptr;
    for (Kingdom& kingdom : *kingdoms) {
        if (!kingdom.alive || kingdom.id == exclude_id) continue;
        if (find_city(kingdom, city_id) != nullptr) return &kingdom;
    }
    return nullptr;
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
    for (int child_id : target.children_ids) {
        PersonSystem::add_trauma(ctx, child_id, "亲人被暗杀", 30, turn,
                                 target.name + " 被暗杀");
    }
    for (int parent_id : {target.father_id, target.mother_id}) {
        if (parent_id >= 0) {
            PersonSystem::add_trauma(ctx, parent_id, "丧子之痛", 30, turn,
                                     target.name + " 被暗杀");
        }
    }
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

ActionResult ActionExecutor::execute_secede(Settlement& city, Kingdom& parent,
                                               GameContext& ctx, int turn,
                                               std::vector<Kingdom>* kingdoms) const {
    if (kingdoms == nullptr || !parent.alive || city.is_capital ||
        parent.territory.settlements.size() <= 1 || ctx.ownerMap.empty()) {
        return ActionResult{};
    }
    // 独立城市允许突破动态建国上限：分裂本身就是对“只兼并”的反向修正。

    const int parent_id = parent.id;
    const int city_id = city.id;
    const std::string city_name = city.name;
    const std::string parent_name = parent.name;

    ActionDescriptor action;
    action.id = "secede";
    std::map<std::string, std::string> extra;
    extra["city"] = city_name;
    extra["kingdom"] = parent_name;
    extra["parent_kingdom_id"] = std::to_string(parent_id);
    const int old_parent = ctx.current_causal_parent_event_id;
    if (old_parent < 0) {
        ctx.current_causal_parent_event_id = push_structural_cause(
            ctx, parent_id, turn,
            "【结构性压力】" + city_name + " 的宗教与文化张力已越过地方承受阈值。");
    }
    ActionResult result = push_event(ctx, action, city_name, parent_name,
                                     parent_id, parent_id, turn, extra, true);
    ctx.current_causal_parent_event_id = old_parent;
    if (!result.executed) return result;
    const int action_event_id = result_event_id(result);

    WorldData world(WORLD_WIDTH, WORLD_HEIGHT);
    const size_t event_start = ctx.globalEventLog.size();
    const int new_id = create_kingdom(ctx, *kingdoms, world,
                                      city.pos.x, city.pos.y, turn);
    Kingdom* rebel = find_kingdom_in(kingdoms, new_id);
    Kingdom* parent_now = find_kingdom_in(kingdoms, parent_id);
    if (rebel == nullptr || parent_now == nullptr) return result;

    Settlement* source = find_city(*parent_now, city_id);
    if (source == nullptr) return result;

    Settlement moved = *source;
    parent_now->territory.settlements.erase(
        std::remove_if(parent_now->territory.settlements.begin(),
                       parent_now->territory.settlements.end(),
                       [city_id](const Settlement& s) { return s.id == city_id; }),
        parent_now->territory.settlements.end());

    // create_kingdom 会先造一座临时首都；独立城市取代它成为新政权首都。
    for (int tile : rebel->territory.tiles) parent_now->territory.tiles.erase(tile);
    rebel->territory.settlements.clear();
    moved.is_capital = true;
    rebel->territory.settlements.push_back(moved);
    rebel->territory.tiles.insert(linear_index(moved.pos.x, moved.pos.y, WORLD_WIDTH));
    rebel->territory.max_territory_size = 1;
    rebel->name = moved.name + "共和国";
    rebel->economy.treasury = std::max(rebel->economy.treasury, moved.local_treasury);
    rebel->culture.values = moved.local_culture;
    rebel->politics.religion_type = CultureWeightSystem::dominant_local_religion(
        moved, parent_now->politics.religion_type);
    rebel->politics.stability = 40.0;
    rebel->politics.legitimacy = 10.0;
    CultureWeightSystem::recompute_official(*rebel);

    parent_now->territory.max_territory_size =
        static_cast<int>(parent_now->territory.settlements.size());
    parent_now->politics.stability = std::max(0.0, parent_now->politics.stability - 10.0);
    parent_now->politics.legitimacy = std::max(0.0, parent_now->politics.legitimacy - 10.0);

    if (moved.pos.y >= 0 && moved.pos.y < static_cast<int>(ctx.ownerMap.size()) &&
        moved.pos.x >= 0 && moved.pos.x < static_cast<int>(ctx.ownerMap[moved.pos.y].size())) {
        ctx.ownerMap[moved.pos.y][moved.pos.x] = new_id;
        ctx.controlMap[moved.pos.y][moved.pos.x] = 1.0;
        ctx.cultureMap[moved.pos.y][moved.pos.x] = rebel->culture.values;
    }

    for (Person& person : ctx.persons) {
        if (!person.is_alive) continue;
        if (person.kingdom_id == parent_id && person.settlement_id == city_id) {
            person.kingdom_id = new_id;
        }
    }

    if (new_id < static_cast<int>(ctx.warMatrix.size()) &&
        parent_id < static_cast<int>(ctx.warMatrix.size())) {
        ctx.warMatrix[parent_id][new_id] = 1;
        ctx.warMatrix[new_id][parent_id] = 1;
        ctx.warStateMatrix[parent_id][new_id].start_turn = turn;
        ctx.warStateMatrix[new_id][parent_id].start_turn = turn;
        ctx.diplomacyMatrix[parent_id][new_id] = -100.0;
        ctx.diplomacyMatrix[new_id][parent_id] = -100.0;
    }
    for (size_t i = event_start; i < ctx.globalEventLog.size(); ++i) {
        if (ctx.globalEventLog[i].parent_event_id < 0) {
            ctx.globalEventLog[i].parent_event_id = action_event_id;
        }
    }

    result.context["new_kingdom_id"] = std::to_string(new_id);
    result.context["seceded"] = "1";
    return result;
}

ActionResult ActionExecutor::execute_riot(Settlement& city, Settlement& target,
                                          GameContext& ctx, int turn,
                                          std::vector<Kingdom>* kingdoms) const {
    (void)target;
    if (city.population <= 0) return ActionResult{};

    ActionDescriptor action;
    int parent_id = -1;
    if (kingdoms != nullptr) {
        for (Kingdom& kingdom : *kingdoms) {
            if (!kingdom.alive) continue;
            if (find_city(kingdom, city.id) != nullptr) {
                parent_id = kingdom.id;
                break;
            }
        }
    }
    action.id = "riot";
    std::map<std::string, std::string> extra;
    extra["city"] = city.name;
    extra["kingdom_id"] = std::to_string(parent_id);
    const int old_parent = ctx.current_causal_parent_event_id;
    if (old_parent < 0) {
        ctx.current_causal_parent_event_id = push_structural_cause(
            ctx, parent_id, turn,
            "【结构性压力】" + city.name + " 的民怨与地方经济压力持续累积。");
    }
    ActionResult result = push_event(ctx, action, city.name, city.name,
                                     parent_id, parent_id, turn, extra, false);
    ctx.current_causal_parent_event_id = old_parent;
    if (!result.executed) return result;

    city.last_action_turn = turn;
    city.local_treasury = std::max(0.0, city.local_treasury * 0.6);
    city.happiness = std::max(0.0, city.happiness - 20.0);
    const int loss = std::max(1, city.population / 50);
    city.population = std::max(0, city.population - loss);
    city.sync_age_groups_to_population(ctx);
    city.local_issues.push_back("暴动：平民冲击官署，地方经济受损。");

    if (kingdoms != nullptr) {
        for (Kingdom& kingdom : *kingdoms) {
            if (!kingdom.alive) continue;
            if (find_city(kingdom, city.id) == nullptr) continue;
            kingdom.politics.stability = std::max(0.0, kingdom.politics.stability - 3.0);
            kingdom.politics.legitimacy = std::max(0.0, kingdom.politics.legitimacy - 2.0);
            break;
        }
    }
    result.context["riot"] = "1";
    result.context["population_loss"] = std::to_string(loss);
    return result;
}

ActionResult ActionExecutor::execute_usurp(Person& actor, Kingdom& kingdom,
                                           GameContext& ctx, int turn,
                                           std::vector<Kingdom>* kingdoms) const {
    (void)kingdoms;
    if (!actor.is_alive || !kingdom.alive || actor.kingdom_id != kingdom.id ||
        kingdom.ruler.person_id == actor.id) {
        return ActionResult{};
    }

    ActionDescriptor action;
    action.id = "usurp";
    std::map<std::string, std::string> extra;
    extra["kingdom"] = kingdom.name;
    extra["old_ruler"] = kingdom.ruler.name;
    extra["new_ruler"] = actor.name;
    const int old_parent = ctx.current_causal_parent_event_id;
    if (old_parent < 0) {
        ctx.current_causal_parent_event_id = push_structural_cause(
            ctx, kingdom.id, turn,
            "【结构性压力】" + kingdom.name + " 的军权与王权失衡，野心家看到了机会。");
    }
    ActionResult result = push_event(ctx, action, actor.name, kingdom.name,
                                     kingdom.id, kingdom.id, turn, extra, false);
    ctx.current_causal_parent_event_id = old_parent;
    if (!result.executed) return result;

    const int event_id = result_event_id(result);
    const int old_ruler_id = kingdom.ruler.person_id;
    const std::string old_ruler_name = kingdom.ruler.name;
    const int new_ruler_id = actor.id;
    const std::string new_ruler_name = actor.name;
    const int previous_parent = ctx.current_causal_parent_event_id;
    ctx.current_causal_parent_event_id = event_id;
    if (old_ruler_id >= 0) {
        PersonSystem::retire_ruler_person(ctx, kingdom, turn,
                                          old_ruler_name + " 被篡位者推翻。");
    }
    install_claimant_as_ruler(ctx, kingdom, new_ruler_id, turn);
    ArtifactSystem::on_usurpation(ctx, old_ruler_id, new_ruler_id,
                                  old_ruler_name, new_ruler_name, turn);
    ctx.current_causal_parent_event_id = previous_parent;

    kingdom.politics.stability = std::max(0.0, kingdom.politics.stability - 15.0);
    kingdom.politics.legitimacy = std::max(0.0, kingdom.politics.legitimacy - 10.0);
    kingdom.military.infantry *= 0.95;
    result.context["usurped"] = "1";
    result.context["old_ruler_id"] = std::to_string(old_ruler_id);
    return result;
}

ActionResult ActionExecutor::execute_flee(Person& actor, Kingdom& target,
                                          GameContext& ctx, int turn,
                                          std::vector<Kingdom>* kingdoms) const {
    if (!actor.is_alive || !target.alive || target.territory.settlements.empty() ||
        actor.kingdom_id == target.id) {
        return ActionResult{};
    }
    if (kingdoms != nullptr) {
        Kingdom* source = find_kingdom_in(kingdoms, actor.kingdom_id);
        if (source != nullptr && source->ruler.person_id == actor.id) {
            return ActionResult{};
        }
    }

    const Settlement* target_city = CultureWeightSystem::capital_settlement(target);
    if (target_city == nullptr) return ActionResult{};
    const int target_city_id = target_city->id;

    Kingdom* source = find_kingdom_in(kingdoms, actor.kingdom_id);
    const std::string source_name = source == nullptr ? std::string("故国") : source->name;

    ActionDescriptor action;
    action.id = "flee";
    std::map<std::string, std::string> extra;
    extra["source_kingdom"] = source_name;
    extra["source_kingdom_id"] = std::to_string(actor.kingdom_id);
    extra["target_kingdom_id"] = std::to_string(target.id);
    extra["scholar"] = actor.is_scholar ? "1" : "0";
    const int old_parent = ctx.current_causal_parent_event_id;
    if (old_parent < 0) {
        ctx.current_causal_parent_event_id = push_structural_cause(
            ctx, actor.kingdom_id, turn,
            "【结构性压力】" + source_name + " 的局势让人才开始寻找退路。");
    }
    ActionResult result = push_event(ctx, action, actor.name, target.name,
                                     actor.kingdom_id, target.id, turn, extra, true);
    ctx.current_causal_parent_event_id = old_parent;
    if (!result.executed) return result;

    if (source != nullptr) {
        for (auto it = source->military.commanders.begin();
             it != source->military.commanders.end();) {
            if (it->person_id == actor.id) it = source->military.commanders.erase(it);
            else ++it;
        }
        if (source->active_cmd_index >=
            static_cast<int>(source->military.commanders.size())) {
            source->active_cmd_index = 0;
        }
        if (actor.is_scholar) {
            const double carried = std::min(
                0.25, std::max(0.0, 0.02 + actor.research_skill * 0.002));
            const double actual = std::min(carried, std::max(0.0, source->tech.level));
            source->tech.level = std::max(0.0, source->tech.level - actual);
            target.tech.level = std::min(MAX_TECH_LEVEL, target.tech.level + actual);
        }
    }

    actor.kingdom_id = target.id;
    actor.settlement_id = target_city_id;
    actor.pressure = std::max(0.0, actor.pressure - 20.0);
    actor.loyalty = std::max(0.0, actor.loyalty - 10.0);
    actor.last_idle_turn = turn;
    actor.life_events.push_back(
        "第 " + std::to_string(turn) + " 年，因不满局势，逃往 " + target.name + "。");
    PersonSystem::add_trauma(ctx, actor.id, "流亡", 10, turn,
                             "离开 " + source_name + " 逃往 " + target.name);
    result.context["fled"] = "1";
    result.context["target_settlement_id"] = std::to_string(target_city_id);
    return result;
}

ActionResult ActionExecutor::execute_commoner_riot(Person& actor, Settlement& city,
                                                   GameContext& ctx, int turn,
                                                   std::vector<Kingdom>* kingdoms) const {
    if (!actor.is_alive || !actor.is_commoner_representative ||
        actor.settlement_id != city.id || city.population <= 0 ||
        kingdoms == nullptr) {
        return ActionResult{};
    }
    Kingdom* parent = find_kingdom_for_city(kingdoms, city.id);
    if (parent == nullptr) return ActionResult{};

    ActionDescriptor action;
    action.id = "riot";
    action.actor_scope = ActionScope::PERSON;
    action.target_scope = ActionTargetScope::SETTLEMENT;
    const bool success = actor.pressure > 70.0 && city.happiness < 30.0 &&
                         city.garrison < 15.0 + actor.martial * 0.5;
    std::map<std::string, std::string> extra;
    extra["city"] = city.name;
    extra["occupation"] = actor.occupation;
    extra["family_size"] = std::to_string(actor.family_size);
    extra["actor_id"] = std::to_string(actor.id);
    extra["kingdom_id"] = std::to_string(parent->id);

    ActionResult result;
    if (success) {
        const int old_parent = ctx.current_causal_parent_event_id;
        if (old_parent < 0) {
            ctx.current_causal_parent_event_id = push_structural_cause(
                ctx, parent->id, turn,
                "【结构性压力】" + city.name + " 的饥荒、税负与商路断绝让底层再也无法忍受。");
        }
        result = push_event(ctx, action, actor.name, city.name, parent->id,
                            parent->id, turn, extra, false);
        ctx.current_causal_parent_event_id = old_parent;
        if (!result.executed) return result;
    } else {
        fill_common_context(result, action, actor.name, city.name, turn);
        for (const auto& entry : extra) result.context[entry.first] = entry.second;
        result.executed = true;
    }

    city.last_action_turn = turn;
    city.local_treasury = std::max(0.0, city.local_treasury * (success ? 0.4 : 0.7));
    city.happiness = std::max(0.0, city.happiness - (success ? 20.0 : 8.0));
    const int loss = std::max(1, city.population / (success ? 60 : 150));
    city.population = std::max(0, city.population - loss);
    city.sync_age_groups_to_population(ctx);
    parent->politics.stability = std::max(0.0, parent->politics.stability - (success ? 4.0 : 1.0));
    parent->politics.legitimacy = std::max(0.0, parent->politics.legitimacy - (success ? 2.0 : 1.0));
    actor.pressure = std::max(0.0, actor.pressure - (success ? 15.0 : 5.0));
    actor.life_events.push_back(
        "第 " + std::to_string(turn) + " 年，" + actor.occupation + " " + actor.name +
        (success ? " 带领市民暴动，冲击官署。" : " 试图发动暴动，但被驻军镇压。"));
    if (!success) {
        PersonSystem::add_trauma(ctx, actor.id, "暴动被镇压", 20, turn,
                                 city.name + " 的驻军镇压了暴动");
    }
    if (city.local_issues.size() < 12) {
        city.local_issues.push_back(
            "平民暴动：" + actor.occupation + " " + actor.name +
            (success ? " 率众冲击官署，城市秩序短暂失控。"
                     : " 的暴动被驻军镇压。"));
    }
    result.context["riot_success"] = success ? "1" : "0";
    result.context["population_loss"] = std::to_string(loss);
    return result;
}

ActionResult ActionExecutor::execute_petition(Person& actor, Kingdom& kingdom,
                                              GameContext& ctx, int turn) const {
    if (!actor.is_alive || !actor.is_commoner_representative ||
        actor.kingdom_id != kingdom.id) {
        return ActionResult{};
    }
    Settlement* city = find_city(kingdom, actor.settlement_id);
    if (city == nullptr) return ActionResult{};

    ActionDescriptor action;
    action.id = "petition";
    action.actor_scope = ActionScope::PERSON;
    action.target_scope = ActionTargetScope::KINGDOM;
    ActionResult result;
    fill_common_context(result, action, actor.name, kingdom.name, turn);
    result.context["city"] = city->name;
    result.context["occupation"] = actor.occupation;
    result.context["family_size"] = std::to_string(actor.family_size);
    result.executed = true;

    const double cost = std::min(std::max(0.0, kingdom.economy.treasury * 0.01), 5.0);
    kingdom.economy.treasury = std::max(0.0, kingdom.economy.treasury - cost);
    kingdom.politics.legitimacy = std::max(0.0, kingdom.politics.legitimacy - 2.0);
    city->local_treasury += cost;
    city->happiness = std::min(100.0, city->happiness + 6.0);
    if (!city->local_issues.empty()) city->local_issues.pop_back();
    for (Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != kingdom.id ||
            person.settlement_id != city->id) {
            continue;
        }
        person.pressure = std::max(0.0, person.pressure - 8.0);
    }
    actor.pressure = std::max(0.0, actor.pressure - 20.0);
    actor.life_events.push_back(
        "第 " + std::to_string(turn) + " 年，" + actor.occupation + " " + actor.name +
        " 代表 " + city->name + " 向国王请愿，换来少量赈济。");
    if (city->local_issues.size() < 12) {
        city->local_issues.push_back(
            "请愿：" + actor.occupation + " " + actor.name + " 代表市民向国王请愿，城市压力暂时缓解。");
    }
    result.context["petition"] = "1";
    result.context["amount"] = std::to_string(static_cast<int>(cost + 0.5));
    return result;
}

ActionResult ActionExecutor::execute_join_rebellion(Person& actor, Kingdom& target,
                                                    GameContext& ctx, int turn,
                                                    std::vector<Kingdom>* kingdoms) const {
    if (!actor.is_alive || !actor.is_commoner_representative ||
        !target.alive || actor.kingdom_id == target.id || kingdoms == nullptr) {
        return ActionResult{};
    }
    Kingdom* source = find_kingdom_in(kingdoms, actor.kingdom_id);
    if (source == nullptr) return ActionResult{};
    const Settlement* target_capital = CultureWeightSystem::capital_settlement(target);
    if (target_capital == nullptr) return ActionResult{};
    Settlement* target_city = find_city(target, target_capital->id);
    if (target_city == nullptr) return ActionResult{};
    Settlement* source_city = find_city(*source, actor.settlement_id);

    ActionDescriptor action;
    action.id = "join_rebellion";
    action.actor_scope = ActionScope::PERSON;
    action.target_scope = ActionTargetScope::KINGDOM;
    ActionResult result;
    fill_common_context(result, action, actor.name, target.name, turn);
    result.context["source_kingdom"] = source->name;
    result.context["source_kingdom_id"] = std::to_string(source->id);
    result.context["target_kingdom_id"] = std::to_string(target.id);
    result.context["target_settlement_id"] = std::to_string(target_city->id);
    result.context["occupation"] = actor.occupation;
    result.context["family_size"] = std::to_string(actor.family_size);
    result.executed = true;

    const int family = std::max(0, actor.family_size);
    if (family > 0) {
        target_city->population += family;
        target_city->sync_age_groups_to_population(ctx);
    }
    if (source_city != nullptr && source_city->local_issues.size() < 12) {
        source_city->local_issues.push_back(
            "流亡：" + actor.occupation + " " + actor.name + " 带领 " +
            std::to_string(family) + " 名家人投奔 " + target.name + "。");
    }
    if (target_city->local_issues.size() < 12) {
        target_city->local_issues.push_back(
            "接纳：" + actor.occupation + " " + actor.name + " 带领 " +
            std::to_string(family) + " 名家人从 " + source->name + " 来投。");
    }
    actor.kingdom_id = target.id;
    actor.settlement_id = target_city->id;
    actor.pressure = std::max(0.0, actor.pressure - 25.0);
    actor.loyalty = std::max(0.0, actor.loyalty - 15.0);
    actor.life_events.push_back(
        "第 " + std::to_string(turn) + " 年，" + actor.occupation + " " + actor.name +
        " 带领 " + std::to_string(family) + " 名家人离开 " + source->name +
        "，投奔 " + target.name + " 的异端起义。");
    source->politics.stability = std::max(0.0, source->politics.stability - 2.0);
    result.context["joined"] = "1";
    return result;
}

ActionResult ActionExecutor::execute_aid(Kingdom& actor, Settlement& city,
                                         GameContext& ctx, int turn) const {
    if (!actor.alive || actor.economy.treasury < 1.0) return ActionResult{};
    const double cost = std::min(actor.economy.treasury,
                                 std::max(10.0, actor.economy.treasury * 0.05));

    ActionDescriptor action;
    action.id = "aid";
    std::map<std::string, std::string> extra;
    extra["kingdom"] = actor.name;
    extra["city"] = city.name;
    extra["amount"] = std::to_string(static_cast<int>(cost + 0.5));
    const int old_parent = ctx.current_causal_parent_event_id;
    if (old_parent < 0) {
        ctx.current_causal_parent_event_id = push_structural_cause(
            ctx, actor.id, turn,
            "【结构性压力】" + city.name + " 的灾情与民怨需要国库介入。");
    }
    ActionResult result = push_event(ctx, action, actor.name, city.name,
                                     actor.id, actor.id, turn, extra, false);
    ctx.current_causal_parent_event_id = old_parent;
    if (!result.executed) return result;

    actor.economy.treasury = std::max(0.0, actor.economy.treasury - cost);
    actor.last_aid_turn = turn;
    city.local_treasury += cost * 0.5;
    city.happiness = std::min(100.0, city.happiness + 8.0);
    if (!city.local_issues.empty()) city.local_issues.pop_back();
    for (Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != actor.id ||
            person.settlement_id != city.id) {
            continue;
        }
        person.pressure = std::max(0.0, person.pressure - 15.0);
        person.satisfaction[NeedType::SECURITY] =
            std::min(100.0, person.satisfaction[NeedType::SECURITY] + 5.0);
    }
    result.context["aid"] = "1";
    result.context["amount"] = std::to_string(static_cast<int>(cost + 0.5));
    return result;
}

ActionResult ActionExecutor::execute_subjugate_and_marry(
    Kingdom& actor, Kingdom& target, GameContext& ctx, int turn,
    std::vector<Kingdom>* kingdoms) const {
    if (!actor.alive || !target.alive || actor.id == target.id ||
        actor.is_vassal || target.is_vassal || target.overlord_kingdom_id >= 0 ||
        actor.overlord_kingdom_id == target.id ||
        target.overlord_kingdom_id == actor.id ||
        actor.politics.religion_type != target.politics.religion_type) {
        return ActionResult{};
    }
    if (turn - actor.last_marriage_turn < 20 ||
        turn - target.last_marriage_turn < 20) {
        return ActionResult{};
    }
    if (kingdoms != nullptr) {
        for (const Kingdom& kingdom : *kingdoms) {
            if (kingdom.is_vassal &&
                (kingdom.overlord_kingdom_id == actor.id ||
                 kingdom.overlord_kingdom_id == target.id)) {
                return ActionResult{};
            }
        }
    }

    ActionDescriptor action;
    action.id = "subjugate_and_marry";
    std::map<std::string, std::string> extra;
    extra["kingdom"] = actor.name;
    extra["target"] = target.name;
    const int old_parent = ctx.current_causal_parent_event_id;
    if (old_parent < 0) {
        ctx.current_causal_parent_event_id = push_structural_cause(
            ctx, actor.id, turn,
            "【结构性压力】" + actor.name + " 与 " + target.name +
            " 兵势相近、宗教同源，联姻附庸成为比战争更便宜的选项。");
    }
    ActionResult result = push_event(ctx, action, actor.name, target.name,
                                     actor.id, target.id, turn, extra, true);
    ctx.current_causal_parent_event_id = old_parent;
    if (!result.executed) return result;

    const int macro_event_id = result_event_id(result);
    const int previous_parent = ctx.current_causal_parent_event_id;
    ctx.current_causal_parent_event_id = macro_event_id;
    ActionResult marriage = execute_marry(actor, target, ctx, turn);
    ActionResult vassal = execute_vassalize(actor, target, ctx, turn, kingdoms);
    ctx.current_causal_parent_event_id = previous_parent;

    // 宏动作打包价：比单独操作更便宜；附庸获得短暂政治缓冲，不会立刻造反。
    actor.economy.treasury = std::max(0.0, actor.economy.treasury - 20.0);
    target.politics.stability = std::max(target.politics.stability, 60.0);
    target.politics.cohesion = std::max(target.politics.cohesion, 60.0);
    target.last_person_action_turn = turn;

    result.context["subjugated"] = vassal.executed ? "1" : "0";
    result.context["married"] = marriage.executed ? "1" : "0";
    result.context["target_is_vassal"] = target.is_vassal ? "1" : "0";
    return result;
}

ActionResult ActionExecutor::execute_siege_and_massacre(
    Kingdom& actor, Settlement& city, GameContext& ctx, int turn,
    std::vector<Kingdom>* kingdoms) const {
    if (!actor.alive || city.population <= 0) return ActionResult{};
    Kingdom* enemy = find_kingdom_for_city(kingdoms, city.id, actor.id);
    if (enemy == nullptr || !enemy->alive) return ActionResult{};

    const int killed = city.population;
    const double loot = std::max(0.0, city.local_treasury);
    ActionDescriptor action;
    action.id = "siege_and_massacre";
    std::map<std::string, std::string> extra;
    extra["kingdom"] = actor.name;
    extra["target_kingdom"] = enemy->name;
    extra["city"] = city.name;
    extra["killed"] = std::to_string(killed);
    extra["loot"] = std::to_string(static_cast<int>(loot + 0.5));
    const int old_parent = ctx.current_causal_parent_event_id;
    if (old_parent < 0) {
        ctx.current_causal_parent_event_id = push_structural_cause(
            ctx, actor.id, turn,
            "【结构性压力】" + actor.name + " 的军队已抵近 " + city.name +
            "，战争逻辑开始压过外交逻辑。");
    }
    ActionResult result = push_event(ctx, action, actor.name, city.name,
                                     actor.id, enemy->id, turn, extra, true);
    ctx.current_causal_parent_event_id = old_parent;
    if (!result.executed) return result;

    const int macro_event_id = result_event_id(result);
    const int previous_parent = ctx.current_causal_parent_event_id;
    ctx.current_causal_parent_event_id = macro_event_id;
    bool already_at_war = false;
    if (actor.id < static_cast<int>(ctx.warMatrix.size()) &&
        enemy->id < static_cast<int>(ctx.warMatrix.size())) {
        already_at_war = ctx.warMatrix[actor.id][enemy->id] != 0;
    }
    if (!already_at_war) execute_declare_war(actor, *enemy, ctx, turn);
    ctx.current_causal_parent_event_id = previous_parent;

    actor.economy.treasury = std::min(MAX_GOLD, actor.economy.treasury + loot);
    PersonSystem::add_trauma_to_city(ctx, city.id, "目睹屠城", 40, turn,
                                     "亲眼目睹 " + city.name + " 被攻破与屠戮");
    Person* enemy_ruler = ctx.find_person(enemy->ruler.person_id);
    if (enemy_ruler != nullptr) {
        PersonSystem::add_trauma(ctx, enemy_ruler->id,
                                 city.is_capital ? "王都陷落" : "目睹屠城",
                                 35, turn, city.name + " 在战争中陷落");
    }
    city.local_treasury = 0.0;
    city.population = 0;
    city.sync_age_groups_to_population(ctx);
    city.garrison = 0.0;
    city.happiness = 0.0;
    city.is_besieged = false;
    city.local_issues.push_back("屠城：城市被攻破后遭到洗劫与焚毁。");
    enemy->politics.stability = std::max(0.0, enemy->politics.stability - 8.0);
    enemy->politics.legitimacy = std::max(0.0, enemy->politics.legitimacy - 5.0);

    result.context["massacred"] = "1";
    result.context["killed"] = std::to_string(killed);
    result.context["loot"] = std::to_string(static_cast<int>(loot + 0.5));
    result.context["target_kingdom_id"] = std::to_string(enemy->id);
    return result;
}

ActionResult ActionExecutor::execute_incite_heresy(
    Kingdom& actor, Settlement& city, GameContext& ctx, int turn,
    std::vector<Kingdom>* kingdoms) const {
    if (!actor.alive || city.population <= 0 || actor.economy.treasury < 1.0) {
        return ActionResult{};
    }
    Kingdom* enemy = find_kingdom_for_city(kingdoms, city.id, actor.id);
    if (enemy == nullptr || !enemy->alive) return ActionResult{};

    const double cost = std::min(actor.economy.treasury,
                                 std::max(10.0, actor.economy.treasury * 0.03));
    ActionDescriptor action;
    action.id = "incite_heresy";
    std::map<std::string, std::string> extra;
    extra["kingdom"] = actor.name;
    extra["target_kingdom"] = enemy->name;
    extra["city"] = city.name;
    extra["amount"] = std::to_string(static_cast<int>(cost + 0.5));
    const int old_parent = ctx.current_causal_parent_event_id;
    if (old_parent < 0) {
        ctx.current_causal_parent_event_id = push_structural_cause(
            ctx, actor.id, turn,
            "【结构性压力】" + city.name + " 的宗教裂痕被外部势力视为可乘之机。");
    }
    ActionResult result = push_event(ctx, action, actor.name, city.name,
                                     actor.id, enemy->id, turn, extra, true);
    ctx.current_causal_parent_event_id = old_parent;
    if (!result.executed) return result;

    actor.economy.treasury = std::max(0.0, actor.economy.treasury - cost);
    const ReligionType official = enemy->politics.religion_type;
    if (city.local_religions.empty()) {
        city.local_religions[official] = 1.0;
    }
    ReligionType chosen = official;
    double best_share = 0.0;
    for (const auto& entry : city.local_religions) {
        if (entry.first == official) continue;
        if (entry.second > best_share) {
            best_share = entry.second;
            chosen = entry.first;
        }
    }
    if (chosen == official) {
        chosen = official == ReligionType::POLYTHEIST
            ? ReligionType::PAGAN : ReligionType::POLYTHEIST;
    }
    const double official_share = city.local_religions[official];
    city.local_religions[official] = std::max(0.05, official_share - 0.25);
    city.local_religions[chosen] += 0.25;
    CultureWeightSystem::normalize_religion_map(city.local_religions);
    city.local_treasury += cost * 0.2;
    city.happiness = std::max(0.0, city.happiness - 15.0);
    city.culture_clash_cooldown_until = turn + 5;
    city.local_issues.push_back("异端煽动：外部资金扶持地方教派，宗教冲突加剧。");
    for (Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != enemy->id ||
            person.settlement_id != city.id) {
            continue;
        }
        person.pressure = std::min(100.0, person.pressure + 20.0);
    }
    PersonSystem::add_trauma_to_city(ctx, city.id, "宗教迫害", 15, turn,
                                     city.name + " 的宗教裂痕被外部煽动");
    enemy->politics.stability = std::max(0.0, enemy->politics.stability - 3.0);

    result.context["incited"] = "1";
    result.context["amount"] = std::to_string(static_cast<int>(cost + 0.5));
    result.context["target_kingdom_id"] = std::to_string(enemy->id);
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
    else if (action.id == "subjugate_and_marry") {
        result = execute_subjugate_and_marry(actor, target, ctx, turn, kingdoms);
    }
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
                                     Settlement& actor,
                                     Kingdom& target,
                                     GameContext& ctx,
                                     int turn,
                                     std::vector<Kingdom>* kingdoms) const {
    ActionResult result;
    if (action.id == "secede") {
        result = execute_secede(actor, target, ctx, turn, kingdoms);
    } else {
        std::map<std::string, std::string> extra;
        extra["actor_id"] = std::to_string(actor.id);
        extra["target_id"] = std::to_string(target.id);
        result = push_event(ctx, action, actor.name, target.name, target.id,
                            target.id, turn, extra, true);
    }
    if (result.executed && effect_callback_) {
        effect_callback_(action, ctx, actor.id, target.id, turn);
    }
    return result;
}

ActionResult ActionExecutor::execute(const ActionDescriptor& action,
                                     Settlement& actor,
                                     Settlement& target,
                                     GameContext& ctx,
                                     int turn,
                                     std::vector<Kingdom>* kingdoms) const {
    ActionResult result;
    if (action.id == "riot") {
        result = execute_riot(actor, target, ctx, turn, kingdoms);
    } else {
        std::map<std::string, std::string> extra;
        extra["actor_id"] = std::to_string(actor.id);
        extra["target_id"] = std::to_string(target.id);
        result = push_event(ctx, action, actor.name, target.name, actor.id,
                            target.id, turn, extra, false);
    }
    if (result.executed && effect_callback_) {
        effect_callback_(action, ctx, actor.id, target.id, turn);
    }
    return result;
}

ActionResult ActionExecutor::execute(const ActionDescriptor& action,
                                     Person& actor,
                                     Kingdom& target,
                                     GameContext& ctx,
                                     int turn,
                                     std::vector<Kingdom>* kingdoms) const {
    ActionResult result;
    if (action.id == "usurp") {
        result = execute_usurp(actor, target, ctx, turn, kingdoms);
    } else if (action.id == "flee") {
        result = execute_flee(actor, target, ctx, turn, kingdoms);
    } else if (action.id == "petition") {
        result = execute_petition(actor, target, ctx, turn);
    } else if (action.id == "join_rebellion") {
        result = execute_join_rebellion(actor, target, ctx, turn, kingdoms);
    } else {
        std::map<std::string, std::string> extra;
        extra["actor_id"] = std::to_string(actor.id);
        extra["target_id"] = std::to_string(target.id);
        result = push_event(ctx, action, actor.name, target.name, actor.kingdom_id,
                            target.id, turn, extra, true);
    }
    if (result.executed && effect_callback_) {
        effect_callback_(action, ctx, actor.id, target.id, turn);
    }
    return result;
}

ActionResult ActionExecutor::execute(const ActionDescriptor& action,
                                     Person& actor,
                                     Settlement& target,
                                     GameContext& ctx,
                                     int turn,
                                     std::vector<Kingdom>* kingdoms) const {
    ActionResult result;
    if (action.id == "riot") {
        result = execute_commoner_riot(actor, target, ctx, turn, kingdoms);
    } else {
        std::map<std::string, std::string> extra;
        extra["actor_id"] = std::to_string(actor.id);
        extra["target_id"] = std::to_string(target.id);
        result = push_event(ctx, action, actor.name, target.name, actor.kingdom_id,
                            actor.kingdom_id, turn, extra, false);
    }
    if (result.executed && effect_callback_) {
        effect_callback_(action, ctx, actor.id, target.id, turn);
    }
    return result;
}

ActionResult ActionExecutor::execute(const ActionDescriptor& action,
                                     Kingdom& actor,
                                     Settlement& target,
                                     GameContext& ctx,
                                     int turn,
                                     std::vector<Kingdom>* kingdoms) const {
    (void)kingdoms;
    ActionResult result;
    if (action.id == "aid") {
        result = execute_aid(actor, target, ctx, turn);
    } else if (action.id == "siege_and_massacre") {
        result = execute_siege_and_massacre(actor, target, ctx, turn, kingdoms);
    } else if (action.id == "incite_heresy") {
        result = execute_incite_heresy(actor, target, ctx, turn, kingdoms);
    } else {
        std::map<std::string, std::string> extra;
        extra["actor_id"] = std::to_string(actor.id);
        extra["target_id"] = std::to_string(target.id);
        result = push_event(ctx, action, actor.name, target.name, actor.id,
                            actor.id, turn, extra, false);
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
