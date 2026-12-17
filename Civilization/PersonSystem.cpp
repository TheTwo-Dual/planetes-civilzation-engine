#include "PersonSystem.h"

#include "PersonDecisionSystem.h"
#include "NarrativeSystem.h"
#include "ArtifactSystem.h"
#include "ScriptHooks.h"
#include "SystemCalc.h"
#include "CultureWeight.h"
#include "Common.h"

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <iostream>
#include <random>
#include <set>
#include <sstream>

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
    p.is_commoner = false;
    p.kingdom_id = k.id;
    p.age = age_dist(ctx.global_rng);
    p.birth_turn = std::max(0, turn - p.age);
    if (ambitious) {
        p.preference[NeedType::POWER] = 1.8 + jitter(ctx.global_rng) * 0.6;
        p.preference[NeedType::WEALTH] = 1.2 + jitter(ctx.global_rng) * 0.6;
        p.preference[NeedType::SECURITY] = 0.6 + jitter(ctx.global_rng) * 0.4;
        p.satisfaction[NeedType::POWER] = 10.0 + jitter(ctx.global_rng) * 10.0;
        p.satisfaction[NeedType::WEALTH] = 10.0 + jitter(ctx.global_rng) * 10.0;
        p.satisfaction[NeedType::SECURITY] = 40.0 + jitter(ctx.global_rng) * 20.0;
        p.martial = 35.0 + jitter(ctx.global_rng) * 20.0;
        p.education = 0.25 + jitter(ctx.global_rng) * 0.35;
    } else {
        p.preference[NeedType::POWER] = 0.5 + jitter(ctx.global_rng) * 0.4;
        p.preference[NeedType::WEALTH] = 0.8 + jitter(ctx.global_rng) * 0.4;
        p.preference[NeedType::SECURITY] = 1.3 + jitter(ctx.global_rng) * 0.5;
        p.satisfaction[NeedType::POWER] = 55.0 + jitter(ctx.global_rng) * 20.0;
        p.satisfaction[NeedType::WEALTH] = 60.0 + jitter(ctx.global_rng) * 20.0;
        p.satisfaction[NeedType::SECURITY] = 70.0 + jitter(ctx.global_rng) * 20.0;
        p.martial = 40.0 + jitter(ctx.global_rng) * 20.0;
        p.education = 0.45 + jitter(ctx.global_rng) * 0.5;
    }
    p.is_alive = true;
    p.last_idle_turn = turn;
    push_life_event(p, year_prefix(turn) + "作为贵族加入 " + k.name + "。");
    return p;
}

Person make_commoner(GameContext& ctx, const Kingdom& k, int turn) {
    std::uniform_int_distribution<int> age_dist(18, 50);
    std::uniform_real_distribution<double> jitter(0.0, 1.0);

    Person p;
    p.name = generate_commoner_name(ctx);
    p.is_commoner = true;
    p.kingdom_id = k.id;
    p.age = age_dist(ctx.global_rng);
    p.birth_turn = std::max(0, turn - p.age);
    p.preference[NeedType::POWER] = 0.6 + jitter(ctx.global_rng) * 0.4;
    p.preference[NeedType::WEALTH] = 1.1 + jitter(ctx.global_rng) * 0.5;
    p.preference[NeedType::SECURITY] = 1.2 + jitter(ctx.global_rng) * 0.4;
    p.satisfaction[NeedType::POWER] = 25.0 + jitter(ctx.global_rng) * 15.0;
    p.satisfaction[NeedType::WEALTH] = 18.0 + jitter(ctx.global_rng) * 15.0;
    p.satisfaction[NeedType::SECURITY] = 62.0 + jitter(ctx.global_rng) * 18.0;
    p.martial = 45.0 + jitter(ctx.global_rng) * 30.0;
    p.education = 0.05 + jitter(ctx.global_rng) * 0.15;
    p.is_alive = true;
    p.last_idle_turn = turn;
    push_life_event(p, year_prefix(turn) + "作为平民加入 " + k.name + "。");
    return p;
}

double education_score(const Settlement& settlement) {
    double score = 0.0;
    for (BuildingType building : settlement.buildings) {
        switch (building) {
            case BuildingType::ACADEMY: score += 1.0; break;
            case BuildingType::LIBRARY: score += 1.0; break;
            case BuildingType::UNIVERSITY: score += 2.5; break;
            case BuildingType::OBSERVATORY: score += 1.5; break;
            case BuildingType::SAGE_HALL: score += 1.5; break;
            case BuildingType::GRAND_LIBRARY: score += 3.0; break;
            default: break;
        }
    }
    return score;
}

Person make_scholar(GameContext& ctx, const Kingdom& k, int turn, int settlement_id,
                    double education_bonus) {
    std::uniform_int_distribution<int> age_dist(23, 62);
    std::uniform_real_distribution<double> jitter(0.0, 1.0);

    Person p;
    p.is_commoner = jitter(ctx.global_rng) < 0.65;
    p.name = p.is_commoner ? generate_commoner_name(ctx) : generate_commander_name(ctx);
    p.kingdom_id = k.id;
    p.settlement_id = settlement_id;
    p.age = age_dist(ctx.global_rng);
    p.birth_turn = std::max(0, turn - p.age);
    p.religion_type = k.politics.religion_type;
    p.is_alive = true;
    p.is_scholar = true;
    p.education = clamp01(0.45 + jitter(ctx.global_rng) * 0.45);
    p.research_skill = std::max(
        12.0, std::min(95.0,
            22.0 + p.education * 35.0 + education_bonus * 8.0 +
            jitter(ctx.global_rng) * 20.0 + k.population.literacy * 20.0));
    p.martial = 20.0 + jitter(ctx.global_rng) * 25.0;
    p.preference[NeedType::WEALTH] = 0.8 + jitter(ctx.global_rng) * 0.5;
    p.preference[NeedType::POWER] = 0.5 + jitter(ctx.global_rng) * 0.5;
    p.preference[NeedType::SECURITY] = 1.0 + jitter(ctx.global_rng) * 0.5;
    p.satisfaction[NeedType::WEALTH] = 40.0 + jitter(ctx.global_rng) * 25.0;
    p.satisfaction[NeedType::POWER] = 25.0 + jitter(ctx.global_rng) * 20.0;
    p.satisfaction[NeedType::SECURITY] = 50.0 + jitter(ctx.global_rng) * 25.0;
    p.last_idle_turn = turn;
    push_life_event(p, year_prefix(turn) + "以学者身份加入 " + k.name + "。");
    return p;
}

const Settlement* find_settlement(const Kingdom& k, int settlement_id) {
    for (const Settlement& settlement : k.territory.settlements) {
        if (settlement.id == settlement_id) return &settlement;
    }
    return nullptr;
}

Settlement* find_settlement_mutable(Kingdom& k, int settlement_id) {
    for (Settlement& settlement : k.territory.settlements) {
        if (settlement.id == settlement_id) return &settlement;
    }
    return nullptr;
}

bool has_local_issue(const Settlement& city, const std::string& text) {
    return std::find(city.local_issues.begin(), city.local_issues.end(), text) !=
           city.local_issues.end();
}

void push_local_issue_impl(Settlement& city, const std::string& text) {
    if (text.empty() || has_local_issue(city, text)) return;
    if (city.local_issues.size() >= 12) city.local_issues.erase(city.local_issues.begin());
    city.local_issues.push_back(text);
}

bool city_trade_disrupted_by_war(const GameContext& ctx, int city_id) {
    for (const TradeLane& lane : ctx.trade.routes) {
        if (lane.status != RouteStatus::Interrupted ||
            lane.reason != InterruptReason::War) {
            continue;
        }
        if (lane.from_id == city_id || lane.to_id == city_id) return true;
    }
    return false;
}

constexpr int kMaxCommonerRepresentatives = 64;

double commoner_city_pressure(const GameContext& ctx, const Kingdom& k,
                              const Settlement& city, int turn,
                              bool& trade_disrupted) {
    double pressure = std::max(0.0, 100.0 - city.happiness) * 0.7;
    if (city.happiness < 55.0) pressure += (55.0 - city.happiness) * 0.4;
    pressure += static_cast<double>(city.local_issues.size()) * 6.0;
    pressure += std::max(0.0, 100.0 - k.politics.legitimacy) * 0.2;
    pressure += 25.0;  // 底层固定负担：房租、徭役与日常生计。
    if (city.famine_cooldown_until > turn) pressure += 35.0;
    if (k.politics.tax_rate > 0.35) pressure += 25.0;
    if (city.is_besieged) pressure += 25.0;
    if (city.plague_timer > 0) pressure += 15.0;
    if (k.economy.treasury < 0.0) pressure += 10.0;
    if (ctx.current_season == Season::WINTER &&
        k.population.food < static_cast<double>(std::max(1, k.total_population())) * 0.5) {
        pressure += Balance::WINTER_FAMINE_PRESSURE;
    }
    trade_disrupted = city_trade_disrupted_by_war(ctx, city.id);
    if (trade_disrupted) pressure += 15.0;
    return std::max(0.0, std::min(100.0, pressure));
}

std::string choose_commoner_occupation(const Kingdom& k, const Settlement& city,
                                       int turn) {
    const double heresy = CultureWeightSystem::heresy_rate(
        city, k.politics.religion_type);
    if (heresy > 0.25 || k.politics.has_heresy) return "异端牧师";
    if (city.famine_cooldown_until > turn ||
        k.population.food < static_cast<double>(std::max(1, k.total_population())) * 0.75) {
        return "农夫领袖";
    }
    return ((city.id + turn) % 3 == 0) ? "农夫领袖" : "铁匠";
}

double scholar_pressure(const Person& person, const Kingdom& k, int turn,
                        bool at_war) {
    double pressure = 0.0;
    double inertia = 0.0;
    compute_pressure_inertia(person, k, pressure, inertia, at_war);
    const bool civil_war = k.politics.stability < 30.0 || k.politics.cohesion < 30.0;
    const bool plague = k.population.plague_timer > 0;
    const bool high_tax = k.politics.tax_rate > 0.35;
    const bool persecution = k.politics.religion_type == ReligionType::MONOTHEIST &&
                             (k.politics.has_heresy || k.politics.clergy_power >= 45.0) &&
                             person.religion_type != k.politics.religion_type;
    if (civil_war) pressure += 2.5;
    if (plague) pressure += 2.0;
    if (high_tax) pressure += 1.5;
    if (k.economy.treasury < 0.0) pressure += 1.5;
    if (persecution) pressure += 2.0;
    if (at_war) pressure += 1.0;
    const Settlement* city = find_settlement(k, person.settlement_id);
    if (city != nullptr && (city->is_besieged || city->plague_timer > 0)) pressure += 2.0;
    if (person.research_skill >= 65.0) pressure += 0.5;
    (void)turn;
    return pressure - inertia;
}

int target_scholar_city(const Kingdom& k) {
    int best_id = -1;
    double best_score = -1.0;
    for (const Settlement& settlement : k.territory.settlements) {
        double score = education_score(settlement) * 2.0;
        if (settlement.is_capital) score += 1.5;
        if (settlement.is_besieged) score -= 3.0;
        if (settlement.plague_timer > 0) score -= 2.0;
        score += settlement.happiness / 100.0;
        if (score > best_score) {
            best_score = score;
            best_id = settlement.id;
        }
    }
    return best_id;
}

double clamp_mood(double value) {
    return std::max(0.0, std::min(100.0, value));
}

void set_person_value(Person& person, const std::string& key, double value) {
    person.values[key] = std::max(0.0, std::min(1.0, value));
}

bool has_life_event(const Person& person, const std::string& needle) {
    return std::any_of(person.life_events.begin(), person.life_events.end(),
                       [&needle](const std::string& event) {
                           return event.find(needle) != std::string::npos;
                       });
}

bool is_famous_person(const Kingdom& k, const Person& person) {
    if (person.id == k.ruler.person_id) return true;
    for (const Commander& commander : k.military.commanders) {
        if (commander.active && commander.person_id == person.id) return true;
    }
    return person.led_troops > 0.0 || person.martial >= 80.0;
}

}  // namespace

void push_local_issue(Settlement& city, const std::string& text) {
    push_local_issue_impl(city, text);
}

void push_hidden_secret(Person& person, const std::string& text) {
    if (text.empty()) return;
    if (person.hidden_secrets.size() >= 20) person.hidden_secrets.erase(
        person.hidden_secrets.begin());
    person.hidden_secrets.push_back(text);
}

void push_life_event(Person& person, const std::string& text) {
    if (text.empty()) return;
    if (person.life_events.size() >= 50) person.life_events.erase(
        person.life_events.begin());
    person.life_events.push_back(text);
}

void append_life_event(GameContext& ctx, int person_id, const std::string& text) {
    Person* p = ctx.find_person(person_id);
    if (p != nullptr) push_life_event(*p, text);
}

double person_value(const Person& person, const std::string& key,
                    double fallback) {
    const auto found = person.values.find(key);
    return found == person.values.end() ? fallback : found->second;
}

bool is_insane(const Person& person) {
    return person.is_alive && person.mood < 10 && person.pressure > 80.0;
}

void add_trauma(GameContext& ctx, int person_id, const std::string& tag,
                int mood_loss, int turn, const std::string& cause) {
    Person* person = ctx.find_person(person_id);
    if (person == nullptr || !person->is_alive || tag.empty()) return;
    if (std::find(person->traumas.begin(), person->traumas.end(), tag) !=
        person->traumas.end()) {
        return;
    }

    person->traumas.push_back(tag);
    person->mood = static_cast<int>(clamp_mood(
        static_cast<double>(person->mood) - std::max(0, mood_loss)));

    const bool betrayal = tag.find("背叛") != std::string::npos ||
                          cause.find("背叛") != std::string::npos;
    const bool violent = tag.find("屠城") != std::string::npos ||
                         tag.find("屠杀") != std::string::npos ||
                         tag.find("家破") != std::string::npos ||
                         tag.find("丧子") != std::string::npos ||
                         tag.find("暗杀") != std::string::npos ||
                         tag.find("战败") != std::string::npos;
    const bool deprivation = tag.find("饥荒") != std::string::npos ||
                             tag.find("围城") != std::string::npos ||
                             tag.find("流亡") != std::string::npos ||
                             tag.find("劫掠") != std::string::npos;
    double honor = person_value(*person, "honor", 0.5);
    double vengeance = person_value(*person, "vengeance", 0.0);
    double survival = person_value(*person, "survival", 0.5);
    if (betrayal) {
        if (honor >= 0.7) {
            // 高荣誉者在背叛创伤后会彻底倒向复仇。
            honor = 0.0;
            vengeance = 1.0;
        } else {
            honor -= 0.35;
            vengeance += 0.55;
        }
    } else if (violent) {
        honor -= 0.2;
        vengeance += 0.35;
        survival += 0.1;
    } else if (deprivation) {
        honor -= 0.05;
        survival += 0.25;
    }
    set_person_value(*person, "honor", honor);
    set_person_value(*person, "vengeance", vengeance);
    set_person_value(*person, "survival", survival);

    const std::string detail = cause.empty()
        ? tag : (cause + "（" + tag + "）");
    push_life_event(*person, year_prefix(turn) + "【创伤】" + detail + "。");
}

void add_trauma_to_city(GameContext& ctx, int settlement_id,
                        const std::string& tag, int mood_loss, int turn,
                        const std::string& cause) {
    if (settlement_id < 0) return;
    for (const Person& person : ctx.persons) {
        if (!person.is_alive || person.settlement_id != settlement_id) continue;
        add_trauma(ctx, person.id, tag, mood_loss, turn, cause);
    }
}

void add_trauma_to_kingdom(GameContext& ctx, int kingdom_id,
                           const std::string& tag, int mood_loss, int turn,
                           const std::string& cause) {
    if (kingdom_id < 0) return;
    for (const Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != kingdom_id) continue;
        add_trauma(ctx, person.id, tag, mood_loss, turn, cause);
    }
}

void update_mood(GameContext& ctx, Kingdom& k, int turn) {
    if (!k.alive) return;
    const bool at_war = k.war.timer > 0;
    for (Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != k.id) continue;
        const Settlement* city = find_settlement(k, person.settlement_id);
        const double satisfaction =
            (PersonDecision::need_value(person.satisfaction, NeedType::WEALTH, 50.0) +
             PersonDecision::need_value(person.satisfaction, NeedType::POWER, 50.0) +
             PersonDecision::need_value(person.satisfaction, NeedType::SECURITY, 50.0)) /
            3.0;

        double target = 50.0;
        target += (satisfaction - 50.0) * 0.45;
        target -= person.pressure * 0.35;
        target += (k.politics.stability - 50.0) * 0.18;
        target += (k.politics.legitimacy - 50.0) * 0.10;
        if (k.economy.treasury > 200.0 && !at_war) target += 5.0;
        if (k.economy.treasury < 0.0) target -= 10.0;
        if (at_war) target -= 8.0;
        if (k.politics.tax_rate > 0.35) target -= 6.0;
        if (k.politics.stability < 30.0) target -= 8.0;
        if (k.population.plague_timer > 0) target -= 6.0;
        if (city != nullptr) {
            target += (city->happiness - 50.0) * 0.15;
            if (city->is_besieged) target -= 8.0;
            if (city->plague_timer > 0) target -= 5.0;
            if (city->famine_cooldown_until > turn) target -= 6.0;
        }
        target -= std::min(30.0, static_cast<double>(person.traumas.size()) * 6.0);
        target = clamp_mood(target);

        double delta = (target - static_cast<double>(person.mood)) * 0.25;
        if (std::abs(delta) < 0.25) delta = 0.0;
        if (is_insane(person)) delta = std::min(delta, 0.0);
        person.mood = static_cast<int>(std::lround(clamp_mood(
            static_cast<double>(person.mood) + delta)));

        const bool deeply_traumatized = person.traumas.size() >= 3;
        if ((is_insane(person) || deeply_traumatized) && is_famous_person(k, person)) {
            const std::string marker = is_insane(person) ? "【暴君之殇】" : "【痛史】";
            if (!has_life_event(person, marker)) {
                const std::string cause = person.traumas.empty()
                    ? std::string("漫长的苦难") : person.traumas.back();
                std::string text = NarrativeTranslator::get_narrative_random(
                    is_insane(person) ? "psychology.madness" : "psychology.trauma",
                    static_cast<std::uint64_t>(turn * 97 + person.id * 13 + k.id),
                    {{"name", person.name}, {"kingdom", k.name}, {"cause", cause}});
                if (text.empty() || text == "An event happened.") {
                    text = is_insane(person)
                        ? "【暴君之殇】" + person.name + " 在绝望中陷入疯狂。"
                        : "【痛史】" + person.name + " 背负的创伤再也无法愈合。";
                }
                push_life_event(person, year_prefix(turn) + text);
                EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                                  k.id, text, true);
                event.name = person.name + (is_insane(person) ? "_疯狂" : "_创伤");
                event.involved_kingdom_ids = {k.id};
                ctx.push_global_event(event);
                std::cout << "[" << turn << "] " << text << std::endl;
            }
        }
    }
    refresh_notable_people(ctx, k);
}

void update_psychology(GameContext& ctx, Kingdom& k, int turn) {
    update_mood(ctx, k, turn);
}

void remember_event(GameContext& ctx, int person_id, int event_id) {
    if (event_id < 0) return;
    Person* person = ctx.find_person(person_id);
    if (person == nullptr) return;
    if (std::find(person->memory_event_ids.begin(), person->memory_event_ids.end(),
                  event_id) == person->memory_event_ids.end()) {
        if (person->memory_event_ids.size() >= 30) {
            person->memory_event_ids.erase(person->memory_event_ids.begin());
        }
        person->memory_event_ids.push_back(event_id);
    }
}

void remember_event_for_settlement(GameContext& ctx, int settlement_id, int event_id) {
    if (settlement_id < 0 || event_id < 0) return;
    for (const Person& person : ctx.persons) {
        if (person.settlement_id == settlement_id) {
            remember_event(ctx, person.id, event_id);
        }
    }
}

void remember_event_for_kingdom(GameContext& ctx, int kingdom_id, int event_id) {
    if (kingdom_id < 0 || event_id < 0) return;
    for (const Person& person : ctx.persons) {
        if (person.kingdom_id == kingdom_id) {
            remember_event(ctx, person.id, event_id);
        }
    }
}

std::string memory_narrative(const GameContext& ctx, const Person& person,
                             const std::string& context) {
    for (auto it = person.memory_event_ids.rbegin();
         it != person.memory_event_ids.rend(); ++it) {
        const EventRecord* event = ctx.find_event(*it);
        if (event == nullptr || event->name.empty()) continue;
        const std::string key = "memory." + context;
        const std::string text = NarrativeTranslator::get_narrative_random(
            key, static_cast<std::uint64_t>(event->id),
            {{"event", event->name}, {"name", event->name}});
        if (!text.empty() && text != "An event happened.") return text;
        const std::string fallback = NarrativeTranslator::get_narrative_random(
            "memory.revenge", static_cast<std::uint64_t>(event->id),
            {{"event", event->name}, {"name", event->name}});
        if (!fallback.empty() && fallback != "An event happened.") return fallback;
    }
    return "";
}

void mark_person_dead(GameContext& ctx, int person_id, int turn,
                      const std::string& reason, Kingdom* kingdom) {
    Person* p = ctx.find_person(person_id);
    if (p == nullptr || !p->is_alive) return;

    p->is_alive = false;
    if (p->death_turn < 0) p->death_turn = turn;
    if (!reason.empty()) push_life_event(*p, year_prefix(turn) + reason);
    if (p->is_scholar && p->research_skill >= 55.0) {
        ScriptHooks::trigger_hook("hook_scholar_death", ctx, p, kingdom);
    }

    // 父/母死亡会给存活子嗣留下动荡与仇恨：忠诚 -5，负面的王国关系继承 30%。
    std::vector<std::pair<int, double>> inherited;
    for (const auto& kv : p->kingdom_relations) {
        if (kv.second < 0.0) inherited.push_back(std::make_pair(kv.first, kv.second * 0.3));
    }
    std::set<int> child_ids(p->children_ids.begin(), p->children_ids.end());
    for (const Person& other : ctx.persons) {
        if (other.father_id == p->id || other.mother_id == p->id) child_ids.insert(other.id);
    }
    for (int child_id : child_ids) {
        Person* child = ctx.find_person(child_id);
        if (child == nullptr || !child->is_alive) continue;
        child->satisfaction[NeedType::SECURITY] =
            clamp_trait(child->satisfaction[NeedType::SECURITY] - 5.0);
        for (const auto& kv : inherited) {
            double& relation = child->kingdom_relations[kv.first];
            relation = std::max(-100.0, std::min(100.0, relation + kv.second));
        }
        if (!inherited.empty()) {
            push_life_event(*child, year_prefix(turn) + "继承 " + p->name +
                                         " 未竟的仇恨。");
        } else {
            push_life_event(*child, year_prefix(turn) + "继承 " + p->name +
                                         " 的遗志。");
        }
    }
    const std::string dead_name = p->name;
    for (int parent_id : {p->father_id, p->mother_id}) {
        if (parent_id < 0 || parent_id == p->id) continue;
        add_trauma(ctx, parent_id, "丧子之痛", 25, turn,
                   dead_name + " 死去");
    }
}

double derive_aggression(const Person& person) {
    return clamp01(PersonDecision::preference_value(person, NeedType::POWER) / 2.0);
}

double derive_caution(const Person& person) {
    return clamp01(PersonDecision::preference_value(person, NeedType::SECURITY) / 2.0);
}

void assign_person_locations(GameContext& ctx, Kingdom& k) {
    if (k.territory.settlements.empty()) return;
    int capital_id = k.territory.settlements.front().id;
    bool found_capital = false;
    std::set<int> known_ids;
    for (const Settlement& s : k.territory.settlements) {
        known_ids.insert(s.id);
        if (s.is_capital && !found_capital) {
            capital_id = s.id;
            found_capital = true;
        }
    }
    for (Person& p : ctx.persons) {
        if (p.kingdom_id != k.id) continue;
        const bool known_settlement = known_ids.count(p.settlement_id) != 0;
        if (p.id == k.ruler.person_id) {
            p.settlement_id = capital_id;
        } else if (!known_settlement) {
            p.settlement_id = k.territory.settlements[p.id % k.territory.settlements.size()].id;
        }
        if (!known_settlement && p.religion_type == ReligionType::PAGAN) {
            p.religion_type = k.politics.religion_type;
        }
    }
}

void refresh_notable_people(GameContext& ctx, Kingdom& k) {
    assign_person_locations(ctx, k);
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
        person.preference[NeedType::POWER] = 0.8 + k.personality.aggression * 0.6;
        person.preference[NeedType::WEALTH] = 0.8 + k.personality.greed * 0.6;
        person.preference[NeedType::SECURITY] = 0.8 + k.personality.caution * 0.6;
        person.satisfaction[NeedType::POWER] =
            clamp_trait(60.0 + k.personality.aggression * 20.0);
        person.satisfaction[NeedType::WEALTH] =
            clamp_trait(60.0 + k.personality.industriousness * 20.0);
        person.satisfaction[NeedType::SECURITY] =
            clamp_trait(60.0 + k.personality.caution * 20.0);
        person.martial = clamp_trait(
            (k.personality.aggression * 0.4 +
             (1.0 - k.personality.caution) * 0.4 +
             k.personality.industriousness * 0.2) * 100.0);
        person.education = clamp01(0.45 + k.personality.industriousness * 0.45);
        person.last_idle_turn = turn;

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
    p->last_idle_turn = turn;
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
        person.is_commoner = c.is_commoner;
        person.kingdom_id = k.id;
        person.age = commander_age(c, turn);
        person.birth_turn = std::max(0, turn - person.age);
        person.preference[NeedType::POWER] = 0.8 + c.aggression * 0.8;
        person.preference[NeedType::WEALTH] = 1.0;
        person.preference[NeedType::SECURITY] = 0.8 + c.caution * 0.8;
        person.satisfaction[NeedType::POWER] = clamp_trait(55.0 + c.aggression * 25.0);
        person.satisfaction[NeedType::WEALTH] = 55.0;
        person.satisfaction[NeedType::SECURITY] = clamp_trait(55.0 + c.caution * 25.0);
        person.martial = clamp_trait((c.aggression * 0.5 + (1.0 - c.caution) * 0.5) * 100.0);
        person.education = clamp01(0.15 + c.caution * 0.25);
        person.is_alive = c.active;
        person.death_turn = c.active ? c.death_turn
                                     : (c.death_turn >= 0 ? c.death_turn : turn);
        person.last_idle_turn = c.active ? turn : 0;

        c.person_id = ctx.add_person(person);
        append_life_event(ctx, c.person_id,
                          year_prefix(turn) + "成为 " + k.name + " 的指挥官。");
        return c.person_id;
    }

    // Person 是权威记录，Commander 只是旧代码读取的缓存。
    p->kingdom_id = k.id;
    c.name = p->name;
    c.aggression = derive_aggression(*p);
    c.caution = derive_caution(*p);
    if (c.active) {
        p->is_alive = true;
        p->death_turn = -1;
        p->last_idle_turn = turn;
    } else if (p->is_alive) {
        mark_person_dead(ctx, p->id, turn, c.name + " 卸任指挥官。");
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
            gp->satisfaction[NeedType::POWER] = 70.0;
            gp->satisfaction[NeedType::WEALTH] = 60.0;
            gp->satisfaction[NeedType::SECURITY] = 75.0;
            gp->preference[NeedType::POWER] = 1.2;
            gp->preference[NeedType::WEALTH] = 0.9;
            gp->preference[NeedType::SECURITY] = 1.1;
            gp->martial = std::max(gp->martial, 90.0);
            sync_commander_person(ctx, k, general, turn);
        }
    }

    // 一名贵族野心家 + 一名平民忠臣：让叛乱者与正统王军拥有不同命名风格。
    ctx.add_person(make_noble(ctx, k, turn, true));
    ctx.add_person(make_commoner(ctx, k, turn));

    refresh_notable_people(ctx, k);
}

double settlement_education_score(const Settlement& settlement) {
    return education_score(settlement);
}

void spawn_scholars(GameContext& ctx, Kingdom& k, int turn) {
    if (!k.alive || k.territory.settlements.empty()) return;
    std::uniform_real_distribution<double> chance(0.0, 1.0);
    int kingdom_scholars = 0;
    for (const Person& person : ctx.persons) {
        if (person.is_alive && person.is_scholar && person.kingdom_id == k.id) {
            ++kingdom_scholars;
        }
    }
    if (kingdom_scholars >= Balance::MAX_SCHOLARS_PER_KINGDOM) return;
    for (const Settlement& settlement : k.territory.settlements) {
        int scholar_count = 0;
        for (const Person& person : ctx.persons) {
            if (person.is_alive && person.is_scholar &&
                person.kingdom_id == k.id &&
                person.settlement_id == settlement.id) {
                ++scholar_count;
            }
        }
        const double score = education_score(settlement);
        const int target = (settlement.population >= 700 ? 1 : 0) +
                           std::min(4, static_cast<int>(score));
        const bool first_scholar = kingdom_scholars == 0;
        if (scholar_count >= target && !(first_scholar && settlement.is_capital)) continue;
        const double spawn_chance =
            std::min(0.55, 0.08 + score * 0.05 + k.population.literacy * 0.10);
        if (!first_scholar && chance(ctx.global_rng) >= spawn_chance) continue;
        Person scholar = make_scholar(ctx, k, turn, settlement.id, score);
        const int scholar_id = ctx.add_person(scholar);
        ++kingdom_scholars;
        append_life_event(ctx, scholar_id,
                          year_prefix(turn) + "在 " + settlement.name + " 讲学，成为当地学者。");
        if (kingdom_scholars >= Balance::MAX_SCHOLARS_PER_KINGDOM) break;
    }
    refresh_notable_people(ctx, k);
}

void update_commoner_pressure(GameContext& ctx, Kingdom& k, int turn) {
    if (!k.alive) return;
    for (Person& person : ctx.persons) {
        if (!person.is_alive || !person.is_commoner_representative ||
            person.kingdom_id != k.id) {
            continue;
        }
        Settlement* city = find_settlement_mutable(k, person.settlement_id);
        if (city == nullptr) {
            // 城市已易主/消失：代表失去生计来源，压力拉满并等待动作总线裁决。
            person.pressure = 100.0;
            const bool homeless_noted = std::any_of(
                person.life_events.begin(), person.life_events.end(),
                [](const std::string& event) {
                    return event.find("失去家园") != std::string::npos;
                });
            if (!homeless_noted) {
                push_life_event(person,
                    year_prefix(turn) + person.occupation + " " + person.name +
                    " 失去家园，流离失所。");
            }
            continue;
        }
        bool trade_disrupted = false;
        person.pressure = commoner_city_pressure(ctx, k, *city, turn, trade_disrupted);
        if (!trade_disrupted) continue;
        push_local_issue(
            *city,
            "商路断绝：" + city->name +
            " 因战争导致商路中断，物价飞涨，底层市民苦不堪言。");
        const bool already_noted = std::any_of(
            person.life_events.begin(), person.life_events.end(),
            [](const std::string& event) {
                return event.find("商路") != std::string::npos &&
                       event.find("断绝") != std::string::npos;
            });
        if (!already_noted) {
            push_life_event(person,
                year_prefix(turn) + "商路因战争断绝，物价飞涨，" + person.occupation +
                " " + person.name + " 的生计日益艰难。");
        }
    }
}

void promote_commoners(GameContext& ctx, Kingdom& k, int turn, bool force) {
    if (!k.alive) return;
    update_commoner_pressure(ctx, k, turn);

    std::map<int, int> representative_count;
    int global_representatives = 0;
    for (const Person& person : ctx.persons) {
        if (!person.is_commoner_representative) continue;
        ++global_representatives;
        if (person.is_alive && person.kingdom_id == k.id) {
            ++representative_count[person.settlement_id];
        }
    }
    if (global_representatives >= kMaxCommonerRepresentatives) return;

    const int family_size = 20;
    bool has_large_city = false;
    for (const Settlement& city : k.territory.settlements) {
        if (city.population > 500) {
            has_large_city = true;
            break;
        }
    }

    // 本世界城市人口尺度较小（默认种子最大城市约 140 人）。单城 > 500
    // 严格按规格触发；否则每个总人口 > 500 的王国只选一个城市化聚集区，
    // 避免代表随城市数量无限增长。
    Settlement* fallback_city = nullptr;
    if (!has_large_city && k.total_population() > 500) {
        double best_score = -1.0;
        for (Settlement& city : k.territory.settlements) {
            double score = static_cast<double>(city.population);
            if (city.happiness < 30.0) score += 1000.0;
            if (score > best_score ||
                (std::abs(score - best_score) < 1e-9 &&
                 (fallback_city == nullptr || city.id < fallback_city->id))) {
                best_score = score;
                fallback_city = &city;
            }
        }
    }

    bool promoted_any = false;
    int kingdom_representatives = 0;
    for (const auto& entry : representative_count) {
        kingdom_representatives += entry.second;
    }
    std::uniform_real_distribution<double> chance(0.0, 1.0);
    for (Settlement& city : k.territory.settlements) {
        const bool large_city = city.population > 500;
        const bool urban_center = !has_large_city && &city == fallback_city;
        if (!large_city && (!urban_center || kingdom_representatives >= 2)) continue;
        const int reserve = large_city ? 500 : 0;
        int reps = representative_count[city.id];
        while (reps < 2) {
            const int minimum = reps == 0
                ? (large_city ? reserve + 1 : family_size)
                : reserve + family_size;
            if (city.population < minimum) break;
            bool trade_disrupted = false;
            const double pressure = commoner_city_pressure(
                ctx, k, city, turn, trade_disrupted);
            const double promote_chance = force ? 1.0 :
                std::min(0.75, (reps == 0 ? 0.18 : 0.06) + pressure / 300.0);
            if (!force && chance(ctx.global_rng) >= promote_chance) break;

            const std::string occupation = choose_commoner_occupation(k, city, turn);
            Person p;
            p.name = generate_commoner_name(ctx);
            p.is_commoner = true;
            p.is_commoner_representative = true;
            p.occupation = occupation;
            p.family_size = family_size;
            p.kingdom_id = k.id;
            p.settlement_id = city.id;
            p.religion_type = k.politics.religion_type;
            if (occupation == "异端牧师") {
                p.religion_type = k.politics.religion_type == ReligionType::PAGAN
                    ? ReligionType::POLYTHEIST : ReligionType::PAGAN;
            }
            std::uniform_int_distribution<int> age_dist(18, 40);
            std::uniform_real_distribution<double> jitter(0.0, 1.0);
            p.age = age_dist(ctx.global_rng);
            p.birth_turn = std::max(0, turn - p.age);
            p.is_alive = true;
            p.pressure = pressure;
            p.loyalty = 45.0 + jitter(ctx.global_rng) * 15.0;
            p.private_wealth = 2.0 + jitter(ctx.global_rng) * 8.0;
            p.preference[NeedType::POWER] = 0.6 + jitter(ctx.global_rng) * 0.4;
            p.preference[NeedType::WEALTH] = 1.1 + jitter(ctx.global_rng) * 0.5;
            p.preference[NeedType::SECURITY] = 1.2 + jitter(ctx.global_rng) * 0.5;
            p.satisfaction[NeedType::POWER] = 20.0 + jitter(ctx.global_rng) * 15.0;
            p.satisfaction[NeedType::WEALTH] = 25.0 + jitter(ctx.global_rng) * 15.0;
            p.satisfaction[NeedType::SECURITY] =
                std::max(5.0, 65.0 - pressure * 0.45 + jitter(ctx.global_rng) * 10.0);
            p.martial = occupation == "农夫领袖" ? 42.0 + jitter(ctx.global_rng) * 18.0
                       : occupation == "异端牧师" ? 20.0 + jitter(ctx.global_rng) * 15.0
                       : 38.0 + jitter(ctx.global_rng) * 20.0;
            p.education = occupation == "异端牧师" ? 0.30 + jitter(ctx.global_rng) * 0.20
                                                   : 0.05 + jitter(ctx.global_rng) * 0.15;
            p.last_idle_turn = turn;
            push_life_event(p,
                year_prefix(turn) + "作为" + occupation + "被推举为 " + city.name +
                " 的平民代表，代表 " + std::to_string(family_size) + " 名家人。");
            ctx.add_person(p);
            promoted_any = true;
            ++kingdom_representatives;
            city.population = std::max(1, city.population - family_size);
            city.sync_age_groups_to_population(ctx);
            push_local_issue(
                city, "平民代表：" + occupation + " " + p.name + " 代表 " +
                      std::to_string(family_size) + " 名家人进入城市议事。");
            if (trade_disrupted) {
                push_local_issue(
                    city,
                    "商路断绝：" + city.name +
                    " 因战争导致商路中断，物价飞涨，底层市民苦不堪言。");
            }
            ++reps;
        }
        representative_count[city.id] = reps;
    }
    if (promoted_any) refresh_notable_people(ctx, k);
}

void promote_commoners(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn,
                       bool force) {
    for (Kingdom& kingdom : kingdoms) {
        if (kingdom.alive) promote_commoners(ctx, kingdom, turn, force);
    }
}

void process_scholar_exile(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    for (Kingdom& from : kingdoms) {
        if (!from.alive || from.territory.settlements.empty()) continue;
        bool plague = from.population.plague_timer > 0;
        bool besieged = false;
        for (const Settlement& settlement : from.territory.settlements) {
            plague = plague || settlement.plague_timer > 0;
            besieged = besieged || settlement.is_besieged;
        }
        const bool civil_war = from.politics.stability < 30.0 ||
                               from.politics.cohesion < 30.0;
        const bool high_tax = from.politics.tax_rate > 0.35;
        const bool bankrupt = from.economy.treasury < 0.0;
        const bool persecution = from.politics.religion_type == ReligionType::MONOTHEIST &&
                                 (from.politics.has_heresy ||
                                  from.politics.clergy_power >= 45.0);
        if (!civil_war && !plague && !high_tax && !besieged && !bankrupt &&
            !persecution) {
            continue;
        }

        std::vector<std::pair<double, int>> candidates;
        for (const Person& person : ctx.persons) {
            if (!person.is_alive || !person.is_scholar ||
                person.kingdom_id != from.id ||
                person.id == from.ruler.person_id) continue;
            const double margin = scholar_pressure(
                person, from, turn, from.war.timer > 0);
            if (margin > 0.0) candidates.push_back(std::make_pair(margin, person.id));
        }
        std::sort(candidates.begin(), candidates.end(),
                  [](const std::pair<double, int>& a,
                     const std::pair<double, int>& b) {
                      if (std::abs(a.first - b.first) > 1e-9) return a.first > b.first;
                      return a.second < b.second;
                  });

        int exiled = 0;
        for (const auto& candidate : candidates) {
            if (exiled >= 2) break;
            Person* scholar = ctx.find_person(candidate.second);
            if (scholar == nullptr || !scholar->is_alive) continue;

            Kingdom* best = nullptr;
            double best_score = -1.0;
            for (Kingdom& to : kingdoms) {
                if (!to.alive || to.id == from.id || to.territory.settlements.empty()) continue;
                if (SystemCalc::at_war(ctx, from, to)) continue;
                if (!SystemCalc::kingdoms_share_border(ctx, from, to)) continue;
                if (to.politics.stability < 35.0 || to.politics.cohesion < 30.0) continue;
                double score = to.politics.stability * 0.01 +
                               to.politics.cohesion * 0.01 -
                               to.politics.tax_rate;
                if (to.politics.religion_type == ReligionType::HUMANIST) score += 1.5;
                else if (to.politics.religion_type == ReligionType::POLYTHEIST) score += 0.6;
                bool safe = true;
                for (const Settlement& settlement : to.territory.settlements) {
                    if (settlement.is_besieged || settlement.plague_timer > 0) safe = false;
                }
                if (!safe) continue;
                if (score > best_score) {
                    best_score = score;
                    best = &to;
                }
            }
            if (best == nullptr) continue;

            const int target_city = target_scholar_city(*best);
            if (target_city < 0) continue;

            for (auto it = from.military.commanders.begin();
                 it != from.military.commanders.end();) {
                if (it->person_id == scholar->id) it = from.military.commanders.erase(it);
                else ++it;
            }
            if (from.active_cmd_index >= static_cast<int>(from.military.commanders.size())) {
                from.active_cmd_index = 0;
            }

            std::string reason;
            if (civil_war) reason = "国内战乱与迫害";
            else if (plague) reason = "瘟疫与迫害";
            else if (high_tax) reason = "苛捐杂税与迫害";
            else if (bankrupt) reason = "国库破产与迫害";
            else if (persecution) reason = "宗教迫害";
            else reason = "围城与迫害";

            const double carried = std::min(
                0.25, std::max(0.0, 0.02 + scholar->research_skill * 0.002));
            const double actual = std::min(carried, std::max(0.0, from.tech.level));
            from.tech.level = std::max(0.0, from.tech.level - actual);
            best->tech.level = std::min(MAX_TECH_LEVEL, best->tech.level + actual);

            scholar->kingdom_id = best->id;
            scholar->settlement_id = target_city;
            scholar->last_idle_turn = turn;
            scholar->pressure = std::max(0.0, scholar->pressure - 20.0);
            scholar->loyalty = std::max(0.0, scholar->loyalty - 10.0);
            push_life_event(*scholar,
                year_prefix(turn) + "因不满" + reason + "，携带书籍逃往 " +
                best->name + "。");

            std::ostringstream oss;
            oss << "【学者流亡】" << scholar->name << " 因不满" << reason
                << "，携带着珍贵的书籍逃往了 " << best->name << "。";
            EventRecord event(turn, format_time(turn), EventType::TECHNOLOGICAL,
                              from.id, oss.str(), true);
            event.involved_kingdom_ids = {from.id, best->id};
            const Settlement* target_settlement = find_settlement(*best, target_city);
            if (target_settlement != nullptr) {
                event.x = target_settlement->pos.x;
                event.y = target_settlement->pos.y;
            }
            const int old_parent = ctx.current_causal_parent_event_id;
            if (old_parent < 0) {
                EventRecord cause(turn, format_time(turn), EventType::POLITICAL,
                                  from.id,
                                  "【结构性压力】" + from.name +
                                  " 的战乱、迫害或财政危机迫使学者外流。",
                                  false);
                ctx.current_causal_parent_event_id = ctx.push_global_event(cause);
            }
            ctx.push_global_event(event);
            ctx.current_causal_parent_event_id = old_parent;
            std::cout << "[" << turn << "] " << oss.str() << std::endl;
            refresh_notable_people(ctx, from);
            refresh_notable_people(ctx, *best);
            ++exiled;
        }
    }
}

void process_scholar_persecution(GameContext& ctx, Kingdom& k, int turn) {
    if (!k.alive || k.politics.religion_type != ReligionType::MONOTHEIST) return;
    const bool zealot = k.politics.has_heresy || k.politics.clergy_power >= 45.0;
    if (!zealot) return;

    std::uniform_real_distribution<double> chance(0.0, 1.0);
    std::vector<int> victims;
    for (const Person& person : ctx.persons) {
        if (!person.is_alive || !person.is_scholar || person.kingdom_id != k.id) continue;
        const Settlement* city = find_settlement(k, person.settlement_id);
        double heresy = 0.0;
        if (city != nullptr) {
            heresy = CultureWeightSystem::heresy_rate(*city, k.politics.religion_type);
        }
        const bool different_faith = person.religion_type != k.politics.religion_type;
        const bool suspect = different_faith || heresy > 0.15 || zealot;
        if (!suspect) continue;
        const double risk = std::min(
            0.35, 0.02 + k.politics.clergy_power / 500.0 + heresy * 0.08);
        if (chance(ctx.global_rng) < risk) victims.push_back(person.id);
    }

    for (int person_id : victims) {
        Person* person = ctx.find_person(person_id);
        if (person == nullptr || !person->is_alive) continue;
        mark_person_dead(ctx, person_id, turn,
                         "被宗教裁判所裁定为异端，处以火刑。", &k);
        std::ostringstream oss;
        oss << "【异端审判】学者 " << person->name
            << " 因异端思想被处死，其手稿与藏书在火中化为灰烬。";
        EventRecord event(turn, format_time(turn), EventType::RELIGIOUS, k.id,
                          oss.str(), true);
        event.involved_kingdom_ids = {k.id};
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }
}

void advance_kingdom_age(GameContext& ctx, Kingdom& k, int turn) {
    bool ruler_aged = false;
    for (Person& p : ctx.persons) {
        if (p.kingdom_id != k.id || !p.is_alive) continue;
        p.age++;
        if (p.id == k.ruler.person_id) ruler_aged = true;
    }
    if (!ruler_aged) k.ruler.age++;
    sync_kingdom_persons(ctx, k, turn);
}

static double person_hatred_toward(const Person& person, const Kingdom& k, int target_id) {
    double relation = 0.0;
    auto it = person.kingdom_relations.find(target_id);
    if (it != person.kingdom_relations.end()) relation = it->second;
    if (person.id == k.ruler.person_id) {
        for (const MemoryEvent& m : k.ruler.memories) {
            if (m.target_kingdom_id == target_id) relation += m.emotion;
        }
    }
    for (const Commander& c : k.military.commanders) {
        if (c.person_id != person.id) continue;
        for (const MemoryEvent& m : c.memories) {
            if (m.target_kingdom_id == target_id) relation += m.emotion;
        }
    }
    return relation;
}

static bool has_war_influence(const Person& person, const Kingdom& k) {
    if (person.id == k.ruler.person_id) return true;
    if (person.martial > 60.0) return true;
    for (const Commander& c : k.military.commanders) {
        if (c.person_id == person.id && c.active) return true;
    }
    return false;
}

static WarLeader make_war_leader_for_person(GameContext& ctx, Kingdom& k,
                                            Person& person, int enemy_id,
                                            int turn) {
    const double relation = person_hatred_toward(person, k, enemy_id);
    person.kingdom_relations[enemy_id] = relation;
    person.last_idle_turn = turn;

    int cmd_index = -1;
    for (size_t i = 0; i < k.military.commanders.size(); ++i) {
        if (k.military.commanders[i].person_id == person.id) {
            cmd_index = static_cast<int>(i);
            break;
        }
    }
    if (cmd_index < 0) {
        Commander cmd(person.name, derive_aggression(person), derive_caution(person));
        cmd.person_id = person.id;
        cmd.birth_turn = turn;
        k.military.commanders.push_back(cmd);
        cmd_index = static_cast<int>(k.military.commanders.size()) - 1;
    }
    k.active_cmd_index = cmd_index;

    WarLeader leader;
    leader.person_id = person.id;
    leader.name = person.name;
    leader.private_grudge = relation < -30.0;
    leader.motive = leader.private_grudge ? "revenge" : "ambition";
    leader.utility = leader.private_grudge ? 1.0 : 0.5;
    (void)ctx;
    return leader;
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
    return make_war_leader_for_person(ctx, k, *person, enemy_id, turn);
}

WarLeader find_war_instigator(GameContext& ctx, Kingdom& aggressor,
                              const Kingdom& target, int turn) {
    refresh_notable_people(ctx, aggressor);
    constexpr double kWarUtilityThreshold = 0.60;

    WarLeader best;
    for (const Person& p : aggressor.notable_people) {
        if (!p.is_alive || !has_war_influence(p, aggressor)) continue;

        const double power_pref = PersonDecision::preference_value(p, NeedType::POWER);
        const double hatred = person_hatred_toward(p, aggressor, target.id);
        double utility = std::max(0.0, power_pref - 1.0) * 0.6;
        utility += p.martial / 200.0;
        if (hatred < -30.0) {
            utility += 0.5 + std::min(0.5, (-hatred - 30.0) / 70.0);
        }
        if (utility < kWarUtilityThreshold) continue;

        if (best.person_id < 0 || utility > best.utility + 1e-9 ||
            (std::abs(utility - best.utility) < 1e-9 && p.id < best.person_id)) {
            best.person_id = p.id;
            best.name = p.name;
            best.private_grudge = hatred < -30.0;
            best.motive = best.private_grudge ? "revenge" : "ambition";
            best.utility = utility;
        }
    }
    (void)turn;
    return best;
}

WarLeader prepare_war(GameContext& ctx, Kingdom& aggressor, Kingdom& target,
                      int turn, int preferred_person_id) {
    WarLeader leader;
    if (preferred_person_id >= 0) {
        Person* preferred = ctx.find_person(preferred_person_id);
        if (preferred != nullptr && preferred->is_alive &&
            preferred->kingdom_id == aggressor.id) {
            leader = make_war_leader_for_person(ctx, aggressor, *preferred, target.id, turn);
        }
    }
    if (leader.person_id < 0) leader = choose_warlord(ctx, aggressor, target.id, turn);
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

    if (leader.person_id >= 0) {
        append_life_event(ctx, leader.person_id,
                          "主导了对 " + target.name + " 的战争。");
    }
    return leader;
}

std::string war_declaration_text(const Kingdom& aggressor, const Kingdom& target,
                                 const WarLeader& leader, WarType type) {
    std::string general = leader.name;
    if (general.empty()) general = aggressor.ruler.name.empty() ? "无名将领" : aggressor.ruler.name;
    std::string king = aggressor.ruler.name.empty() ? "国王" : aggressor.ruler.name;
    const bool leader_is_king = leader.person_id >= 0 &&
                                leader.person_id == aggressor.ruler.person_id;
    if (type != WarType::CONQUEST && optional_feature_enabled("CIV_WAR_TYPES")) {
        const char* key = nullptr;
        switch (type) {
            case WarType::RELIGIOUS: key = "war.type_religious"; break;
            case WarType::SUCCESSION: key = "war.type_succession"; break;
            case WarType::TRADE: key = "war.type_trade"; break;
            case WarType::INDEPENDENCE: key = "war.type_independence"; break;
            case WarType::EXTINCTION: key = "war.type_extinction"; break;
            case WarType::UNIFICATION: key = "war.type_unification"; break;
            case WarType::CONQUEST: break;
        }
        if (key != nullptr) {
            const std::string typed = NarrativeTranslator::get_narrative(
                key, {{"name", general}, {"king", king}, {"enemy", target.name}});
            if (!typed.empty() && typed != "An event happened.") return typed;
        }
    }
    if (leader.motive == "revenge") {
        if (leader_is_king) {
            return NarrativeTranslator::get_narrative(
                "war.king_revenge",
                {{"name", general}, {"enemy", target.name}});
        }
        return NarrativeTranslator::get_narrative(
            "war.instigator_revenge",
            {{"name", general}, {"king", king}, {"enemy", target.name}});
    }
    if (leader.motive == "ambition") {
        if (leader_is_king) {
            return NarrativeTranslator::get_narrative(
                "war.king_ambition",
                {{"name", general}, {"enemy", target.name}});
        }
        return NarrativeTranslator::get_narrative(
            "war.instigator_ambition",
            {{"name", general}, {"king", king}, {"enemy", target.name}});
    }
    return NarrativeTranslator::get_narrative(
        "war.generic",
        {{"name", general}, {"king", king}, {"enemy", target.name}});
}

void compute_pressure_inertia(const Person& person, const Kingdom& k,
                              double& pressure, double& inertia, bool at_war) {
    const double wealth = PersonDecision::need_value(
        person.satisfaction, NeedType::WEALTH, 50.0);
    const double power = PersonDecision::need_value(
        person.satisfaction, NeedType::POWER, 50.0);
    const double security = PersonDecision::need_value(
        person.satisfaction, NeedType::SECURITY, 50.0);
    const double wealth_pref = PersonDecision::preference_value(person, NeedType::WEALTH);
    const double power_pref = PersonDecision::preference_value(person, NeedType::POWER);
    const double security_pref = PersonDecision::preference_value(person, NeedType::SECURITY);

    pressure = 0.0;
    const bool disadvantage = k.lost_battle_this_turn ||
        static_cast<int>(k.territory.settlements.size()) < k.turn_start_settlements;
    if (at_war && disadvantage) pressure += 2.0;
    if (k.politics.tax_rate > 0.3) pressure += 2.0;
    if (power_pref > 1.5) pressure += 1.5;
    pressure += person.defeat_pressure;
    if (k.politics.legitimacy < 0.0) {
        pressure += (-k.politics.legitimacy) * 0.08;
    }
    pressure += (1.0 - wealth / 100.0) * wealth_pref;
    pressure += (1.0 - power / 100.0) * power_pref;
    pressure += (1.0 - security / 100.0) * security_pref;
    pressure += std::max(0.0, 50.0 - person.loyalty) * 0.08;
    pressure += person.revanchism * 0.5;

    inertia = 1.0;
    inertia += (wealth / 100.0) * 2.0;

    double relation_to_king = 0.0;
    if (k.ruler.person_id >= 0) {
        auto it = person.relations.find(k.ruler.person_id);
        if (it != person.relations.end()) relation_to_king = it->second;
    }
    auto kingdom_it = person.kingdom_relations.find(k.id);
    if (kingdom_it != person.kingdom_relations.end()) {
        relation_to_king = std::max(relation_to_king, kingdom_it->second);
    }
    inertia += std::max(0.0, relation_to_king) / 100.0 * 2.0;

    int wins = 0;
    bool is_commander = false;
    for (const Commander& c : k.military.commanders) {
        if (c.person_id != person.id) continue;
        is_commander = true;
        wins += c.wins;
    }
    if (is_commander) inertia += 0.5;
    inertia += std::min(2.0, wins * 0.3);
    inertia += std::min(1.5, person.children_ids.size() * 0.2);
}

double policy_pressure_bonus(const Person& person, Policy policy) {
    const double wealth_pref = PersonDecision::preference_value(person, NeedType::WEALTH);
    if (policy == Policy::WAR_LORD && wealth_pref > 1.5) return 2.0;
    if (policy == Policy::MERCHANT && person.martial > 60.0) return 2.0;
    return 0.0;
}

int find_rebel_candidate(GameContext& ctx, Kingdom& k) {
    refresh_notable_people(ctx, k);
    int best_id = -1;
    double best_pressure = -1.0;
    for (const Person& p : k.notable_people) {
        if (!p.is_alive || p.id == k.ruler.person_id) continue;
        // CR-1: 平民代表只通过 ActionSystem 的 petition/riot/join_rebellion 行动。
        if (p.is_commoner_representative) continue;
        // 战时富商更倾向于断供而不是武装叛乱。
        if (p.merchant_supply_cut &&
            PersonDecision::preference_value(p, NeedType::WEALTH) > 1.5) continue;
        double pressure = 0.0;
        double inertia = 0.0;
        compute_pressure_inertia(
            p, k, pressure, inertia, k.war.timer > 0);
        auto policy_it = ctx.kingdom_policies.find(k.id);
        if (policy_it != ctx.kingdom_policies.end()) {
            pressure += policy_pressure_bonus(p, policy_it->second);
        }
        ArtifactSystem::apply_person_effects(ctx, p, k, ctx.current_turn, pressure, inertia);
        if (pressure < PersonDecision::kThetaMeta * inertia) continue;
        if (pressure > best_pressure ||
            (std::abs(pressure - best_pressure) < 1e-9 &&
             (best_id < 0 || p.id < best_id))) {
            best_pressure = pressure;
            best_id = p.id;
        }
    }
    return best_id;
}

int find_rebel_candidate(GameContext& ctx, Kingdom& k,
                         const std::vector<Kingdom>& kingdoms) {
    (void)kingdoms;
    return find_rebel_candidate(ctx, k);
}

bool defect_person(GameContext& ctx, Kingdom& from, Kingdom& to,
                   int person_id, int turn) {
    Person* p = ctx.find_person(person_id);
    if (p == nullptr || !p->is_alive || from.id == to.id) return false;
    if (person_id == from.ruler.person_id) return false;
    if (p->is_commoner_representative) return false;

    for (auto it = from.military.commanders.begin(); it != from.military.commanders.end();) {
        if (it->person_id == person_id) {
            it = from.military.commanders.erase(it);
        } else {
            ++it;
        }
    }
    if (from.active_cmd_index >= static_cast<int>(from.military.commanders.size())) {
        from.active_cmd_index = 0;
    }

    p->kingdom_id = to.id;
    p->last_idle_turn = turn;
    push_life_event(*p, year_prefix(turn) + PersonDecision::defect_reason(*p, to));
    refresh_notable_people(ctx, from);
    refresh_notable_people(ctx, to);
    return true;
}

void handle_defection(GameContext& ctx, Kingdom& k,
                      std::vector<Kingdom>& kingdoms, int turn) {
    if (!k.alive) return;
    refresh_notable_people(ctx, k);

    int best_id = -1;
    int target_id = -1;
    double best_utility = -1.0;
    for (const Person& p : k.notable_people) {
        if (!p.is_alive || p.id == k.ruler.person_id) continue;
        // CR-1: 平民代表的流亡/投奔由 MA 动作总线裁决，避免旧系统重复行动。
        if (p.is_commoner_representative) continue;
        PersonDecision::Evaluation evaluation = PersonDecision::evaluate(p, k, kingdoms);
        if (evaluation.best == PersonDecision::Action::DEFECT &&
            evaluation.defect >= PersonDecision::kActionThreshold &&
            evaluation.defect > best_utility &&
            evaluation.defect_target >= 0) {
            best_utility = evaluation.defect;
            best_id = p.id;
            target_id = evaluation.defect_target;
        }
    }
    if (best_id < 0 || target_id < 0 ||
        target_id >= static_cast<int>(kingdoms.size()) || !kingdoms[target_id].alive) {
        return;
    }
    defect_person(ctx, k, kingdoms[target_id], best_id, turn);
}

bool promote_rebel(GameContext& ctx, Kingdom& mother, Kingdom& rebel, int person_id, int turn) {
    Person* p = ctx.find_person(person_id);
    if (p == nullptr || !p->is_alive) return false;

    int generated_king = rebel.ruler.person_id;
    const Person* generated_person = ctx.find_person(generated_king);
    const std::string generated_name =
        generated_person == nullptr ? std::string("新国旧王") : generated_person->name;
    const int old_king_id = mother.ruler.person_id;
    const std::string old_king_name = mother.ruler.name;
    if (generated_king >= 0 && generated_king != person_id) {
        ctx.remove_person(generated_king);
        // remove_person 会移动 vector 元素，重新取得权威指针。
        p = ctx.find_person(person_id);
        if (p == nullptr) return false;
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
    p->last_idle_turn = turn;
    push_life_event(*p, year_prefix(turn) + "发动叛变，建立新国。");

    rebel.ruler.name = p->name;
    rebel.ruler.age = p->age;
    rebel.ruler.person_id = p->id;
    rebel.ruler.history.clear();
    rebel.ruler.history.push_back(KingRecord(p->name, turn));
    rebel.ruler.recent_names.clear();
    rebel.ruler.recent_names.push_back(p->name);

    rebel.personality.aggression = derive_aggression(*p);
    rebel.personality.greed = clamp01(PersonDecision::preference_value(*p, NeedType::WEALTH) / 2.0);
    rebel.personality.caution = derive_caution(*p);
    rebel.personality.industriousness = 0.5;
    rebel.personality.diplomacy = clamp01(PersonDecision::preference_value(*p, NeedType::SECURITY) / 2.0);

    bool captured_capital = false;
    if (!rebel.territory.settlements.empty()) {
        const Position& rebel_pos = rebel.territory.settlements.front().pos;
        for (const Settlement& settlement : mother.territory.settlements) {
            if (settlement.is_capital && settlement.pos.x == rebel_pos.x &&
                settlement.pos.y == rebel_pos.y) {
                captured_capital = true;
                break;
            }
        }
    }
    ArtifactSystem::on_rebel_usurpation(ctx, mother, old_king_id, generated_king,
                                        p->id, old_king_name, generated_name,
                                        p->name, turn, captured_capital);
    refresh_notable_people(ctx, mother);
    refresh_notable_people(ctx, rebel);
    return true;
}

void process_adulthood(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn) {
    for (Person& p : ctx.persons) {
        if (!p.is_alive || p.age < 16 || p.adulthood_processed) continue;
        p.adulthood_processed = true;

        std::set<int> enemies;
        const int parents[2] = {p.father_id, p.mother_id};
        for (int parent_id : parents) {
            const Person* parent = ctx.find_person(parent_id);
            if (parent == nullptr) continue;
            for (const auto& kv : parent->kingdom_relations) {
                if (kv.second >= -30.0) continue;
                double inherited = kv.second * 0.5;
                auto it = p.kingdom_relations.find(kv.first);
                if (it == p.kingdom_relations.end() || inherited < it->second) {
                    p.kingdom_relations[kv.first] = inherited;
                }
                enemies.insert(kv.first);
            }
        }

        for (int enemy_id : enemies) {
            std::string enemy_name = "敌国" + std::to_string(enemy_id);
            for (const Kingdom& k : kingdoms) {
                if (k.id == enemy_id) {
                    enemy_name = k.name;
                    break;
                }
            }
            push_life_event(p, year_prefix(turn) + "自幼听闻 " + enemy_name +
                                    " 的暴行，誓报此仇。");
        }
    }
}

void annual_reproduction(GameContext& ctx, Kingdom& k, int turn) {
    if (!k.alive) return;
    refresh_notable_people(ctx, k);

    std::vector<int> eligible;
    for (const Person& p : k.notable_people) {
        if (p.is_alive && p.age >= 20 && p.age <= 45) eligible.push_back(p.id);
    }

    std::uniform_real_distribution<double> birth_chance(0.0, 1.0);
    std::uniform_real_distribution<double> offset(-10.0, 10.0);

    for (size_t i = 0; i + 1 < eligible.size(); i += 2) {
        if (birth_chance(ctx.global_rng) >= 0.15) continue;

        Person* father = ctx.find_person(eligible[i]);
        Person* mother = ctx.find_person(eligible[i + 1]);
        if (father == nullptr || mother == nullptr ||
            !father->is_alive || !mother->is_alive) {
            continue;
        }

        int father_id = father->id;
        int mother_id = mother->id;
        std::string father_name = father->name;
        std::string mother_name = mother->name;

        Person child;
        const bool commoner_child = father->is_commoner && mother->is_commoner;
        child.name = commoner_child ? generate_commoner_name(ctx)
                                    : generate_commander_name(ctx);
        child.is_commoner = commoner_child;
        child.kingdom_id = k.id;
        child.age = 0;
        child.birth_turn = turn;
        child.last_idle_turn = turn;
        child.father_id = father_id;
        child.mother_id = mother_id;
        for (NeedType need : {NeedType::WEALTH, NeedType::POWER, NeedType::SECURITY}) {
            child.satisfaction[need] = clamp_trait(
                (PersonDecision::need_value(father->satisfaction, need, 50.0) +
                 PersonDecision::need_value(mother->satisfaction, need, 50.0)) / 2.0 +
                offset(ctx.global_rng));
            child.preference[need] = std::max(
                0.1, std::min(3.0,
                    (PersonDecision::preference_value(*father, need) +
                     PersonDecision::preference_value(*mother, need)) / 2.0 +
                    offset(ctx.global_rng) / 50.0));
        }
        child.martial = clamp_trait((father->martial + mother->martial) / 2.0 +
                                    offset(ctx.global_rng));
        child.education = clamp01((father->education + mother->education) / 2.0 +
                                  offset(ctx.global_rng) / 100.0);

        int child_id = ctx.add_person(child);
        Person* fp = ctx.find_person(father_id);
        Person* mp = ctx.find_person(mother_id);
        if (fp != nullptr) fp->children_ids.push_back(child_id);
        if (mp != nullptr) mp->children_ids.push_back(child_id);

        append_life_event(ctx, father_id,
                          year_prefix(turn) + "喜得贵子 " + child.name + "。");
        append_life_event(ctx, mother_id,
                          year_prefix(turn) + "喜得贵子 " + child.name + "。");
        append_life_event(ctx, child_id,
                          year_prefix(turn) + "出生于 " + k.name + "，父亲 " +
                          father_name + "，母亲 " + mother_name + "。");
        ScriptHooks::trigger_hook("hook_person_birth", ctx,
                                  ctx.find_person(child_id), &k);
    }

    refresh_notable_people(ctx, k);
}

void purge_rebel_family(GameContext& ctx, Kingdom& mother, int rebel_person_id, int turn) {
    Person* rebel = ctx.find_person(rebel_person_id);
    if (rebel == nullptr) return;

    std::vector<int> relatives;
    if (rebel->father_id >= 0) relatives.push_back(rebel->father_id);
    if (rebel->mother_id >= 0) relatives.push_back(rebel->mother_id);
    for (int child_id : rebel->children_ids) relatives.push_back(child_id);

    int killed = 0;
    for (int relative_id : relatives) {
        Person* relative = ctx.find_person(relative_id);
        if (relative == nullptr || !relative->is_alive) continue;
        if (relative->kingdom_id != mother.id) continue;
        if (relative_id == mother.ruler.person_id) continue;
        mark_person_dead(ctx, relative_id, turn,
                         NarrativeTranslator::get_narrative(
                             "rebellion.execution", {{"name", rebel->name}}));
        ++killed;
    }

    if (killed > 0) {
        push_life_event(*rebel,
            year_prefix(turn) + NarrativeTranslator::get_narrative(
                "rebellion.family_massacre"));
        add_trauma(ctx, rebel_person_id, "家破人亡", 45, turn,
                   "起兵时留在故国的亲人被处决");
        add_trauma(ctx, rebel_person_id, "被国王背叛", 30, turn,
                   mother.name + " 处决了留在国内的亲人");
    }
    rebel->kingdom_relations[mother.id] = -100.0;
    refresh_notable_people(ctx, mother);
}

void retire_ruler_person(GameContext& ctx, Kingdom& k, int turn, const std::string& reason) {
    mark_person_dead(ctx, k.ruler.person_id, turn, reason);
    k.ruler.person_id = -1;
    refresh_notable_people(ctx, k);
}

void retire_kingdom_persons(GameContext& ctx, Kingdom& k, int turn, const std::string& reason) {
    for (size_t i = 0; i < ctx.persons.size(); ++i) {
        if (ctx.persons[i].kingdom_id != k.id) continue;
        mark_person_dead(ctx, ctx.persons[i].id, turn, reason);
    }
    k.ruler.person_id = -1;
    refresh_notable_people(ctx, k);
}

}  // namespace PersonSystem
