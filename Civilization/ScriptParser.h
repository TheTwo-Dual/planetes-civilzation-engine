#ifndef CIVILIZATION_SCRIPTPARSER_H
#define CIVILIZATION_SCRIPTPARSER_H

#include <memory>
#include <string>
#include <vector>

#include "ScriptLexer.h"

// Z25-A: AST for nested trigger_all / trigger_any / comparison rules.
enum class NodeType {
    ALL,
    ANY,
    COMPARE,
    ACTION,
    LET,
    EFFECT_IF,
    FOR_EACH_SETTLEMENT,
    FOR_EACH_PERSON,
    FOR_EACH_TREATY
};

struct ScriptNode {
    NodeType type = NodeType::ALL;
    std::string expression;  // COMPARE or ACTION source text
    std::string action_target;
    std::string action_operator;  // +=, -=, =
    std::string action_value;
    int line_number = 0;
    bool valid = true;
    bool has_else = false;
    std::vector<std::unique_ptr<ScriptNode>> children;
    std::vector<std::unique_ptr<ScriptNode>> else_children;

    explicit ScriptNode(NodeType node_type = NodeType::ALL) : type(node_type) {}
};

struct ScriptProgram {
    std::string id;
    std::string scope;
    std::unique_ptr<ScriptNode> root;        // trigger tree
    std::unique_ptr<ScriptNode> effect_root; // effect_all tree
};

class ScriptParser {
public:
    // Parse already-lexed lines. Metadata (id/scope) is consumed here.
    static ScriptProgram parse(const std::vector<ScriptLine>& lines);

    static ScriptProgram parse_text(const std::string& source);
    static ScriptProgram parse_file(const std::string& path);
};

#endif  // CIVILIZATION_SCRIPTPARSER_H
