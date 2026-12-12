#include "UtilityEvaluator.h"

#include <algorithm>
#include <set>

#include "CultureWeight.h"
#include "GameContext.h"
#include "Kingdom.h"

namespace {

const Person* ruler_person(const Kingdom& kingdom, const GameContext* ctx) {
    if (ctx == nullptr || kingdom.ruler.person_id < 0) return nullptr;
    return ctx->find_person(kingdom.ruler.person_id);
}

}  // namespace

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

    double utility = action.base_utility;
    if (action.id == "vassalize") {
        utility += ratio * 20.0;
        if (collapsed) utility += 30.0;
        if (heathen) utility -= 20.0;
        if (heretic_city) utility -= 10.0;
        utility += aggression * 8.0;
        utility += (stability - 50.0) * 0.2;
        utility += treasury > 0.0 ? 5.0 : -5.0;
        utility -= shared_memories * 4.0;
    } else if (action.id == "marry") {
        utility += heathen ? -15.0 : 15.0;
        utility += (stability - 50.0) * 0.2;
        utility += (target.politics.stability - 50.0) * 0.1;
        utility += aggression * 2.0;
        utility -= shared_memories * 2.0;
    } else if (action.id == "declare_war") {
        utility += ratio * 15.0;
        utility += aggression * 20.0;
        if (collapsed) utility += 10.0;
        if (heathen) utility += 5.0;
        if (heretic_city) utility += 5.0;
        utility += (stability - 50.0) * 0.2;
        utility += treasury > 0.0 ? 3.0 : -8.0;
        utility += shared_memories * 3.0;
    } else {
        // 未注册的自定义动作只使用基础效用与稳定度/国力修正。
        utility += (stability - 50.0) * 0.1;
        utility += ratio * 2.0;
    }
    return clamp_utility(utility);
}

double UtilityEvaluator::evaluate(const ActionDescriptor& action,
                                  const Person& actor,
                                  const Person& target,
                                  const GameContext* ctx) const {
    const int shared_memories = shared_memory_count(actor, target);
    double utility = action.base_utility;
    if (action.id == "assassinate") {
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
    (void)ctx;
    return clamp_utility(utility);
}
