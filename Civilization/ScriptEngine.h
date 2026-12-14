#ifndef CIVILIZATION_SCRIPTENGINE_H
#define CIVILIZATION_SCRIPTENGINE_H

#include <set>
#include <string>

#include "ScriptActionExecutor.h"
#include "PropertyResolver.h"
#include "ScriptEvaluator.h"
#include "ScriptParser.h"

struct GameContext;
struct Person;
struct Kingdom;

// Z25-B: unified script entry point: parse -> evaluate trigger -> execute effect.
class ScriptEngine {
public:
    ScriptEngine();
    explicit ScriptEngine(GameContext* context);

    void set_context(GameContext* context);
    void set_event_callback(ScriptActionExecutor::EventCallback callback);
    // CR-7B: namespace for persistent script_var.<name> values.
    void set_script_id(const std::string& script_id);
    const std::string& script_id() const { return script_id_; }

    bool load_file(const std::string& path);
    bool load_text(const std::string& source);
    bool load_text(const std::string& source, const std::string& script_id);

    bool run(Person* person, Kingdom* kingdom);
    bool run(const std::string& path, Person* person, Kingdom* kingdom);
    bool run_file(const std::string& path, Person* person, Kingdom* kingdom);
    bool run_text(const std::string& source, Person* person, Kingdom* kingdom);
    bool run_text(const std::string& source, const std::string& script_id,
                  Person* person, Kingdom* kingdom);
    bool run_program(const ScriptProgram& program, Person* person, Kingdom* kingdom);

    const ScriptProgram& program() const { return program_; }
    PropertyResolver& resolver() { return resolver_; }
    const PropertyResolver& resolver() const { return resolver_; }
    ScriptActionExecutor& executor() { return executor_; }

private:
    void install_event_callback();
    void on_event(const std::string& text);
    void validate_program(ScriptProgram& program, const std::string& source_name);
    void validate_node(ScriptNode& node, const std::string& source_name,
                       const std::set<std::string>& local_vars);

    PropertyResolver resolver_;
    ScriptEvaluator evaluator_;
    ScriptActionExecutor executor_;
    ScriptProgram program_;
    GameContext* context_ = nullptr;
    std::string script_id_;
    bool script_id_explicit_ = false;
    int active_kingdom_id_ = -1;
    bool loaded_ = false;
};

#endif  // CIVILIZATION_SCRIPTENGINE_H
