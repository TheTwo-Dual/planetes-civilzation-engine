#include "PropertyResolver.h"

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

bool PropertyResolver::has_property(const std::string& prop_name) const {
    const std::string name = trim(prop_name);
    if (getters_.find(name) != getters_.end()) return true;
    return name.compare(0, std::string("kingdom.has_treaty(").size(),
                        "kingdom.has_treaty(") == 0 &&
           !name.empty() && name.back() == ')';
}

void PropertyResolver::set_treaty_query(TreatyQuery query) {
    treaty_query_ = std::move(query);
}
