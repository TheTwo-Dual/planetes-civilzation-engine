#include "ScriptEngine.h"

#include <utility>

#include "Common.h"
#include "GameContext.h"

ScriptEngine::ScriptEngine()
    : resolver_(), evaluator_(&resolver_), executor_(resolver_) {
    install_event_callback();
}

ScriptEngine::ScriptEngine(GameContext* context)
    : resolver_(), evaluator_(&resolver_), executor_(resolver_), context_(context) {
    install_event_callback();
}

void ScriptEngine::install_event_callback() {
    executor_.set_event_callback([this](const std::string& text) { on_event(text); });
}

void ScriptEngine::set_context(GameContext* context) {
    context_ = context;
}

void ScriptEngine::set_event_callback(ActionExecutor::EventCallback callback) {
    executor_.set_event_callback(std::move(callback));
}

void ScriptEngine::on_event(const std::string& text) {
    if (context_ == nullptr) return;
    EventRecord event(context_->current_turn, format_time(context_->current_turn),
                      EventType::SOCIAL, active_kingdom_id_, text, false);
    if (active_kingdom_id_ >= 0) event.involved_kingdom_ids.push_back(active_kingdom_id_);
    context_->globalEventLog.push_back(event);
}

bool ScriptEngine::load_file(const std::string& path) {
    program_ = ScriptParser::parse_file(path);
    loaded_ = true;
    return true;
}

bool ScriptEngine::load_text(const std::string& source) {
    program_ = ScriptParser::parse_text(source);
    loaded_ = true;
    return true;
}

bool ScriptEngine::run_program(const ScriptProgram& program, Person* person, Kingdom* kingdom) {
    active_kingdom_id_ = kingdom != nullptr ? kingdom->id : -1;
    const bool triggered =
        !program.root || evaluator_.evaluate(*program.root, person, kingdom);
    if (!triggered) return false;
    return executor_.execute(program, person, kingdom);
}

bool ScriptEngine::run(Person* person, Kingdom* kingdom) {
    if (!loaded_) return false;
    return run_program(program_, person, kingdom);
}

bool ScriptEngine::run(const std::string& path, Person* person, Kingdom* kingdom) {
    return run_file(path, person, kingdom);
}

bool ScriptEngine::run_file(const std::string& path, Person* person, Kingdom* kingdom) {
    if (!load_file(path)) return false;
    return run(person, kingdom);
}

bool ScriptEngine::run_text(const std::string& source, Person* person, Kingdom* kingdom) {
    if (!load_text(source)) return false;
    return run(person, kingdom);
}
