#include "NetworkSystem.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Common.h"
#include "contracts/BalanceTable.h"
#include "Constants.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "KingdomFactory.h"
#include "SystemCalc.h"
#include "NarrativeSystem.h"
#include "NameGenerator.h"
#include "PersonDecisionSystem.h"
#include "PersonSystem.h"
#include "WorldData.h"

namespace NetworkSystem {
namespace {

double inertia_of(const Person& person) {
    return person.inertia > 0.0 ? person.inertia : 1.0;
}

double satisfaction_value(const Person& person, NeedType need) {
    auto it = person.satisfaction.find(need);
    return it == person.satisfaction.end() ? 50.0 : it->second;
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

int choose_leader(const GameContext& ctx, const std::vector<int>& members) {
    int leader = -1;
    double best_martial = -1.0;
    for (int id : members) {
        const Person* person = ctx.find_person(id);
        if (person == nullptr || !person->is_alive) continue;
        if (person->martial > best_martial ||
            (person->martial == best_martial && (leader < 0 || id < leader))) {
            best_martial = person->martial;
            leader = id;
        }
    }
    return leader;
}

std::string joined_names(const GameContext& ctx, const std::vector<int>& members,
                         size_t limit) {
    std::string result;
    size_t count = 0;
    for (int id : members) {
        const Person* person = ctx.find_person(id);
        if (person == nullptr || !person->is_alive) continue;
        if (count > 0) result += "、";
        result += person->name;
        if (++count >= limit) break;
    }
    return result;
}

void apply_resonance_rebellion(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                               int mother_index, const WorldData& world,
                               const std::vector<int>& members, int turn) {
    if (kingdoms.size() >= static_cast<size_t>(MAX_KINGDOM_COUNT)) return;
    Kingdom& mother = kingdoms[mother_index];
    if (!mother.alive || mother.territory.settlements.empty()) return;

    // FR-5A2a: a rebellion must secede with a non-capital city. Taking the
    // mother's last capital would extinguish it, which is not what a
    // secession is. This mirrors handle_rebellion()'s non-capital guard.
    if (mother.territory.settlements.size() <= 1) {
        PersonSystem::push_local_issue(
            mother.territory.settlements.front(),
            "【共振流产】无可用非首都城市");
        return;
    }

    std::map<int, int> city_votes;
    for (int id : members) {
        const Person* person = ctx.find_person(id);
        if (person != nullptr && person->is_alive) city_votes[person->settlement_id]++;
    }

    int city_idx = -1;
    int city_id = -1;
    int best_votes = -1;
    for (size_t i = 0; i < mother.territory.settlements.size(); ++i) {
        const Settlement& settlement = mother.territory.settlements[i];
        if (settlement.is_capital) continue;
        auto it = city_votes.find(settlement.id);
        const int votes = it == city_votes.end() ? 0 : it->second;
        if (votes > best_votes ||
            (votes == best_votes && (city_id < 0 || settlement.id < city_id))) {
            best_votes = votes;
            city_idx = static_cast<int>(i);
            city_id = settlement.id;
        }
    }
    if (city_idx < 0) {
        Settlement* seat = &mother.territory.settlements.front();
        for (Settlement& settlement : mother.territory.settlements) {
            if (settlement.is_capital) {
                seat = &settlement;
                break;
            }
        }
        PersonSystem::push_local_issue(*seat, "【共振流产】无可用非首都城市");
        return;
    }

    const Settlement& city = mother.territory.settlements[city_idx];
    const Position city_pos = city.pos;
    std::string city_name = city.name;
    const int city_pop = city.population;
    const int old_kingdom_id = mother.id;

    const int leader = choose_leader(ctx, members);
    if (leader < 0) return;
    const std::string cause = resonance_cause(ctx, mother, members);

    const int new_id = create_kingdom(ctx, kingdoms, world,
                                      city_pos.x, city_pos.y, turn);
    if (new_id < 0 || new_id >= static_cast<int>(kingdoms.size())) return;
    ctx.resize_matrices(kingdoms.size());

    Kingdom& mother_after = kingdoms[mother_index];
    Kingdom& rebel = kingdoms[new_id];
    if (rebel.territory.settlements.empty()) return;
    if (!PersonSystem::promote_rebel(ctx, mother_after, rebel, leader, turn)) return;
    if (!rebel.territory.settlements.empty()) {
        Settlement& rebel_city = rebel.territory.settlements.front();
        rebel_city.name = generate_npc_settlement_name(
            ctx, rebel, world, rebel_city.pos.x, rebel_city.pos.y, false);
        city_name = rebel_city.name;
    }

    for (int id : members) {
        Person* person = ctx.find_person(id);
        if (person == nullptr || !person->is_alive) continue;
        for (auto it = mother_after.military.commanders.begin();
             it != mother_after.military.commanders.end();) {
            if (it->person_id == id) it = mother_after.military.commanders.erase(it);
            else ++it;
        }
        person->kingdom_id = new_id;
        person->settlement_id = rebel.territory.settlements.empty()
            ? -1 : rebel.territory.settlements.front().id;
        person->last_idle_turn = turn;
    }
    if (mother_after.active_cmd_index >= static_cast<int>(mother_after.military.commanders.size())) {
        mother_after.active_cmd_index = 0;
    }

    PersonSystem::purge_rebel_family(ctx, mother_after, leader, turn);

    const int transferred_pop = std::max(Balance::MIN_SETTLEMENT_POP, city_pop * 80 / 100);
    rebel.territory.settlements.front().population = transferred_pop;
    rebel.territory.settlements.front().init_age_groups(transferred_pop, ctx);
    rebel.politics.stability = 50.0;

    int center_idx = linear_index(city_pos.x, city_pos.y, WORLD_WIDTH);
    mother_after.territory.tiles.erase(center_idx);
    for (size_t i = 0; i < mother_after.territory.settlements.size(); ++i) {
        if (mother_after.territory.settlements[i].id == city_id) {
            mother_after.territory.settlements.erase(
                mother_after.territory.settlements.begin() + static_cast<int>(i));
            break;
        }
    }

    mother_after.military.infantry = std::max(0.0, mother_after.military.infantry - 10.0);
    mother_after.politics.stability = std::min(MAX_STABILITY,
                                                mother_after.politics.stability + 15.0);
    mother_after.politics.cohesion = std::max(
        kBalanceDefinitions.at(BalanceKey::COHESION_MIN),
        mother_after.politics.cohesion -
            kBalanceDefinitions.at(BalanceKey::COHESION_REBELLION_PENALTY));

    std::string narrative = NarrativeTranslator::get_narrative(
        "rebellion.resonance",
        {{"city_name", city_name},
         {"names", joined_names(ctx, members, 3)},
         {"count", std::to_string(members.size())},
         {"cause", cause}});
    const Person* leader_person = ctx.find_person(leader);
    if (leader_person != nullptr) {
        const std::string memory_clause =
            PersonSystem::memory_narrative(ctx, *leader_person, "rebellion");
        if (!memory_clause.empty()) narrative += " " + memory_clause;
    }

    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                      old_kingdom_id, narrative, false, city_pos.x, city_pos.y);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << narrative << std::endl;

    for (int id : members) {
        PersonSystem::append_life_event(ctx, id, narrative);
    }
    PersonSystem::refresh_notable_people(ctx, mother_after);
    PersonSystem::refresh_notable_people(ctx, rebel);
}

}  // namespace

std::int64_t distance_key(int a, int b) {
    if (a > b) std::swap(a, b);
    return (static_cast<std::int64_t>(a) << 32) |
           static_cast<std::int64_t>(static_cast<std::uint32_t>(b));
}

double physical_distance(const Person& a, const Person& b) {
    if (a.kingdom_id != b.kingdom_id) {
        return std::numeric_limits<double>::infinity();
    }
    if (a.settlement_id >= 0 && a.settlement_id == b.settlement_id) return 1.0;
    return 5.0;
}

double social_distance(const Person& a, const Person& b) {
    return std::abs(satisfaction_value(a, NeedType::WEALTH) -
                    satisfaction_value(b, NeedType::WEALTH)) * 0.1;
}

double cultural_distance(const Person& a, const Person& b) {
    return std::abs(static_cast<int>(a.religion_type) -
                    static_cast<int>(b.religion_type)) * 3.0;
}

int shared_memory_count(const Person& a, const Person& b) {
    if (a.memory_event_ids.empty() || b.memory_event_ids.empty()) return 0;
    int count = 0;
    for (int event_id : a.memory_event_ids) {
        if (std::find(b.memory_event_ids.begin(), b.memory_event_ids.end(), event_id) !=
            b.memory_event_ids.end()) {
            ++count;
        }
    }
    return count;
}

double memory_adjusted_distance(double base, const Person& a, const Person& b) {
    if (!std::isfinite(base)) return base;
    const int shared = shared_memory_count(a, b);
    if (shared <= 0) return base;
    return std::max(0.5, base - Balance::MEMORY_NETWORK_BONUS * shared);
}

double total_distance(const GameContext& ctx, int a, int b) {
    if (a < 0 || b < 0 || a == b) return 0.0;
    auto it = ctx.network_distance.find(distance_key(a, b));
    if (it != ctx.network_distance.end()) return it->second;
    const Person* pa = ctx.find_person(a);
    const Person* pb = ctx.find_person(b);
    if (pa == nullptr || pb == nullptr) return std::numeric_limits<double>::infinity();
    const double base = physical_distance(*pa, *pb) + social_distance(*pa, *pb) +
                        cultural_distance(*pa, *pb);
    return memory_adjusted_distance(base, *pa, *pb);
}

void update_distances(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn) {
    (void)turn;
    ctx.network_distance.clear();
    std::vector<int> ids;
    for (const Person& person : ctx.persons) {
        if (person.is_alive) ids.push_back(person.id);
    }
    std::sort(ids.begin(), ids.end());
    for (size_t i = 0; i < ids.size(); ++i) {
        const Person* a = ctx.find_person(ids[i]);
        if (a == nullptr) continue;
        for (size_t j = i + 1; j < ids.size(); ++j) {
            const Person* b = ctx.find_person(ids[j]);
            if (b == nullptr) continue;
            const double base = physical_distance(*a, *b) +
                                social_distance(*a, *b) +
                                cultural_distance(*a, *b);
            ctx.network_distance[distance_key(ids[i], ids[j])] =
                memory_adjusted_distance(base, *a, *b);
        }
    }
    (void)kingdoms;
}

void apply_pressure_resonance(GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                              int turn) {
    (void)turn;
    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        std::vector<int> dangerous;
        for (const Person& person : ctx.persons) {
            if (!person.is_alive || person.kingdom_id != kingdom.id) continue;
            if (person.pressure > inertia_of(person)) dangerous.push_back(person.id);
        }
        std::sort(dangerous.begin(), dangerous.end());
        if (dangerous.size() < 2) continue;

        std::vector<double> base_pressure;
        base_pressure.reserve(dangerous.size());
        for (int id : dangerous) {
            const Person* person = ctx.find_person(id);
            base_pressure.push_back(person == nullptr ? 0.0 : person->pressure);
        }

        std::vector<double> delta(dangerous.size(), 0.0);
        for (size_t i = 0; i < dangerous.size(); ++i) {
            for (size_t j = i + 1; j < dangerous.size(); ++j) {
                if (total_distance(ctx, dangerous[i], dangerous[j]) >=
                    Balance::NETWORK_RESONANCE_DISTANCE) {
                    continue;
                }
                delta[i] += base_pressure[j] * Balance::NETWORK_RESONANCE_TRANSFER;
                delta[j] += base_pressure[i] * Balance::NETWORK_RESONANCE_TRANSFER;
            }
        }

        for (size_t i = 0; i < dangerous.size(); ++i) {
            Person* person = ctx.find_person(dangerous[i]);
            if (person == nullptr || !person->is_alive) continue;
            person->pressure += delta[i];
            person->dangerous_rebel =
                person->pressure >= PersonDecision::kThetaMeta * inertia_of(*person);
        }
    }
}

bool find_resonance_group(const GameContext& ctx, const Kingdom& kingdom,
                          std::vector<int>& members) {
    members.clear();
    std::vector<int> ids;
    for (const Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != kingdom.id) continue;
        if (person.pressure > inertia_of(person)) ids.push_back(person.id);
    }
    std::sort(ids.begin(), ids.end());
    if (ids.size() < 2) return false;

    std::vector<int> parent(ids.size());
    for (size_t i = 0; i < ids.size(); ++i) parent[i] = static_cast<int>(i);

    for (size_t i = 0; i < ids.size(); ++i) {
        for (size_t j = i + 1; j < ids.size(); ++j) {
            if (total_distance(ctx, ids[i], ids[j]) <
                Balance::NETWORK_RESONANCE_DISTANCE) {
                unite(parent, static_cast<int>(i), static_cast<int>(j));
            }
        }
    }

    std::map<int, std::vector<int>> groups;
    for (size_t i = 0; i < ids.size(); ++i) {
        groups[find_root(parent, static_cast<int>(i))].push_back(ids[i]);
    }

    bool found = false;
    size_t best_count = 0;
    double best_average = -1.0;
    for (auto& group : groups) {
        if (group.second.size() < 2) continue;
        double total_pressure = 0.0;
        for (int id : group.second) {
            const Person* person = ctx.find_person(id);
            if (person != nullptr) total_pressure += person->pressure;
        }
        const double average = total_pressure / group.second.size();
        const bool qualifies =
            group.second.size() >= static_cast<size_t>(Balance::NETWORK_RESONANCE_MIN_MEMBERS) ||
            average >= Balance::NETWORK_RESONANCE_PRESSURE_THRESHOLD;
        if (!qualifies) continue;
        if (!found || group.second.size() > best_count ||
            (group.second.size() == best_count && average > best_average)) {
            found = true;
            best_count = group.second.size();
            best_average = average;
            members = group.second;
        }
    }
    if (!found) members.clear();
    return found;
}

void process_resonance(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                       const WorldData& world, int turn) {
    update_distances(ctx, kingdoms, turn);
    apply_pressure_resonance(ctx, kingdoms, turn);
    for (size_t i = 0; i < kingdoms.size(); ++i) {
        if (!kingdoms[i].alive || kingdoms[i].territory.settlements.empty()) continue;
        std::vector<int> members;
        if (!find_resonance_group(ctx, kingdoms[i], members)) continue;
        apply_resonance_rebellion(ctx, kingdoms, static_cast<int>(i), world, members, turn);
        break;
    }
}

std::string resonance_cause(const GameContext& ctx, const Kingdom& kingdom,
                            const std::vector<int>& members) {
    double wealth = 0.0;
    double security = 0.0;
    double power = 0.0;
    int count = 0;
    for (int id : members) {
        const Person* person = ctx.find_person(id);
        if (person == nullptr || !person->is_alive) continue;
        wealth += satisfaction_value(*person, NeedType::WEALTH);
        security += satisfaction_value(*person, NeedType::SECURITY);
        power += satisfaction_value(*person, NeedType::POWER);
        ++count;
    }
    if (count == 0) return "长期积压的怨愤";
    wealth /= count;
    security /= count;
    power /= count;

    if (kingdom.politics.tax_rate > 0.3) return "苛捐杂税与贫困";
    if (kingdom.population.food <= 0.0 || wealth < 30.0) return "饥饿与贫困";
    if (SystemCalc::kingdom_at_war(ctx, kingdom) || security < 35.0) {
        return "战乱与恐惧";
    }
    if (power < 35.0) return "权力被剥夺";
    return "长期积压的怨愤";
}

}  // namespace NetworkSystem
