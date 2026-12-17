// ============================================================
// EventSystem.h - 事件系统（模板与全局事件）
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_EVENTSYSTEM_H
#define CIVILIZATION_EVENTSYSTEM_H

#include <functional>
#include <vector>
#include <string>

#include "Enums.h"
#include "Types.h"
#include "Constants.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "GameContext.h"

struct Kingdom;  // 前置声明，避免与 Kingdom.h 的包含循环

// 外置事件表中的通用条件与效果。stat/key 由 events.txt 的
// condition_<stat>_<op> / effect_<key> 键名解析得到，避免为每个剧本新增 C++ 字段。
struct StoryCondition {
    std::string stat;
    std::string op;
    double value = 0.0;
    StoryCondition() = default;
    StoryCondition(const std::string& s, const std::string& o, double v)
        : stat(s), op(o), value(v) {}
};

struct StoryEffect {
    std::string key;
    double value = 0.0;
    StoryEffect() = default;
    StoryEffect(const std::string& k, double v) : key(k), value(v) {}
};

struct EventTemplate {
    int id;
    std::string name;
    EventType type;
    double probability;
    std::string scope;
    int cooldown = 0;
    int last_triggered_turn = -1;
    std::vector<Condition> conditions;
    std::vector<Effect> effects;
    bool record = true;
    bool is_international = false;
    std::string message;
    // 外置剧本事件字段；内置事件保持 is_story=false。
    bool is_story = false;
    bool valid = true;
    std::string script_id;
    int min_turn = 0;
    std::vector<StoryCondition> story_conditions;
    std::vector<StoryEffect> story_effects;
    std::string narrative;
    std::string narrative_key;  // 直接引用 narrative.txt 中的语法树键
    EventTemplate() = default;
    EventTemplate(int _id, const std::string& _name, EventType _type,
                  double _prob, const std::string& _scope,
                  const std::vector<Condition>& _cond,
                  const std::vector<Effect>& _eff,
                  bool _record = true, bool _intl = false,
                  const std::string& _msg = "")
        : id(_id), name(_name), type(_type), probability(_prob),
          scope(_scope), conditions(_cond), effects(_eff),
          record(_record), is_international(_intl), message(_msg) {}
};
struct GlobalEvent {
    int id;
    std::string name;
    std::string description;
    std::function<bool(const std::vector<Kingdom>&, const WorldData&, int)> condition;  // 全局条件
    std::vector<Effect> effects;   // 对每个存活王国应用
    int global_cooldown;
    int last_triggered_turn;
    bool is_one_time;
    bool triggered_once;

    GlobalEvent() : id(-1), global_cooldown(0), last_triggered_turn(-1),
                    is_one_time(false), triggered_once(false) {}

    GlobalEvent(int _id, const std::string& _name, const std::string& _desc,
            	std::function<bool(const std::vector<Kingdom>&, const WorldData&, int)> _cond,
                const std::vector<Effect>& _eff,
                int _cooldown, bool _one_time = false)
        : id(_id), name(_name), description(_desc), condition(_cond), effects(_eff),
          global_cooldown(_cooldown), last_triggered_turn(-1),
          is_one_time(_one_time), triggered_once(false) {}
};

bool event_on_cooldown(int event_id, int kingdom_id, int current_turn, int cooldown);
void mark_event_triggered(int event_id, int kingdom_id, int turn);
void reset_event_cooldowns();
void check_global_events(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn);
void process_domestic_events(GameContext& ctx, Kingdom& k, int turn);
void process_hidden_events(GameContext& ctx, Kingdom& k, int turn);
// 外置 events.txt 剧本事件：每 10 回合扫描一次，按王国独立冷却。
void process_story_events(GameContext& ctx, Kingdom& k, int turn);
void apply_disasters(GameContext& ctx, Kingdom& k, const WorldData& world, int turn);
void recover_disaster_environment(Kingdom& k, WorldData& world, int turn);
void destroy_buildings_prioritized(GameContext& ctx, Settlement& s, int count);
bool is_settlement_affected_by_disaster(const Settlement& s, const WorldData& world,
                                        const EventTemplate& ev, double& intensity);

// Z21: settlement-scoped disasters. These are deliberately separate from the
// kingdom-wide event templates so one bad harvest or plague outbreak cannot
// become a nationwide event every turn.
double settlement_sanitation_score(const Kingdom& k, const Settlement& s);
double settlement_carrying_capacity(const Settlement& s);
bool trigger_settlement_famine(GameContext& ctx, Kingdom& k, int turn,
                               const std::string& cause);
bool trigger_settlement_plague(GameContext& ctx, Kingdom& k, Settlement& s, int turn,
                               bool announce = true);
void progress_settlement_plague(GameContext& ctx, Kingdom& k, int turn);
void apply_settlement_plague_wave(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

// 可选的世界级里程碑：默认关闭，开启后只追加叙事事件，不改变底层数值。
void record_world_famine_deaths(GameContext& ctx, int deaths);
void record_world_plague_deaths(GameContext& ctx, int deaths);
void record_world_refugees(GameContext& ctx, int refugees);
void check_world_milestones(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

#endif // CIVILIZATION_EVENTSYSTEM_H
