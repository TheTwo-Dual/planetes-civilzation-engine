#ifndef CIVILIZATION_PROPERTYRESOLVER_H
#define CIVILIZATION_PROPERTYRESOLVER_H

#include <functional>
#include <string>
#include <unordered_map>

struct Person;
struct Kingdom;

// Z25-A: reflection center for script-visible properties.
class PropertyResolver {
public:
    using Getter = std::function<double(const Person*, const Kingdom*)>;
    using TreatyQuery = std::function<bool(const Kingdom*, const std::string&)>;

    PropertyResolver();

    void register_property(const std::string& name, Getter getter);
    double resolve_property(const std::string& prop_name, const Person* person,
                            const Kingdom* kingdom) const;
    void set_property(const std::string& prop_name, Person* person, Kingdom* kingdom,
                      double value);
    bool has_property(const std::string& prop_name) const;
    bool is_writable(const std::string& prop_name) const;

    // Optional bridge for function-style properties such as
    // kingdom.has_treaty(TRADE). Without a bridge the value is false.
    void set_treaty_query(TreatyQuery query);

private:
    std::unordered_map<std::string, Getter> getters_;
    TreatyQuery treaty_query_;
};

#endif  // CIVILIZATION_PROPERTYRESOLVER_H
