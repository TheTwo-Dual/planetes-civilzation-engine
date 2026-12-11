#include "PersonDecisionSystem.h"

#include "NarrativeSystem.h"

#include <algorithm>
#include <cmath>

#include "Kingdom.h"

namespace PersonDecision {
namespace {

double clamp01(double value) {
    return std::max(0.0, std::min(1.0, value));
}

bool is_active_commander(const Person& person, const Kingdom& kingdom) {
    for (const Commander& commander : kingdom.military.commanders) {
        if (commander.active && commander.person_id == person.id) return true;
    }
    return false;
}

double relation_to(const Person& person, int kingdom_id) {
    auto it = person.kingdom_relations.find(kingdom_id);
    return it == person.kingdom_relations.end() ? 0.0 : it->second;
}

}  // namespace

double need_value(const std::unordered_map<NeedType, double>& values,
                  NeedType type, double fallback) {
    auto it = values.find(type);
    return it == values.end() ? fallback : it->second;
}

double preference_value(const Person& person, NeedType type) {
    return std::max(0.01, need_value(person.preference, type, 1.0));
}

const char* need_name(NeedType type) {
    switch (type) {
        case NeedType::WEALTH: return "财富";
        case NeedType::POWER: return "权力";
        case NeedType::SECURITY: return "安全";
    }
    return "未知";
}

double utility_loyal(const Person& person, const Kingdom& kingdom) {
    const double wealth = need_value(person.satisfaction, NeedType::WEALTH, 50.0);
    const double power = need_value(person.satisfaction, NeedType::POWER, 50.0);
    const double security = need_value(person.satisfaction, NeedType::SECURITY, 50.0);
    const double base = (wealth * 0.3 + power * 0.3 + security * 0.4) / 100.0;

    const double stability = clamp01(kingdom.politics.stability / 100.0);
    const double treasury = kingdom.economy.treasury >= 0.0 ? 1.0 : 0.7;
    const double loyalty_factor = 0.7 + 0.3 * std::min(1.0, person.loyalty / 50.0);
    return clamp01(base * (0.8 + 0.2 * stability) * treasury * loyalty_factor);
}

double utility_rebellion(const Person& person, const Kingdom& kingdom) {
    const double power_pref = preference_value(person, NeedType::POWER);
    const double wealth_pref = preference_value(person, NeedType::WEALTH);
    const double power_gap = 1.0 - need_value(person.satisfaction, NeedType::POWER, 50.0) / 100.0;
    const double wealth_gap = 1.0 - need_value(person.satisfaction, NeedType::WEALTH, 50.0) / 100.0;

    const double base = (power_gap * power_pref + wealth_gap * wealth_pref) /
                        (power_pref + wealth_pref);
    const double military_bonus = is_active_commander(person, kingdom) ? 0.10 : 0.0;
    const double brutality = clamp01(person.pref_raid / 100.0);
    return clamp01(base + military_bonus + brutality * 0.15);
}

int best_defect_target(const Person& person, const Kingdom& current,
                       const std::vector<Kingdom>& kingdoms) {
    int best_id = -1;
    double best_score = -1e9;
    for (const Kingdom& target : kingdoms) {
        if (!target.alive || target.id == current.id) continue;
        const double wealth = clamp01(target.economy.treasury / 1000.0);
        const double affinity = relation_to(person, target.id) / 200.0;
        const double score = wealth + affinity;
        if (score > best_score || (score == best_score && target.id < best_id)) {
            best_score = score;
            best_id = target.id;
        }
    }
    return best_id;
}

double utility_defect(const Person& person, const Kingdom& current,
                      const Kingdom& target) {
    const double hate = clamp01(-relation_to(person, current.id) / 100.0);
    const double security_gap =
        1.0 - need_value(person.satisfaction, NeedType::SECURITY, 50.0) / 100.0;
    const double target_wealth = clamp01(target.economy.treasury / 1000.0);
    const double security_pref = preference_value(person, NeedType::SECURITY);
    const double wealth_pref = preference_value(person, NeedType::WEALTH);

    return clamp01(0.4 * hate * security_pref +
                   0.3 * security_gap * security_pref +
                   0.3 * target_wealth * wealth_pref);
}

Evaluation evaluate(const Person& person, const Kingdom& current,
                    const std::vector<Kingdom>& kingdoms) {
    Evaluation result;
    result.loyal = utility_loyal(person, current);
    result.rebellion = utility_rebellion(person, current);
    result.defect_target = best_defect_target(person, current, kingdoms);
    if (result.defect_target >= 0) {
        const Kingdom* target = nullptr;
        for (const Kingdom& kingdom : kingdoms) {
            if (kingdom.id == result.defect_target) {
                target = &kingdom;
                break;
            }
        }
        if (target != nullptr) result.defect = utility_defect(person, current, *target);
    }

    result.best = Action::LOYAL;
    double best_value = result.loyal;
    if (result.rebellion >= best_value) {
        result.best = Action::REBEL;
        best_value = result.rebellion;
    }
    if (result.defect > best_value) {
        result.best = Action::DEFECT;
    }
    return result;
}

std::string rebellion_reason(const Person& person) {
    const double wealth_gap =
        (100.0 - need_value(person.satisfaction, NeedType::WEALTH, 50.0)) *
        preference_value(person, NeedType::WEALTH);
    const double power_gap =
        (100.0 - need_value(person.satisfaction, NeedType::POWER, 50.0)) *
        preference_value(person, NeedType::POWER);
    const double security_gap =
        (100.0 - need_value(person.satisfaction, NeedType::SECURITY, 50.0)) *
        preference_value(person, NeedType::SECURITY);

    if (power_gap >= wealth_gap && power_gap >= security_gap) {
        return NarrativeTranslator::get_narrative("rebellion.reason_power");
    }
    if (wealth_gap >= security_gap) {
        return NarrativeTranslator::get_narrative("rebellion.reason_wealth");
    }
    return NarrativeTranslator::get_narrative("rebellion.reason_security");
}


std::string rebellion_narrative(const Person& person) {
    const double wealth = need_value(person.satisfaction, NeedType::WEALTH, 50.0);
    const double power = need_value(person.satisfaction, NeedType::POWER, 50.0);
    const double wealth_gap = (100.0 - wealth) *
        preference_value(person, NeedType::WEALTH);
    const double power_gap = (100.0 - power) *
        preference_value(person, NeedType::POWER);

    if (wealth < 30.0 || wealth_gap >= power_gap) {
        return NarrativeTranslator::get_narrative(
            "rebellion.low_wealth", {{"name", person.name}});
    }
    return NarrativeTranslator::get_narrative(
        "rebellion.ambition", {{"name", person.name}});
}

std::string defect_reason(const Person& person, const Kingdom& target) {
    (void)person;
    return NarrativeTranslator::get_narrative(
        "rebellion.defect", {{"target", target.name}});
}

}  // namespace PersonDecision
