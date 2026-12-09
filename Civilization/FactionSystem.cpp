#include "FactionSystem.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ArtifactSystem.h"
#include "Common.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
#include "PersonDecisionSystem.h"
#include "PersonSystem.h"

namespace FactionSystem {
namespace {

constexpr int kContactKeyBase = 100000;
constexpr double kFactionDistance = 0.2;

double clamp01(double value) {
    return std::max(0.0, std::min(1.0, value));
}

double clamp100(double value) {
    return std::max(0.0, std::min(100.0, value));
}

Policy preferred_policy(const Person& person) {
    const double wealth_pref = PersonDecision::preference_value(person, NeedType::WEALTH);
    const double war_weight = person.martial > 60.0
        ? 1.0 + (person.martial - 60.0) / 40.0 : 0.0;
    const double merchant_weight = wealth_pref > 1.5 ? wealth_pref * 1.25 : 0.0;
    const double enlightened_weight = person.education > 0.6
        ? 1.0 + (person.education - 0.6) * 2.0 : 0.0;

    if (war_weight > 0.0 && war_weight >= merchant_weight &&
        war_weight >= enlightened_weight) return Policy::WAR_LORD;
    if (merchant_weight > 0.0 && merchant_weight >= enlightened_weight)
        return Policy::MERCHANT;
    if (enlightened_weight > 0.0) return Policy::ENLIGHTENED;
    return Policy::MERCHANT;
}

double inertia_of(const Person& person) {
    return person.inertia > 0.0 ? person.inertia : 1.0;
}

int find_root(std::vector<int>& parent, int value) {
    if (parent[value] == value) return value;
    parent[value] = find_root(parent, parent[value]);
    return parent[value];
}

void unite(std::vector<int>& parent, int a, int b) {
    a = find_root(parent, a);
    b = find_root(parent, b);
    if (a == b) return;
    if (a < b) parent[b] = a;
    else parent[a] = b;
}

void emit_faction_event(GameContext& ctx, const Kingdom& k, int turn,
                        const std::string& text, const std::vector<int>& members) {
    EventRecord event(turn, format_time(turn), EventType::POLITICAL, k.id, text, false);
    ctx.globalEventLog.push_back(event);
    for (int id : members) PersonSystem::append_life_event(ctx, id, text);
    std::cout << "[" << turn << "] " << text << std::endl;
}

void apply_faction_coup(GameContext& ctx, Kingdom& k, int leader_id,
                        const std::vector<int>& members, const std::string& type,
                        int faction_policy, int turn) {
    Person* leader = ctx.find_person(leader_id);
    if (leader == nullptr || !leader->is_alive) return;
    const std::string leader_name = leader->name;
    const int old_king_id = k.ruler.person_id;
    const std::string old_king_name = k.ruler.name;

    if (!k.ruler.history.empty()) k.ruler.history.back().reign_end_turn = turn;
    PersonSystem::retire_ruler_person(ctx, k, turn, old_king_name + " 被派系政变推翻。");

    leader = ctx.find_person(leader_id);
    if (leader == nullptr || !leader->is_alive) return;
    k.ruler.name = leader->name;
    k.ruler.age = leader->age;
    k.ruler.person_id = leader->id;
    k.ruler.history.push_back(KingRecord(leader->name, turn));
    k.ruler.recent_names.push_back(leader->name);
    if (k.ruler.recent_names.size() > Balance::KING_NAME_HISTORY_SIZE) {
        k.ruler.recent_names.erase(k.ruler.recent_names.begin());
    }
    k.personality.aggression = PersonSystem::derive_aggression(*leader);
    k.personality.greed = clamp01(
        PersonDecision::preference_value(*leader, NeedType::WEALTH) / 2.0);
    k.personality.caution = PersonSystem::derive_caution(*leader);
    k.personality.industriousness = 0.5;
    k.personality.diplomacy = clamp01(
        PersonDecision::preference_value(*leader, NeedType::SECURITY) / 2.0);
    PersonSystem::sync_kingdom_persons(ctx, k, turn);
    ArtifactSystem::on_usurpation(ctx, old_king_id, leader_id,
                                  old_king_name, leader_name, turn);

    const std::string coup_text = NarrativeTranslator::get_narrative(
        "faction.coup", {{"name1", leader_name}, {"faction_type", type}});
    emit_faction_event(ctx, k, turn, coup_text, members);

    for (int id : members) {
        if (id == leader_id) continue;
        Person* ally = ctx.find_person(id);
        if (ally == nullptr || !ally->is_alive) continue;
        ally->satisfaction[NeedType::POWER] =
            clamp100(ally->satisfaction[NeedType::POWER] + 8.0);
        ally->satisfaction[NeedType::WEALTH] =
            clamp100(ally->satisfaction[NeedType::WEALTH] + 5.0);
        const std::string reward_text = NarrativeTranslator::get_narrative(
            "faction.reward", {{"faction_type", type}, {"name", ally->name}});
        PersonSystem::append_life_event(ctx, id, reward_text);
        EventRecord reward_event(turn, format_time(turn), EventType::POLITICAL,
                                 k.id, reward_text, false);
        ctx.globalEventLog.push_back(reward_event);
        std::cout << "[" << turn << "] " << reward_text << std::endl;
    }

    std::vector<int> opponents;
    std::string opponent_name;
    for (const Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != k.id) continue;
        if (person.faction_id < 0 || person.faction_policy == faction_policy) continue;
        opponents.push_back(person.id);
        if (opponent_name.empty()) opponent_name = person.name;
    }
    for (int id : opponents) {
        Person* opponent = ctx.find_person(id);
        if (opponent == nullptr || !opponent->is_alive) continue;
        opponent->pressure += 3.0;
        opponent->satisfaction[NeedType::SECURITY] =
            clamp100(opponent->satisfaction[NeedType::SECURITY] - 3.0);
        const std::string purge_text = NarrativeTranslator::get_narrative(
            "faction.purge", {{"faction_type", type}, {"name", opponent->name}});
        PersonSystem::append_life_event(ctx, id, purge_text);
        EventRecord purge_event(turn, format_time(turn), EventType::POLITICAL,
                                k.id, purge_text, false);
        ctx.globalEventLog.push_back(purge_event);
        std::cout << "[" << turn << "] " << purge_text << std::endl;
    }

    if (!opponents.empty()) {
        const std::string fire_text = NarrativeTranslator::get_narrative(
            "faction.fire",
            {{"name1", leader_name}, {"name2", opponent_name}, {"faction_type", type}});
        EventRecord event(turn, format_time(turn), EventType::POLITICAL, k.id, fire_text, false);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << fire_text << std::endl;
    }
    k.politics.stability = std::max(20.0, k.politics.stability - 8.0);
}

}  // namespace

int contact_key(int a, int b) {
    if (a > b) std::swap(a, b);
    return a * kContactKeyBase + b;
}

double contact_frequency(const GameContext& ctx, int a, int b) {
    if (a < 0 || b < 0 || a == b) return 0.0;
    auto it = ctx.contact_freq.find(contact_key(a, b));
    return it == ctx.contact_freq.end() ? 0.0 : it->second;
}

double social_distance(const GameContext& ctx, int a, int b) {
    return 1.0 / (contact_frequency(ctx, a, b) + 0.1);
}

void update_contacts(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn) {
    (void)turn;
    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        std::vector<int> ids;
        for (const Person& person : ctx.persons) {
            if (person.is_alive && person.kingdom_id == kingdom.id) ids.push_back(person.id);
        }
        std::sort(ids.begin(), ids.end());
        for (size_t i = 0; i < ids.size(); ++i) {
            for (size_t j = i + 1; j < ids.size(); ++j) {
                ctx.contact_freq[contact_key(ids[i], ids[j])] += 1.0;
            }
        }
    }
}

void rebuild_factions(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn) {
    std::unordered_map<int, int> old_faction;
    for (Person& person : ctx.persons) {
        old_faction[person.id] = person.faction_id;
        person.faction_id = -1;
        person.faction_type.clear();
        person.faction_policy = -1;
    }

    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        std::vector<int> ids;
        for (const Person& person : ctx.persons) {
            if (person.is_alive && person.kingdom_id == kingdom.id) ids.push_back(person.id);
        }
        std::sort(ids.begin(), ids.end());
        if (ids.size() < 2) continue;

        std::vector<int> parent(ids.size());
        for (size_t i = 0; i < ids.size(); ++i) parent[i] = static_cast<int>(i);

        std::vector<Policy> issues(ids.size(), Policy::MERCHANT);
        std::vector<bool> active(ids.size(), false);
        for (size_t i = 0; i < ids.size(); ++i) {
            const Person* person = ctx.find_person(ids[i]);
            if (person == nullptr || !person->is_alive) continue;
            issues[i] = preferred_policy(*person);
            active[i] = person->pressure > inertia_of(*person);
        }

        for (size_t i = 0; i < ids.size(); ++i) {
            if (!active[i]) continue;
            for (size_t j = i + 1; j < ids.size(); ++j) {
                if (!active[j] || issues[i] != issues[j]) continue;
                if (social_distance(ctx, ids[i], ids[j]) >= kFactionDistance) continue;
                unite(parent, static_cast<int>(i), static_cast<int>(j));
            }
        }

        std::map<int, std::vector<int>> groups;
        for (size_t i = 0; i < ids.size(); ++i) {
            if (!active[i]) continue;
            groups[find_root(parent, static_cast<int>(i))].push_back(ids[i]);
        }

        int component_index = 0;
        for (auto& group : groups) {
            std::vector<int>& members = group.second;
            if (members.size() < 2) continue;
            std::sort(members.begin(), members.end());
            const int faction_id = kingdom.id * 1000 + component_index++;
            const auto member_it = std::find(ids.begin(), ids.end(), members[0]);
            const Policy policy = member_it == ids.end()
                ? Policy::MERCHANT : issues[static_cast<size_t>(member_it - ids.begin())];
            const std::string type = faction_type_for_policy(policy);
            for (int id : members) {
                Person* person = ctx.find_person(id);
                if (person == nullptr) continue;
                person->faction_id = faction_id;
                person->faction_type = type;
                person->faction_policy = static_cast<int>(policy);
            }
            bool is_new = false;
            for (int id : members) {
                auto old_it = old_faction.find(id);
                if (old_it == old_faction.end() || old_it->second != faction_id) {
                    is_new = true;
                    break;
                }
            }
            if (is_new) {
                const Person* first = ctx.find_person(members[0]);
                const Person* second = ctx.find_person(members.size() > 1 ? members[1] : members[0]);
                const std::string formed = NarrativeTranslator::get_narrative(
                    "faction.formed",
                    {{"name1", first == nullptr ? std::string("无名之辈") : first->name},
                     {"name2", second == nullptr ? std::string("无名之辈") : second->name},
                     {"faction_type", type}});
                emit_faction_event(ctx, kingdom, turn, formed, members);
            }
        }
    }
}

void update_social_network(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn) {
    update_contacts(ctx, kingdoms, turn);
    rebuild_factions(ctx, kingdoms, turn);
}

bool dominant_faction(const GameContext& ctx, const Kingdom& k, int& faction_id,
                      int& policy, std::vector<int>& members, std::string& type) {
    std::map<int, std::vector<int>> groups;
    for (const Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != k.id || person.faction_id < 0) continue;
        groups[person.faction_id].push_back(person.id);
    }
    if (groups.empty()) return false;

    int best_id = -1;
    double best_martial = -1.0;
    size_t best_count = 0;
    for (const auto& group : groups) {
        double martial = 0.0;
        for (int id : group.second) {
            const Person* person = ctx.find_person(id);
            if (person != nullptr) martial += person->martial;
        }
        if (group.second.size() > best_count ||
            (group.second.size() == best_count && martial > best_martial) ||
            (group.second.size() == best_count && std::abs(martial - best_martial) < 1e-9 &&
             (best_id < 0 || group.first < best_id))) {
            best_id = group.first;
            best_martial = martial;
            best_count = group.second.size();
            members = group.second;
        }
    }
    if (best_id < 0 || members.empty()) return false;
    const Person* first = ctx.find_person(members[0]);
    if (first == nullptr || first->faction_policy < 0) return false;
    faction_id = best_id;
    policy = first->faction_policy;
    type = first->faction_type;
    return true;
}

void process_faction_actions(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (turn <= 30) return;
    for (Kingdom& k : kingdoms) {
        if (!k.alive) continue;
        auto cooldown = ctx.last_faction_coup_turn.find(k.id);
        if (cooldown != ctx.last_faction_coup_turn.end() && turn - cooldown->second < 40) continue;

        std::map<int, std::vector<int>> groups;
        for (const Person& person : ctx.persons) {
            if (!person.is_alive || person.kingdom_id != k.id || person.faction_id < 0) continue;
            groups[person.faction_id].push_back(person.id);
        }

        int best_leader = -1;
        int best_policy = -1;
        double best_score = -1.0;
        std::vector<int> best_members;
        std::string best_type;
        for (const auto& group : groups) {
            if (group.second.size() < 2) continue;
            int leader = -1;
            double leader_martial = -1.0;
            double pressure_sum = 0.0;
            double inertia_sum = 0.0;
            int count = 0;
            for (int id : group.second) {
                const Person* person = ctx.find_person(id);
                if (person == nullptr || !person->is_alive) continue;
                ++count;
                pressure_sum += person->pressure;
                inertia_sum += inertia_of(*person);
                if (id == k.ruler.person_id) continue;
                if (person->martial > leader_martial ||
                    (person->martial == leader_martial && (leader < 0 || id < leader))) {
                    leader_martial = person->martial;
                    leader = id;
                }
            }
            if (leader < 0 || count < 2) continue;
            const double avg_pressure = pressure_sum / count;
            const double avg_inertia = inertia_sum / count;
            if (avg_pressure <= avg_inertia) continue;
            const Person* first = ctx.find_person(group.second[0]);
            if (first == nullptr || first->faction_policy < 0) continue;
            auto policy_it = ctx.kingdom_policies.find(k.id);
            const int current_policy = policy_it == ctx.kingdom_policies.end()
                ? static_cast<int>(Policy::MERCHANT) : static_cast<int>(policy_it->second);
            if (first->faction_policy == current_policy) continue;
            const double score = avg_pressure - avg_inertia;
            if (score > best_score) {
                best_score = score;
                best_leader = leader;
                best_policy = first->faction_policy;
                best_members = group.second;
                best_type = first->faction_type;
            }
        }
        if (best_leader < 0) continue;
        ctx.last_faction_coup_turn[k.id] = turn;
        apply_faction_coup(ctx, k, best_leader, best_members, best_type, best_policy, turn);
        break;
    }
}

std::string faction_type_for_policy(Policy policy) {
    switch (policy) {
        case Policy::WAR_LORD: return "主战党";
        case Policy::MERCHANT: return "商人党";
        case Policy::ENLIGHTENED: return "启蒙党";
    }
    return "朝堂派系";
}

}  // namespace FactionSystem
