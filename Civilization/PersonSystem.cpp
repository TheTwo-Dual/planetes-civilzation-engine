#include "PersonSystem.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "GameContext.h"
#include "Kingdom.h"
#include "KingdomFactory.h"

namespace PersonSystem {
namespace {

double clamp01(double value) {
    return std::max(0.0, std::min(1.0, value));
}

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

Person make_noble(GameContext& ctx, const Kingdom& k, int turn, bool ambitious) {
    std::uniform_int_distribution<int> age_dist(22, 55);
    std::uniform_real_distribution<double> jitter(0.0, 1.0);

    Person p;
    p.name = generate_commander_name(ctx);
    p.kingdom_id = k.id;
    p.age = age_dist(ctx.global_rng);
    p.birth_turn = std::max(0, turn - p.age);
    if (ambitious) {
        p.ambition = 82.0 + jitter(ctx.global_rng) * 12.0;
        p.loyalty = 8.0 + jitter(ctx.global_rng) * 10.0;
        p.martial = 35.0 + jitter(ctx.global_rng) * 20.0;
    } else {
        p.ambition = 25.0 + jitter(ctx.global_rng) * 20.0;
        p.loyalty = 70.0 + jitter(ctx.global_rng) * 20.0;
        p.martial = 40.0 + jitter(ctx.global_rng) * 20.0;
    }
    p.is_alive = true;
    p.life_events.push_back(year_prefix(turn) + "作为贵族加入 " + k.name + "。");
    return p;
}

}  // namespace

void append_life_event(GameContext& ctx, int person_id, const std::string& text) {
    Person* p = ctx.find_person(person_id);
    if (p != nullptr && !text.empty()) p->life_events.push_back(text);
}

void refresh_notable_people(GameContext& ctx, Kingdom& k) {
    k.notable_people.clear();
    for (const Person& p : ctx.persons) {
        if (p.kingdom_id == k.id) k.notable_people.push_back(p);
    }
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

    // Person 是权威记录，RulerState 只是旧代码读取的缓存。
    p->kingdom_id = k.id;
    p->is_alive = true;
    p->death_turn = -1;
    k.ruler.name = p->name;
    k.ruler.age = p->age;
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

    // Person 是权威记录，Commander 只是旧代码读取的缓存。
    p->kingdom_id = k.id;
    c.name = p->name;
    c.aggression = clamp01(p->ambition / 100.0);
    c.caution = clamp01(1.0 - p->loyalty / 100.0);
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
    refresh_notable_people(ctx, k);
}

void seed_founding_people(GameContext& ctx, Kingdom& k, int turn) {
    if (k.people_seeded) return;
    k.people_seeded = true;

    sync_ruler_person(ctx, k, turn);

    if (k.military.commanders.empty()) {
        Commander general(generate_commander_name(ctx), 0.6, 0.3);
        k.military.commanders.push_back(general);
        k.active_cmd_index = 0;
    }
    for (Commander& c : k.military.commanders) sync_commander_person(ctx, k, c, turn);

    // 第一位指挥官是建国将领：武勇高，保证战争统帅通常由军人担任。
    if (!k.military.commanders.empty()) {
        Commander& general = k.military.commanders[0];
        Person* gp = ctx.find_person(general.person_id);
        if (gp != nullptr) {
            gp->ambition = 60.0;
            gp->loyalty = 70.0;
            gp->martial = std::max(gp->martial, 90.0);
            sync_commander_person(ctx, k, general, turn);
        }
    }

    // 一名野心家 + 一名忠臣，保证叛乱有人可依，同时保留性格差异。
    ctx.add_person(make_noble(ctx, k, turn, true));
    ctx.add_person(make_noble(ctx, k, turn, false));

    refresh_notable_people(ctx, k);
}

void advance_kingdom_age(GameContext& ctx, Kingdom& k, int turn) {
    Person* p = ctx.find_person(k.ruler.person_id);
    if (p != nullptr && p->is_alive) {
        p->age++;
    } else {
        k.ruler.age++;
    }
    sync_kingdom_persons(ctx, k, turn);
}

WarLeader choose_warlord(GameContext& ctx, Kingdom& k, int enemy_id, int turn) {
    refresh_notable_people(ctx, k);

    int best_id = -1;
    double best_martial = -1.0;
    for (const Person& p : k.notable_people) {
        if (!p.is_alive) continue;
        if (p.martial > best_martial || (p.martial == best_martial && p.id < best_id)) {
            best_martial = p.martial;
            best_id = p.id;
        }
    }
    if (best_id < 0) best_id = k.ruler.person_id;

    Person* person = ctx.find_person(best_id);
    if (person == nullptr || !person->is_alive) {
        WarLeader fallback;
        fallback.name = k.ruler.name;
        return fallback;
    }

    double relation = 0.0;
    if (person->id == k.ruler.person_id) {
        for (const MemoryEvent& m : k.ruler.memories) {
            if (m.target_kingdom_id == enemy_id) relation += m.emotion;
        }
    }
    for (const Commander& c : k.military.commanders) {
        if (c.person_id != person->id) continue;
        for (const MemoryEvent& m : c.memories) {
            if (m.target_kingdom_id == enemy_id) relation += m.emotion;
        }
    }
    person->kingdom_relations[enemy_id] = relation;

    int cmd_index = -1;
    for (size_t i = 0; i < k.military.commanders.size(); ++i) {
        if (k.military.commanders[i].person_id == person->id) {
            cmd_index = static_cast<int>(i);
            break;
        }
    }
    if (cmd_index < 0) {
        Commander cmd(person->name, clamp01(person->ambition / 100.0),
                      clamp01(1.0 - person->loyalty / 100.0));
        cmd.person_id = person->id;
        cmd.birth_turn = turn;
        k.military.commanders.push_back(cmd);
        cmd_index = static_cast<int>(k.military.commanders.size()) - 1;
    }
    k.active_cmd_index = cmd_index;

    WarLeader leader;
    leader.person_id = person->id;
    leader.name = person->name;
    leader.private_grudge = relation < -30.0;
    return leader;
}

WarLeader prepare_war(GameContext& ctx, Kingdom& aggressor, Kingdom& target, int turn) {
    WarLeader leader = choose_warlord(ctx, aggressor, target.id, turn);
    WarLeader defender = choose_warlord(ctx, target, aggressor.id, turn);

    if (aggressor.id >= 0 && target.id >= 0 &&
        static_cast<size_t>(aggressor.id) < ctx.warStateMatrix.size() &&
        static_cast<size_t>(target.id) < ctx.warStateMatrix.size() &&
        static_cast<size_t>(target.id) < ctx.warStateMatrix[aggressor.id].size() &&
        static_cast<size_t>(aggressor.id) < ctx.warStateMatrix[target.id].size()) {
        WarState& forward = ctx.warStateMatrix[aggressor.id][target.id];
        forward.commander_person_id = leader.person_id;
        forward.private_grudge = leader.private_grudge;
        WarState& backward = ctx.warStateMatrix[target.id][aggressor.id];
        backward.commander_person_id = defender.person_id;
        backward.private_grudge = defender.private_grudge;
    }
    return leader;
}

std::string war_declaration_text(const Kingdom& aggressor, const Kingdom& target,
                                 const WarLeader& leader) {
    std::string general = leader.name;
    if (general.empty()) general = aggressor.ruler.name.empty() ? "无名将领" : aggressor.ruler.name;
    std::string king = aggressor.ruler.name.empty() ? "国王" : aggressor.ruler.name;
    return "在 " + general + " 的煽动下，" + king + " 下令对 " + target.name + " 宣战！";
}

int find_rebel_candidate(GameContext& ctx, Kingdom& k) {
    refresh_notable_people(ctx, k);
    for (const Person& p : k.notable_people) {
        if (!p.is_alive) continue;
        if (p.id == k.ruler.person_id) continue;
        if (p.ambition > 80.0 && p.loyalty < 20.0) return p.id;
    }
    return -1;
}

bool promote_rebel(GameContext& ctx, Kingdom& mother, Kingdom& rebel, int person_id, int turn) {
    Person* p = ctx.find_person(person_id);
    if (p == nullptr || !p->is_alive) return false;

    int generated_king = rebel.ruler.person_id;
    if (generated_king >= 0 && generated_king != person_id) {
        ctx.remove_person(generated_king);
    }

    for (auto it = mother.military.commanders.begin(); it != mother.military.commanders.end();) {
        if (it->person_id == person_id) {
            it = mother.military.commanders.erase(it);
        } else {
            ++it;
        }
    }
    if (mother.active_cmd_index >= static_cast<int>(mother.military.commanders.size())) {
        mother.active_cmd_index = 0;
    }

    p->kingdom_id = rebel.id;
    p->is_alive = true;
    p->death_turn = -1;
    p->life_events.push_back(year_prefix(turn) + "发动叛变，建立新国。");

    rebel.ruler.name = p->name;
    rebel.ruler.age = p->age;
    rebel.ruler.person_id = p->id;
    rebel.ruler.history.clear();
    rebel.ruler.history.push_back(KingRecord(p->name, turn));
    rebel.ruler.recent_names.clear();
    rebel.ruler.recent_names.push_back(p->name);

    rebel.personality.aggression = clamp01(p->ambition / 100.0);
    rebel.personality.greed = clamp01(1.0 - p->loyalty / 100.0);
    rebel.personality.caution = clamp01(1.0 - p->martial / 100.0);
    rebel.personality.industriousness = 0.5;
    rebel.personality.diplomacy = clamp01(p->loyalty / 100.0);

    refresh_notable_people(ctx, mother);
    refresh_notable_people(ctx, rebel);
    return true;
}

void retire_ruler_person(GameContext& ctx, Kingdom& k, int turn, const std::string& reason) {
    Person* p = ctx.find_person(k.ruler.person_id);
    if (p != nullptr) {
        p->is_alive = false;
        p->death_turn = turn;
        if (!reason.empty()) append_life_event(ctx, p->id, year_prefix(turn) + reason);
    }
    k.ruler.person_id = -1;
    refresh_notable_people(ctx, k);
}

void retire_kingdom_persons(GameContext& ctx, Kingdom& k, int turn, const std::string& reason) {
    for (Person& p : ctx.persons) {
        if (p.kingdom_id != k.id || !p.is_alive) continue;
        p.is_alive = false;
        if (p.death_turn < 0) p.death_turn = turn;
        if (!reason.empty()) p.life_events.push_back(year_prefix(turn) + reason);
    }
    k.ruler.person_id = -1;
    refresh_notable_people(ctx, k);
}

}  // namespace PersonSystem
