#include "test_framework.h"

#include <string>
#include <vector>

#include "DataRegistry.h"

namespace {

const EventTemplate* find_event(const std::vector<EventTemplate>& data, int id) {
    for (const EventTemplate& ev : data) {
        if (ev.id == id) return &ev;
    }
    return nullptr;
}

void check_same_event(const EventTemplate& a, const EventTemplate& b) {
    CHECK_EQ(a.id, b.id);
    CHECK(a.name == b.name);
    CHECK(a.type == b.type);
    CHECK_EQ(a.probability, b.probability);
    CHECK(a.scope == b.scope);
    CHECK_EQ(a.cooldown, b.cooldown);
    CHECK_EQ(a.last_triggered_turn, b.last_triggered_turn);
    CHECK(a.record == b.record);
    CHECK(a.is_international == b.is_international);
    CHECK(a.message == b.message);
    CHECK(a.is_story == b.is_story);
    CHECK(a.valid == b.valid);
    CHECK_EQ(a.conditions.size(), b.conditions.size());
    for (size_t i = 0; i < a.conditions.size() && i < b.conditions.size(); ++i) {
        CHECK(a.conditions[i].stat == b.conditions[i].stat);
        CHECK(a.conditions[i].op == b.conditions[i].op);
        CHECK_EQ(a.conditions[i].value_num, b.conditions[i].value_num);
        CHECK(a.conditions[i].value_bool == b.conditions[i].value_bool);
        CHECK(a.conditions[i].value_str == b.conditions[i].value_str);
        CHECK(a.conditions[i].has_value_num == b.conditions[i].has_value_num);
        CHECK(a.conditions[i].has_value_bool == b.conditions[i].has_value_bool);
    }
    CHECK_EQ(a.effects.size(), b.effects.size());
    for (size_t i = 0; i < a.effects.size() && i < b.effects.size(); ++i) {
        CHECK(a.effects[i].stat == b.effects[i].stat);
        CHECK_EQ(a.effects[i].value, b.effects[i].value);
        CHECK_EQ(a.effects[i].duration, b.effects[i].duration);
        CHECK(a.effects[i].target == b.effects[i].target);
        CHECK_EQ(a.effects[i].chance, b.effects[i].chance);
        CHECK(a.effects[i].tag == b.effects[i].tag);
    }
}

} // namespace

TEST_CASE(test_event_templates_loaded_from_txt) {
    std::vector<EventTemplate> loaded;
    CHECK(load_event_templates_from_txt("data/event_templates.txt", loaded));
    CHECK_EQ(loaded.size(), static_cast<size_t>(37));
    CHECK_EQ(loaded.front().id, 1);
    CHECK(loaded.front().name == "贵族内斗");

    const EventTemplate* reform = find_event(loaded, 2);
    CHECK(reform != nullptr);
    CHECK_EQ(reform->conditions.size(), static_cast<size_t>(1));
    CHECK(reform->conditions[0].stat == ConditionStat::STABILITY);
    CHECK(reform->conditions[0].op == ">");
    CHECK_EQ(reform->conditions[0].value_num, 60.0);

    const EventTemplate* volcano = find_event(loaded, 200);
    CHECK(volcano != nullptr);
    CHECK(volcano->type == EventType::DISASTER);
    CHECK_EQ(volcano->probability, 0.001);
    CHECK_EQ(volcano->cooldown, 40);
    CHECK(volcano->record && !volcano->is_international);
    CHECK_EQ(volcano->effects.size(), static_cast<size_t>(4));
    CHECK(volcano->effects[0].stat == EffectStat::STABILITY);
    CHECK_EQ(volcano->effects[0].value, -20.0);
    CHECK(volcano->effects[1].stat == EffectStat::ARMY);
    CHECK_EQ(volcano->effects[1].value, -15.0);
    CHECK(volcano->effects[2].stat == EffectStat::POPULATION);
    CHECK_EQ(volcano->effects[2].value, -0.1);
    CHECK(volcano->effects[3].stat == EffectStat::GOLD);
    CHECK_EQ(volcano->effects[3].value, -100.0);

    const EventTemplate* hidden = find_event(loaded, 100);
    CHECK(hidden != nullptr);
    CHECK(!hidden->record);
    CHECK_EQ(hidden->last_triggered_turn, -1);
    CHECK(!hidden->is_story);

    init_data_registry();
    CHECK(globalEventTemplates.size() >= loaded.size());
    for (size_t i = 0; i < loaded.size() && i < globalEventTemplates.size(); ++i) {
        check_same_event(loaded[i], globalEventTemplates[i]);
    }
}
