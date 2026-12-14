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

bool is_effect_block_name(const std::string& text) {
    const std::string name = lower_copy(trim(text));
    return name == "effect_all" || name == "effect";
}

NodeType parse_trigger_block_type(const std::string& text, int line_number) {
    const std::string name = lower_copy(trim(text));
    if (name == "trigger_all" || name == "all") return NodeType::ALL;
    if (name == "trigger_any" || name == "any") return NodeType::ANY;
    throw std::runtime_error("unknown script block at line " + std::to_string(line_number) +
                             ": " + text);
}

bool split_action(const std::string& text, std::string& target, std::string& op,
                  std::string& value) {
    bool quoted = false;
    int depth = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '"' || c == '\'') {
            quoted = !quoted;
            continue;
        }
        if (quoted) continue;
        if (c == '(') {
            ++depth;
            continue;
        }
        if (c == ')') {
            if (depth > 0) --depth;
            continue;
        }
        if (depth != 0) continue;

        if ((c == '+' || c == '-') && i + 1 < text.size() && text[i + 1] == '=') {
            target = trim(text.substr(0, i));
            op = text.substr(i, 2);
            value = trim(text.substr(i + 2));
            return !target.empty() && !value.empty();
        }
        if (c == '=' && (i == 0 || (text[i - 1] != '+' && text[i - 1] != '-' &&
                                    text[i - 1] != '=' && text[i - 1] != '!' &&
                                    text[i - 1] != '>' && text[i - 1] != '<')) &&
            (i + 1 >= text.size() || text[i + 1] != '=')) {
            target = trim(text.substr(0, i));
            op = "=";
            value = trim(text.substr(i + 1));
            return !target.empty() && !value.empty();
        }
    }
    return false;
}

}  // namespace

ScriptProgram ScriptParser::parse(const std::vector<ScriptLine>& lines) {
    ScriptProgram program;
    std::unique_ptr<ScriptNode> root;
    std::unique_ptr<ScriptNode> effect_root;
    bool effect_context = false;
    struct Frame {
        ScriptNode* node;
        int indent;
        bool else_branch;
    };
    std::vector<Frame> stack;

    const auto add_effect_child = [&stack](std::unique_ptr<ScriptNode> node) {
        ScriptNode* parent = stack.back().node;
        if (stack.back().else_branch) {
            parent->else_children.push_back(std::move(node));
        } else {
            parent->children.push_back(std::move(node));
        }
    };

    for (const ScriptLine& line : lines) {
        const size_t equals_pos = line.text.find('=');
        if (!line.is_block && !effect_context && is_metadata_line(line.text, equals_pos)) {
            const std::string key = lower_copy(trim(line.text.substr(0, equals_pos)));
            const std::string value = trim(line.text.substr(equals_pos + 1));
            if (key == "id") {
                program.id = value;
                continue;
            }
            if (key == "scope") {
                program.scope = value;
                continue;
            }
        }

        if (line.is_block) {
            while (!stack.empty() && stack.back().indent >= line.indent) stack.pop_back();

            const std::string lower = lower_copy(trim(line.text));
            if (lower == "effect_any") {
                throw std::runtime_error(
                    "effect_any is no longer supported; use effect_all at line " +
                    std::to_string(line.line_number));
            }
            if (is_effect_block_name(line.text)) {
                if (!stack.empty()) {
                    throw std::runtime_error("effect block must be top-level at line " +
                                             std::to_string(line.line_number));
                }
                if (effect_root) {
                    throw std::runtime_error("multiple effect blocks at line " +
                                             std::to_string(line.line_number));
                }
                effect_root.reset(new ScriptNode(NodeType::ALL));
                effect_root->line_number = line.line_number;
                stack.push_back({effect_root.get(), line.indent, false});
                effect_context = true;
                continue;
            }

            if (effect_context) {
                if (stack.empty()) {
                    throw std::runtime_error("effect block outside effect_all at line " +
                                             std::to_string(line.line_number));
                }
                if (lower == "else") {
                    ScriptNode* parent = stack.back().node;
                    std::vector<std::unique_ptr<ScriptNode>>& siblings =
                        stack.back().else_branch ? parent->else_children
                                                 : parent->children;
                    if (siblings.empty() ||
                        siblings.back()->type != NodeType::EFFECT_IF) {
                        throw std::runtime_error("else without effect_if at line " +
                                                 std::to_string(line.line_number));
                    }
                    ScriptNode* if_node = siblings.back().get();
                    if (if_node->has_else) {
                        throw std::runtime_error("duplicate else at line " +
                                                 std::to_string(line.line_number));
                    }
                    if_node->has_else = true;
                    stack.push_back({if_node, line.indent, true});
                    continue;
                }

                NodeType effect_type = NodeType::ALL;
                std::string condition;
                if (lower == "effect_if" ||
                    (lower.compare(0, 9, "effect_if") == 0 &&
                     lower.size() > 9 &&
                     std::isspace(static_cast<unsigned char>(line.text[9])))) {
                    condition = trim(line.text.substr(9));
                    if (condition.empty()) {
                        throw std::runtime_error("effect_if without condition at line " +
                                                 std::to_string(line.line_number));
                    }
                    effect_type = NodeType::EFFECT_IF;
                } else if (lower == "for_each_settlement_in_kingdom" ||
                           lower == "for_each_settlement") {
                    effect_type = NodeType::FOR_EACH_SETTLEMENT;
                } else if (lower == "for_each_person_in_kingdom" ||
                           lower == "for_each_person") {
                    effect_type = NodeType::FOR_EACH_PERSON;
                } else if (lower == "for_each_treaty_in_kingdom" ||
                           lower == "for_each_treaty_of_kingdom" ||
                           lower == "for_each_treaty") {
                    effect_type = NodeType::FOR_EACH_TREATY;
                } else {
                    throw std::runtime_error("unknown effect block at line " +
                                             std::to_string(line.line_number) + ": " +
                                             line.text);
                }

                std::unique_ptr<ScriptNode> node(new ScriptNode(effect_type));
                node->line_number = line.line_number;
                node->expression = condition;
                ScriptNode* raw = node.get();
                add_effect_child(std::move(node));
                stack.push_back({raw, line.indent, false});
                continue;
            }

            std::unique_ptr<ScriptNode> node(
                new ScriptNode(parse_trigger_block_type(line.text, line.line_number)));
            node->line_number = line.line_number;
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
            stack.push_back({raw, line.indent, false});
            effect_context = false;
            continue;
        }

        if (effect_context) {
            if (effect_root == nullptr || stack.empty()) {
                throw std::runtime_error("action outside effect block at line " +
                                         std::to_string(line.line_number));
            }
            const std::string lower = lower_copy(trim(line.text));
            std::unique_ptr<ScriptNode> node;
            if (lower.compare(0, 3, "let") == 0 && lower.size() > 3 &&
                std::isspace(static_cast<unsigned char>(line.text[3]))) {
                const std::string rest = trim(line.text.substr(3));
                const size_t eq = rest.find('=');
                if (eq == std::string::npos) {
                    throw std::runtime_error("invalid let at line " +
                                             std::to_string(line.line_number) + ": " +
                                             line.text);
                }
                const std::string name = trim(rest.substr(0, eq));
                const std::string value = trim(rest.substr(eq + 1));
                if (name.empty() || value.empty()) {
                    throw std::runtime_error("invalid let at line " +
                                             std::to_string(line.line_number) + ": " +
                                             line.text);
                }
                node.reset(new ScriptNode(NodeType::LET));
                node->action_target = name;
                node->action_value = value;
                node->expression = line.text;
            } else {
                node.reset(new ScriptNode(NodeType::ACTION));
                node->expression = line.text;
                if (!split_action(line.text, node->action_target, node->action_operator,
                                  node->action_value)) {
                    throw std::runtime_error("invalid action at line " +
                                             std::to_string(line.line_number) + ": " +
                                             line.text);
                }
            }
            node->line_number = line.line_number;
            add_effect_child(std::move(node));
            continue;
        }

        if (!root) {
            root.reset(new ScriptNode(NodeType::ALL));
            stack.push_back({root.get(), -1, false});
        }
        while (!stack.empty() && stack.back().indent >= line.indent) stack.pop_back();
        if (stack.empty()) {
            stack.push_back({root.get(), -1, false});
        }

        std::unique_ptr<ScriptNode> node(new ScriptNode(NodeType::COMPARE));
        node->expression = line.text;
        node->line_number = line.line_number;
        stack.back().node->children.push_back(std::move(node));
    }

    if (!root) root.reset(new ScriptNode(NodeType::ALL));
    program.root = std::move(root);
    program.effect_root = std::move(effect_root);
    return program;
}

ScriptProgram ScriptParser::parse_text(const std::string& source) {
    return parse(ScriptLexer::lex(source));
}

ScriptProgram ScriptParser::parse_file(const std::string& path) {
    return parse(ScriptLexer::lex_file(path));
}
