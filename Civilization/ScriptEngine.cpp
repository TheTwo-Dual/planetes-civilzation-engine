#include "ScriptEngine.h"

#include <cctype>
#include <cstdlib>
#include <iostream>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Common.h"
#include "GameContext.h"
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

void collect_let_names(const ScriptNode& node, std::set<std::string>& names) {
    if (node.type == NodeType::LET && !node.action_target.empty()) {
        names.insert(node.action_target);
    }
    for (const std::unique_ptr<ScriptNode>& child : node.children) {
        if (child) collect_let_names(*child, names);
    }
    for (const std::unique_ptr<ScriptNode>& child : node.else_children) {
        if (child) collect_let_names(*child, names);
    }
}

}  // namespace

ScriptEngine::ScriptEngine()
    : resolver_(), evaluator_(&resolver_), executor_(resolver_) {
    resolver_.set_context(context_);
    install_event_callback();
}

ScriptEngine::ScriptEngine(GameContext* context)
    : resolver_(), evaluator_(&resolver_), executor_(resolver_), context_(context) {
    resolver_.set_context(context_);
    install_event_callback();
}

void ScriptEngine::install_event_callback() {
    executor_.set_event_callback([this](const std::string& text) { on_event(text); });
}

void ScriptEngine::set_context(GameContext* context) {
    context_ = context;
    resolver_.set_context(context_);
}

void ScriptEngine::set_event_callback(ScriptActionExecutor::EventCallback callback) {
    executor_.set_event_callback(std::move(callback));
}

void ScriptEngine::on_event(const std::string& text) {
    if (context_ == nullptr) return;
    EventRecord event(context_->current_turn, format_time(context_->current_turn),
                      EventType::SOCIAL, active_kingdom_id_, text, false);
    if (active_kingdom_id_ >= 0) event.involved_kingdom_ids.push_back(active_kingdom_id_);
    context_->globalEventLog.push_back(event);
}

void ScriptEngine::validate_node(ScriptNode& node, const std::string& source_name,
                                  const std::set<std::string>& local_vars) {
    const auto validate_expression = [&](const std::string& expression) {
        for (const std::string& property :
             ScriptExpression::collect_properties(expression)) {
            if (local_vars.find(property) != local_vars.end()) continue;
            if (resolver_.has_property(property)) continue;
            node.valid = false;
            const std::string context =
                node.type == NodeType::COMPARE ? "in trigger; condition skipped"
                                               : "in expression; node skipped";
            std::cerr << "[script warning] " << source_name << ":" << node.line_number
                      << ": unknown property '" << property << "' " << context
                      << std::endl;
        }
    };

    if (node.type == NodeType::COMPARE || node.type == NodeType::EFFECT_IF) {
        validate_expression(node.expression);
    } else if (node.type == NodeType::LET) {
        validate_expression(node.action_value);
    } else if (node.type == NodeType::ACTION) {
        if (node.action_target != "spawn_event" &&
            local_vars.find(node.action_target) == local_vars.end()) {
            if (!resolver_.has_property(node.action_target)) {
                node.valid = false;
                std::cerr << "[script warning] " << source_name << ":" << node.line_number
                          << ": unknown property '" << node.action_target
                          << "' in action; action skipped" << std::endl;
            } else if (!resolver_.is_writable(node.action_target)) {
                node.valid = false;
                std::cerr << "[script warning] " << source_name << ":" << node.line_number
                          << ": property '" << node.action_target
                          << "' is read-only; action skipped" << std::endl;
            }
        }
    }

    for (const std::unique_ptr<ScriptNode>& child : node.children) {
        if (child) validate_node(*child, source_name, local_vars);
    }
    for (const std::unique_ptr<ScriptNode>& child : node.else_children) {
        if (child) validate_node(*child, source_name, local_vars);
    }
}

void ScriptEngine::validate_program(ScriptProgram& program,
                                    const std::string& source_name) {
    std::set<std::string> local_vars;
    if (program.effect_root) collect_let_names(*program.effect_root, local_vars);
    if (program.root) validate_node(*program.root, source_name, local_vars);
    if (program.effect_root) validate_node(*program.effect_root, source_name, local_vars);
}

bool ScriptEngine::load_file(const std::string& path) {
    program_ = ScriptParser::parse_file(path);
    validate_program(program_, path);
    loaded_ = true;
    return true;
}

bool ScriptEngine::load_text(const std::string& source) {
    program_ = ScriptParser::parse_text(source);
    validate_program(program_, "<text>");
    loaded_ = true;
    return true;
}

bool ScriptEngine::run_program(const ScriptProgram& program, Person* person, Kingdom* kingdom) {
    active_kingdom_id_ = kingdom != nullptr ? kingdom->id : -1;
    const bool triggered =
        !program.root || evaluator_.evaluate(*program.root, person, kingdom);
    if (!triggered) return false;
    return executor_.execute(program, person, kingdom);
}

bool ScriptEngine::run(Person* person, Kingdom* kingdom) {
    if (!loaded_) return false;
    return run_program(program_, person, kingdom);
}

bool ScriptEngine::run(const std::string& path, Person* person, Kingdom* kingdom) {
    return run_file(path, person, kingdom);
}

bool ScriptEngine::run_file(const std::string& path, Person* person, Kingdom* kingdom) {
    if (!load_file(path)) return false;
    return run(person, kingdom);
}

bool ScriptEngine::run_text(const std::string& source, Person* person, Kingdom* kingdom) {
    if (!load_text(source)) return false;
    return run(person, kingdom);
}
