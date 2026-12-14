#ifndef CIVILIZATION_PROPERTYRESOLVER_H
#define CIVILIZATION_PROPERTYRESOLVER_H

#include <functional>
#include <string>
#include <unordered_map>

struct Person;
struct Kingdom;
struct Settlement;
struct Treaty;
struct GameContext;

// Z25-A: reflection center for script-visible properties.
class PropertyResolver {
public:
    using Getter = std::function<double(const Person*, const Kingdom*)>;
    using TreatyQuery = std::function<bool(const Kingdom*, const std::string&)>;

    PropertyResolver();

    void register_property(const std::string& name, Getter getter);
    double resolve_property(const std::string& prop_name, const Person* person,
                            const Kingdom* kingdom) const;
    void set_property(const std::string& prop_name, Person* person, Kingdom* kingdom,
                      double value);
    bool has_property(const std::string& prop_name) const;
    bool is_writable(const std::string& prop_name) const;

    // OS1: 允许 script action 作用于全国人物，例如 kingdom.crown_tax = 0.1。
    void set_context(GameContext* context) { context_ = context; }

    // CR-7B: namespace for persistent script_var.<name> storage.
    void set_script_id(const std::string& script_id) { script_id_ = script_id; }
    const std::string& script_id() const { return script_id_; }

    // Optional bridge for function-style properties such as
    // kingdom.has_treaty(TRADE). Without a bridge the value is false.
    void set_treaty_query(TreatyQuery query);

    // MA4: 脚本效用注入上下文。active 时暴露 action.<id>_score 与 action.score。
    void begin_action_score(const std::string& action_id, double score);
    void end_action_score();
    double action_score() const { return action_score_; }
    bool action_score_active() const { return action_score_active_; }

    // CR-7A: bounded loop contexts. The executor saves/restores these around
    // each iteration so nested loops do not leak state.
    void set_loop_person(const Person* person) { loop_person_ = person; }
    const Person* loop_person() const { return loop_person_; }
    void set_loop_settlement(const Settlement* settlement) { loop_settlement_ = settlement; }
    const Settlement* loop_settlement() const { return loop_settlement_; }
    void set_loop_treaty(const Treaty* treaty) { loop_treaty_ = treaty; }
    const Treaty* loop_treaty() const { return loop_treaty_; }

    GameContext* context() const { return context_; }

private:
    std::unordered_map<std::string, Getter> getters_;
    TreatyQuery treaty_query_;
    GameContext* context_ = nullptr;
    std::string script_id_;
    bool action_score_active_ = false;
    std::string action_score_key_;
    double action_score_ = 0.0;
    const Person* loop_person_ = nullptr;
    const Settlement* loop_settlement_ = nullptr;
    const Treaty* loop_treaty_ = nullptr;
};

#endif  // CIVILIZATION_PROPERTYRESOLVER_H
