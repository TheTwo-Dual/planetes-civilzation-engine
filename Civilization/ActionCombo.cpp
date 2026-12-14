#include "ActionCombo.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <sys/stat.h>

#include "ActionExecutor.h"
#include "Common.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "PropertyResolver.h"
#include "ScriptExpression.h"

namespace {

std::string trim(const std::string& value) {
    size_t begin = 0;
    while (begin < value.size() &&
           std::isspace(static_cast<unsigned char>(value[begin]))) {
        ++begin;
    }
    size_t end = value.size();
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        --end;
    }
    return value.substr(begin, end - begin);
}

std::string lower_copy(const std::string& value) {
    std::string result = value;
    for (char& c : result) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return result;
}

bool parse_bool(const std::string& text, bool& value) {
    const std::string lower = lower_copy(trim(text));
    if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") {
        value = true;
        return true;
    }
    if (lower == "false" || lower == "0" || lower == "no" || lower == "off") {
        value = false;
        return true;
    }
    return false;
}

bool file_info(const std::string& path, long long& mtime, long long& size) {
    struct stat info;
    if (path.empty() || stat(path.c_str(), &info) != 0) return false;
#if defined(__linux__)
    mtime = static_cast<long long>(info.st_mtim.tv_sec) * 1000000000LL +
            static_cast<long long>(info.st_mtim.tv_nsec);
#else
    mtime = static_cast<long long>(info.st_mtime);
#endif
    size = static_cast<long long>(info.st_size);
    return true;
}

bool valid_condition(const std::string& condition, const std::string& rule_id,
                     int line) {
    PropertyResolver resolver;
    for (const std::string& property :
         ScriptExpression::collect_properties(condition)) {
        if (resolver.has_property(property)) continue;
        std::cerr << "[ActionCombo] line " << line << " rule '" << rule_id
                  << "': unknown property '" << property
                  << "'; rule skipped" << std::endl;
        return false;
    }
    return true;
}

bool is_war_action(const std::string& id) {
    return id == "declare_war" || id == "massacre" || id == "raid";
}

const Kingdom* find_kingdom(const std::vector<Kingdom>* kingdoms, int id) {
    if (kingdoms == nullptr) return nullptr;
    for (const Kingdom& kingdom : *kingdoms) {
        if (kingdom.alive && kingdom.id == id) return &kingdom;
    }
    return nullptr;
}

const Settlement* find_city(const std::vector<Kingdom>* kingdoms, int id,
                            const Kingdom*& owner) {
    owner = nullptr;
    if (kingdoms == nullptr) return nullptr;
    for (const Kingdom& kingdom : *kingdoms) {
        if (!kingdom.alive) continue;
        for (const Settlement& city : kingdom.territory.settlements) {
            if (city.id == id) {
                owner = &kingdom;
                return &city;
            }
        }
    }
    return nullptr;
}

void locate_target(const ActionCandidate& candidate,
                   const std::vector<Kingdom>* kingdoms,
                   const Kingdom*& kingdom, const Settlement*& city) {
    kingdom = nullptr;
    city = nullptr;
    if (candidate.target_scope == ActionTargetScope::KINGDOM) {
        kingdom = find_kingdom(kingdoms, candidate.target_id);
    } else if (candidate.target_scope == ActionTargetScope::SETTLEMENT) {
        const Kingdom* owner = nullptr;
        city = find_city(kingdoms, candidate.target_id, owner);
        kingdom = owner;
    }
}

std::uint64_t stable_hash(const std::string& value) {
    std::uint64_t hash = 1469598103934665603ULL;
    for (unsigned char c : value) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

struct RuleBuilder {
    ActionComboRule rule;
    bool has_id = false;
    bool has_action_a = false;
    bool has_action_b = false;
    int line = 0;

    void reset() {
        rule = ActionComboRule();
        has_id = false;
        has_action_a = false;
        has_action_b = false;
        line = 0;
    }
};

}  // namespace

void ActionComboRegistry::set_path(const std::string& path) {
    path_ = path;
    path_explicit_ = true;
    loaded_ = false;
    mtime_ = -1;
    file_size_ = -1;
    rules_.clear();
}

void ActionComboRegistry::clear() {
    rules_.clear();
    path_.clear();
    loaded_ = false;
    mtime_ = -1;
    file_size_ = -1;
    path_explicit_ = false;
}

std::string ActionComboRegistry::default_path() {
    const char* env = std::getenv("CIV_ACTION_COMBOS_PATH");
    if (env != nullptr && env[0] != '\0') return env;
    const char* candidates[] = {
        "data/scripts/action_combos.txt",
        "Civilization/data/scripts/action_combos.txt"
    };
    for (const char* candidate : candidates) {
        long long mtime = 0;
        long long size = 0;
        if (file_info(candidate, mtime, size)) return candidate;
    }
    return candidates[0];
}

ActionComboRegistry& ActionComboRegistry::instance() {
    static ActionComboRegistry registry;
    return registry;
}

bool ActionComboRegistry::load_file(const std::string& path) {
    path_ = path;
    path_explicit_ = true;
    rules_.clear();
    loaded_ = true;
    mtime_ = -1;
    file_size_ = -1;

    long long mtime = 0;
    long long size = 0;
    if (!file_info(path_, mtime, size)) return false;

    std::ifstream input(path_);
    if (!input.good()) return false;

    std::vector<ActionComboRule> parsed;
    std::set<std::string> seen_ids;
    RuleBuilder current;
    bool in_combo = false;
    bool in_conditions = false;
    int line_number = 0;
    int processed_lines = 0;

    auto finish_rule = [&]() {
        if (!in_combo || current.line == 0) {
            current.reset();
            return;
        }
        if (!current.has_id || !current.has_action_a || !current.has_action_b ||
            current.rule.action_a == current.rule.action_b) {
            std::cerr << "[ActionCombo] line " << current.line
                      << ": missing id/action_a/action_b or duplicate actions; rule skipped"
                      << std::endl;
            current.reset();
            return;
        }
        current.rule.mode = lower_copy(trim(current.rule.mode));
        if (current.rule.mode.empty()) current.rule.mode = "sequential";
        if (current.rule.mode != "sequential") {
            std::cerr << "[ActionCombo] line " << current.line << " rule '"
                      << current.rule.id << "': unsupported mode '"
                      << current.rule.mode << "'; rule skipped" << std::endl;
            current.reset();
            return;
        }
        if (current.rule.conditions.size() >
            static_cast<size_t>(MAX_ACTION_COMBO_CONDITIONS)) {
            std::cerr << "[ActionCombo] line " << current.line << " rule '"
                      << current.rule.id << "': too many conditions; rule skipped"
                      << std::endl;
            current.reset();
            return;
        }
        for (const std::string& condition : current.rule.conditions) {
            if (condition.empty() ||
                condition.size() > MAX_ACTION_COMBO_EXPR_LENGTH) {
                std::cerr << "[ActionCombo] line " << current.line << " rule '"
                          << current.rule.id << "': invalid condition; rule skipped"
                          << std::endl;
                current.reset();
                return;
            }
            if (!valid_condition(condition, current.rule.id, current.line)) {
                current.reset();
                return;
            }
        }
        if (!seen_ids.insert(current.rule.id).second) {
            std::cerr << "[ActionCombo] line " << current.line << " rule '"
                      << current.rule.id << "': duplicate id; later rule skipped"
                      << std::endl;
            current.reset();
            return;
        }
        if (parsed.size() >= static_cast<size_t>(MAX_ACTION_COMBO_RULES)) {
            std::cerr << "[ActionCombo] line " << current.line << " rule '"
                      << current.rule.id << "': rule limit reached; rule skipped"
                      << std::endl;
            current.reset();
            return;
        }
        parsed.push_back(current.rule);
        current.reset();
    };

    std::string raw;
    while (std::getline(input, raw)) {
        ++line_number;
        if (++processed_lines > MAX_ACTION_COMBO_LINES) {
            std::cerr << "[ActionCombo] line limit reached; remaining rules skipped"
                      << std::endl;
            break;
        }
        if (raw.size() > MAX_ACTION_COMBO_LINE_LENGTH) {
            std::cerr << "[ActionCombo] line " << line_number
                      << ": line too long; skipped" << std::endl;
            continue;
        }
        std::string line = trim(raw);
        if (line_number == 1 && line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line = trim(line.substr(3));
        }
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line = trim(line.substr(0, hash));
        const size_t slash_comment = line.find("//");
        if (slash_comment != std::string::npos) {
            line = trim(line.substr(0, slash_comment));
        }
        if (line.empty() || line[0] == ';') continue;
        if (!line.empty() && line[0] == '[') {
            finish_rule();
            in_conditions = false;
            in_combo = lower_copy(line) == "[combo]";
            if (!in_combo) {
                std::cerr << "[ActionCombo] line " << line_number
                          << ": unknown section; skipped" << std::endl;
            }
            continue;
        }
        if (in_conditions) {
            const size_t equals = line.find('=');
            const std::string key = equals == std::string::npos
                ? std::string()
                : lower_copy(trim(line.substr(0, equals)));
            const bool known_key =
                key == "id" || key == "action_a" || key == "action_b" ||
                key == "narrative_key" || key == "mode" ||
                key == "allow_war_combo" || key == "condition_all";
            if (line[0] != '[' && !known_key) {
                current.rule.conditions.push_back(line);
                continue;
            }
            in_conditions = false;
        }

        const size_t equals = line.find('=');
        std::string key;
        std::string value;
        bool block = false;
        if (equals != std::string::npos) {
            key = trim(line.substr(0, equals));
            value = trim(line.substr(equals + 1));
        } else if (!line.empty() && line.back() == ':') {
            key = trim(line.substr(0, line.size() - 1));
            block = true;
        } else {
            std::cerr << "[ActionCombo] line " << line_number
                      << ": malformed line; skipped" << std::endl;
            continue;
        }
        key = lower_copy(key);
        if (!in_combo) {
            std::cerr << "[ActionCombo] line " << line_number
                      << ": key outside [combo]; skipped" << std::endl;
            continue;
        }
        if (key == "condition_all") {
            if (block || value.empty()) {
                in_conditions = true;
            } else {
                current.rule.conditions.push_back(value);
            }
            continue;
        }
        if (key == "id") {
            current.rule.id = value;
            current.has_id = !value.empty();
        } else if (key == "action_a") {
            current.rule.action_a = value;
            current.has_action_a = !value.empty();
        } else if (key == "action_b") {
            current.rule.action_b = value;
            current.has_action_b = !value.empty();
        } else if (key == "narrative_key") {
            current.rule.narrative_key = value;
        } else if (key == "mode") {
            current.rule.mode = value;
        } else if (key == "allow_war_combo") {
            bool allowed = false;
            if (!parse_bool(value, allowed)) {
                std::cerr << "[ActionCombo] line " << line_number
                          << ": invalid allow_war_combo; rule skipped" << std::endl;
                current.reset();
                in_combo = false;
            } else {
                current.rule.allow_war_combo = allowed;
            }
        } else {
            std::cerr << "[ActionCombo] line " << line_number << ": unknown key '"
                      << key << "'; ignored" << std::endl;
        }
        if (current.line == 0) current.line = line_number;
    }
    finish_rule();

    std::sort(parsed.begin(), parsed.end(),
              [](const ActionComboRule& a, const ActionComboRule& b) {
                  return a.id < b.id;
              });
    rules_.swap(parsed);
    mtime_ = mtime;
    file_size_ = size;
    return true;
}

bool ActionComboRegistry::reload_if_changed() {
    if (!path_explicit_ || path_.empty()) path_ = default_path();
    long long mtime = -1;
    long long size = -1;
    if (!file_info(path_, mtime, size)) {
        if (!loaded_ || !rules_.empty()) {
            rules_.clear();
            loaded_ = true;
            mtime_ = -1;
            file_size_ = -1;
        }
        return false;
    }
    if (!loaded_ || mtime != mtime_ || size != file_size_) {
        return load_file(path_);
    }
    return true;
}

const std::vector<ActionComboRule>& ActionComboRegistry::rules() {
    reload_if_changed();
    return rules_;
}

ActionResult execute_external_action_combo(const ActionPlan& plan, Kingdom& actor,
                                           GameContext& ctx, int turn,
                                           std::vector<Kingdom>* kingdoms,
                                           const ActionExecutor& executor) {
    ActionResult result;
    if (!plan.external_combo || !plan.has_primary() || !plan.has_secondary ||
        !actor.alive || kingdoms == nullptr) {
        return result;
    }

    const bool has_war = is_war_action(plan.primary.action.id) ||
                         is_war_action(plan.secondary.action.id);
    if (has_war && !plan.allow_war_combo) {
        result = executor.execute_kingdom_action(plan.primary, actor, ctx, turn,
                                                 kingdoms);
        result.context["combo"] = plan.combo_id;
        result.context["combo_fallback"] = "1";
        result.context["first_executed"] = result.executed ? "1" : "0";
        result.context["second_executed"] = "0";
        return result;
    }

    const Kingdom* target_kingdom = nullptr;
    const Settlement* target_city = nullptr;
    locate_target(plan.primary, kingdoms, target_kingdom, target_city);
    if (target_kingdom == nullptr) {
        locate_target(plan.secondary, kingdoms, target_kingdom, target_city);
    }
    if (target_kingdom == nullptr) {
        result = executor.execute_kingdom_action(plan.primary, actor, ctx, turn,
                                                 kingdoms);
        return result;
    }

    const std::string target_name = target_city != nullptr
        ? target_city->name : target_kingdom->name;
    const bool international = target_kingdom->id != actor.id;
    EventType type = has_war ? EventType::WAR
                             : (international ? EventType::INTERNATIONAL
                                              : EventType::POLITICAL);

    std::map<std::string, std::string> args;
    args["attacker"] = actor.name;
    args["defender"] = target_kingdom->name;
    args["target"] = target_name;
    args["settlement"] = target_name;
    args["combo"] = plan.combo_id;
    args["turn"] = std::to_string(turn);
    std::string description;
    if (!plan.combo_narrative_key.empty()) {
        const std::uint64_t seed = stable_hash(plan.combo_id + "|" + actor.name +
                                               "|" + target_name + "|" +
                                               std::to_string(turn));
        description = NarrativeTranslator::get_narrative_random(
            plan.combo_narrative_key, seed, args);
    }
    if (description.empty()) {
        description = "【" + plan.combo_id + "】" + actor.name + " 对 " +
                      target_name + " 发动组合行动。";
    }

    EventRecord event(turn, format_time(turn), type, actor.id, description,
                      international);
    event.name = plan.combo_id;
    event.involved_kingdom_ids.push_back(actor.id);
    if (target_kingdom->id != actor.id) {
        event.involved_kingdom_ids.push_back(target_kingdom->id);
    }
    const int parent_event_id = ctx.push_global_event(event);

    const int old_parent = ctx.current_causal_parent_event_id;
    ctx.current_causal_parent_event_id = parent_event_id;
    const ActionResult first_result =
        executor.execute_kingdom_action(plan.primary, actor, ctx, turn, kingdoms);
    const ActionResult second_result =
        executor.execute_kingdom_action(plan.secondary, actor, ctx, turn, kingdoms);
    ctx.current_causal_parent_event_id = old_parent;

    result.executed = true;
    result.narrative_key = plan.combo_narrative_key;
    result.context["action"] = plan.combo_id;
    result.context["combo"] = plan.combo_id;
    result.context["actor"] = actor.name;
    result.context["target"] = target_name;
    result.context["attacker"] = actor.name;
    result.context["defender"] = target_kingdom->name;
    result.context["settlement"] = target_name;
    result.context["turn"] = std::to_string(turn);
    result.context["event_id"] = std::to_string(parent_event_id);
    result.context["first_executed"] = first_result.executed ? "1" : "0";
    result.context["second_executed"] = second_result.executed ? "1" : "0";
    return result;
}
