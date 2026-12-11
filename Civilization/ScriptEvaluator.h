#ifndef CIVILIZATION_SCRIPTEVALUATOR_H
#define CIVILIZATION_SCRIPTEVALUATOR_H

#include "PropertyResolver.h"
#include "ScriptParser.h"

struct Person;
struct Kingdom;

// Z25-A: recursive boolean evaluator for a parsed script AST.
class ScriptEvaluator {
public:
    ScriptEvaluator();
    explicit ScriptEvaluator(PropertyResolver resolver);
    explicit ScriptEvaluator(PropertyResolver* resolver);
    ScriptEvaluator(const ScriptEvaluator&) = delete;
    ScriptEvaluator& operator=(const ScriptEvaluator&) = delete;
    ScriptEvaluator(ScriptEvaluator&&) = delete;
    ScriptEvaluator& operator=(ScriptEvaluator&&) = delete;

    bool evaluate(const ScriptNode& node, const Person* person, const Kingdom* kingdom) const;
    bool evaluate(const ScriptNode* node, const Person* person, const Kingdom* kingdom) const;
    bool evaluate(const ScriptProgram& program, const Person* person,
                  const Kingdom* kingdom) const;
    bool evaluate(const ScriptProgram* program, const Person* person,
                  const Kingdom* kingdom) const;

    const PropertyResolver& resolver() const { return *resolver_; }
    PropertyResolver& resolver() { return *resolver_; }

private:
    double operand_value(const std::string& operand, const Person* person,
                         const Kingdom* kingdom) const;
    bool evaluate_compare(const std::string& expression, const Person* person,
                          const Kingdom* kingdom) const;

    PropertyResolver owned_resolver_;
    PropertyResolver* resolver_;
};

#endif  // CIVILIZATION_SCRIPTEVALUATOR_H
