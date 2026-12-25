#include "PersonSystem.h"
#include "ActionSystem.h"

#include "ActionCompositor.h"
#include "ActionCombo.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <sys/stat.h>

#include "Common.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "SystemCalc.h"
#include "CultureWeight.h"
#include "ScriptEngine.h"
#include "ScriptParser.h"
#include "WarSystem.h"

namespace {

struct BestAction {
    const ActionDescriptor* action = nullptr;
    int target_id = -1;
    ActionTargetScope target_scope = ActionTargetScope::KINGDOM;
    double utility = 0.0;
};

bool better(const BestAction& candidate, const BestAction& current) {
    if (current.action == nullptr) return true;
    if (candidate.utility > current.utility + 1e-9) return true;
    if (std::abs(candidate.utility - current.utility) <= 1e-9) {
        if (candidate.action->id != current.action->id) {
            return candidate.action->id < current.action->id;
        }
        return candidate.target_id < current.target_id;
    }
    return false;
}

Kingdom* find_kingdom(std::vector<Kingdom>& kingdoms, int id) {
    for (Kingdom& kingdom : kingdoms) {
        if (kingdom.alive && kingdom.id == id) return &kingdom;
    }
    return nullptr;
}

Person* ruler_of(GameContext& ctx, Kingdom& kingdom) {
    if (kingdom.ruler.person_id < 0) return nullptr;
    Person* ruler = ctx.find_person(kingdom.ruler.person_id);
    return ruler != nullptr && ruler->is_alive ? ruler : nullptr;
}

// One pass over ctx.persons per refresh, then O(city population) lookups.
// The cache stores pointers only for the duration of an action evaluation;
// callers must rebuild it after any executor call that may mutate persons.
struct CityNotablesCache {
    std::map<int, std::vector<Person*>> by_city;

    void rebuild(GameContext& ctx) {
        by_city.clear();
        for (Person& person : ctx.persons) {
            if (!person.is_alive || person.kingdom_id < 0) continue;
            by_city[person.settlement_id].push_back(&person);
        }
    }
};

Person* notable_in_city(const CityNotablesCache& cache, const Settlement& city) {
    const auto found = cache.by_city.find(city.id);
    if (found == cache.by_city.end()) return nullptr;
    Person* best = nullptr;
    double best_score = -1.0;
    for (Person* person : found->second) {
        const double score = person->martial + person->pressure * 0.5 +
                             person->education * 20.0;
        if (score > best_score || (std::abs(score - best_score) <= 1e-9 &&
                                   (best == nullptr || person->id < best->id))) {
            best = person;
            best_score = score;
        }
    }
    return best;
}

constexpr int MAX_ACTION_CANDIDATES = 5;
constexpr int LARGE_SCALE_KINGDOMS = 32;

struct ScoredTarget {
    int id;
    double score;
};

bool scored_better(const ScoredTarget& a, const ScoredTarget& b) {
    if (a.score > b.score + 1e-9) return true;
    if (std::abs(a.score - b.score) <= 1e-9) return a.id < b.id;
    return false;
}

void keep_top(std::vector<ScoredTarget>& targets, size_t limit) {
    if (targets.size() <= limit) return;
    std::partial_sort(targets.begin(), targets.begin() + limit,
                      targets.end(), scored_better);
    targets.resize(limit);
}

Settlement* find_city(Kingdom& kingdom, int id) {
    for (Settlement& city : kingdom.territory.settlements) {
        if (city.id == id) return &city;
    }
    return nullptr;
}

bool large_scale_world(const std::vector<Kingdom>& kingdoms) {
    int alive = 0;
    for (const Kingdom& kingdom : kingdoms) {
        if (kingdom.alive && ++alive > LARGE_SCALE_KINGDOMS) return true;
    }
    return false;
}

bool has_diplomatic_contact(const GameContext& ctx, int a, int b) {
    if (a < 0 || b < 0 ||
        a >= static_cast<int>(ctx.diplomacyMatrix.size()) ||
        b >= static_cast<int>(ctx.diplomacyMatrix[a].size())) {
        return false;
    }
    return std::abs(ctx.diplomacyMatrix[a][b]) > 1e-9;
}

bool coarse_kingdom_relevant(const GameContext& ctx, const Kingdom& actor,
                             const Kingdom& target) {
    if (SystemCalc::at_war(ctx, actor, target) ||
        SystemCalc::kingdoms_share_border(ctx, actor, target) ||
        has_diplomatic_contact(ctx, actor.id, target.id)) {
        return true;
    }
    const Position a = actor.get_capital_position();
    const Position b = target.get_capital_position();
    return std::abs(a.x - b.x) + std::abs(a.y - b.y) <= 80;
}

double coarse_kingdom_score(const GameContext& ctx, const Kingdom& actor,
                            const Kingdom& target) {
    double score = target.military.army() * 0.05 +
                   std::max(0.0, target.economy.treasury) * 0.01;
    if (SystemCalc::at_war(ctx, actor, target)) score += 100.0;
    if (SystemCalc::kingdoms_share_border(ctx, actor, target)) score += 50.0;
    if (has_diplomatic_contact(ctx, actor.id, target.id)) score += 25.0;
    return score;
}

double coarse_city_score(const Settlement& city) {
    return static_cast<double>(city.population) +
           std::max(0.0, city.local_treasury) * 0.01 +
           std::max(0.0, 100.0 - city.happiness);
}

double coarse_person_score(const Person& person) {
    return person.martial + person.pressure + person.led_troops * 0.1 +
           (person.is_scholar ? 15.0 : 0.0);
}

struct ActionScoreHookCache {
    bool initialized = false;
    bool available = false;
    std::time_t mtime = 0;
    ScriptProgram program;
};

ActionScoreHookCache& action_score_hook() {
    static ActionScoreHookCache cache;
    return cache;
}

bool ensure_action_score_hook(ActionScoreHookCache& cache) {
    std::vector<std::string> paths;
    const char* env_dir = std::getenv("CIV_HOOKS_PATH");
    if (env_dir != nullptr && env_dir[0] != '\0') {
        paths.push_back(std::string(env_dir) + "/hook_action_score.txt");
    }
    paths.push_back("data/scripts/hooks/hook_action_score.txt");
    paths.push_back("Civilization/data/scripts/hooks/hook_action_score.txt");

    const std::string exe_dir = executable_directory();
    if (!exe_dir.empty()) {
        paths.push_back(exe_dir + "/data/scripts/hooks/hook_action_score.txt");
        paths.push_back(exe_dir + "/../data/scripts/hooks/hook_action_score.txt");
    }

    std::string found;
    struct stat info;
    for (const std::string& path : paths) {
        if (stat(path.c_str(), &info) == 0) {
            found = path;
            break;
        }
    }
    if (found.empty()) {
        cache.initialized = true;
        cache.available = false;
        return false;
    }
    if (cache.available && cache.initialized && cache.mtime == info.st_mtime) {
        return true;
    }
    try {
        cache.program = ScriptParser::parse_file(found);
        cache.mtime = info.st_mtime;
        cache.available = true;
        cache.initialized = true;
        return true;
    } catch (const std::exception& error) {
        std::cerr << "[action-score-hook] " << found << ": "
                  << error.what() << std::endl;
        cache.initialized = true;
        cache.available = false;
        return false;
    }
}

}  // namespace

ActionSystem::ActionSystem()
    : owned_registry_(),
      owned_evaluator_(),
      owned_executor_(),
      registry_(&owned_registry_),
      evaluator_(&owned_evaluator_),
      executor_(&owned_executor_) {}

ActionSystem::ActionSystem(ActionRegistry& registry,
                           UtilityEvaluator& evaluator,
                           ActionExecutor& executor)
    : owned_registry_(),
      owned_evaluator_(),
      owned_executor_(),
      registry_(&registry),
      evaluator_(&evaluator),
      executor_(&executor) {}

bool ActionSystem::tick(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn,
                        double threshold) {
    bool executed_any = false;
    CityNotablesCache notables;
    notables.rebuild(ctx);
    ctx.rebuild_person_pressure_cache();
    // The coarse filter and 5-target cap are enabled only beyond the current
    // golden-world scale. This keeps the 21-kingdom baseline byte-identical
    // while preventing O(64^2) target scans in larger worlds.
    const bool large_scale = large_scale_world(kingdoms);
    const std::vector<ActionDescriptor> kingdom_actions =
        registry_->get_actions(ActionScope::KINGDOM);

    // Kingdom 层：只遍历国家 x 国家/本国城市，不做全实体笛卡尔积。
    for (Kingdom& actor : kingdoms) {
        if (!actor.alive) continue;
        std::vector<ActionCandidate> candidates;
        for (const ActionDescriptor& action : kingdom_actions) {
            if (action.target_scope == ActionTargetScope::KINGDOM) {
                if (action.id == "marry" && turn - actor.last_marriage_turn < 20) continue;
                if (action.id == "vassalize" && actor.is_vassal) continue;
                std::vector<Kingdom*> target_kingdoms;
                if (large_scale) {
                    std::vector<ScoredTarget> scored;
                    for (Kingdom& target : kingdoms) {
                        if (!target.alive || target.id == actor.id) continue;
                        if (action.id == "marry" &&
                            turn - target.last_marriage_turn < 20) {
                            continue;
                        }
                        if (action.id == "vassalize" &&
                            (target.is_vassal || target.overlord_kingdom_id >= 0)) {
                            continue;
                        }
                        if (!coarse_kingdom_relevant(ctx, actor, target)) continue;
                        scored.push_back(ScoredTarget{
                            target.id, coarse_kingdom_score(ctx, actor, target)});
                    }
                    keep_top(scored, MAX_ACTION_CANDIDATES);
                    for (const ScoredTarget& item : scored) {
                        Kingdom* target = find_kingdom(kingdoms, item.id);
                        if (target != nullptr) target_kingdoms.push_back(target);
                    }
                } else {
                    for (Kingdom& target : kingdoms) {
                        if (!target.alive || target.id == actor.id) continue;
                        if (action.id == "marry" &&
                            turn - target.last_marriage_turn < 20) {
                            continue;
                        }
                        if (action.id == "vassalize" &&
                            (target.is_vassal || target.overlord_kingdom_id >= 0)) {
                            continue;
                        }
                        target_kingdoms.push_back(&target);
                    }
                }
                for (Kingdom* target_ptr : target_kingdoms) {
                    Kingdom& target = *target_ptr;
                    const double raw = evaluator_->evaluate(action, actor, target, &ctx);
                    ActionCandidate candidate;
                    candidate.action = action;
                    candidate.target_id = target.id;
                    candidate.target_group_id = target.id;
                    candidate.target_scope = ActionTargetScope::KINGDOM;
                    candidate.utility = apply_script_interventions(
                        ctx, action, raw, ruler_of(ctx, actor), &actor, nullptr);
                    candidates.push_back(candidate);
                }
            } else if (action.target_scope == ActionTargetScope::SETTLEMENT) {
                if (action.id == "aid" && turn - actor.last_aid_turn < 10) {
                    continue;
                }
                if (action.id == "aid") {
                    std::vector<Settlement*> target_cities;
                    if (large_scale &&
                        actor.territory.settlements.size() > MAX_ACTION_CANDIDATES) {
                        std::vector<ScoredTarget> scored;
                        for (Settlement& city : actor.territory.settlements) {
                            if (city.population <= 0) continue;
                            scored.push_back(ScoredTarget{
                                city.id, UtilityEvaluator::settlement_pressure(
                                             city, &ctx, &actor)});
                        }
                        keep_top(scored, MAX_ACTION_CANDIDATES);
                        for (const ScoredTarget& item : scored) {
                            Settlement* city = find_city(actor, item.id);
                            if (city != nullptr) target_cities.push_back(city);
                        }
                    } else {
                        for (Settlement& city : actor.territory.settlements) {
                            if (city.population > 0) target_cities.push_back(&city);
                        }
                    }
                    for (Settlement* city_ptr : target_cities) {
                        Settlement& city = *city_ptr;
                        const double raw = evaluator_->evaluate(action, actor, city, &ctx);
                        ActionCandidate candidate;
                        candidate.action = action;
                        candidate.target_id = city.id;
                        candidate.target_group_id = actor.id;
                        candidate.target_scope = ActionTargetScope::SETTLEMENT;
                        candidate.utility = apply_script_interventions(
                            ctx, action, raw, notable_in_city(notables, city), &actor, &city);
                        candidates.push_back(candidate);
                    }
                } else {
                    // 屠城/劫掠/煽动异端只针对敌国城市；遍历范围仍是“国家 x 敌城”。
                    struct CityTarget { Settlement* city; Kingdom* kingdom; };
                    std::vector<CityTarget> target_cities;
                    for (Kingdom& target_kingdom : kingdoms) {
                        if (!target_kingdom.alive || target_kingdom.id == actor.id) continue;
                        for (Settlement& city : target_kingdom.territory.settlements) {
                            if (city.population <= 0) continue;
                            if (action.id == "incite_heresy" &&
                                turn < city.culture_clash_cooldown_until) {
                                continue;
                            }
                            target_cities.push_back(CityTarget{&city, &target_kingdom});
                        }
                    }
                    if (large_scale && target_cities.size() > MAX_ACTION_CANDIDATES) {
                        std::vector<ScoredTarget> scored;
                        for (const CityTarget& item : target_cities) {
                            scored.push_back(ScoredTarget{
                                item.city->id, coarse_city_score(*item.city)});
                        }
                        keep_top(scored, MAX_ACTION_CANDIDATES);
                        std::vector<CityTarget> limited;
                        for (const ScoredTarget& item : scored) {
                            for (const CityTarget& candidate : target_cities) {
                                if (candidate.city->id == item.id) {
                                    limited.push_back(candidate);
                                    break;
                                }
                            }
                        }
                        target_cities.swap(limited);
                    }
                    for (const CityTarget& item : target_cities) {
                        Settlement& city = *item.city;
                        Kingdom& target_kingdom = *item.kingdom;
                        const double raw = action.id == "incite_heresy"
                            ? evaluator_->evaluate(action, actor, city,
                                                   target_kingdom, &ctx)
                            : evaluator_->evaluate(action, actor, city, &ctx);
                        ActionCandidate candidate;
                        candidate.action = action;
                        candidate.target_id = city.id;
                        candidate.target_group_id = target_kingdom.id;
                        candidate.target_scope = ActionTargetScope::SETTLEMENT;
                        candidate.utility = apply_script_interventions(
                            ctx, action, raw, ruler_of(ctx, actor), &actor, &city);
                        candidates.push_back(candidate);
                    }
                }
            }
        }

        const ActionPlan plan = ActionCompositor::select(
            candidates, 40.0, &ActionComboRegistry::instance(), &ctx, &actor);
        if (!plan.has_primary() || plan.primary.utility < threshold) continue;

        ActionResult result;
        if (plan.has_secondary) {
            if (plan.external_combo) {
                result = execute_external_action_combo(plan, actor, ctx, turn,
                                                       &kingdoms, *executor_);
            } else {
                result = executor_->execute_combo(plan.primary, plan.secondary,
                                                  actor, ctx, turn, &kingdoms);
            }
            if (!result.executed) {
                result = executor_->execute_kingdom_action(
                    plan.primary, actor, ctx, turn, &kingdoms);
            }
        } else {
            result = executor_->execute_kingdom_action(
                plan.primary, actor, ctx, turn, &kingdoms);
        }
        if (result.executed) {
            executed_any = true;
            notables.rebuild(ctx);
            ctx.rebuild_person_pressure_cache();
        }
    }

    // Settlement 层：先收集高危城市，再逐个重新定位，避免扩容后引用失效。
    struct CityRef { int kingdom_id; int city_id; };
    std::vector<CityRef> high_risk_cities;
    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        for (const Settlement& city : kingdom.territory.settlements) {
            const double pressure = UtilityEvaluator::settlement_pressure(city, &ctx, &kingdom);
            if (city.population > 1000 || pressure > 60.0) {
                high_risk_cities.push_back(CityRef{kingdom.id, city.id});
            }
        }
    }

    const std::vector<ActionDescriptor> settlement_actions =
        registry_->get_actions(ActionScope::SETTLEMENT);
    for (const CityRef& ref : high_risk_cities) {
        Kingdom* kingdom = find_kingdom(kingdoms, ref.kingdom_id);
        if (kingdom == nullptr) continue;
        Settlement* city = nullptr;
        for (Settlement& candidate : kingdom->territory.settlements) {
            if (candidate.id == ref.city_id) { city = &candidate; break; }
        }
        if (city == nullptr || city->population <= 0) continue;
        if (turn - city->last_action_turn < 10) continue;

        BestAction best;
        for (const ActionDescriptor& action : settlement_actions) {
            if (action.target_scope == ActionTargetScope::KINGDOM) {
                const double raw = evaluator_->evaluate(action, *city, *kingdom, &ctx);
                BestAction candidate;
                candidate.action = &action;
                candidate.target_id = kingdom->id;
                candidate.utility = apply_script_interventions(
                    ctx, action, raw, notable_in_city(notables, *city), kingdom, city);
                if (better(candidate, best)) best = candidate;
            } else if (action.target_scope == ActionTargetScope::SETTLEMENT) {
                const double raw = evaluator_->evaluate(action, *city, *city, &ctx);
                BestAction candidate;
                candidate.action = &action;
                candidate.target_id = city->id;
                candidate.utility = apply_script_interventions(
                    ctx, action, raw, notable_in_city(notables, *city), kingdom, city);
                if (better(candidate, best)) best = candidate;
            }
        }
        if (best.action == nullptr || best.utility < threshold) continue;

        city->last_action_turn = turn;
        if (best.action->target_scope == ActionTargetScope::KINGDOM) {
            if (executor_->execute(*best.action, *city, *kingdom, ctx, turn, &kingdoms).executed) {
                executed_any = true;
                notables.rebuild(ctx);
                ctx.rebuild_person_pressure_cache();
            }
        } else {
            if (executor_->execute(*best.action, *city, *city, ctx, turn, &kingdoms).executed) {
                executed_any = true;
                notables.rebuild(ctx);
                ctx.rebuild_person_pressure_cache();
            }
        }
    }

    // Person 层：重臣/将领与高压平民代表共享动作总线；每国最多处理 10 人。
    struct PersonRef { int id; int kingdom_id; double score; };
    std::map<int, std::vector<PersonRef>> top_people;
    for (const Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id < 0) continue;
        if (person.is_commoner && !person.is_commoner_representative) continue;
        double score = person.martial + person.pressure * 0.5 +
                       person.education * 20.0 + person.led_troops * 0.1 +
                       (person.is_scholar ? 15.0 : 0.0);
        if (person.is_commoner_representative) {
            // 平民代表只有 1~2 人/城，给高压力者稳定的入池权重，避免被重臣淹没。
            score += 120.0 + person.pressure * 1.5;
        }
        top_people[person.kingdom_id].push_back(PersonRef{person.id, person.kingdom_id, score});
    }
    for (auto& entry : top_people) {
        const auto order = [](const PersonRef& a, const PersonRef& b) {
            if (std::abs(a.score - b.score) > 1e-9) return a.score > b.score;
            return a.id < b.id;
        };
        if (entry.second.size() > 10) {
            std::partial_sort(entry.second.begin(), entry.second.begin() + 10,
                              entry.second.end(), order);
            entry.second.resize(10);
        } else {
            std::sort(entry.second.begin(), entry.second.end(), order);
        }
    }

    const std::vector<ActionDescriptor> person_actions =
        registry_->get_actions(ActionScope::PERSON);
    for (auto& entry : top_people) {
        Kingdom* actor_kingdom = find_kingdom(kingdoms, entry.first);
        if (actor_kingdom == nullptr) continue;
        for (const PersonRef& ref : entry.second) {
            Person* actor = ctx.find_person(ref.id);
            if (actor == nullptr || !actor->is_alive) continue;
            if (turn - actor->last_action_turn < 20) continue;
            if (turn - actor_kingdom->last_person_action_turn < 10) continue;

            const bool commoner = actor->is_commoner_representative;
            bool person_executed = false;
            BestAction best;
            for (const ActionDescriptor& action : person_actions) {
                if (commoner) {
                    if (action.id == "riot" &&
                        action.target_scope == ActionTargetScope::SETTLEMENT) {
                        Settlement* city = find_city(*actor_kingdom, actor->settlement_id);
                        if (city == nullptr) continue;
                        const double raw = evaluator_->evaluate(action, *actor, *city, &ctx);
                        BestAction candidate;
                        candidate.action = &action;
                        candidate.target_id = city->id;
                        candidate.target_scope = ActionTargetScope::SETTLEMENT;
                        candidate.utility = apply_script_interventions(
                            ctx, action, raw, actor, actor_kingdom, city);
                        if (better(candidate, best)) best = candidate;
                    } else if (action.id == "madness_rampage" &&
                               (action.target_scope == ActionTargetScope::SETTLEMENT ||
                                action.target_scope == ActionTargetScope::PERSON_OR_SETTLEMENT)) {
                        Settlement* city = find_city(*actor_kingdom, actor->settlement_id);
                        if (city == nullptr) continue;
                        const double raw = evaluator_->evaluate(action, *actor, *city, &ctx);
                        BestAction candidate;
                        candidate.action = &action;
                        candidate.target_id = city->id;
                        candidate.target_scope = ActionTargetScope::SETTLEMENT;
                        candidate.utility = apply_script_interventions(
                            ctx, action, raw, actor, actor_kingdom, city);
                        if (better(candidate, best)) best = candidate;
                    } else if (action.id == "martyrdom" &&
                               action.target_scope == ActionTargetScope::KINGDOM) {
                        const double raw = evaluator_->evaluate(
                            action, *actor, *actor_kingdom, &ctx);
                        BestAction candidate;
                        candidate.action = &action;
                        candidate.target_id = actor_kingdom->id;
                        candidate.utility = apply_script_interventions(
                            ctx, action, raw, actor, actor_kingdom, nullptr);
                        if (better(candidate, best)) best = candidate;
                    } else if (action.id == "petition" &&
                               action.target_scope == ActionTargetScope::KINGDOM) {
                        const double raw = evaluator_->evaluate(
                            action, *actor, *actor_kingdom, &ctx);
                        BestAction candidate;
                        candidate.action = &action;
                        candidate.target_id = actor_kingdom->id;
                        candidate.utility = apply_script_interventions(
                            ctx, action, raw, actor, actor_kingdom, nullptr);
                        if (better(candidate, best)) best = candidate;
                    } else if (action.id == "join_rebellion" &&
                               action.target_scope == ActionTargetScope::KINGDOM) {
                        if (actor->pressure < 50.0) continue;
                        for (Kingdom& target : kingdoms) {
                            if (!target.alive || target.id == actor_kingdom->id) continue;
                            if (!SystemCalc::kingdoms_share_border(
                                    ctx, *actor_kingdom, target)) continue;
                            const double raw = evaluator_->evaluate(
                                action, *actor, target, &ctx);
                            BestAction candidate;
                            candidate.action = &action;
                            candidate.target_id = target.id;
                            candidate.utility = apply_script_interventions(
                                ctx, action, raw, actor, &target, nullptr);
                            if (better(candidate, best)) best = candidate;
                        }
                    } else if (action.id == "create_art" &&
                               action.target_scope == ActionTargetScope::SETTLEMENT &&
                               (actor->is_scholar || actor->education >= 0.6)) {
                        Settlement* city = find_city(*actor_kingdom, actor->settlement_id);
                        if (city == nullptr) continue;
                        const double raw = evaluator_->evaluate(
                            action, *actor, *city, &ctx, actor_kingdom);
                        BestAction candidate;
                        candidate.action = &action;
                        candidate.target_id = city->id;
                        candidate.target_scope = ActionTargetScope::SETTLEMENT;
                        candidate.utility = apply_script_interventions(
                            ctx, action, raw, actor, actor_kingdom, city);
                        if (better(candidate, best)) best = candidate;
                    }
                    continue;
                }

                if (action.id == "create_art" &&
                    action.target_scope == ActionTargetScope::SETTLEMENT) {
                    Settlement* city = find_city(*actor_kingdom, actor->settlement_id);
                    if (city == nullptr) continue;
                    const double raw = evaluator_->evaluate(
                        action, *actor, *city, &ctx, actor_kingdom);
                    BestAction candidate;
                    candidate.action = &action;
                    candidate.target_id = city->id;
                    candidate.target_scope = ActionTargetScope::SETTLEMENT;
                    candidate.utility = apply_script_interventions(
                        ctx, action, raw, actor, actor_kingdom, city);
                    if (better(candidate, best)) best = candidate;
                    continue;
                }
                if (action.id == "petition" || action.id == "join_rebellion" ||
                    (action.id == "riot" &&
                     action.actor_scope == ActionScope::PERSON)) {
                    continue;
                }
                if (action.target_scope == ActionTargetScope::PERSON ||
                    action.target_scope == ActionTargetScope::PERSON_OR_SETTLEMENT) {
                    if (action.id != "assassinate" &&
                        action.id != "madness_rampage") {
                        continue;
                    }
                    std::vector<Person*> targets;
                    for (const auto& other : top_people) {
                        if (other.first == actor->kingdom_id) continue;
                        for (const PersonRef& target_ref : other.second) {
                            Person* target = ctx.find_person(target_ref.id);
                            if (target != nullptr && target->is_alive) {
                                targets.push_back(target);
                            }
                        }
                    }
                    if (large_scale && targets.size() > MAX_ACTION_CANDIDATES) {
                        std::vector<ScoredTarget> scored;
                        for (const Person* target : targets) {
                            scored.push_back(ScoredTarget{
                                target->id, coarse_person_score(*target)});
                        }
                        keep_top(scored, MAX_ACTION_CANDIDATES);
                        std::vector<Person*> limited;
                        for (const ScoredTarget& item : scored) {
                            Person* target = ctx.find_person(item.id);
                            if (target != nullptr && target->is_alive) {
                                limited.push_back(target);
                            }
                        }
                        targets.swap(limited);
                    }
                    for (Person* target : targets) {
                        const double raw = evaluator_->evaluate(action, *actor, *target, &ctx);
                        BestAction candidate;
                        candidate.action = &action;
                        candidate.target_id = target->id;
                        candidate.target_scope = ActionTargetScope::PERSON;
                        candidate.utility = apply_script_interventions(
                            ctx, action, raw, actor, actor_kingdom, nullptr);
                        if (better(candidate, best)) best = candidate;
                    }
                    if (action.target_scope == ActionTargetScope::PERSON_OR_SETTLEMENT) {
                        Settlement* city = find_city(*actor_kingdom, actor->settlement_id);
                        if (city != nullptr) {
                            const double raw = evaluator_->evaluate(
                                action, *actor, *city, &ctx);
                            BestAction candidate;
                            candidate.action = &action;
                            candidate.target_id = city->id;
                            candidate.target_scope = ActionTargetScope::SETTLEMENT;
                            candidate.utility = apply_script_interventions(
                                ctx, action, raw, actor, actor_kingdom, city);
                            if (better(candidate, best)) best = candidate;
                        }
                    }
                } else if (action.target_scope == ActionTargetScope::SETTLEMENT) {
                    if (action.id != "madness_rampage") continue;
                    Settlement* city = find_city(*actor_kingdom, actor->settlement_id);
                    if (city == nullptr) continue;
                    const double raw = evaluator_->evaluate(action, *actor, *city, &ctx);
                    BestAction candidate;
                    candidate.action = &action;
                    candidate.target_id = city->id;
                    candidate.target_scope = ActionTargetScope::SETTLEMENT;
                    candidate.utility = apply_script_interventions(
                        ctx, action, raw, actor, actor_kingdom, city);
                    if (better(candidate, best)) best = candidate;
                } else if (action.target_scope == ActionTargetScope::KINGDOM) {
                    if (action.id == "usurp") {
                        if (actor->id == actor_kingdom->ruler.person_id) continue;
                        const double raw = evaluator_->evaluate(
                            action, *actor, *actor_kingdom, &ctx);
                        BestAction candidate;
                        candidate.action = &action;
                        candidate.target_id = actor_kingdom->id;
                        candidate.utility = apply_script_interventions(
                            ctx, action, raw, actor, actor_kingdom, nullptr);
                        if (better(candidate, best)) best = candidate;
                    } else if (action.id == "flee") {
                        if (actor->id == actor_kingdom->ruler.person_id) continue;
                        for (Kingdom& target : kingdoms) {
                            if (!target.alive || target.id == actor_kingdom->id) continue;
                            if (!SystemCalc::kingdoms_share_border(
                                    ctx, *actor_kingdom, target)) continue;
                            if (SystemCalc::at_war(ctx, *actor_kingdom, target)) continue;
                            const double raw = evaluator_->evaluate(
                                action, *actor, target, &ctx);
                            BestAction candidate;
                            candidate.action = &action;
                            candidate.target_id = target.id;
                            candidate.utility = apply_script_interventions(
                                ctx, action, raw, actor, &target, nullptr);
                            if (better(candidate, best)) best = candidate;
                        }
                    } else if (action.id == "martyrdom" ||
                               action.id == "desert_and_plunder") {
                        if (actor->kingdom_id != actor_kingdom->id) continue;
                        const double raw = evaluator_->evaluate(
                            action, *actor, *actor_kingdom, &ctx);
                        BestAction candidate;
                        candidate.action = &action;
                        candidate.target_id = actor_kingdom->id;
                        candidate.utility = apply_script_interventions(
                            ctx, action, raw, actor, actor_kingdom, nullptr);
                        if (better(candidate, best)) best = candidate;
                    }
                }
            }
            if (best.action == nullptr || best.utility < threshold) continue;

            actor->last_action_turn = turn;
            actor_kingdom->last_person_action_turn = turn;
            if (best.target_scope == ActionTargetScope::PERSON) {
                Person* target = ctx.find_person(best.target_id);
                if (target == nullptr || !target->is_alive) continue;
                if (executor_->execute(*best.action, *actor, *target, ctx, turn, &kingdoms).executed) {
                    executed_any = true;
                    person_executed = true;
                }
            } else if (best.target_scope == ActionTargetScope::SETTLEMENT) {
                Settlement* target = find_city(*actor_kingdom, best.target_id);
                if (target == nullptr) continue;
                if (executor_->execute(*best.action, *actor, *target, ctx, turn, &kingdoms).executed) {
                    executed_any = true;
                    person_executed = true;
                }
            } else {
                Kingdom* target = find_kingdom(kingdoms, best.target_id);
                if (target == nullptr) continue;
                if (executor_->execute(*best.action, *actor, *target, ctx, turn, &kingdoms).executed) {
                    executed_any = true;
                    person_executed = true;
                }
            }
            if (person_executed) {
                notables.rebuild(ctx);
                ctx.rebuild_person_pressure_cache();
            }
        }
    }
    return executed_any;
}

double ActionSystem::apply_script_interventions(GameContext& ctx,
                                                const ActionDescriptor& action,
                                                double score,
                                                const Person* person,
                                                const Kingdom* kingdom,
                                                const Settlement* settlement) {
    (void)settlement;
    ActionScoreHookCache& cache = action_score_hook();
    if (!ensure_action_score_hook(cache)) return score;

    static ScriptEngine engine;
    engine.set_context(&ctx);
    engine.set_script_id("hook_action_score");
    engine.resolver().begin_action_score(action.id, score);
    try {
        engine.run_program(cache.program,
                           const_cast<Person*>(person),
                           const_cast<Kingdom*>(kingdom));
    } catch (const std::exception& error) {
        std::cerr << "[action-score-hook] run failed: " << error.what() << std::endl;
    }
    const double modified = engine.resolver().action_score();
    engine.resolver().end_action_score();
    return modified;
}

bool ActionSystem::run_action_tick(GameContext& ctx,
                                   std::vector<Kingdom>& kingdoms,
                                   int turn,
                                   double threshold) {
    ActionSystem system;
    return system.tick(ctx, kingdoms, turn, threshold);
}

namespace {

void break_vassal(GameContext& ctx, Kingdom& vassal, Kingdom& overlord,
                  int turn, const std::string& reason) {
    const int parent_event_id = vassal.vassalized_by_event_id;
    vassal.is_vassal = false;
    vassal.overlord_kingdom_id = -1;
    vassal.vassalized_by_event_id = -1;
    vassal.politics.stability = std::max(0.0, vassal.politics.stability - 10.0);

    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                      vassal.id,
                      "【附庸独立】" + vassal.name + " 撕毁与 " +
                          overlord.name + " 的附庸条约：" + reason,
                      true);
    event.involved_kingdom_ids = {overlord.id, vassal.id};
    event.parent_event_id = parent_event_id;
    const int event_id = ctx.push_global_event(event);
    declare_war(ctx, vassal, overlord, turn, event_id);
}

}  // namespace

void ActionSystem::process_vassal_obedience(GameContext& ctx,
                                            std::vector<Kingdom>& kingdoms,
                                            int turn) {
    for (Kingdom& vassal : kingdoms) {
        if (!vassal.alive || !vassal.is_vassal) continue;
        Kingdom* overlord = find_kingdom(kingdoms, vassal.overlord_kingdom_id);
        if (overlord == nullptr || overlord == &vassal) {
            vassal.is_vassal = false;
            vassal.overlord_kingdom_id = -1;
            vassal.vassalized_by_event_id = -1;
            continue;
        }

        for (Person& person : ctx.persons) {
            if (!person.is_alive || person.kingdom_id != vassal.id ||
                person.is_commoner) {
                continue;
            }
            person.revanchism += Balance::VASSAL_REVANCHISM_PER_TURN;
        }

        const double required_army =
            vassal.military.army() * Balance::VASSAL_GARRISON_RATIO +
            static_cast<double>(vassal.territory.settlements.size()) *
                Balance::VASSAL_GARRISON_FLAT;
        if (overlord->economy.treasury < Balance::VASSAL_MIN_OVERLORD_TREASURY) {
            break_vassal(ctx, vassal, *overlord, turn, "宗主国库枯竭，驻军欠饷");
            continue;
        }
        if (overlord->military.army() < required_army) {
            break_vassal(ctx, vassal, *overlord, turn, "宗主常备军不足以维持驻军");
        }
    }
}

void ActionSystem::process_ruined_settlements(GameContext& ctx,
                                              std::vector<Kingdom>& kingdoms,
                                              int turn) {
    for (Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        for (Settlement& city : kingdom.territory.settlements) {
            if (!city.ruined || city.rebuild_cost <= 0.0) continue;
            if (kingdom.economy.treasury < city.rebuild_cost) continue;
            kingdom.economy.treasury -= city.rebuild_cost;
            city.ruined = false;
            city.rebuild_cost = 0.0;
            city.population = std::max(20, city.population);
            city.sync_age_groups_to_population(ctx);
            city.happiness = std::max(city.happiness, 50.0);
            PersonSystem::push_local_issue(city, "重建：废墟被清理，幸存者开始返回。");
            auto record = ctx.trade.records.find(city.id);
            if (record != ctx.trade.records.end()) {
                record->second.ruined = false;
                record->second.last_calc_turn = -1;
            }
        }
    }
}

void ActionSystem::process_vassal_tribute(GameContext& ctx,
                                          std::vector<Kingdom>& kingdoms,
                                          int turn) {
    process_vassal_obedience(ctx, kingdoms, turn);
    for (Kingdom& vassal : kingdoms) {
        if (!vassal.alive || !vassal.is_vassal) continue;
        Kingdom* overlord = find_kingdom(kingdoms, vassal.overlord_kingdom_id);
        if (overlord == nullptr || overlord == &vassal) {
            vassal.is_vassal = false;
            vassal.overlord_kingdom_id = -1;
            vassal.vassalized_by_event_id = -1;
            continue;
        }

        double requested = 0.0;
        for (Settlement& settlement : vassal.territory.settlements) {
            const double tribute = std::max(0.0, settlement.local_treasury) * 0.2;
            settlement.local_treasury =
                std::max(0.0, settlement.local_treasury - tribute);
            requested += tribute;
        }
        const double due = std::min(requested, std::max(0.0, vassal.economy.treasury));
        if (due <= 1e-9) continue;
        vassal.economy.treasury -= due;
        overlord->economy.treasury = std::min(MAX_GOLD, overlord->economy.treasury + due);

        std::map<std::string, std::string> args = {
            {"vassal", vassal.name},
            {"overlord", overlord->name},
            {"amount", std::to_string(static_cast<int>(due + 0.5))}
        };
        const std::string text = NarrativeTranslator::get_narrative_random(
            "ma.effect.vassal_tribute",
            static_cast<std::uint64_t>(turn * 131 + vassal.id * 17 + overlord->id),
            args);
        EventRecord event(turn, format_time(turn), EventType::ECONOMIC,
                          overlord->id, text, true);
        event.involved_kingdom_ids = {overlord->id, vassal.id};
        event.parent_event_id = vassal.vassalized_by_event_id;
        ctx.push_global_event(event);
    }
}
