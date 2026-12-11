#include "ScriptParser.h"

#include <cctype>
#include <stdexcept>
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

bool is_metadata_line(const std::string& text, size_t equals_pos) {
    if (equals_pos == std::string::npos) return false;
    if (equals_pos + 1 < text.size() && text[equals_pos + 1] == '=') return false;
    if (equals_pos > 0 && (text[equals_pos - 1] == '>' || text[equals_pos - 1] == '<' ||
                           text[equals_pos - 1] == '!' || text[equals_pos - 1] == '=')) {
        return false;
    }
    return true;
}

NodeType parse_block_type(const std::string& text, int line_number) {
    const std::string name = lower_copy(trim(text));
    if (name == "trigger_all" || name == "all") return NodeType::ALL;
    if (name == "trigger_any" || name == "any") return NodeType::ANY;
    throw std::runtime_error("unknown script block at line " + std::to_string(line_number) +
                             ": " + text);
}

}  // namespace

ScriptProgram ScriptParser::parse(const std::vector<ScriptLine>& lines) {
    ScriptProgram program;
    std::unique_ptr<ScriptNode> root;
    struct Frame {
        ScriptNode* node;
        int indent;
    };
    std::vector<Frame> stack;

    for (const ScriptLine& line : lines) {
        const size_t equals_pos = line.text.find('=');
        if (!line.is_block && is_metadata_line(line.text, equals_pos)) {
            const std::string key = lower_copy(trim(line.text.substr(0, equals_pos)));
            const std::string value = trim(line.text.substr(equals_pos + 1));
            if (key == "id") program.id = value;
            if (key == "scope") program.scope = value;
            continue;
        }

        if (line.is_block) {
            while (!stack.empty() && stack.back().indent >= line.indent) stack.pop_back();

            std::unique_ptr<ScriptNode> node(
                new ScriptNode(parse_block_type(line.text, line.line_number)));
            ScriptNode* raw = node.get();
            if (stack.empty()) {
                if (root) {
                    throw std::runtime_error("multiple root blocks at line " +
                                             std::to_string(line.line_number));
                }
                root = std::move(node);
            } else {
                stack.back().node->children.push_back(std::move(node));
            }
            stack.push_back({raw, line.indent});
            continue;
        }

        if (!root) {
            root.reset(new ScriptNode(NodeType::ALL));
            stack.push_back({root.get(), -1});
        }
        while (!stack.empty() && stack.back().indent >= line.indent) stack.pop_back();
        if (stack.empty()) {
            stack.push_back({root.get(), -1});
        }

        std::unique_ptr<ScriptNode> node(new ScriptNode(NodeType::COMPARE));
        node->expression = line.text;
        stack.back().node->children.push_back(std::move(node));
    }

    if (!root) root.reset(new ScriptNode(NodeType::ALL));
    program.root = std::move(root);
    return program;
}

ScriptProgram ScriptParser::parse_text(const std::string& source) {
    return parse(ScriptLexer::lex(source));
}

ScriptProgram ScriptParser::parse_file(const std::string& path) {
    return parse(ScriptLexer::lex_file(path));
}
