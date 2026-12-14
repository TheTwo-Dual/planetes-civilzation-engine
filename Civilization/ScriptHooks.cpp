#include "ScriptHooks.h"

#include <fstream>
#include <string>

#include "GameContext.h"
#include "ScriptEngine.h"

void ScriptHooks::trigger_hook(const std::string& hook_name, GameContext& ctx,
                               Person* person, Kingdom* kingdom) {
    if (hook_name.empty() || hook_name.find('/') != std::string::npos ||
        hook_name.find('\\') != std::string::npos) {
        return;
    }

    std::string path = "data/scripts/hooks/" + hook_name + ".txt";
    std::ifstream input(path);
    if (!input.good()) {
        input.clear();
        path = "Civilization/data/scripts/hooks/" + hook_name + ".txt";
        input.open(path);
    }
    if (!input.good()) return;
    input.close();

    try {
        ScriptEngine engine(&ctx);
        engine.set_script_id(hook_name);
        engine.run_file(path, person, kingdom);
    } catch (...) {
        // A broken mod script must not take down the simulation.
    }
}

void trigger_hook(const std::string& hook_name, GameContext& ctx, Person* person,
                  Kingdom* kingdom) {
    ScriptHooks::trigger_hook(hook_name, ctx, person, kingdom);
}
