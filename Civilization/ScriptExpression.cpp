#include "ScriptExpression.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "ScriptLexer.h"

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

class ExpressionParser {
public:
    ExpressionParser(const std::vector<ScriptToken>& tokens, PropertyResolver& resolver,
                     const Person* person, const Kingdom* kingdom,
                     const std::map<std::string, double>* variables)
        : tokens_(tokens), resolver_(resolver), person_(person), kingdom_(kingdom),
          variables_(variables) {}

    double parse(bool* ok) {
        ok_ = true;
        if (tokens_.empty()) {
            *ok = false;
            return 0.0;
        }
        const double value = parse_expression();
        if (pos_ != tokens_.size()) ok_ = false;
        *ok = ok_;
        return value;
    }

private:
    double parse_expression() {
        double value = parse_term();
        while (pos_ < tokens_.size() && tokens_[pos_].type == ScriptToken::Type::OPERATOR &&
               (tokens_[pos_].text == "+" || tokens_[pos_].text == "-")) {
            const std::string op = tokens_[pos_++].text;
            const double rhs = parse_term();
            value = op == "+" ? value + rhs : value - rhs;
        }
        return value;
    }

    double parse_term() {
        double value = parse_unary();
        while (pos_ < tokens_.size() && tokens_[pos_].type == ScriptToken::Type::OPERATOR &&
               (tokens_[pos_].text == "*" || tokens_[pos_].text == "/")) {
            const std::string op = tokens_[pos_++].text;
            const double rhs = parse_unary();
            if (op == "/" && rhs == 0.0) {
                ok_ = false;
                return 0.0;
            }
            value = op == "*" ? value * rhs : value / rhs;
        }
        return value;
    }

    double parse_unary() {
        if (pos_ < tokens_.size() && tokens_[pos_].type == ScriptToken::Type::OPERATOR &&
            (tokens_[pos_].text == "+" || tokens_[pos_].text == "-")) {
            const std::string op = tokens_[pos_++].text;
            const double value = parse_unary();
            return op == "-" ? -value : value;
        }
        return parse_primary();
    }

    double parse_primary() {
        if (pos_ >= tokens_.size()) {
            ok_ = false;
            return 0.0;
        }
        const ScriptToken& token = tokens_[pos_];
        if (token.type == ScriptToken::Type::NUMBER) {
            ++pos_;
            char* end = nullptr;
            const double value = std::strtod(token.text.c_str(), &end);
            if (end == nullptr || *end != '\0') ok_ = false;
            return value;
        }
        if (token.type == ScriptToken::Type::BOOLEAN) {
            ++pos_;
            return token.text == "true" ? 1.0 : 0.0;
        }
        if (token.type == ScriptToken::Type::LPAREN) {
            ++pos_;
            const double value = parse_expression();
            if (pos_ >= tokens_.size() ||
                tokens_[pos_].type != ScriptToken::Type::RPAREN) {
                ok_ = false;
                return 0.0;
            }
            ++pos_;
            return value;
        }
        if (token.type == ScriptToken::Type::IDENTIFIER) {
            std::string name = token.text;
            ++pos_;
            if (pos_ < tokens_.size() &&
                tokens_[pos_].type == ScriptToken::Type::LPAREN) {
                name = parse_function_name(name);
            }
            if (variables_ != nullptr) {
                const auto it = variables_->find(name);
                if (it != variables_->end()) return it->second;
            }
            if (!resolver_.has_property(name)) {
                ok_ = false;
                return 0.0;
            }
            return resolver_.resolve_property(name, person_, kingdom_);
        }
        ok_ = false;
        return 0.0;
    }

    std::string parse_function_name(const std::string& name) {
        ++pos_;  // '('
        std::string result = name + "(";
        int depth = 1;
        bool first = true;
        while (pos_ < tokens_.size() && depth > 0) {
            const ScriptToken& token = tokens_[pos_++];
            if (token.type == ScriptToken::Type::LPAREN) {
                ++depth;
            } else if (token.type == ScriptToken::Type::RPAREN) {
                --depth;
                if (depth == 0) break;
            }
            if (!first) result += ",";
            result += token.text;
            first = false;
        }
        result += ")";
        return result;
    }

    const std::vector<ScriptToken>& tokens_;
    PropertyResolver& resolver_;
    const Person* person_;
    const Kingdom* kingdom_;
    const std::map<std::string, double>* variables_;
    size_t pos_ = 0;
    bool ok_ = true;
};

}  // namespace

double ScriptExpression::evaluate(const std::string& expression,
                                  PropertyResolver& resolver, const Person* person,
                                  const Kingdom* kingdom,
                                  const std::map<std::string, double>* variables,
                                  bool* ok) {
    const std::vector<ScriptToken> tokens =
        ScriptLexer::tokenize_expression(expression);
    ExpressionParser parser(tokens, resolver, person, kingdom, variables);
    bool local_ok = false;
    const double value = parser.parse(&local_ok);
    if (ok != nullptr) *ok = local_ok;
    return value;
}

bool ScriptExpression::evaluate_condition(const std::string& expression,
                                          PropertyResolver& resolver,
                                          const Person* person, const Kingdom* kingdom,
                                          const std::map<std::string, double>* variables,
                                          bool* ok) {
    std::string lhs;
    std::string op;
    std::string rhs;
    if (!split_comparison(expression, lhs, op, rhs)) {
        bool expression_ok = false;
        const double value =
            evaluate(expression, resolver, person, kingdom, variables, &expression_ok);
        if (ok != nullptr) *ok = expression_ok;
        return expression_ok && value != 0.0;
    }

    bool left_ok = false;
    bool right_ok = false;
    const double left = evaluate(lhs, resolver, person, kingdom, variables, &left_ok);
    const double right = evaluate(rhs, resolver, person, kingdom, variables, &right_ok);
    if (ok != nullptr) *ok = left_ok && right_ok;
    if (!left_ok || !right_ok) return false;
    if (op == ">") return left > right;
    if (op == "<") return left < right;
    if (op == ">=") return left >= right;
    if (op == "<=") return left <= right;
    if (op == "==") return std::fabs(left - right) <= 1e-9;
    if (op == "!=") return std::fabs(left - right) > 1e-9;
    return false;
}

std::vector<std::string> ScriptExpression::collect_properties(
    const std::string& expression) {
    std::vector<std::string> properties;
    const std::vector<ScriptToken> tokens =
        ScriptLexer::tokenize_expression(expression);
    for (size_t i = 0; i < tokens.size(); ++i) {
        if (tokens[i].type != ScriptToken::Type::IDENTIFIER) continue;
        std::string name = tokens[i].text;
        if (i + 1 < tokens.size() &&
            tokens[i + 1].type == ScriptToken::Type::LPAREN) {
            name += "(";
            size_t j = i + 2;
            int depth = 1;
            bool first = true;
            while (j < tokens.size() && depth > 0) {
                if (tokens[j].type == ScriptToken::Type::LPAREN) {
                    ++depth;
                } else if (tokens[j].type == ScriptToken::Type::RPAREN) {
                    --depth;
                    if (depth == 0) break;
                }
                if (!first) name += ",";
                name += tokens[j].text;
                first = false;
                ++j;
            }
            name += ")";
            i = j;
        }
        properties.push_back(name);
    }
    return properties;
}
