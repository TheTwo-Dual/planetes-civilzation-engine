#include "ScriptLexer.h"

#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>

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

std::string strip_comment(const std::string& line) {
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '"') quoted = !quoted;
        if (quoted) continue;
        if (line[i] == '#') return line.substr(0, i);
        if (line[i] == '/' && i + 1 < line.size() && line[i + 1] == '/') {
            return line.substr(0, i);
        }
    }
    return line;
}

bool is_identifier_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}

bool is_identifier_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.';
}

std::string lower_copy(const std::string& value) {
    std::string result = value;
    for (char& c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}

}  // namespace

std::vector<ScriptLine> ScriptLexer::lex(const std::string& source) {
    std::vector<ScriptLine> lines;
    std::istringstream input(source);
    std::string raw;
    int line_number = 0;

    while (std::getline(input, raw)) {
        ++line_number;
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();

        int indent = 0;
        size_t cursor = 0;
        while (cursor < raw.size()) {
            if (raw[cursor] == ' ') {
                ++indent;
                ++cursor;
            } else if (raw[cursor] == '\t') {
                indent += 4;
                ++cursor;
            } else {
                break;
            }
        }

        std::string text = trim(strip_comment(raw.substr(cursor)));
        if (text.empty()) continue;
        if (text.front() == '[' && text.back() == ']') continue;

        ScriptLine line;
        line.line_number = line_number;
        line.indent = indent;
        line.is_block = text.back() == ':';
        if (line.is_block) {
            text.pop_back();
            line.text = trim(text);
        } else {
            line.text = text;
        }
        if (!line.text.empty()) lines.push_back(line);
    }
    return lines;
}

std::vector<ScriptLine> ScriptLexer::lex_file(const std::string& path) {
    std::ifstream input(path.c_str(), std::ios::binary);
    if (!input) throw std::runtime_error("cannot open script file: " + path);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return lex(buffer.str());
}

std::vector<ScriptToken> ScriptLexer::tokenize_expression(const std::string& expression) {
    std::vector<ScriptToken> tokens;
    bool expect_operand = true;
    size_t i = 0;
    while (i < expression.size()) {
        const char c = expression[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
            continue;
        }

        if (c == '(') {
            tokens.push_back({ScriptToken::Type::LPAREN, "("});
            expect_operand = true;
            ++i;
            continue;
        }
        if (c == ')') {
            tokens.push_back({ScriptToken::Type::RPAREN, ")"});
            expect_operand = false;
            ++i;
            continue;
        }
        if (c == ',') {
            tokens.push_back({ScriptToken::Type::COMMA, ","});
            expect_operand = true;
            ++i;
            continue;
        }

        if (c == '"' || c == '\'') {
            const char quote = c;
            ++i;
            std::string value;
            while (i < expression.size() && expression[i] != quote) {
                if (expression[i] == '\\' && i + 1 < expression.size()) {
                    value.push_back(expression[i + 1]);
                    i += 2;
                } else {
                    value.push_back(expression[i++]);
                }
            }
            if (i < expression.size()) ++i;
            tokens.push_back({ScriptToken::Type::STRING, value});
            expect_operand = false;
            continue;
        }

        if (c == '>' || c == '<' || c == '=' || c == '!') {
            std::string op(1, c);
            if (i + 1 < expression.size() && expression[i + 1] == '=') {
                op.push_back('=');
                ++i;
            }
            tokens.push_back({ScriptToken::Type::OPERATOR, op});
            expect_operand = true;
            ++i;
            continue;
        }

        if (c == '+' || c == '-' || c == '*' || c == '/') {
            const bool negative_number =
                c == '-' && expect_operand && i + 1 < expression.size() &&
                std::isdigit(static_cast<unsigned char>(expression[i + 1]));
            if (negative_number) {
                size_t start = i++;
                while (i < expression.size() &&
                       (std::isdigit(static_cast<unsigned char>(expression[i])) ||
                        expression[i] == '.')) {
                    ++i;
                }
                tokens.push_back({ScriptToken::Type::NUMBER,
                                  expression.substr(start, i - start)});
                expect_operand = false;
            } else {
                tokens.push_back({ScriptToken::Type::OPERATOR, std::string(1, c)});
                expect_operand = true;
                ++i;
            }
            continue;
        }

        if (std::isdigit(static_cast<unsigned char>(c))) {
            size_t start = i;
            while (i < expression.size() &&
                   (std::isdigit(static_cast<unsigned char>(expression[i])) ||
                    expression[i] == '.')) {
                ++i;
            }
            tokens.push_back({ScriptToken::Type::NUMBER, expression.substr(start, i - start)});
            expect_operand = false;
            continue;
        }

        if (is_identifier_start(c)) {
            size_t start = i;
            while (i < expression.size() && is_identifier_char(expression[i])) ++i;
            const std::string word = expression.substr(start, i - start);
            const std::string lower = lower_copy(word);
            const ScriptToken::Type type =
                (lower == "true" || lower == "false")
                    ? ScriptToken::Type::BOOLEAN
                    : ScriptToken::Type::IDENTIFIER;
            tokens.push_back({type, word});
            expect_operand = false;
            continue;
        }

        tokens.push_back({ScriptToken::Type::UNKNOWN, std::string(1, c)});
        ++i;
    }
    return tokens;
}
