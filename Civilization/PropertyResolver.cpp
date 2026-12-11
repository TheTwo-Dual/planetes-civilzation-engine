#include "PropertyResolver.h"

#include <algorithm>
#include <cctype>
#include <utility>

#include "Kingdom.h"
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

}  // namespace

PropertyResolver::PropertyResolver() {
    register_property("person.pressure", [](const Person* p, const Kingdom*) {
        return p != nullptr ? p->pressure : 0.0;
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
    register_property("person.is_alive", [](const Person* p, const Kingdom*) {
        return p != nullptr && p->is_alive ? 1.0 : 0.0;
    });
    register_property("person.dangerous_rebel", [](const Person* p, const Kingdom*) {
        return p != nullptr && p->dangerous_rebel ? 1.0 : 0.0;
    });

    register_property("kingdom.gold", [](const Person*, const Kingdom* k) {
        return k != nullptr ? k->economy.gold : 0.0;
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
    register_property("kingdom.alive", [](const Person*, const Kingdom* k) {
        return k != nullptr && k->alive ? 1.0 : 0.0;
    });
    register_property("kingdom.id", [](const Person*, const Kingdom* k) {
        return k != nullptr ? static_cast<double>(k->id) : 0.0;
    });
    register_property("kingdom.population", [](const Person*, const Kingdom* k) {
        return k != nullptr ? static_cast<double>(k->total_population()) : 0.0;
    });
}

void PropertyResolver::register_property(const std::string& name, Getter getter) {
    getters_[name] = std::move(getter);
}

double PropertyResolver::resolve_property(const std::string& prop_name, const Person* person,
                                          const Kingdom* kingdom) const {
    const std::string name = trim(prop_name);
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
    const auto clamp = [](double v, double low, double high) {
        return std::max(low, std::min(high, v));
    };

    if (name == "person.pressure" && person != nullptr) {
        person->pressure = clamp(value, 0.0, 100.0);
        return;
    }
    if (name == "person.inertia" && person != nullptr) {
        person->inertia = clamp(value, 0.0, 100.0);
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

    if (name == "kingdom.gold" && kingdom != nullptr) {
        kingdom->economy.gold = clamp(value, 0.0, MAX_GOLD);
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
}

bool PropertyResolver::has_property(const std::string& prop_name) const {
    const std::string name = trim(prop_name);
    if (getters_.find(name) != getters_.end()) return true;
    return name.compare(0, std::string("kingdom.has_treaty(").size(),
                        "kingdom.has_treaty(") == 0 &&
           !name.empty() && name.back() == ')';
}

bool PropertyResolver::is_writable(const std::string& prop_name) const {
    const std::string name = trim(prop_name);
    return name == "person.pressure" || name == "person.inertia" ||
           name == "person.loyalty" || name == "person.martial" ||
           name == "person.age" || name == "person.is_commoner" ||
           name == "person.dangerous_rebel" || name == "kingdom.gold" ||
           name == "kingdom.stability" || name == "kingdom.tax_rate" ||
           name == "kingdom.legitimacy";
}

void PropertyResolver::set_treaty_query(TreatyQuery query) {
    treaty_query_ = std::move(query);
}
