#ifndef CIVILIZATION_SCRIPTEXPRESSION_H
#define CIVILIZATION_SCRIPTEXPRESSION_H

#include <map>
#include <string>
#include <vector>

#include "PropertyResolver.h"

struct Person;
struct Kingdom;

// CR-7A: arithmetic expression and comparison evaluation shared by the
// trigger evaluator and the effect executor. Local variables are supplied by
// the caller and live only for one script run.
class ScriptExpression {
public:
    static double evaluate(const std::string& expression, PropertyResolver& resolver,
                           const Person* person, const Kingdom* kingdom,
                           const std::map<std::string, double>* variables, bool* ok);

    static bool evaluate_condition(const std::string& expression,
                                   PropertyResolver& resolver, const Person* person,
                                   const Kingdom* kingdom,
                                   const std::map<std::string, double>* variables,
                                   bool* ok);

    // Collect property-like identifiers from an expression. Function-style
    // properties such as kingdom.has_treaty(TRADE) are returned as one name.
    static std::vector<std::string> collect_properties(const std::string& expression);
};

#endif  // CIVILIZATION_SCRIPTEXPRESSION_H
