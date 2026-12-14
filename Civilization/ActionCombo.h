#ifndef CIVILIZATION_ACTION_COMBO_H
#define CIVILIZATION_ACTION_COMBO_H

#include <string>
#include <vector>

#include "Types.h"

struct GameContext;
struct Kingdom;
class ActionExecutor;

// CR-7B: external action-combo rules loaded from data/scripts/action_combos.txt.
struct ActionComboRule {
    std::string id;
    std::string action_a;
    std::string action_b;
    std::string narrative_key;
    std::vector<std::string> conditions;
    std::string mode = "sequential";
    bool allow_war_combo = false;
};

class ActionComboRegistry {
public:
    ActionComboRegistry() = default;

    void set_path(const std::string& path);
    const std::string& path() const { return path_; }
    void clear();

    bool load_file(const std::string& path);
    bool reload_if_changed();
    const std::vector<ActionComboRule>& rules();
    const std::vector<ActionComboRule>& rules() const { return rules_; }

    static std::string default_path();
    static ActionComboRegistry& instance();

private:
    std::string path_;
    std::vector<ActionComboRule> rules_;
    long long mtime_ = -1;
    long long file_size_ = -1;
    bool loaded_ = false;
    bool path_explicit_ = false;
};

// Executes an external rule's sequential effects and builds the parent/child
// causal chain. Never modifies MA ActionExecutor internals.
ActionResult execute_external_action_combo(const ActionPlan& plan, Kingdom& actor,
                                           GameContext& ctx, int turn,
                                           std::vector<Kingdom>* kingdoms,
                                           const ActionExecutor& executor);

#endif  // CIVILIZATION_ACTION_COMBO_H
