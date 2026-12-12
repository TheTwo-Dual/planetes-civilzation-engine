#include "ScriptActionExecutor.h"

#include <cctype>
#include <cstdlib>
#include <string>
#include <utility>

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

std::string lower_copy(const std::string& value) {
    std::string result = value;
    for (char& c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}

bool split_action(const std::string& text, std::string& target, std::string& op,
                  std::string& value) {
    bool quoted = false;
    int depth = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '"' || c == '\'') {
            quoted = !quoted;
            continue;
        }
        if (quoted) continue;
        if (c == '(') {
            ++depth;
            continue;
        }
        if (c == ')') {
            if (depth > 0) --depth;
            continue;
        }
        if (depth != 0) continue;

        if ((c == '+' || c == '-') && i + 1 < text.size() && text[i + 1] == '=') {
            target = trim(text.substr(0, i));
            op = text.substr(i, 2);
            value = trim(text.substr(i + 2));
            return !target.empty() && !value.empty();
        }
        if (c == '=' && (i == 0 || (text[i - 1] != '+' && text[i - 1] != '-' &&
                                    text[i - 1] != '=' && text[i - 1] != '!' &&
                                    text[i - 1] != '>' && text[i - 1] != '<')) &&
            (i + 1 >= text.size() || text[i + 1] != '=')) {
            target = trim(text.substr(0, i));
            op = "=";
            value = trim(text.substr(i + 1));
            return !target.empty() && !value.empty();
        }
    }
    return false;
}

bool parse_number(const std::string& text, double& result) {
    const std::string value = trim(text);
    const std::string lower = lower_copy(value);
    if (lower == "true") {
        result = 1.0;
        return true;
    }
    if (lower == "false") {
        result = 0.0;
        return true;
    }
    if (value.empty()) return false;
    char* end = nullptr;
    result = std::strtod(value.c_str(), &end);
    return end != nullptr && *end == '\0';
}

std::string unquote(const std::string& text) {
    const std::string value = trim(text);
    if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
                              (value.front() == '\'' && value.back() == '\''))) {
        return value.substr(1, value.size() - 2);
    }
    return value;
}

}  // namespace

ScriptActionExecutor::ScriptActionExecutor() : owned_resolver_(), resolver_(&owned_resolver_) {}

ScriptActionExecutor::ScriptActionExecutor(PropertyResolver& resolver)
    : owned_resolver_(), resolver_(&resolver) {}

void ScriptActionExecutor::set_event_callback(EventCallback callback) {
    event_callback_ = std::move(callback);
}

bool ScriptActionExecutor::execute_action(const ScriptNode& node, Person* person,
                                    Kingdom* kingdom) const {
    std::string target = node.action_target;
    std::string op = node.action_operator;
    std::string value = node.action_value;
    if (target.empty() || op.empty() || value.empty()) {
        if (!split_action(node.expression, target, op, value)) return false;
    }

    if (target == "spawn_event") {
        const std::string event_text = unquote(value);
        if (!event_text.empty() && event_callback_) event_callback_(event_text);
        return !event_text.empty();
    }

    double delta = 0.0;
    if (!parse_number(value, delta)) return false;

    const double current = resolver_->resolve_property(target, person, kingdom);
    double next = current;
    if (op == "+=") {
        next = current + delta;
    } else if (op == "-=") {
        next = current - delta;
    } else if (op == "=") {
        next = delta;
    } else {
        return false;
    }
    resolver_->set_property(target, person, kingdom, next);
    return true;
}

bool ScriptActionExecutor::execute(const ScriptNode& node, Person* person, Kingdom* kingdom) const {
    if (node.type == NodeType::ACTION) {
        if (!node.valid) return true;
        return execute_action(node, person, kingdom);
    }
    if (node.type == NodeType::ALL) {
        for (const std::unique_ptr<ScriptNode>& child : node.children) {
            if (child && !execute(*child, person, kingdom)) return false;
        }
        return true;
    }
    if (node.type == NodeType::ANY) {
        bool any = false;
        for (const std::unique_ptr<ScriptNode>& child : node.children) {
            if (child && execute(*child, person, kingdom)) any = true;
        }
        return any;
    }
    return false;
}

bool ScriptActionExecutor::execute(const ScriptProgram& program, Person* person,
                             Kingdom* kingdom) const {
    if (!program.effect_root) return true;
    return execute(*program.effect_root, person, kingdom);
}
