#include "ScriptHooks.h"

#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "Common.h"
#include "GameContext.h"
#include "ScriptEngine.h"

namespace {

std::vector<std::string> hook_candidate_paths(const std::string& hook_name) {
    std::vector<std::string> paths;
    const char* env_dir = std::getenv("CIV_HOOKS_PATH");
    if (env_dir != nullptr && env_dir[0] != '\0') {
        paths.push_back(std::string(env_dir) + "/" + hook_name + ".txt");
    }
    paths.push_back("data/scripts/hooks/" + hook_name + ".txt");
    paths.push_back("Civilization/data/scripts/hooks/" + hook_name + ".txt");

    const std::string exe_dir = executable_directory();
    if (!exe_dir.empty()) {
        paths.push_back(exe_dir + "/data/scripts/hooks/" + hook_name + ".txt");
        paths.push_back(exe_dir + "/../data/scripts/hooks/" + hook_name + ".txt");
    }
    return paths;
}

}  // namespace

void ScriptHooks::trigger_hook(const std::string& hook_name, GameContext& ctx,
                               Person* person, Kingdom* kingdom) {
    if (hook_name.empty() || hook_name.find('/') != std::string::npos ||
        hook_name.find('\\') != std::string::npos) {
        return;
    }

    std::string path;
    for (const std::string& candidate : hook_candidate_paths(hook_name)) {
        std::ifstream input(candidate);
        if (input.good()) {
            path = candidate;
            break;
        }
    }
    if (path.empty()) return;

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
