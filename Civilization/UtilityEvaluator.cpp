#include "UtilityEvaluator.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "CultureWeight.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "SystemCalc.h"

namespace {

const Person* ruler_person(const Kingdom& kingdom, const GameContext* ctx) {
    if (ctx == nullptr || kingdom.ruler.person_id < 0) return nullptr;
    return ctx->find_person(kingdom.ruler.person_id);
}

double value_of(const Person& person, const std::string& key, double fallback) {
    const auto found = person.values.find(key);
    return found == person.values.end() ? fallback : found->second;
}

bool hates_kingdom(const Person& person, int kingdom_id) {
    const auto found = person.kingdom_relations.find(kingdom_id);
    return found != person.kingdom_relations.end() && found->second < -10.0;
}

bool hates_person(const Person& person, int person_id) {
    const auto found = person.relations.find(person_id);
    return found != person.relations.end() && found->second < -10.0;
}

bool are_allies(const GameContext* ctx, int a, int b) {
    if (ctx == nullptr || a < 0 || b < 0 ||
        a >= static_cast<int>(ctx->allianceMatrix.size()) ||
        b >= static_cast<int>(ctx->allianceMatrix[a].size())) {
        return false;
    }
    return ctx->allianceMatrix[a][b];
}

// CR-2: 情绪与创伤作为乘数。低落情绪压低常规合作动作，却放大极端动作；
// 每一条永久创伤都会削弱理性计算。
double psychology_scale(const Person* person, bool extreme) {
    if (person == nullptr) return 1.0;
    const double mood = std::max(0.0, std::min(100.0, static_cast<double>(person->mood)));
    double scale = extreme ? (1.0 + (50.0 - mood) * 0.006)
                           : (0.6 + mood * 0.008);
    scale *= std::max(0.6, 1.0 - static_cast<double>(person->traumas.size()) * 0.04);
    return std::max(0.4, std::min(1.5, scale));
}

double clamp_person_utility(const Person& actor, const std::string& action_id,
                            double utility) {
    // 崩溃状态下，只有鱼死网破可以拿满分；其他动作统一让位。
    if (UtilityEvaluator::is_insane(actor) && action_id != "madness_rampage") {
        utility = std::min(utility, 99.0);
    }
    return UtilityEvaluator::clamp_utility(utility);
}

bool madness_ready(const Person& person) {
    return person.is_alive && person.mood < 15 && person.pressure > 85.0;
}

bool martyrdom_ready(const Person& person, const Kingdom& kingdom) {
    if (!person.is_alive || person.kingdom_id != kingdom.id) return false;
    const double faith = value_of(person, "faith", 0.5);
    const double honor = value_of(person, "honor", 0.5);
    const bool deep_trauma = !person.traumas.empty() || person.mood < 25;
    const bool different_faith =
        person.religion_type != kingdom.politics.religion_type;
    const bool commoner_sacrifice =
        person.is_commoner_representative && person.pressure > 80.0;
    return deep_trauma && (different_faith || commoner_sacrifice) &&
           (faith >= 0.8 || honor >= 0.9 || commoner_sacrifice);
}

bool desert_ready(const Person& person, const Kingdom& kingdom) {
    return person.is_alive && person.kingdom_id == kingdom.id &&
           person.id != kingdom.ruler.person_id &&
           person.led_troops > 0.0 && person.loyalty < 10.0 &&
           kingdom.military.unpaid_turns >= 3;
}

bool has_trauma_tag(const Person& person, const char* needle) {
    for (const std::string& tag : person.traumas) {
        if (tag.find(needle) != std::string::npos) return true;
    }
    return false;
}

}  // namespace

bool UtilityEvaluator::is_insane(const Person& person) {
    return person.is_alive && person.mood < 10 && person.pressure > 80.0;
}

double UtilityEvaluator::clamp_utility(double value) {
    return std::max(0.0, std::min(100.0, value));
}

int UtilityEvaluator::shared_memory_count(const std::vector<int>& a,
                                          const std::vector<int>& b) {
    std::set<int> first(a.begin(), a.end());
    int shared = 0;
    for (int id : b) {
        if (first.count(id) > 0) ++shared;
    }
    return shared;
}

int UtilityEvaluator::shared_memory_count(const Person& a, const Person& b) {
    return shared_memory_count(a.memory_event_ids, b.memory_event_ids);
}

double UtilityEvaluator::max_commander_aggression(const Kingdom& kingdom) {
    double result = 0.0;
    for (const Commander& commander : kingdom.military.commanders) {
        if (commander.active) result = std::max(result, commander.aggression);
    }
    return result;
}

bool UtilityEvaluator::economy_collapsed(const Kingdom& kingdom) {
    return kingdom.economy.treasury < 0.0 || kingdom.politics.stability < 20.0;
}

bool UtilityEvaluator::religion_differs(const Kingdom& actor, const Kingdom& target) {
    return actor.politics.religion_type != target.politics.religion_type;
}

bool UtilityEvaluator::has_high_weight_heretic_city(const Kingdom& kingdom) {
    const double threshold =
        std::max(80.0, culture_weight_separatist_threshold(kingdom));
    for (const Settlement& settlement : kingdom.territory.settlements) {
        if (settlement.local_religions.empty()) continue;
        const double heresy = CultureWeightSystem::heresy_rate(
            settlement, kingdom.politics.religion_type);
        if (heresy >= 0.5 &&
            CultureWeightSystem::settlement_weight(settlement) >= threshold) {
            return true;
        }
    }
    return false;
}

double UtilityEvaluator::evaluate(const ActionDescriptor& action,
                                  const Kingdom& actor,
                                  const Kingdom& target,
                                  const GameContext* ctx) const {
    const double actor_army = std::max(0.0, actor.military.army());
    const double target_army = std::max(0.0, target.military.army());
    double ratio = target_army > 0.0 ? actor_army / target_army : 3.0;
    ratio = std::max(0.0, std::min(3.0, ratio));

    const double aggression = max_commander_aggression(actor);
    const double stability = actor.politics.stability;
    const double treasury = actor.economy.treasury;
    const bool collapsed = economy_collapsed(target);
    const bool heathen = religion_differs(actor, target);
    const bool heretic_city = has_high_weight_heretic_city(target);
    const Person* actor_ruler = ruler_person(actor, ctx);
    const Person* target_ruler = ruler_person(target, ctx);
    const int shared_memories = (actor_ruler != nullptr && target_ruler != nullptr)
        ? shared_memory_count(*actor_ruler, *target_ruler) : 0;
    const bool actor_insane = actor_ruler != nullptr && is_insane(*actor_ruler);
    const double honor = actor_ruler == nullptr ? 0.5 : value_of(*actor_ruler, "honor", 0.5);
    const double vengeance = actor_ruler == nullptr ? 0.0
        : value_of(*actor_ruler, "vengeance", 0.0);
    const bool allied = are_allies(ctx, actor.id, target.id);

    if (honor >= 0.999 && action.id == "declare_war" && allied) return 0.0;

    double utility = action.base_utility;
    if (action.id == "vassalize") {
        const double upkeep = std::max(0.0, treasury) *
                              Balance::VASSAL_UPKEEP_RATIO;
        const double reserve = std::max(0.0, treasury) - upkeep;
        const double required_army =
            target.military.army() * Balance::VASSAL_GARRISON_RATIO +
            static_cast<double>(target.territory.settlements.size()) *
                Balance::VASSAL_GARRISON_FLAT;
        // 付不起驻军费或没有足够常备军时，附庸只会立刻反叛。
        if (reserve < Balance::VASSAL_MIN_OVERLORD_TREASURY ||
            actor.military.army() < required_army) {
            return 0.0;
        }
        if (actor_insane) utility -= 30.0;
        utility += ratio * 20.0;
        if (collapsed) utility += 30.0;
        if (heathen) utility -= 20.0;
        if (heretic_city) utility -= 10.0;
        utility += aggression * 8.0;
        utility += (stability - 50.0) * 0.2;
        utility += std::min(15.0, reserve * 0.02);
        utility += std::min(10.0, (actor.military.army() - required_army) * 0.05);
        utility -= shared_memories * 4.0;
    } else if (action.id == "marry") {
        if (actor_insane) utility -= 30.0;
        utility += heathen ? -15.0 : 15.0;
        utility += (stability - 50.0) * 0.2;
        utility += (target.politics.stability - 50.0) * 0.1;
        utility += aggression * 2.0;
        utility -= shared_memories * 2.0;
    } else if (action.id == "declare_war") {
        if (actor_ruler != nullptr && hates_kingdom(*actor_ruler, target.id)) {
            utility += vengeance * 30.0;
        }
        if (actor_insane) utility += 40.0;
        utility += ratio * 15.0;
        utility += aggression * 20.0;
        if (collapsed) utility += 10.0;
        if (heathen) utility += 5.0;
        if (heretic_city) utility += 5.0;
        if (ctx != nullptr && target.massacre_notoriety_until > ctx->current_turn &&
            SystemCalc::kingdoms_share_border(*ctx, actor, target)) {
            // CR-4: 屠城者的邻国被“文明之敌”状态激怒，宣战意愿直接抬升。
            utility += 50.0;
        }
        utility += (stability - 50.0) * 0.2;
        utility += treasury > 0.0 ? 3.0 : -8.0;
        utility += shared_memories * 3.0;
        if (ctx != nullptr && ctx->current_season == Season::WINTER) {
            utility -= 18.0;  // 冬季行军艰难，AI 不愿开辟新战场。
        }
    } else {
        // 未注册的自定义动作只使用基础效用与稳定度/国力修正。
        utility += (stability - 50.0) * 0.1;
        utility += ratio * 2.0;
    }
    utility *= psychology_scale(actor_ruler, action.id == "declare_war");
    return clamp_utility(utility);
}

double UtilityEvaluator::settlement_pressure(const Settlement& city,
                                            const GameContext* ctx,
                                            const Kingdom* kingdom) {
    double person_sum = 0.0;
    int person_count = 0;
    if (ctx != nullptr) {
        const auto& cache = ctx->person_pressure_cache();
        const auto found = cache.find(city.id);
        if (found != cache.end()) {
            person_sum = found->second.first;
            person_count = found->second.second;
        }
    }
    const double person_pressure = person_count > 0
        ? person_sum / static_cast<double>(person_count) : 0.0;
    const double unrest = std::max(0.0, 100.0 - city.happiness) * 0.5 +
                          static_cast<double>(city.local_issues.size()) * 8.0;
    double religious_pressure = 0.0;
    if (kingdom != nullptr) {
        religious_pressure =
            CultureWeightSystem::heresy_rate(city, kingdom->politics.religion_type) * 100.0;
    }
    return std::max(0.0, std::min(100.0,
        std::max(person_pressure, std::max(unrest, religious_pressure))));
}

double UtilityEvaluator::evaluate(const ActionDescriptor& action,
                                  const Settlement& actor,
                                  const Kingdom& target,
                                  const GameContext* ctx) const {
    if (action.id != "secede") return action.base_utility;
    if (actor.is_capital || target.territory.settlements.size() <= 1) return 0.0;
    const double heresy = CultureWeightSystem::heresy_rate(
        actor, target.politics.religion_type);
    const double pressure = settlement_pressure(actor, ctx, &target);
    const double culture_gap = CultureWeightSystem::culture_diff_to_capital(target, actor);
    const double garrison = std::max(0.0, actor.garrison);
    // 独立不是单纯不满，而是“地方共同体已经形成”：给政治门槛一个固定底盘。
    double utility = 25.0;
    utility += heresy * 30.0;
    utility += pressure * 0.5;
    utility += culture_gap * 20.0;
    utility -= std::min(30.0, garrison * 0.15);
    return clamp_utility(utility);
}

double UtilityEvaluator::evaluate(const ActionDescriptor& action,
                                  const Settlement& actor,
                                  const Settlement& target,
                                  const GameContext* ctx) const {
    (void)target;
    if (action.id != "riot") return action.base_utility;
    const double pressure = settlement_pressure(actor, ctx, nullptr);
    const double garrison = std::max(0.0, actor.garrison);
    double utility = 5.0;
    utility += pressure * 0.8;
    utility += std::max(0.0, 100.0 - actor.happiness) * 0.2;
    utility -= std::min(20.0, garrison * 0.1);
    return clamp_utility(utility);
}

double UtilityEvaluator::evaluate(const ActionDescriptor& action,
                                  const Person& actor,
                                  const Kingdom& target,
                                  const GameContext* ctx) const {
    const bool insane = is_insane(actor);
    if (action.id == "madness_rampage") return 0.0;
    if (action.id == "martyrdom") {
        if (!martyrdom_ready(actor, target)) return 0.0;
        const double faith = value_of(actor, "faith", 0.5);
        const double honor = value_of(actor, "honor", 0.5);
        double utility = 92.0 + faith * 8.0 + honor * 5.0 +
                         static_cast<double>(actor.traumas.size()) * 2.0;
        if (actor.is_commoner_representative) utility += 5.0;
        return clamp_person_utility(actor, action.id, utility);
    }
    if (action.id == "desert_and_plunder") {
        if (!desert_ready(actor, target)) return 0.0;
        double utility = 85.0 + (10.0 - actor.loyalty) * 2.0 +
                         target.military.unpaid_turns * 3.0 +
                         std::min(10.0, std::max(0.0, actor.led_troops) * 0.1);
        return clamp_person_utility(actor, action.id, utility);
    }
    if (action.id == "petition") {
        if (insane) return 0.0;
        if (!actor.is_commoner_representative || actor.kingdom_id != target.id) {
            return 0.0;
        }
        const Settlement* city = nullptr;
        for (const Settlement& settlement : target.territory.settlements) {
            if (settlement.id == actor.settlement_id) {
                city = &settlement;
                break;
            }
        }
        if (city == nullptr || actor.pressure < 30.0) return 0.0;
        double utility = 45.0 + actor.pressure * 0.65;
        utility += std::max(0.0, 60.0 - city->happiness) * 0.4;
        utility += std::max(0.0, 50.0 - target.politics.legitimacy) * 0.2;
        utility -= target.politics.stability * 0.08;
        if (actor.pressure >= 80.0) utility -= 15.0;
        utility *= psychology_scale(&actor, false);
        return clamp_person_utility(actor, action.id, utility);
    }
    if (action.id == "join_rebellion") {
        if (!actor.is_commoner_representative ||
            actor.kingdom_id == target.id) {
            return 0.0;
        }
        const bool heretic_target = target.politics.has_heresy ||
            has_high_weight_heretic_city(target);
        if (!heretic_target && target.politics.stability >= 45.0) return 0.0;
        if (actor.pressure < 50.0) return 0.0;
        double utility = 35.0 + actor.pressure * 0.55;
        utility += std::max(0.0, 100.0 - target.politics.stability) * 0.25;
        utility += heretic_target ? 20.0 : 0.0;
        utility += std::max(0.0, 100.0 - actor.loyalty) * 0.15;
        if (insane) utility += 30.0;
        utility *= psychology_scale(&actor, true);
        return clamp_person_utility(actor, action.id, utility);
    }
    if (action.id == "usurp") {
        if (actor.id == target.ruler.person_id || actor.kingdom_id != target.id) return 0.0;
        const Person* ruler = ruler_person(target, ctx);
        const double ruler_prestige = ruler == nullptr ? 0.0
            : ruler->martial * 0.3 + target.politics.legitimacy * 0.3 +
              target.politics.stability * 0.2 + ruler->prestige * 0.5;
        double utility = 5.0;
        utility += std::max(0.0, actor.pressure) * 0.6;
        utility += std::max(0.0, actor.led_troops) * 1.5;
        utility += actor.martial * 0.2 + actor.prestige * 0.4;
        utility -= ruler_prestige;
        if (insane) utility += 40.0;
        utility *= psychology_scale(&actor, true);
        return clamp_person_utility(actor, action.id, utility);
    }
    if (action.id == "flee") {
        if (actor.kingdom_id == target.id) return 0.0;
        double utility = 5.0;
        utility += std::max(0.0, actor.pressure) * 0.5;
        utility += std::max(0.0, 100.0 - actor.loyalty) * 0.4;
        utility += actor.is_scholar ? 20.0 : 0.0;
        utility += target.politics.stability * 0.1;
        if (insane) utility -= 20.0;
        utility *= psychology_scale(&actor, false);
        return clamp_person_utility(actor, action.id, utility);
    }
    return action.base_utility;
}

double UtilityEvaluator::evaluate(const ActionDescriptor& action,
                                  const Person& actor,
                                  const Settlement& target,
                                  const GameContext* ctx,
                                  const Kingdom* actor_kingdom) const {
    (void)ctx;
    if (action.id == "madness_rampage") {
        return madness_ready(actor) && target.population > 0 ? 100.0 : 0.0;
    }
    if (action.id == "create_art") {
        if (!actor.is_alive || target.population <= 0 || target.ruined) return 0.0;
        const double treasury = actor_kingdom != nullptr
            ? std::max(0.0, actor_kingdom->economy.treasury)
            : std::max(0.0, target.local_treasury);
        if (treasury < Balance::ART_CREATION_MIN_TREASURY) return 0.0;

        const bool massacre =
            has_trauma_tag(actor, "屠城") || has_trauma_tag(actor, "屠杀") ||
            has_trauma_tag(actor, "焚城") || has_trauma_tag(actor, "极度血腥");
        const double trauma_pull =
            static_cast<double>(actor.traumas.size()) *
                Balance::ART_TRAUMA_UTILITY_PER_TAG +
            (massacre ? Balance::ART_MASSACRE_TRAUMA_UTILITY : 0.0) +
            std::max(0, 50 - actor.mood) * Balance::ART_LOW_MOOD_UTILITY_SCALE +
            std::max(0.0, actor.pressure - 50.0) *
                Balance::ART_PRESSURE_UTILITY_SCALE;
        const double literacy = actor_kingdom != nullptr
            ? actor_kingdom->population.literacy : 0.1;
        const double scholarly =
            (actor.is_scholar ? Balance::ART_SCHOLAR_UTILITY : 0.0) +
            actor.education * 25.0 + literacy * Balance::ART_LITERACY_UTILITY_SCALE;
        const double patronage =
            std::min(Balance::ART_TREASURY_UTILITY_CAP,
                     treasury * Balance::ART_TREASURY_UTILITY_SCALE) +
            static_cast<double>(target.tier) * 3.0;
        double utility = action.base_utility +
                         std::max(trauma_pull, scholarly + patronage);
        return clamp_person_utility(actor, action.id, utility);
    }
    if (action.id != "riot") return action.base_utility;
    if (!actor.is_commoner_representative ||
        actor.settlement_id != target.id ||
        actor.pressure <= 70.0 || target.happiness >= 30.0) {
        return 0.0;
    }
    double utility = 85.0 + (actor.pressure - 70.0) * 0.6 +
                     (30.0 - target.happiness) * 0.6;
    utility -= std::min(20.0, std::max(0.0, target.garrison) * 0.15);
    if (is_insane(actor)) utility += 50.0;
    utility *= psychology_scale(&actor, true);
    return clamp_person_utility(actor, action.id, utility);
}

double UtilityEvaluator::evaluate(const ActionDescriptor& action,
                                  const Kingdom& actor,
                                  const Settlement& target,
                                  const GameContext* ctx) const {
    if (action.id == "massacre") {
        if (!actor.alive || target.population <= 0) return 0.0;
        const double army = std::max(0.0, actor.military.army());
        const double garrison = std::max(1.0, target.garrison);
        if (army < garrison * 0.9) return 0.0;
        const double rebuild_cost = std::max(
            Balance::MASSACRE_REBUILD_MIN,
            static_cast<double>(target.population) *
                    Balance::MASSACRE_REBUILD_PER_POP +
                static_cast<double>(target.buildings.size()) *
                    Balance::MASSACRE_REBUILD_PER_BUILDING);
        const double treasury = std::max(0.0, actor.economy.treasury);
        // 屠城后的废墟、重建与天下共讨都必须由国库承担。
        if (treasury < rebuild_cost * Balance::MASSACRE_RESERVE_RATIO) return 0.0;
        double utility = action.base_utility;
        utility += std::min(30.0, army / garrison * 10.0);
        utility += std::min(20.0, std::max(0.0, target.local_treasury) * 0.02);
        utility += std::min(15.0, treasury / std::max(1.0, rebuild_cost) * 5.0);
        const Person* ruler = ruler_person(actor, ctx);
        if (ruler != nullptr && is_insane(*ruler)) utility += 40.0;
        utility *= psychology_scale(ruler, true);
        return clamp_utility(utility);
    }
    if (action.id == "raid") {
        if (!actor.alive || target.population <= 0) return 0.0;
        const double army = std::max(0.0, actor.military.army());
        const double garrison = std::max(1.0, target.garrison);
        if (army < garrison * 0.3) return 0.0;
        double utility = action.base_utility;
        utility += std::min(20.0, std::max(0.0, target.local_treasury) * 0.03);
        utility += std::max(0.0, 100.0 - target.happiness) * 0.08;
        utility -= target.is_capital ? 4.0 : 0.0;
        if (ctx != nullptr && ctx->current_season == Season::WINTER) {
            utility -= 15.0;  // 冬季劫掠队走不动。
        } else if (ctx != nullptr && ctx->current_season == Season::AUTUMN) {
            utility += 12.0;  // 秋收后敌方粮仓充盈，抢一把过冬。
        }
        utility *= psychology_scale(ruler_person(actor, ctx), false);
        return clamp_utility(utility);
    }
    if (action.id == "incite_heresy") {
        if (!actor.alive || target.population <= 0 ||
            actor.economy.treasury < 10.0) {
            return 0.0;
        }
        const double heresy = CultureWeightSystem::heresy_rate(
            target, actor.politics.religion_type);
        double utility = 20.0;
        utility += heresy * 60.0;
        utility += static_cast<double>(target.local_issues.size()) * 5.0;
        utility += std::max(0.0, 100.0 - target.happiness) * 0.1;
        utility *= psychology_scale(ruler_person(actor, ctx), false);
        return clamp_utility(utility);
    }
    if (action.id != "aid") return action.base_utility;
    const double pressure = settlement_pressure(target, ctx, &actor);
    const double culture_gap = CultureWeightSystem::culture_diff_to_capital(actor, target);
    const double heresy = CultureWeightSystem::heresy_rate(
        target, actor.politics.religion_type);
    double utility = 35.0;
    utility += std::min(40.0, std::max(0.0, actor.economy.treasury) * 0.04);
    utility += std::max(0.0, 100.0 - pressure) * 0.4;
    utility -= culture_gap * 10.0;
    utility -= heresy * 10.0;
    utility *= psychology_scale(ruler_person(actor, ctx), false);
    return clamp_utility(utility);
}

double UtilityEvaluator::evaluate(const ActionDescriptor& action,
                                  const Kingdom& actor,
                                  const Settlement& target,
                                  const Kingdom& target_kingdom,
                                  const GameContext* ctx) const {
    if (action.id != "incite_heresy") {
        return evaluate(action, actor, target, ctx);
    }
    if (!actor.alive || target.population <= 0 || actor.economy.treasury < 10.0) {
        return 0.0;
    }
    const double heresy = CultureWeightSystem::heresy_rate(
        target, target_kingdom.politics.religion_type);
    if (heresy < 0.35) return 0.0;
    double utility = 20.0;
    utility += heresy * 60.0;
    utility += static_cast<double>(target.local_issues.size()) * 5.0;
    utility += std::max(0.0, 100.0 - target.happiness) * 0.1;
    utility *= psychology_scale(ruler_person(actor, ctx), false);
    return clamp_utility(utility);
}

double UtilityEvaluator::evaluate(const ActionDescriptor& action,
                                  const Person& actor,
                                  const Person& target,
                                  const GameContext* ctx) const {
    const int shared_memories = shared_memory_count(actor, target);
    const double honor = value_of(actor, "honor", 0.5);
    const double vengeance = value_of(actor, "vengeance", 0.0);
    const bool insane = is_insane(actor);
    if (action.id == "madness_rampage") {
        if (!madness_ready(actor) || !target.is_alive || target.id == actor.id) {
            return 0.0;
        }
        return 100.0;
    }
    double utility = action.base_utility;
    if (action.id == "assassinate") {
        if (honor >= 0.999) return 0.0;
        if (vengeance > 0.0 &&
            (hates_kingdom(actor, target.kingdom_id) || hates_person(actor, target.id))) {
            utility += vengeance * 30.0;
        }
        if (insane) utility += 50.0;
        utility += actor.martial * 0.5;
        utility += shared_memories * 5.0;
        utility += target.martial * 0.1;
        utility += actor.pressure >= 65.0 ? 10.0 : 0.0;
        utility += target.kingdom_id != actor.kingdom_id ? 20.0 : 0.0;
        utility -= target.martial * 0.2;
        utility -= target.research_skill * 0.05;
        utility += target.id == actor.id ? -100.0 : 0.0;
    } else {
        utility += (actor.education - 0.5) * 10.0;
        utility += (actor.loyalty - 50.0) * 0.1;
        utility += shared_memories * 1.0;
    }
    utility *= psychology_scale(&actor, action.id == "assassinate");
    (void)ctx;
    return clamp_person_utility(actor, action.id, utility);
}
