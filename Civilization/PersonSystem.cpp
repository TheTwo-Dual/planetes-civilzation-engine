#include "PersonSystem.h"

#include <algorithm>

#include "GameContext.h"
#include "Kingdom.h"

namespace PersonSystem {
namespace {

double clamp_trait(double value) {
    return std::max(0.0, std::min(100.0, value));
}

std::string year_prefix(int turn) {
    return "第 " + std::to_string(turn) + " 年，";
}

int ruler_age(const Kingdom& k) {
    return std::max(0, k.ruler.age);
}

int commander_age(const Commander& c, int turn) {
    if (c.birth_turn > 0 && turn > c.birth_turn) {
        return std::max(18, std::min(70, turn - c.birth_turn));
    }
    return 30;
}

}  // namespace

void append_life_event(GameContext& ctx, int person_id, const std::string& text) {
    Person* p = ctx.find_person(person_id);
    if (p != nullptr && !text.empty()) p->life_events.push_back(text);
}

int sync_ruler_person(GameContext& ctx, Kingdom& k, int turn) {
    if (k.ruler.name.empty()) return -1;

    Person* p = ctx.find_person(k.ruler.person_id);
    if (p != nullptr && !p->is_alive) {
        // 正常情况下 retire_ruler_person 会先断开链接；这里防御旧快照。
        k.ruler.person_id = -1;
        p = nullptr;
    }

    if (p == nullptr) {
        Person person;
        person.name = k.ruler.name;
        person.kingdom_id = k.id;
        person.age = ruler_age(k);
        person.birth_turn = std::max(0, turn - person.age);
        person.ambition = clamp_trait(k.personality.aggression * 100.0);
        person.loyalty = clamp_trait((1.0 - k.personality.greed) * 100.0);
        person.martial = clamp_trait(
            (k.personality.aggression * 0.4 +
             (1.0 - k.personality.caution) * 0.4 +
             k.personality.industriousness * 0.2) * 100.0);

        k.ruler.person_id = ctx.add_person(person);
        append_life_event(ctx, k.ruler.person_id,
                          year_prefix(turn) + k.ruler.name + " 出生于 " + k.name + "。");
        append_life_event(ctx, k.ruler.person_id,
                          year_prefix(turn) + "继承 " + k.name + " 王位。");
        return k.ruler.person_id;
    }

    p->name = k.ruler.name;
    p->kingdom_id = k.id;
    p->age = ruler_age(k);
    p->is_alive = true;
    p->death_turn = -1;
    return p->id;
}

int sync_commander_person(GameContext& ctx, Kingdom& k, Commander& c, int turn) {
    if (c.name.empty()) return -1;

    Person* p = ctx.find_person(c.person_id);
    if (p != nullptr && !p->is_alive) {
        if (!c.active) return p->id;
        c.person_id = -1;
        p = nullptr;
    }

    if (p == nullptr) {
        Person person;
        person.name = c.name;
        person.kingdom_id = k.id;
        person.age = commander_age(c, turn);
        person.birth_turn = std::max(0, turn - person.age);
        person.ambition = clamp_trait(c.aggression * 100.0);
        person.loyalty = clamp_trait((1.0 - c.caution) * 100.0);
        person.martial = clamp_trait((c.aggression * 0.5 + (1.0 - c.caution) * 0.5) * 100.0);
        person.is_alive = c.active;
        person.death_turn = c.active ? c.death_turn
                                     : (c.death_turn >= 0 ? c.death_turn : turn);

        c.person_id = ctx.add_person(person);
        append_life_event(ctx, c.person_id,
                          year_prefix(turn) + "成为 " + k.name + " 的指挥官。");
        return c.person_id;
    }

    p->name = c.name;
    p->kingdom_id = k.id;
    p->age = commander_age(c, turn);
    if (c.active) {
        p->is_alive = true;
        p->death_turn = -1;
    } else if (p->is_alive) {
        p->is_alive = false;
        p->death_turn = c.death_turn >= 0 ? c.death_turn : turn;
        append_life_event(ctx, p->id, year_prefix(turn) + c.name + " 卸任指挥官。");
    }
    return p->id;
}

void sync_kingdom_persons(GameContext& ctx, Kingdom& k, int turn) {
    if (!k.alive) return;
    sync_ruler_person(ctx, k, turn);
    for (Commander& c : k.military.commanders) {
        sync_commander_person(ctx, k, c, turn);
    }
}

void retire_ruler_person(GameContext& ctx, Kingdom& k, int turn, const std::string& reason) {
    Person* p = ctx.find_person(k.ruler.person_id);
    if (p != nullptr) {
        p->is_alive = false;
        p->death_turn = turn;
        if (!reason.empty()) append_life_event(ctx, p->id, year_prefix(turn) + reason);
    }
    k.ruler.person_id = -1;
}

void retire_kingdom_persons(GameContext& ctx, Kingdom& k, int turn, const std::string& reason) {
    retire_ruler_person(ctx, k, turn, reason);
    for (Commander& c : k.military.commanders) {
        Person* p = ctx.find_person(c.person_id);
        if (p == nullptr) continue;
        p->is_alive = false;
        if (p->death_turn < 0) p->death_turn = turn;
        if (!reason.empty()) append_life_event(ctx, p->id, year_prefix(turn) + reason);
    }
}

}  // namespace PersonSystem
