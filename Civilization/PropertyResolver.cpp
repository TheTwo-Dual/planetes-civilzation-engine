#include "PropertyResolver.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "Constants.h"

#include "GameContext.h"
#include "CultureWeight.h"
#include "CulturalWorkSystem.h"
#include "Kingdom.h"
#include "PersonSystem.h"
#include "Types.h"

namespace {

std::string trim(const std::string& value) {
    size_t begin = 0;
    while (begin < value.size() && std::isspace(static_cast<unsigned char>(value[begin]))) {
        ++begin;
    }
    size_t end = value.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        --end;
    }
    return value.substr(begin, end - begin);
}

const Settlement* settlement_for(const Person* person, const Kingdom* kingdom) {
    if (person == nullptr || kingdom == nullptr || person->settlement_id < 0) return nullptr;
    for (const Settlement& settlement : kingdom->territory.settlements) {
        if (settlement.id == person->settlement_id) return &settlement;
    }
    return nullptr;
}

bool script_var_name(const std::string& name, std::string& variable) {
    const std::string prefix = "script_var.";
    if (name.compare(0, prefix.size(), prefix) != 0) return false;
    variable = name.substr(prefix.size());
    return !variable.empty() && variable.size() <= MAX_SCRIPT_VAR_NAME_LENGTH;
}

std::string script_var_key(const std::string& script_id, const std::string& variable) {
    return script_id + ":" + variable;
}

bool parse_religion_name(const std::string& text, ReligionType& type) {
    std::string lower = text;
    for (char& c : lower) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (lower == "pagan") { type = ReligionType::PAGAN; return true; }
    if (lower == "polytheist") { type = ReligionType::POLYTHEIST; return true; }
    if (lower == "monotheist") { type = ReligionType::MONOTHEIST; return true; }
    if (lower == "humanist") { type = ReligionType::HUMANIST; return true; }
    char* end = nullptr;
    const long numeric = std::strtol(lower.c_str(), &end, 10);
    if (end == lower.c_str() || *end != '\0') return false;
    if (numeric < static_cast<long>(ReligionType::PAGAN) ||
        numeric > static_cast<long>(ReligionType::HUMANIST)) {
        return false;
    }
    type = static_cast<ReligionType>(numeric);
    return true;
}

bool parse_religion_call(const std::string& name, ReligionType& type) {
    const std::string prefix = "kingdom.has_religion(";
    if (name.compare(0, prefix.size(), prefix) != 0) return false;
    if (name.size() <= prefix.size() || name.back() != ')') return false;
    const std::string arg = trim(name.substr(prefix.size(),
                                             name.size() - prefix.size() - 1));
    return !arg.empty() && parse_religion_name(arg, type);
}

}  // namespace

PropertyResolver::PropertyResolver() {
    register_property("person.id", [](const Person* p, const Kingdom*) {
        return p != nullptr ? static_cast<double>(p->id) : 0.0;
    });
    register_property("person.pressure", [](const Person* p, const Kingdom*) {
        return p != nullptr ? p->pressure : 0.0;
    });
    register_property("person.mood", [](const Person* p, const Kingdom*) {
        return p != nullptr ? static_cast<double>(p->mood) : 0.0;
    });
    register_property("person.inertia", [](const Person* p, const Kingdom*) {
        return p != nullptr ? p->inertia : 0.0;
    });
    register_property("person.is_commoner", [](const Person* p, const Kingdom*) {
        return p != nullptr && p->is_commoner ? 1.0 : 0.0;
    });
    register_property("person.loyalty", [](const Person* p, const Kingdom*) {
        return p != nullptr ? p->loyalty : 0.0;
    });
    register_property("person.age", [](const Person* p, const Kingdom*) {
        return p != nullptr ? static_cast<double>(p->age) : 0.0;
    });
    register_property("person.martial", [](const Person* p, const Kingdom*) {
        return p != nullptr ? p->martial : 0.0;
    });
    register_property("person.aggression", [](const Person* p, const Kingdom*) {
        return p != nullptr ? PersonSystem::derive_aggression(*p) * 100.0 : 0.0;
    });
    register_property("person.caution", [](const Person* p, const Kingdom*) {
        return p != nullptr ? PersonSystem::derive_caution(*p) * 100.0 : 0.0;
    });
    register_property("person.research_skill", [](const Person* p, const Kingdom*) {
        return p != nullptr ? p->research_skill : 0.0;
    });
    register_property("person.is_scholar", [](const Person* p, const Kingdom*) {
        return p != nullptr && p->is_scholar ? 1.0 : 0.0;
    });
    register_property("person.is_alive", [](const Person* p, const Kingdom*) {
        return p != nullptr && p->is_alive ? 1.0 : 0.0;
    });
    register_property("person.dangerous_rebel", [](const Person* p, const Kingdom*) {
        return p != nullptr && p->dangerous_rebel ? 1.0 : 0.0;
    });
    register_property("person.private_wealth", [](const Person* p, const Kingdom*) {
        return p != nullptr ? p->private_wealth : 0.0;
    });
    register_property("person.prestige", [](const Person* p, const Kingdom*) {
        return p != nullptr ? p->prestige : 0.0;
    });

    register_property("settlement.id", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr ? static_cast<double>(settlement->id) : 0.0;
    });
    register_property("settlement.population", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr ? static_cast<double>(settlement->population) : 0.0;
    });
    register_property("settlement.happiness", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr ? settlement->happiness : 0.0;
    });
    register_property("settlement.local_issues", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr
            ? static_cast<double>(settlement->local_issues.size()) : 0.0;
    });
    register_property("settlement.local_treasury", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr ? settlement->local_treasury : 0.0;
    });
    register_property("settlement.local_issues_count", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr
            ? static_cast<double>(settlement->local_issues.size()) : 0.0;
    });
    register_property("settlement.heresy_rate", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        if (settlement == nullptr || k == nullptr) return 0.0;
        return CultureWeightSystem::heresy_rate(*settlement, k->politics.religion_type);
    });
    register_property("settlement.culture_diff_to_capital",
                      [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        if (settlement == nullptr || k == nullptr) return 0.0;
        return CultureWeightSystem::culture_diff_to_capital(*k, *settlement);
    });
    register_property("settlement.demographic_weight",
                      [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr
            ? CultureWeightSystem::settlement_weight(*settlement) : 0.0;
    });
    register_property("settlement.culture_weight", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr
            ? CultureWeightSystem::settlement_weight(*settlement) : 0.0;
    });
    register_property("settlement.religion_weight", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr
            ? CultureWeightSystem::settlement_weight(*settlement) : 0.0;
    });
    register_property("settlement.elite_weight", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr
            ? CultureWeightSystem::elite_settlement_weight(*settlement) : 0.0;
    });
    register_property("settlement.dominant_religion", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        if (settlement == nullptr || k == nullptr) return 0.0;
        return static_cast<double>(CultureWeightSystem::dominant_local_religion(
            *settlement, k->politics.religion_type));
    });
    register_property("settlement.culture_clash_pressure",
                      [](const Person*, const Kingdom*) { return 0.0; });
    register_property("settlement.garrison", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr ? settlement->garrison : 0.0;
    });
    register_property("settlement.terrain_type", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr
            ? static_cast<double>(settlement->terrain_type) : 0.0;
    });
    register_property("settlement.is_besieged", [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr && settlement->is_besieged ? 1.0 : 0.0;
    });
    register_property("settlement.siege_remaining_food",
                      [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr ? settlement->siege_remaining_food : 0.0;
    });
    register_property("settlement.warlord_controlled",
                      [](const Person* p, const Kingdom* k) {
        const Settlement* settlement = settlement_for(p, k);
        return settlement != nullptr && settlement->warlord_controlled ? 1.0 : 0.0;
    });

    register_property("kingdom.gold", [](const Person*, const Kingdom* k) {
        return k != nullptr ? k->economy.treasury : 0.0;
    });
    register_property("kingdom.treasury", [](const Person*, const Kingdom* k) {
        return k != nullptr ? k->economy.treasury : 0.0;
    });
    // 写入时表示“加冕税”税率：对全国存活 NPC 的私产征收该比例。
    register_property("kingdom.crown_tax", [](const Person*, const Kingdom*) {
        return 0.0;
    });
    register_property("kingdom.stability", [](const Person*, const Kingdom* k) {
        return k != nullptr ? k->politics.stability : 0.0;
    });
    register_property("kingdom.tax_rate", [](const Person*, const Kingdom* k) {
        return k != nullptr ? k->politics.tax_rate : 0.0;
    });
    register_property("kingdom.legitimacy", [](const Person*, const Kingdom* k) {
        return k != nullptr ? k->politics.legitimacy : 0.0;
    });
    register_property("kingdom.official_religion", [](const Person*, const Kingdom* k) {
        return k != nullptr ? static_cast<double>(k->politics.religion_type) : 0.0;
    });
    register_property("kingdom.culture_weight_total", [](const Person*, const Kingdom* k) {
        if (k == nullptr) return 0.0;
        double total = 0.0;
        for (const Settlement& settlement : k->territory.settlements) {
            total += CultureWeightSystem::settlement_weight(settlement);
        }
        return total;
    });
    register_property("kingdom.alive", [](const Person*, const Kingdom* k) {
        return k != nullptr && k->alive ? 1.0 : 0.0;
    });
    register_property("kingdom.id", [](const Person*, const Kingdom* k) {
        return k != nullptr ? static_cast<double>(k->id) : 0.0;
    });
    register_property("kingdom.population", [](const Person*, const Kingdom* k) {
        return k != nullptr ? static_cast<double>(k->total_population()) : 0.0;
    });
    // CR-6: 脚本可见的文化产物只读属性。
    register_property("kingdom.cultural_works_count", [this](const Person*,
                                                             const Kingdom* k) {
        if (k == nullptr || context_ == nullptr) return 0.0;
        return static_cast<double>(CulturalWorkSystem::count_active_works(*context_, k->id));
    });
    register_property("work.is_destroyed", [this](const Person*, const Kingdom*) {
        if (context_ == nullptr) return 0.0;
        const CulturalWork* work =
            context_->find_cultural_work(context_->active_cultural_work_id);
        return work != nullptr && work->is_destroyed ? 1.0 : 0.0;
    });
    register_property("work.cultural_weight", [this](const Person*, const Kingdom*) {
        if (context_ == nullptr) return 0.0;
        const CulturalWork* work =
            context_->find_cultural_work(context_->active_cultural_work_id);
        return work != nullptr ? work->cultural_weight : 0.0;
    });
    register_property("work.type", [this](const Person*, const Kingdom*) {
        if (context_ == nullptr) return 0.0;
        const CulturalWork* work =
            context_->find_cultural_work(context_->active_cultural_work_id);
        return work != nullptr ? static_cast<double>(work->type) : 0.0;
    });
    register_property("work.city_id", [this](const Person*, const Kingdom*) {
        if (context_ == nullptr) return 0.0;
        const CulturalWork* work =
            context_->find_cultural_work(context_->active_cultural_work_id);
        return work != nullptr ? static_cast<double>(work->city_id) : 0.0;
    });
    register_property("work.origin_kingdom_id", [this](const Person*, const Kingdom*) {
        if (context_ == nullptr) return 0.0;
        const CulturalWork* work =
            context_->find_cultural_work(context_->active_cultural_work_id);
        return work != nullptr ? static_cast<double>(work->origin_kingdom_id) : 0.0;
    });
    register_property("work.age", [this](const Person*, const Kingdom*) {
        if (context_ == nullptr) return 0.0;
        const CulturalWork* work =
            context_->find_cultural_work(context_->active_cultural_work_id);
        if (work == nullptr) return 0.0;
        return static_cast<double>(context_->current_turn - work->turn_created);
    });
    register_property("military.morale", [](const Person*, const Kingdom* k) {
        return k != nullptr ? k->military.morale : 0.0;
    });
}

void PropertyResolver::register_property(const std::string& name, Getter getter) {
    getters_[name] = std::move(getter);
}

double PropertyResolver::resolve_property(const std::string& prop_name, const Person* person,
                                          const Kingdom* kingdom) const {
    const std::string name = trim(prop_name);
    std::string variable;
    if (script_var_name(name, variable)) {
        if (context_ == nullptr || script_id_.empty()) return 0.0;
        const auto found = context_->script_vars.find(script_var_key(script_id_, variable));
        return found != context_->script_vars.end() ? found->second : 0.0;
    }
    ReligionType religion = ReligionType::PAGAN;
    if (parse_religion_call(name, religion)) {
        return kingdom != nullptr && kingdom->politics.religion_type == religion ? 1.0 : 0.0;
    }
    if (name.compare(0, 12, "loop.person.") == 0) {
        if (loop_person_ == nullptr || name.compare(12, 5, "loop.") == 0) return 0.0;
        return resolve_property("person." + name.substr(12), loop_person_, kingdom);
    }
    if (name.compare(0, 16, "loop.settlement.") == 0) {
        if (loop_settlement_ == nullptr || name.compare(16, 5, "loop.") == 0) return 0.0;
        Person proxy;
        proxy.settlement_id = loop_settlement_->id;
        return resolve_property("settlement." + name.substr(16), &proxy, kingdom);
    }
    if (name.compare(0, 12, "loop.treaty.") == 0) {
        if (loop_treaty_ == nullptr || name.compare(12, 5, "loop.") == 0) return 0.0;
        const std::string suffix = name.substr(12);
        if (suffix == "id") return static_cast<double>(loop_treaty_->id);
        if (suffix == "type") return static_cast<double>(loop_treaty_->type);
        if (suffix == "party_a") return static_cast<double>(loop_treaty_->party_a);
        if (suffix == "party_b") return static_cast<double>(loop_treaty_->party_b);
        if (suffix == "sign_turn") return static_cast<double>(loop_treaty_->sign_turn);
        if (suffix == "expire_turn") return static_cast<double>(loop_treaty_->expire_turn);
        if (suffix == "trust") return loop_treaty_->trust;
        if (suffix == "breaker_id") return static_cast<double>(loop_treaty_->breaker_id);
        if (suffix == "broken_turn") return static_cast<double>(loop_treaty_->broken_turn);
        if (suffix == "is_broken") return loop_treaty_->breaker_id >= 0 ? 1.0 : 0.0;
        return 0.0;
    }
    if (action_score_active_ &&
        (name == action_score_key_ || name == "action.score")) {
        return action_score_;
    }
    const auto it = getters_.find(name);
    if (it != getters_.end()) return it->second(person, kingdom);

    const std::string treaty_prefix = "kingdom.has_treaty(";
    if (name.compare(0, treaty_prefix.size(), treaty_prefix) == 0 &&
        !name.empty() && name.back() == ')') {
        const std::string treaty_type =
            trim(name.substr(treaty_prefix.size(), name.size() - treaty_prefix.size() - 1));
        if (treaty_query_ && kingdom != nullptr) {
            return treaty_query_(kingdom, treaty_type) ? 1.0 : 0.0;
        }
        return 0.0;
    }
    return 0.0;
}

void PropertyResolver::set_property(const std::string& prop_name, Person* person,
                                    Kingdom* kingdom, double value) {
    const std::string name = trim(prop_name);
    std::string variable;
    if (script_var_name(name, variable)) {
        if (context_ == nullptr || script_id_.empty()) return;
        const std::string key = script_var_key(script_id_, variable);
        if (context_->script_vars.find(key) == context_->script_vars.end()) {
            const std::string prefix = script_id_ + ":";
            size_t count = 0;
            for (const auto& entry : context_->script_vars) {
                if (entry.first.compare(0, prefix.size(), prefix) == 0 &&
                    entry.first.find(':', prefix.size()) == std::string::npos) {
                    ++count;
                }
            }
            if (count >= static_cast<size_t>(MAX_SCRIPT_VARS_PER_SCRIPT)) return;
        }
        double bounded = std::isfinite(value) ? value : 0.0;
        bounded = std::max(SCRIPT_VAR_MIN, std::min(SCRIPT_VAR_MAX, bounded));
        context_->script_vars[key] = bounded;
        return;
    }
    if (name.compare(0, 12, "loop.person.") == 0) {
        if (loop_person_ == nullptr || name.compare(12, 5, "loop.") == 0) return;
        set_property("person." + name.substr(12), const_cast<Person*>(loop_person_),
                     kingdom, value);
        return;
    }
    if (name.compare(0, 16, "loop.settlement.") == 0) {
        if (loop_settlement_ == nullptr || name.compare(16, 5, "loop.") == 0) return;
        Person proxy;
        proxy.settlement_id = loop_settlement_->id;
        set_property("settlement." + name.substr(16), &proxy, kingdom, value);
        return;
    }
    if (name.compare(0, 12, "loop.treaty.") == 0) {
        if (loop_treaty_ == nullptr || name.compare(12, 5, "loop.") == 0) return;
        if (name.substr(12) == "trust") {
            const_cast<Treaty*>(loop_treaty_)->trust = value;
        }
        return;
    }
    const auto clamp = [](double v, double low, double high) {
        return std::max(low, std::min(high, v));
    };

    if (action_score_active_ &&
        (name == action_score_key_ || name == "action.score")) {
        action_score_ = clamp(value, 0.0, 200.0);
        return;
    }
    if (name == "person.pressure" && person != nullptr) {
        person->pressure = clamp(value, 0.0, 100.0);
        return;
    }
    if (name == "person.inertia" && person != nullptr) {
        person->inertia = clamp(value, 0.0, 100.0);
        return;
    }
    if (name == "person.mood" && person != nullptr) {
        person->mood = static_cast<int>(clamp(value, 0.0, 100.0));
        return;
    }
    if (name == "person.loyalty" && person != nullptr) {
        person->loyalty = clamp(value, 0.0, 100.0);
        return;
    }
    if (name == "person.martial" && person != nullptr) {
        person->martial = clamp(value, 0.0, 100.0);
        return;
    }
    if (name == "person.research_skill" && person != nullptr) {
        person->research_skill = clamp(value, 0.0, 100.0);
        return;
    }
    if (name == "person.is_scholar" && person != nullptr) {
        person->is_scholar = value != 0.0;
        return;
    }
    if (name == "person.age" && person != nullptr) {
        person->age = static_cast<int>(clamp(value, 0.0, 200.0));
        return;
    }
    if (name == "person.is_commoner" && person != nullptr) {
        person->is_commoner = value != 0.0;
        return;
    }
    if (name == "person.dangerous_rebel" && person != nullptr) {
        person->dangerous_rebel = value != 0.0;
        return;
    }
    if (name == "person.private_wealth" && person != nullptr) {
        person->private_wealth = clamp(value, 0.0, 1000000000.0);
        return;
    }
    if (name == "person.prestige" && person != nullptr) {
        person->prestige = clamp(value, 0.0, 100.0);
        return;
    }

    if (name == "settlement.local_issues" && person != nullptr && kingdom != nullptr) {
        for (Settlement& settlement : kingdom->territory.settlements) {
            if (settlement.id != person->settlement_id) continue;
            const int target = static_cast<int>(clamp(value, 0.0, 1000.0));
            while (static_cast<int>(settlement.local_issues.size()) < target) {
                settlement.local_issues.push_back("脚本干预");
            }
            while (static_cast<int>(settlement.local_issues.size()) > target) {
                settlement.local_issues.pop_back();
            }
            break;
        }
        return;
    }
    if (name == "settlement.culture_clash_pressure" && person != nullptr &&
        kingdom != nullptr && context_ != nullptr) {
        for (Settlement& settlement : kingdom->territory.settlements) {
            if (settlement.id != person->settlement_id) continue;
            const double amount = clamp(value, 0.0, 100.0);
            for (Person& resident : context_->persons) {
                if (!resident.is_alive || resident.kingdom_id != kingdom->id ||
                    resident.settlement_id != settlement.id) continue;
                resident.pressure = std::min(100.0, resident.pressure + amount);
            }
            break;
        }
        return;
    }
    if ((name == "kingdom.gold" || name == "kingdom.treasury") && kingdom != nullptr) {
        kingdom->economy.treasury = clamp(value, 0.0, MAX_GOLD);
        return;
    }
    if (name == "kingdom.crown_tax" && kingdom != nullptr && context_ != nullptr) {
        const double rate = clamp(value, 0.0, 1.0);
        double collected = 0.0;
        for (Person& person : context_->persons) {
            if (!person.is_alive || person.kingdom_id != kingdom->id) continue;
            const double tax = person.private_wealth * rate;
            person.private_wealth -= tax;
            collected += tax;
        }
        kingdom->economy.treasury = clamp(kingdom->economy.treasury + collected,
                                          0.0, MAX_GOLD);
        return;
    }
    if (name == "kingdom.stability" && kingdom != nullptr) {
        kingdom->politics.stability = clamp(value, MIN_STABILITY, MAX_STABILITY);
        return;
    }
    if (name == "kingdom.tax_rate" && kingdom != nullptr) {
        kingdom->politics.tax_rate = clamp(value, 0.0, 1.0);
        return;
    }
    if (name == "kingdom.legitimacy" && kingdom != nullptr) {
        kingdom->politics.legitimacy = clamp(value, -100.0, 100.0);
        return;
    }
    if (name == "military.morale" && kingdom != nullptr) {
        kingdom->military.morale = clamp(value, 0.0, 100.0);
        return;
    }
}

bool PropertyResolver::has_property(const std::string& prop_name) const {
    const std::string name = trim(prop_name);
    std::string variable;
    if (script_var_name(name, variable)) return true;
    ReligionType religion = ReligionType::PAGAN;
    if (parse_religion_call(name, religion)) return true;
    if (name.compare(0, 12, "loop.person.") == 0) {
        if (name.compare(12, 5, "loop.") == 0) return false;
        return has_property("person." + name.substr(12));
    }
    if (name.compare(0, 16, "loop.settlement.") == 0) {
        if (name.compare(16, 5, "loop.") == 0) return false;
        return has_property("settlement." + name.substr(16));
    }
    if (name.compare(0, 12, "loop.treaty.") == 0) {
        if (name.compare(12, 5, "loop.") == 0) return false;
        const std::string suffix = name.substr(12);
        return suffix == "id" || suffix == "type" || suffix == "party_a" ||
               suffix == "party_b" || suffix == "sign_turn" ||
               suffix == "expire_turn" || suffix == "trust" ||
               suffix == "breaker_id" || suffix == "broken_turn" ||
               suffix == "is_broken";
    }
    if (action_score_active_ &&
        (name == action_score_key_ || name == "action.score")) {
        return true;
    }
    if (getters_.find(name) != getters_.end()) return true;
    return name.compare(0, std::string("kingdom.has_treaty(").size(),
                        "kingdom.has_treaty(") == 0 &&
           !name.empty() && name.back() == ')';
}

bool PropertyResolver::is_writable(const std::string& prop_name) const {
    const std::string name = trim(prop_name);
    std::string variable;
    if (script_var_name(name, variable)) return true;
    if (name.compare(0, 12, "loop.person.") == 0) {
        if (name.compare(12, 5, "loop.") == 0) return false;
        return is_writable("person." + name.substr(12));
    }
    if (name.compare(0, 16, "loop.settlement.") == 0) {
        if (name.compare(16, 5, "loop.") == 0) return false;
        return is_writable("settlement." + name.substr(16));
    }
    if (name.compare(0, 12, "loop.treaty.") == 0) {
        if (name.compare(12, 5, "loop.") == 0) return false;
        return name.substr(12) == "trust";
    }
    if (action_score_active_ &&
        (name == action_score_key_ || name == "action.score")) {
        return true;
    }
    return name == "person.pressure" || name == "person.inertia" ||
           name == "person.loyalty" || name == "person.martial" ||
           name == "person.research_skill" || name == "person.is_scholar" ||
           name == "person.age" || name == "person.is_commoner" ||
           name == "person.dangerous_rebel" || name == "person.private_wealth" ||
           name == "person.prestige" || name == "person.mood" ||
           name == "kingdom.gold" ||
           name == "kingdom.treasury" ||
           name == "kingdom.crown_tax" || name == "kingdom.stability" ||
           name == "kingdom.tax_rate" || name == "kingdom.legitimacy" ||
           name == "military.morale" ||
           name == "settlement.culture_clash_pressure" ||
           name == "settlement.local_issues";
}

void PropertyResolver::set_treaty_query(TreatyQuery query) {
    treaty_query_ = std::move(query);
}

void PropertyResolver::begin_action_score(const std::string& action_id, double score) {
    action_score_active_ = true;
    action_score_key_ = "action." + action_id + "_score";
    action_score_ = score;
}

void PropertyResolver::end_action_score() {
    action_score_active_ = false;
    action_score_key_.clear();
    action_score_ = 0.0;
}
