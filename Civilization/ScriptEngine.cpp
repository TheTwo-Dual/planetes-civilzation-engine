#include "ScriptEngine.h"

#include <cctype>
#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "Common.h"
#include "GameContext.h"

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

bool split_comparison(const std::string& expression, std::string& lhs,
                      std::string& op, std::string& rhs) {
    int depth = 0;
    for (size_t i = 0; i < expression.size(); ++i) {
        const char c = expression[i];
        if (c == '(') {
            ++depth;
            continue;
        }
        if (c == ')') {
            if (depth > 0) --depth;
            continue;
        }
        if (depth != 0) continue;

        size_t width = 0;
        if ((c == '>' || c == '<' || c == '=' || c == '!') &&
            i + 1 < expression.size() && expression[i + 1] == '=') {
            width = 2;
        } else if (c == '>' || c == '<') {
            width = 1;
        }
        if (width == 0) continue;

        lhs = trim(expression.substr(0, i));
        op = expression.substr(i, width);
        rhs = trim(expression.substr(i + width));
        return !lhs.empty() && !rhs.empty();
    }
    return false;
}

void collect_operand(const std::string& raw, std::vector<std::string>& operands) {
    const std::string value = trim(raw);
    if (value.empty()) return;
    const std::string lower = lower_copy(value);
    if (lower == "true" || lower == "false") return;
    if (value.front() == '"' || value.front() == '\'') return;

    char* end = nullptr;
    std::strtod(value.c_str(), &end);
    if (end != nullptr && *end == '\0') return;

    operands.push_back(value);
}

void collect_operands(const std::string& expression,
                      std::vector<std::string>& operands) {
    std::string lhs;
    std::string op;
    std::string rhs;
    if (split_comparison(expression, lhs, op, rhs)) {
        collect_operand(lhs, operands);
        collect_operand(rhs, operands);
        return;
    }
    collect_operand(expression, operands);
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

void ScriptEngine::validate_node(ScriptNode& node, const std::string& source_name) {
    if (node.type == NodeType::COMPARE) {
        std::vector<std::string> operands;
        collect_operands(node.expression, operands);
        for (const std::string& property : operands) {
            if (resolver_.has_property(property)) continue;
            node.valid = false;
            std::cerr << "[script warning] " << source_name << ":" << node.line_number
                      << ": unknown property '" << property
                      << "' in trigger; condition skipped" << std::endl;
        }
    } else if (node.type == NodeType::ACTION) {
        if (node.action_target != "spawn_event") {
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
        if (child) validate_node(*child, source_name);
    }
}

void ScriptEngine::validate_program(ScriptProgram& program,
                                    const std::string& source_name) {
    if (program.root) validate_node(*program.root, source_name);
    if (program.effect_root) validate_node(*program.effect_root, source_name);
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
