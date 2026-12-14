#include "ScriptActionExecutor.h"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "Constants.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "ScriptExpression.h"
#include "Types.h"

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

std::string unquote(const std::string& text) {
    const std::string value = trim(text);
    if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
                              (value.front() == '\'' && value.back() == '\''))) {
        return value.substr(1, value.size() - 2);
    }
    return value;
}

template <typename T>
void sort_by_id(std::vector<T*>& values) {
    std::stable_sort(values.begin(), values.end(),
                     [](const T* a, const T* b) { return a->id < b->id; });
}

}  // namespace

ScriptActionExecutor::ScriptActionExecutor() : owned_resolver_(), resolver_(&owned_resolver_) {}

ScriptActionExecutor::ScriptActionExecutor(PropertyResolver& resolver)
    : owned_resolver_(), resolver_(&resolver) {}

void ScriptActionExecutor::set_event_callback(EventCallback callback) {
    event_callback_ = std::move(callback);
}

bool ScriptActionExecutor::charge(ExecState& state) const {
    if (state.aborted) return false;
    ++state.ops;
    if (state.ops > MAX_SCRIPT_OPS_PER_RUN) {
        if (!state.budget_warned) {
            std::cerr << "[script warning] operation budget exceeded ("
                      << MAX_SCRIPT_OPS_PER_RUN << "); script aborted" << std::endl;
            state.budget_warned = true;
        }
        state.aborted = true;
        return false;
    }
    return true;
}

bool ScriptActionExecutor::execute_action(const ScriptNode& node, Person* person,
                                          Kingdom* kingdom, ExecState& state) const {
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

    bool expression_ok = false;
    const double delta = ScriptExpression::evaluate(
        value, *resolver_, person, kingdom, &state.variables, &expression_ok);
    if (!expression_ok) {
        std::cerr << "[script warning] invalid expression in action at line "
                  << node.line_number << ": " << value << std::endl;
        return false;
    }

    const auto variable = state.variables.find(target);
    const double current = variable != state.variables.end()
        ? variable->second
        : resolver_->resolve_property(target, person, kingdom);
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
    if (variable != state.variables.end()) {
        state.variables[target] = next;
    } else {
        resolver_->set_property(target, person, kingdom, next);
    }
    return true;
}

bool ScriptActionExecutor::execute_node(const ScriptNode& node, Person* person,
                                        Kingdom* kingdom, ExecState& state,
                                        int depth) const {
    if (state.aborted) return false;
    if (depth > MAX_SCRIPT_DEPTH) {
        if (!state.depth_warned) {
            std::cerr << "[script warning] nesting depth exceeded ("
                      << MAX_SCRIPT_DEPTH << "); script aborted" << std::endl;
            state.depth_warned = true;
        }
        state.aborted = true;
        return false;
    }
    if (!charge(state)) return false;

    if (node.type == NodeType::ACTION) {
        if (!node.valid) return true;
        return execute_action(node, person, kingdom, state);
    }
    if (node.type == NodeType::LET) {
        if (!node.valid) return true;
        bool ok = false;
        const double value = ScriptExpression::evaluate(
            node.action_value, *resolver_, person, kingdom, &state.variables, &ok);
        if (!ok) {
            std::cerr << "[script warning] invalid let expression at line "
                      << node.line_number << ": " << node.action_value << std::endl;
            return false;
        }
        state.variables[node.action_target] = value;
        return true;
    }
    if (node.type == NodeType::EFFECT_IF) {
        if (!node.valid) return true;
        bool ok = false;
        const bool condition = ScriptExpression::evaluate_condition(
            node.expression, *resolver_, person, kingdom, &state.variables, &ok);
        if (!ok) {
            std::cerr << "[script warning] invalid condition at line "
                      << node.line_number << ": " << node.expression << std::endl;
            return false;
        }
        const std::vector<std::unique_ptr<ScriptNode>>& branch =
            condition ? node.children : node.else_children;
        for (const std::unique_ptr<ScriptNode>& child : branch) {
            if (!child) continue;
            if (!execute_node(*child, person, kingdom, state, depth + 1)) return false;
        }
        return true;
    }
    if (node.type == NodeType::FOR_EACH_SETTLEMENT) {
        if (kingdom == nullptr) return true;
        std::vector<Settlement*> settlements;
        for (Settlement& settlement : kingdom->territory.settlements) {
            settlements.push_back(&settlement);
        }
        sort_by_id(settlements);
        const Settlement* previous = resolver_->loop_settlement();
        for (Settlement* settlement : settlements) {
            if (!charge(state)) break;
            resolver_->set_loop_settlement(settlement);
            for (const std::unique_ptr<ScriptNode>& child : node.children) {
                if (!child) continue;
                if (!execute_node(*child, person, kingdom, state, depth + 1)) break;
            }
            if (state.aborted) break;
        }
        resolver_->set_loop_settlement(previous);
        return !state.aborted;
    }
    if (node.type == NodeType::FOR_EACH_PERSON) {
        GameContext* context = resolver_->context();
        if (context == nullptr || kingdom == nullptr) return true;
        std::vector<Person*> persons;
        for (Person& resident : context->persons) {
            if (resident.is_alive && resident.kingdom_id == kingdom->id) {
                persons.push_back(&resident);
            }
        }
        sort_by_id(persons);
        const Person* previous = resolver_->loop_person();
        for (Person* resident : persons) {
            if (!charge(state)) break;
            resolver_->set_loop_person(resident);
            for (const std::unique_ptr<ScriptNode>& child : node.children) {
                if (!child) continue;
                if (!execute_node(*child, person, kingdom, state, depth + 1)) break;
            }
            if (state.aborted) break;
        }
        resolver_->set_loop_person(previous);
        return !state.aborted;
    }
    if (node.type == NodeType::FOR_EACH_TREATY) {
        GameContext* context = resolver_->context();
        if (context == nullptr || kingdom == nullptr) return true;
        std::vector<Treaty*> treaties;
        for (Treaty& treaty : context->active_treaties) {
            if (treaty.party_a == kingdom->id || treaty.party_b == kingdom->id) {
                treaties.push_back(&treaty);
            }
        }
        sort_by_id(treaties);
        const Treaty* previous = resolver_->loop_treaty();
        for (Treaty* treaty : treaties) {
            if (!charge(state)) break;
            resolver_->set_loop_treaty(treaty);
            for (const std::unique_ptr<ScriptNode>& child : node.children) {
                if (!child) continue;
                if (!execute_node(*child, person, kingdom, state, depth + 1)) break;
            }
            if (state.aborted) break;
        }
        resolver_->set_loop_treaty(previous);
        return !state.aborted;
    }
    if (node.type == NodeType::ALL) {
        for (const std::unique_ptr<ScriptNode>& child : node.children) {
            if (child && !execute_node(*child, person, kingdom, state, depth + 1)) {
                return false;
            }
        }
        return true;
    }
    if (node.type == NodeType::ANY) {
        bool any = false;
        for (const std::unique_ptr<ScriptNode>& child : node.children) {
            if (child && execute_node(*child, person, kingdom, state, depth + 1)) {
                any = true;
            }
            if (state.aborted) break;
        }
        return any && !state.aborted;
    }
    return false;
}

bool ScriptActionExecutor::execute(const ScriptNode& node, Person* person,
                                   Kingdom* kingdom) const {
    ExecState state;
    return execute_node(node, person, kingdom, state, 0);
}

bool ScriptActionExecutor::execute(const ScriptProgram& program, Person* person,
                                   Kingdom* kingdom) const {
    if (!program.effect_root) return true;
    ExecState state;
    return execute_node(*program.effect_root, person, kingdom, state, 0);
}
