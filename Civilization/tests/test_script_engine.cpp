// Z25-A micro script engine tests: lexer, parser, reflection and evaluator.
#include "test_framework.h"

#include <cmath>

#include "ActionExecutor.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "PropertyResolver.h"
#include "ScriptEngine.h"
#include "ScriptEvaluator.h"
#include "ScriptLexer.h"
#include "ScriptParser.h"
#include "Types.h"

namespace {

const char* kExampleRule =
    "[script]\n"
    "id = test_rule\n"
    "scope = person\n"
    "\n"
    "trigger_all:\n"
    "    person.pressure > 80\n"
    "    person.is_commoner == true\n"
    "    trigger_any:\n"
    "        kingdom.gold < 500\n"
    "        kingdom.has_treaty(TRADE) == true\n";

const char* kNestedAnyRule =
    "trigger_all:\n"
    "    person.pressure > 80\n"
    "    trigger_any:\n"
    "        kingdom.gold < 500\n"
    "        person.inertia > 50\n";

}  // namespace

TEST_CASE(script_lexer_tracks_indentation_and_blocks) {
    const std::vector<ScriptLine> lines = ScriptLexer::lex(
        "trigger_all:\n"
        "    person.pressure > 80\n"
        "    trigger_any:\n"
        "        kingdom.gold < 500\n");

    CHECK_EQ(lines.size(), static_cast<size_t>(4));
    CHECK_EQ(lines[0].indent, 0);
    CHECK(lines[0].is_block);
    CHECK(lines[0].text == "trigger_all");
    CHECK_EQ(lines[1].indent, 4);
    CHECK(!lines[1].is_block);
    CHECK(lines[1].text == "person.pressure > 80");
    CHECK(lines[2].is_block);
    CHECK_EQ(lines[3].indent, 8);
}

TEST_CASE(script_lexer_tokenizes_function_style_property) {
    const std::vector<ScriptToken> tokens =
        ScriptLexer::tokenize_expression("kingdom.has_treaty(TRADE) == true");

    CHECK_EQ(tokens.size(), static_cast<size_t>(6));
    CHECK(tokens[0].type == ScriptToken::Type::IDENTIFIER);
    CHECK(tokens[0].text == "kingdom.has_treaty");
    CHECK(tokens[1].type == ScriptToken::Type::LPAREN);
    CHECK(tokens[2].text == "TRADE");
    CHECK(tokens[3].type == ScriptToken::Type::RPAREN);
    CHECK(tokens[4].type == ScriptToken::Type::OPERATOR);
    CHECK(tokens[4].text == "==");
    CHECK(tokens[5].type == ScriptToken::Type::BOOLEAN);
    CHECK(tokens[5].text == "true");
}

TEST_CASE(script_parser_builds_nested_ast) {
    const ScriptProgram program = ScriptParser::parse_text(kExampleRule);

    CHECK(program.id == "test_rule");
    CHECK(program.scope == "person");
    CHECK(program.root != nullptr);
    CHECK(program.root->type == NodeType::ALL);
    CHECK_EQ(program.root->children.size(), static_cast<size_t>(3));
    CHECK(program.root->children[0]->type == NodeType::COMPARE);
    CHECK(program.root->children[0]->expression == "person.pressure > 80");
    CHECK(program.root->children[1]->type == NodeType::COMPARE);
    CHECK(program.root->children[2]->type == NodeType::ANY);
    CHECK_EQ(program.root->children[2]->children.size(), static_cast<size_t>(2));
}

TEST_CASE(script_parser_reads_data_script_file) {
    const ScriptProgram program = ScriptParser::parse_file("data/scripts/test_rule.txt");

    CHECK(program.id == "test_rule");
    CHECK(program.root != nullptr);
    CHECK(program.root->type == NodeType::ALL);
    CHECK_EQ(program.root->children.size(), static_cast<size_t>(3));
}

TEST_CASE(property_resolver_reflects_person_and_kingdom) {
    Person person;
    person.pressure = 85.0;
    person.inertia = 12.0;
    person.is_commoner = true;

    Kingdom kingdom;
    kingdom.economy.gold = 250.0;
    kingdom.politics.stability = 42.0;

    PropertyResolver resolver;
    CHECK(std::fabs(resolver.resolve_property("person.pressure", &person, &kingdom) - 85.0) <
          1e-12);
    CHECK(std::fabs(resolver.resolve_property("person.inertia", &person, &kingdom) - 12.0) <
          1e-12);
    CHECK(std::fabs(resolver.resolve_property("person.is_commoner", &person, &kingdom) - 1.0) <
          1e-12);
    CHECK(std::fabs(resolver.resolve_property("kingdom.gold", &person, &kingdom) - 250.0) <
          1e-12);
    CHECK(std::fabs(resolver.resolve_property("kingdom.stability", &person, &kingdom) - 42.0) <
          1e-12);
    CHECK(resolver.has_property("kingdom.has_treaty(TRADE)"));
    CHECK(std::fabs(resolver.resolve_property("kingdom.has_treaty(TRADE)", &person, &kingdom)) <
          1e-12);
}

TEST_CASE(property_resolver_supports_treaty_bridge) {
    Person person;
    Kingdom kingdom;
    PropertyResolver resolver;
    resolver.set_treaty_query([](const Kingdom*, const std::string& type) {
        return type == "TRADE";
    });

    CHECK(std::fabs(resolver.resolve_property("kingdom.has_treaty(TRADE)", &person, &kingdom) -
                    1.0) < 1e-12);
    CHECK(std::fabs(resolver.resolve_property("kingdom.has_treaty(PEACE)", &person, &kingdom)) <
          1e-12);
}

TEST_CASE(script_engine_example_rule_true_and_false) {
    Person person;
    person.pressure = 85.0;
    person.is_commoner = true;

    Kingdom kingdom;
    kingdom.economy.gold = 100.0;

    const ScriptProgram program = ScriptParser::parse_text(kExampleRule);
    ScriptEvaluator evaluator;
    CHECK(evaluator.evaluate(program, &person, &kingdom));

    person.pressure = 50.0;
    CHECK(!evaluator.evaluate(program, &person, &kingdom));
}

TEST_CASE(script_engine_nested_any_logic) {
    Person person;
    person.pressure = 85.0;
    person.inertia = 0.0;

    Kingdom kingdom;
    kingdom.economy.gold = 1000.0;

    const ScriptProgram program = ScriptParser::parse_text(kNestedAnyRule);
    ScriptEvaluator evaluator;
    CHECK(!evaluator.evaluate(program, &person, &kingdom));

    person.inertia = 60.0;
    CHECK(evaluator.evaluate(program, &person, &kingdom));

    person.inertia = 0.0;
    kingdom.economy.gold = 100.0;
    CHECK(evaluator.evaluate(program, &person, &kingdom));

    person.pressure = 50.0;
    CHECK(!evaluator.evaluate(program, &person, &kingdom));
}

TEST_CASE(script_engine_comparison_operators) {
    Person person;
    person.pressure = 85.0;
    Kingdom kingdom;
    kingdom.economy.gold = 500.0;
    kingdom.politics.stability = 40.0;

    const ScriptProgram program = ScriptParser::parse_text(
        "trigger_all:\n"
        "    person.pressure >= 85\n"
        "    kingdom.gold <= 500\n"
        "    kingdom.stability != 0\n");
    ScriptEvaluator evaluator;
    CHECK(evaluator.evaluate(program, &person, &kingdom));

    person.pressure = 84.0;
    CHECK(!evaluator.evaluate(program, &person, &kingdom));
}

TEST_CASE(script_engine_boolean_property_is_truthy) {
    Person person;
    person.is_commoner = true;
    Kingdom kingdom;
    const ScriptProgram program =
        ScriptParser::parse_text("trigger_all:\n    person.is_commoner\n");
    ScriptEvaluator evaluator;
    CHECK(evaluator.evaluate(program, &person, &kingdom));

    person.is_commoner = false;
    CHECK(!evaluator.evaluate(program, &person, &kingdom));
}

namespace {

const char* kEffectRule =
    "[script]\n"
    "id = effect_rule\n"
    "scope = person\n"
    "\n"
    "trigger_all:\n"
    "    person.pressure > 80\n"
    "    person.is_commoner == true\n"
    "\n"
    "effect_all:\n"
    "    person.pressure += 20\n"
    "    kingdom.gold -= 500\n"
    "    person.loyalty = 0\n"
    "    spawn_event = \"平民砸毁了市场\"\n";

}  // namespace

TEST_CASE(script_parser_builds_effect_action_tree) {
    const ScriptProgram program = ScriptParser::parse_text(kEffectRule);

    CHECK(program.effect_root != nullptr);
    CHECK(program.effect_root->type == NodeType::ALL);
    CHECK_EQ(program.effect_root->children.size(), static_cast<size_t>(4));
    CHECK(program.effect_root->children[0]->type == NodeType::ACTION);
    CHECK(program.effect_root->children[0]->action_target == "person.pressure");
    CHECK(program.effect_root->children[0]->action_operator == "+=");
    CHECK(program.effect_root->children[0]->action_value == "20");
    CHECK(program.effect_root->children[1]->action_target == "kingdom.gold");
    CHECK(program.effect_root->children[1]->action_operator == "-=");
    CHECK(program.effect_root->children[2]->action_target == "person.loyalty");
    CHECK(program.effect_root->children[2]->action_operator == "=");
    CHECK(program.effect_root->children[3]->action_target == "spawn_event");
    CHECK(program.effect_root->children[3]->action_value == "\"平民砸毁了市场\"");
}

TEST_CASE(property_resolver_set_property_clamps_values) {
    Person person;
    Kingdom kingdom;
    PropertyResolver resolver;

    resolver.set_property("person.pressure", &person, &kingdom, 105.0);
    CHECK(std::fabs(person.pressure - 100.0) < 1e-12);
    resolver.set_property("person.pressure", &person, &kingdom, -5.0);
    CHECK(std::fabs(person.pressure) < 1e-12);

    kingdom.economy.gold = 1000.0;
    resolver.set_property("kingdom.gold", &person, &kingdom, -500.0);
    CHECK(std::fabs(kingdom.economy.gold) < 1e-12);

    resolver.set_property("kingdom.stability", &person, &kingdom, 150.0);
    CHECK(std::fabs(kingdom.politics.stability - 100.0) < 1e-12);
    resolver.set_property("kingdom.stability", &person, &kingdom, -10.0);
    CHECK(std::fabs(kingdom.politics.stability) < 1e-12);
}

TEST_CASE(script_engine_executes_effects_with_clamps_and_event) {
    GameContext context;
    context.current_turn = 7;

    Person person;
    person.pressure = 85.0;
    person.is_commoner = true;
    person.loyalty = 50.0;

    Kingdom kingdom;
    kingdom.id = 3;
    kingdom.economy.gold = 1000.0;

    ScriptEngine engine(&context);
    CHECK(engine.load_text(kEffectRule));
    CHECK(engine.run(&person, &kingdom));

    CHECK(std::fabs(person.pressure - 100.0) < 1e-12);
    CHECK(std::fabs(kingdom.economy.gold - 500.0) < 1e-12);
    CHECK(std::fabs(person.loyalty) < 1e-12);
    CHECK_EQ(context.globalEventLog.size(), static_cast<size_t>(1));
    CHECK(context.globalEventLog.back().description == "平民砸毁了市场");
    CHECK_EQ(context.globalEventLog.back().primary_kingdom_id, 3);
    CHECK_EQ(context.globalEventLog.back().turn, 7);
}

TEST_CASE(script_engine_does_not_execute_when_trigger_false) {
    GameContext context;
    Person person;
    person.pressure = 50.0;
    person.is_commoner = true;
    Kingdom kingdom;
    kingdom.economy.gold = 1000.0;

    ScriptEngine engine(&context);
    CHECK(engine.load_text(kEffectRule));
    CHECK(!engine.run(&person, &kingdom));
    CHECK(std::fabs(person.pressure - 50.0) < 1e-12);
    CHECK(std::fabs(kingdom.economy.gold - 1000.0) < 1e-12);
    CHECK(context.globalEventLog.empty());
}

TEST_CASE(script_engine_loads_effect_script_from_data_file) {
    GameContext context;
    Person person;
    person.pressure = 85.0;
    person.is_commoner = true;
    Kingdom kingdom;
    kingdom.id = 4;
    kingdom.economy.gold = 1000.0;

    ScriptEngine engine(&context);
    engine.resolver().set_treaty_query([](const Kingdom*, const std::string& type) {
        return type == "TRADE";
    });
    CHECK(engine.load_file("data/scripts/test_rule.txt"));
    CHECK(engine.run(&person, &kingdom));
    CHECK(std::fabs(person.pressure - 100.0) < 1e-12);
    CHECK(std::fabs(kingdom.economy.gold - 500.0) < 1e-12);
    CHECK_EQ(context.globalEventLog.size(), static_cast<size_t>(1));
}
