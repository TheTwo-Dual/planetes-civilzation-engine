#include "ScriptEvaluator.h"

#include "ScriptExpression.h"

#include <utility>

ScriptEvaluator::ScriptEvaluator() : owned_resolver_(), resolver_(&owned_resolver_) {}

ScriptEvaluator::ScriptEvaluator(PropertyResolver resolver)
    : owned_resolver_(std::move(resolver)), resolver_(&owned_resolver_) {}

ScriptEvaluator::ScriptEvaluator(PropertyResolver* resolver)
    : owned_resolver_(), resolver_(resolver != nullptr ? resolver : &owned_resolver_) {}

bool ScriptEvaluator::evaluate_compare(const std::string& expression, const Person* person,
                                       const Kingdom* kingdom) const {
    bool ok = false;
    const bool result = ScriptExpression::evaluate_condition(
        expression, *resolver_, person, kingdom, nullptr, &ok);
    return ok && result;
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
