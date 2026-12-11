#ifndef CIVILIZATION_SCRIPTLEXER_H
#define CIVILIZATION_SCRIPTLEXER_H

#include <string>
#include <vector>

// Z25-A: line-oriented lexer for the micro script format.
// The lexer is intentionally independent from the simulation systems.

struct ScriptToken {
    enum class Type {
        IDENTIFIER,
        NUMBER,
        BOOLEAN,
        STRING,
        OPERATOR,
        LPAREN,
        RPAREN,
        COMMA,
        UNKNOWN
    };

    Type type = Type::UNKNOWN;
    std::string text;
};

struct ScriptLine {
    int line_number = 0;
    int indent = 0;
    std::string text;
    bool is_block = false;
};

class ScriptLexer {
public:
    // Lex a complete UTF-8 source string. Blank lines and comments are skipped.
    static std::vector<ScriptLine> lex(const std::string& source);
    static std::vector<ScriptLine> lex_file(const std::string& path);

    // Tokenize one comparison expression, e.g. "kingdom.gold >= 500".
    static std::vector<ScriptToken> tokenize_expression(const std::string& expression);
};

#endif  // CIVILIZATION_SCRIPTLEXER_H
