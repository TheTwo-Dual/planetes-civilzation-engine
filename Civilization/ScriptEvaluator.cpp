#include "ScriptEvaluator.h"

#include <cctype>
#include <cmath>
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

bool split_comparison(const std::string& expression, std::string& lhs, std::string& op,
                      std::string& rhs) {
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

}  // namespace

ScriptEvaluator::ScriptEvaluator() : owned_resolver_(), resolver_(&owned_resolver_) {}

ScriptEvaluator::ScriptEvaluator(PropertyResolver resolver)
    : owned_resolver_(std::move(resolver)), resolver_(&owned_resolver_) {}

ScriptEvaluator::ScriptEvaluator(PropertyResolver* resolver)
    : owned_resolver_(), resolver_(resolver != nullptr ? resolver : &owned_resolver_) {}

double ScriptEvaluator::operand_value(const std::string& operand, const Person* person,
                                      const Kingdom* kingdom) const {
    const std::string value = trim(operand);
    const std::string lower = lower_copy(value);
    if (lower == "true") return 1.0;
    if (lower == "false") return 0.0;

    if (!value.empty()) {
        char* end = nullptr;
        const double number = std::strtod(value.c_str(), &end);
        if (end != nullptr && *end == '\0') return number;
    }
    return resolver_->resolve_property(value, person, kingdom);
}

bool ScriptEvaluator::evaluate_compare(const std::string& expression, const Person* person,
                                       const Kingdom* kingdom) const {
    std::string lhs;
    std::string op;
    std::string rhs;
    if (!split_comparison(expression, lhs, op, rhs)) {
        return operand_value(expression, person, kingdom) != 0.0;
    }

    const double left = operand_value(lhs, person, kingdom);
    const double right = operand_value(rhs, person, kingdom);
    if (op == ">") return left > right;
    if (op == "<") return left < right;
    if (op == ">=") return left >= right;
    if (op == "<=") return left <= right;
    if (op == "==") return std::fabs(left - right) <= 1e-9;
    if (op == "!=") return std::fabs(left - right) > 1e-9;
    return false;
}

bool ScriptEvaluator::evaluate(const ScriptNode& node, const Person* person,
                               const Kingdom* kingdom) const {
    if (node.type == NodeType::COMPARE) {
        if (!node.valid) return false;
        return evaluate_compare(node.expression, person, kingdom);
    }
    if (node.type == NodeType::ALL) {
        for (const std::unique_ptr<ScriptNode>& child : node.children) {
            if (!child || !evaluate(*child, person, kingdom)) return false;
        }
        return true;
    }
    if (node.type == NodeType::ANY) {
        for (const std::unique_ptr<ScriptNode>& child : node.children) {
            if (child && evaluate(*child, person, kingdom)) return true;
        }
        return false;
    }
    return false;
}

bool ScriptEvaluator::evaluate(const ScriptNode* node, const Person* person,
                               const Kingdom* kingdom) const {
    return node != nullptr && evaluate(*node, person, kingdom);
}

bool ScriptEvaluator::evaluate(const ScriptProgram& program, const Person* person,
                               const Kingdom* kingdom) const {
    return program.root && evaluate(*program.root, person, kingdom);
}

bool ScriptEvaluator::evaluate(const ScriptProgram* program, const Person* person,
                               const Kingdom* kingdom) const {
    return program != nullptr && evaluate(*program, person, kingdom);
}
