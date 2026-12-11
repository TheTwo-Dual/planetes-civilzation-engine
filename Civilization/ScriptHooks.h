#ifndef CIVILIZATION_SCRIPTHOOKS_H
#define CIVILIZATION_SCRIPTHOOKS_H

#include <string>

struct GameContext;
struct Person;
struct Kingdom;

// Z25-C: optional external script hooks. Missing hook files are a no-op.
class ScriptHooks {
public:
    static void trigger_hook(const std::string& hook_name, GameContext& ctx,
                             Person* person, Kingdom* kingdom);
};

void trigger_hook(const std::string& hook_name, GameContext& ctx, Person* person,
                  Kingdom* kingdom);

#endif  // CIVILIZATION_SCRIPTHOOKS_H
