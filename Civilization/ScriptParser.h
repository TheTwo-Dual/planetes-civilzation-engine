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
    COMPARE
};

struct ScriptNode {
    NodeType type = NodeType::ALL;
    std::string expression;  // COMPARE only
    std::vector<std::unique_ptr<ScriptNode>> children;

    explicit ScriptNode(NodeType node_type = NodeType::ALL) : type(node_type) {}
};

struct ScriptProgram {
    std::string id;
    std::string scope;
    std::unique_ptr<ScriptNode> root;
};

class ScriptParser {
public:
    // Parse already-lexed lines. Metadata (id/scope) is consumed here.
    static ScriptProgram parse(const std::vector<ScriptLine>& lines);

    static ScriptProgram parse_text(const std::string& source);
    static ScriptProgram parse_file(const std::string& path);
};

#endif  // CIVILIZATION_SCRIPTPARSER_H
