#ifndef CIVILIZATION_ACTIONEXECUTOR_H
#define CIVILIZATION_ACTIONEXECUTOR_H

#include <functional>
#include <string>

#include "PropertyResolver.h"
#include "ScriptParser.h"

struct Person;
struct Kingdom;

// Z25-B: executes ACTION nodes produced by ScriptParser.
class ActionExecutor {
public:
    using EventCallback = std::function<void(const std::string&)>;

    ActionExecutor();
    explicit ActionExecutor(PropertyResolver& resolver);
    ActionExecutor(const ActionExecutor&) = delete;
    ActionExecutor& operator=(const ActionExecutor&) = delete;
    ActionExecutor(ActionExecutor&&) = delete;
    ActionExecutor& operator=(ActionExecutor&&) = delete;

    void set_event_callback(EventCallback callback);

    bool execute(const ScriptNode& node, Person* person, Kingdom* kingdom) const;
    bool execute(const ScriptProgram& program, Person* person, Kingdom* kingdom) const;

    PropertyResolver& resolver() { return *resolver_; }
    const PropertyResolver& resolver() const { return *resolver_; }

private:
    bool execute_action(const ScriptNode& node, Person* person, Kingdom* kingdom) const;

    PropertyResolver owned_resolver_;
    PropertyResolver* resolver_;
    EventCallback event_callback_;
};

#endif  // CIVILIZATION_ACTIONEXECUTOR_H
