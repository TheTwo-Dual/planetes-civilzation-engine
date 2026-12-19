#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <array>
#include <random>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cfloat>
#include <climits>
#include <limits>
#include <queue>
#include <unordered_set>
#include <unordered_map>
#include <memory>
#include <functional>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <map>

#include "Constants.h"
#include "contracts/BalanceTable.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "MemoryUtils.h"
#include "PoliticsSystem.h"
#include "CultureWeight.h"
#include "ReligionSystem.h"
#include "PersonSystem.h"
#include "ScriptHooks.h"
#include "PersonDecisionSystem.h"
#include "NetworkSystem.h"
#include "NarrativeSystem.h"
#include "NameGenerator.h"
#include "ArtifactSystem.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "RoadSystem.h"
#include "EventSystem.h"
#include "Common.h"
#include "KingdomFactory.h"
#include "DataRegistry.h"
#include "SystemCalc.h"
#include "contracts/ContractAdapters.h"

static std::uint64_t narrative_seed(int turn, int person_id, int event_type, int salt = 0) {
    return static_cast<std::uint64_t>(turn) * 31u +
           static_cast<std::uint64_t>(person_id + 1) * 17u +
           static_cast<std::uint64_t>(event_type) * 7u +
           static_cast<std::uint64_t>(salt);
}


namespace {

struct Claimant {
    int person_id = -1;
    double weight = 0.0;
    double distance = 0.0;
    double inertia = 0.0;
    bool child = false;
    bool ambitious = false;
    bool crown = false;
    int settlement_id = -1;
    Position seat;
};

struct ClaimantState {
    int person_id = -1;
    int kingdom_id = -1;
    int seat_settlement_id = -1;
    Position seat;
    bool crown = false;
};

int settlement_index_by_id(const Kingdom& k, int settlement_id) {
    for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
        if (k.territory.settlements[i].id == settlement_id) return static_cast<int>(i);
    }
    return -1;
}

int find_heresy_rebellion_settlement(const Kingdom& kingdom) {
    const double threshold = culture_weight_separatist_threshold(kingdom);
    int best_index = -1;
    double best_score = -1.0;
    for (size_t i = 0; i < kingdom.territory.settlements.size(); ++i) {
        const Settlement& settlement = kingdom.territory.settlements[i];
        if (settlement.is_capital) continue;
        const double weight = CultureWeightSystem::settlement_weight(settlement);
        if (weight < threshold) continue;
        const double heresy = CultureWeightSystem::heresy_rate(
            settlement, kingdom.politics.religion_type);
        if (heresy <= 0.5) continue;
        const double score = weight * heresy;
        if (score > best_score) {
            best_score = score;
            best_index = static_cast<int>(i);
        }
    }
    return best_index;
}

int choose_heresy_leader(GameContext& ctx, const Kingdom& kingdom,
                         const Settlement& settlement) {
    auto score_of = [](const Person& person) {
        double score = person.pressure;
        if (!person.is_commoner) score += 20.0;
        if (person.dangerous_rebel) score += 30.0;
        score += PersonDecision::preference_value(person, NeedType::POWER) * 5.0;
        return score;
    };

    int best_id = -1;
    double best_score = -1.0;
    for (const Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != kingdom.id ||
            person.settlement_id != settlement.id) continue;
        const double score = score_of(person);
        if (score > best_score) {
            best_score = score;
            best_id = person.id;
        }
    }
    if (best_id >= 0) return best_id;

    // 新城市可能还没有分配居民；从全国精英中挑选一个异端领袖。
    for (const Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != kingdom.id ||
            person.id == kingdom.ruler.person_id) continue;
        const double score = score_of(person);
        if (score > best_score) {
            best_score = score;
            best_id = person.id;
        }
    }
    return best_id;
}

int claimant_settlement_id(const Kingdom& k, const Person& p) {
    if (settlement_index_by_id(k, p.settlement_id) >= 0) return p.settlement_id;
    if (k.territory.settlements.empty()) return -1;
    for (const Settlement& s : k.territory.settlements) {
        if (s.is_capital) return s.id;
    }
    return k.territory.settlements.front().id;
}

std::vector<Claimant> collect_claimants(GameContext& ctx, const Kingdom& k,
                                        int old_king_id) {
    std::vector<Claimant> claimants;
    const Person* old_king = ctx.find_person(old_king_id);
    if (old_king == nullptr) return claimants;

    std::vector<int> crown_holders;
    for (const Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.type != "Crown" ||
            artifact.kingdom_id != k.id) continue;
        const Person* holder = ctx.find_person(artifact.current_owner_id);
        if (holder != nullptr && holder->is_alive) {
            crown_holders.push_back(holder->id);
        }
    }

    // 权臣/将领：按压力、权力缺口和武力选出最接近权力核心的候选人。
    std::vector<std::pair<double, int>> power_candidates;
    for (const Person& p : ctx.persons) {
        if (!p.is_alive || p.id == old_king_id || p.kingdom_id != k.id) continue;
        bool officer = p.martial >= 60.0 ||
                       PersonDecision::need_value(p.satisfaction, NeedType::POWER, 50.0) < 45.0;
        for (const Commander& c : k.military.commanders) {
            if (c.person_id == p.id) officer = true;
        }
        if (!officer) continue;
        const double score = p.pressure +
            (100.0 - PersonDecision::need_value(p.satisfaction, NeedType::POWER, 50.0)) * 0.04 +
            p.martial * 0.01;
        power_candidates.push_back(std::make_pair(score, p.id));
    }
    std::sort(power_candidates.begin(), power_candidates.end(),
              [](const std::pair<double, int>& a, const std::pair<double, int>& b) {
                  if (std::abs(a.first - b.first) > 1e-9) return a.first > b.first;
                  return a.second < b.second;
              });
    std::vector<int> top_power_ids;
    for (size_t i = 0; i < power_candidates.size() && i < 2; ++i) {
        top_power_ids.push_back(power_candidates[i].second);
    }

    for (const Person& p : ctx.persons) {
        if (!p.is_alive || p.id == old_king_id) continue;
        const bool crown =
            std::find(crown_holders.begin(), crown_holders.end(), p.id) != crown_holders.end();
        const bool inside = p.kingdom_id == k.id;
        if (!inside && !crown) continue;

        const bool child = inside &&
            (p.father_id == old_king_id || p.mother_id == old_king_id ||
             std::find(old_king->children_ids.begin(), old_king->children_ids.end(), p.id) !=
                 old_king->children_ids.end());
        const bool ambitious = inside &&
            std::find(top_power_ids.begin(), top_power_ids.end(), p.id) != top_power_ids.end();
        if (!child && !ambitious && !crown) continue;

        Claimant c;
        c.person_id = p.id;
        c.child = child;
        c.ambitious = ambitious;
        c.crown = crown;
        c.settlement_id = claimant_settlement_id(k, p);
        if (c.settlement_id >= 0) {
            const int idx = settlement_index_by_id(k, c.settlement_id);
            if (idx >= 0) c.seat = k.territory.settlements[idx].pos;
        }

        const auto rel_it = p.relations.find(old_king_id);
        const double relation = rel_it == p.relations.end() ? 0.0 : rel_it->second;
        c.weight = p.martial * 0.30 +
                   PersonDecision::need_value(p.satisfaction, NeedType::WEALTH, 50.0) * 0.15 +
                   std::max(0.0, relation) * 0.10 +
                   std::min(20.0, p.pressure * 0.20);
        if (child) c.weight += 25.0;
        if (crown) c.weight += 30.0;
        if (ambitious) c.weight += 15.0;

        double pressure = 0.0;
        PersonSystem::compute_pressure_inertia(
            p, k, pressure, c.inertia, k.war.timer > 0);
        c.distance = NetworkSystem::total_distance(ctx, old_king_id, p.id);
        claimants.push_back(c);
    }

    std::sort(claimants.begin(), claimants.end(),
              [](const Claimant& a, const Claimant& b) {
                  if (std::abs(a.weight - b.weight) > 1e-9) return a.weight > b.weight;
                  return a.person_id < b.person_id;
              });
    return claimants;
}

}  // namespace

void install_claimant_as_ruler(GameContext& ctx, Kingdom& k, int person_id, int turn) {
    Person* p = ctx.find_person(person_id);
    if (p == nullptr || !p->is_alive) return;

    if (!k.ruler.history.empty() && k.ruler.history.back().reign_end_turn < 0) {
        k.ruler.history.back().reign_end_turn = turn;
    }
    p->kingdom_id = k.id;
    p->last_idle_turn = turn;
    k.ruler.name = p->name;
    k.ruler.age = p->age;
    k.ruler.person_id = p->id;
    k.ruler.history.push_back(KingRecord(p->name, turn));
    k.ruler.recent_names.push_back(p->name);
    if (k.ruler.recent_names.size() > Balance::KING_NAME_HISTORY_SIZE) {
        k.ruler.recent_names.erase(k.ruler.recent_names.begin());
    }
    inherit_ruler_memories(k, turn);
    k.personality.aggression = PersonSystem::derive_aggression(*p);
    k.personality.greed = std::max(0.0, std::min(1.0,
        PersonDecision::preference_value(*p, NeedType::WEALTH) / 2.0));
    k.personality.caution = PersonSystem::derive_caution(*p);
    k.personality.industriousness = 0.5;
    k.personality.diplomacy = std::max(0.0, std::min(1.0,
        PersonDecision::preference_value(*p, NeedType::SECURITY) / 2.0));
    PersonSystem::sync_kingdom_persons(ctx, k, turn);
}

namespace {

void assign_crown_to(GameContext& ctx, int old_kingdom_id, int person_id,
                     int target_kingdom_id, int turn) {
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.is_destroyed || artifact.type != "Crown" ||
            artifact.kingdom_id != old_kingdom_id) continue;
        artifact.current_owner_id = person_id;
        artifact.kingdom_id = target_kingdom_id;
        const Person* holder = ctx.find_person(person_id);
        artifact.lore_events.push_back(
            "第 " + std::to_string(turn) + " 年，继承危机中，王冠落入 " +
            (holder == nullptr ? std::string("宣称者") : holder->name) + " 手中。");
        break;
    }
}


bool split_kingdom_by_claimants(GameContext& ctx, int mother_id,
                                std::vector<Kingdom>& kingdoms,
                                const WorldData& world, int turn,
                                int old_king_id, const std::string& old_king_name,
                                const std::vector<Claimant>& strong,
                                bool crown_lost) {
    if (strong.size() < 2) return false;
    const Position old_capital = kingdoms[mother_id].get_capital_position();
    std::unordered_set<int> old_crown_ids;
    for (const Artifact& artifact : ctx.artifacts) {
        if (!artifact.is_destroyed && artifact.type == "Crown" &&
            artifact.kingdom_id == mother_id) {
            old_crown_ids.insert(artifact.id);
        }
    }
    std::vector<ClaimantState> states;
    states.push_back(ClaimantState{strong[0].person_id, mother_id,
                                   strong[0].settlement_id, strong[0].seat,
                                   strong[0].crown});

    for (size_t i = 1; i < strong.size(); ++i) {
        if (static_cast<int>(kingdoms.size()) >= MAX_KINGDOM_COUNT) break;
        const Claimant& c = strong[i];
        if (c.seat.x < 0 || c.seat.y < 0) continue;
        const int new_id = create_kingdom(ctx, kingdoms, world,
                                          c.seat.x, c.seat.y, turn);
        if (new_id < 0) break;
        Kingdom& mother_now = kingdoms[mother_id];
        Kingdom& rebel = kingdoms[new_id];
        if (!PersonSystem::promote_rebel(ctx, mother_now, rebel, c.person_id, turn)) {
            continue;
        }
        states.push_back(ClaimantState{c.person_id, new_id, c.settlement_id,
                                       c.seat, c.crown});
    }

    if (states.size() < 2) return false;
    const std::vector<Settlement> old_settlements =
        kingdoms[mother_id].territory.settlements;
    const std::set<int> old_tiles = kingdoms[mother_id].territory.tiles;

    // 清除新政权自动生成的临时首都和周边地块，随后按宣称者势力范围重划。
    for (const ClaimantState& state : states) {
        Kingdom& target = kingdoms[state.kingdom_id];
        for (int idx : target.territory.tiles) {
            const int x = idx % WORLD_WIDTH;
            const int y = idx / WORLD_WIDTH;
            if (old_tiles.find(idx) == old_tiles.end()) {
                ctx.ownerMap[y][x] = -1;
                ctx.controlMap[y][x] = 0.0;
            }
        }
        target.territory.settlements.clear();
        target.territory.tiles.clear();
    }

    std::vector<std::vector<Settlement>> assigned(states.size());
    for (const Settlement& settlement : old_settlements) {
        size_t best = 0;
        double best_distance = std::numeric_limits<double>::infinity();
        for (size_t i = 0; i < states.size(); ++i) {
            if (settlement.id == states[i].seat_settlement_id) {
                best = i;
                best_distance = -1.0;
                break;
            }
            const double d = std::abs(settlement.pos.x - states[i].seat.x) +
                             std::abs(settlement.pos.y - states[i].seat.y);
            if (d < best_distance) {
                best_distance = d;
                best = i;
            }
        }
        assigned[best].push_back(settlement);
    }

    for (size_t i = 0; i < states.size(); ++i) {
        Kingdom& target = kingdoms[states[i].kingdom_id];
        for (Settlement settlement : assigned[i]) {
            settlement.is_capital = false;
            target.territory.settlements.push_back(settlement);
        }
        if (target.territory.settlements.empty()) continue;
        bool capital_set = false;
        for (Settlement& settlement : target.territory.settlements) {
            if (settlement.id == states[i].seat_settlement_id) {
                settlement.is_capital = true;
                capital_set = true;
                break;
            }
        }
        if (!capital_set) target.territory.settlements.front().is_capital = true;
        target.territory.max_territory_size = static_cast<int>(
            target.territory.settlements.size());
    }

    // 地块按最近宣称者席位划分，确保 ownerMap 与 territory.tiles 一致。
    for (int idx : old_tiles) {
        const int x = idx % WORLD_WIDTH;
        const int y = idx / WORLD_WIDTH;
        size_t best = 0;
        double best_distance = std::numeric_limits<double>::infinity();
        for (size_t i = 0; i < states.size(); ++i) {
            const double d = std::abs(x - states[i].seat.x) +
                             std::abs(y - states[i].seat.y);
            if (d < best_distance) {
                best_distance = d;
                best = i;
            }
        }
        Kingdom& target = kingdoms[states[best].kingdom_id];
        target.territory.tiles.insert(idx);
        ctx.ownerMap[y][x] = target.id;
        ctx.controlMap[y][x] = 0.6;
        ctx.cultureMap[y][x] = target.culture.values;
    }
    for (const ClaimantState& state : states) {
        Kingdom& target = kingdoms[state.kingdom_id];
        target.territory.max_territory_size = std::max(
            target.territory.max_territory_size,
            static_cast<int>(target.territory.tiles.size()));
    }

    // 人口随聚落归属迁移；指挥官也跟随其人物迁移。
    std::unordered_map<int, int> settlement_owner;
    for (const ClaimantState& state : states) {
        for (const Settlement& settlement : kingdoms[state.kingdom_id].territory.settlements) {
            settlement_owner[settlement.id] = state.kingdom_id;
        }
    }
    for (Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != mother_id) continue;
        auto it = settlement_owner.find(person.settlement_id);
        if (it != settlement_owner.end()) person.kingdom_id = it->second;
    }
    for (size_t i = 1; i < states.size(); ++i) {
        Kingdom& mother_now = kingdoms[mother_id];
        Kingdom& target = kingdoms[states[i].kingdom_id];
        std::vector<Commander> moved;
        for (auto it = mother_now.military.commanders.begin();
             it != mother_now.military.commanders.end();) {
            const Person* p = ctx.find_person(it->person_id);
            if (p != nullptr && p->kingdom_id == target.id) {
                moved.push_back(*it);
                it = mother_now.military.commanders.erase(it);
            } else {
                ++it;
            }
        }
        target.military.commanders.insert(target.military.commanders.end(),
                                          moved.begin(), moved.end());
        if (target.active_cmd_index >= static_cast<int>(target.military.commanders.size())) {
            target.active_cmd_index = 0;
        }
    }
    for (const ClaimantState& state : states) {
        PersonSystem::refresh_notable_people(ctx, kingdoms[state.kingdom_id]);
    }

    install_claimant_as_ruler(ctx, kingdoms[mother_id], states[0].person_id, turn);

    // create_kingdom 会给每个新政权铸造一顶临时王冠；继承危机中只有旧王冠有效。
    for (Artifact& artifact : ctx.artifacts) {
        if (artifact.type != "Crown" || old_crown_ids.count(artifact.id) != 0) continue;
        bool created_by_claimant_state = false;
        for (size_t i = 1; i < states.size(); ++i) {
            if (artifact.kingdom_id == states[i].kingdom_id) {
                created_by_claimant_state = true;
                break;
            }
        }
        if (created_by_claimant_state) {
            artifact.is_destroyed = true;
            artifact.current_owner_id = -1;
        }
    }

    size_t crown_target = 0;
    for (size_t i = 0; i < states.size(); ++i) {
        if (states[i].crown) {
            crown_target = i;
            break;
        }
    }
    const bool crown_exists = !old_crown_ids.empty();
    if (crown_exists && !crown_lost) {
        assign_crown_to(ctx, mother_id, states[crown_target].person_id,
                        states[crown_target].kingdom_id, turn);
    }

    for (size_t i = 0; i < states.size(); ++i) {
        Kingdom& target = kingdoms[states[i].kingdom_id];
        const bool has_crown = crown_exists && !crown_lost && i == crown_target;
        double legitimacy = has_crown ? 60.0 : -45.0;
        if (states[i].seat != old_capital) legitimacy = std::min(legitimacy, -20.0);
        target.politics.legitimacy = legitimacy;
        target.politics.stability = std::min(target.politics.stability, has_crown ? 35.0 : 20.0);
        target.politics.cohesion = 0.0;
    }
    kingdoms[mother_id].politics.stability = std::min(
        kingdoms[mother_id].politics.stability, 15.0);

    std::unordered_set<int> target_ids;
    for (const ClaimantState& state : states) target_ids.insert(state.kingdom_id);
    for (Person& person : ctx.persons) {
        if (!person.is_alive || target_ids.find(person.kingdom_id) == target_ids.end()) {
            continue;
        }
        person.pressure += 12.0;
        person.defeat_pressure += 10.0;
    }

    for (size_t i = 1; i < states.size(); ++i) {
        const int other = states[i].kingdom_id;
        ctx.warMatrix[mother_id][other] = 1;
        ctx.warMatrix[other][mother_id] = 1;
        ctx.warStateMatrix[mother_id][other].start_turn = turn;
        ctx.warStateMatrix[other][mother_id].start_turn = turn;
        ctx.warStateMatrix[mother_id][other].campaign_progress = 0.0;
        ctx.warStateMatrix[other][mother_id].campaign_progress = 0.0;
        ctx.diplomacyMatrix[mother_id][other] = -100.0;
        ctx.diplomacyMatrix[other][mother_id] = -100.0;
    }

    const Person* split_leader = ctx.find_person(states[1].person_id);
    const std::string split_person =
        split_leader == nullptr ? std::string("无名宣称者") : split_leader->name;
    std::string split_settlement = old_capital.x >= 0 ? "旧都" : "王都";
    const Kingdom& split_kingdom = kingdoms[states[1].kingdom_id];
    if (!split_kingdom.territory.settlements.empty()) {
        split_settlement = split_kingdom.territory.settlements.front().name;
    }
    std::ostringstream crisis;
    crisis << "[继承危机] ";
    crisis << NarrativeTranslator::get_narrative_random(
        "tpl.inheritance_split",
        narrative_seed(turn, states[1].person_id, static_cast<int>(EventType::POLITICAL), 9),
        {{"person", split_person},
         {"kingdom", kingdoms[mother_id].name},
         {"new_kingdom", split_kingdom.name},
         {"settlement", split_settlement},
         {"target", old_king_name},
         {"cause", "王位继承危机"},
         {"turn", std::to_string(turn)}});
    crisis << " 旧王 [" << old_king_id << "] " << old_king_name
           << " 死亡，检测到 " << strong.size() << " 名强力宣称者：";
    for (size_t i = 0; i < strong.size(); ++i) {
        const Person* p = ctx.find_person(strong[i].person_id);
        if (i) crisis << "、";
        crisis << "[" << (p == nullptr ? std::string("未知") : p->name) << "]";
    }
    crisis << "。因无法达成妥协，王国分裂为 " << states.size()
           << " 个政权，各宣称者宣布独立。";
    const std::string crisis_text = crisis.str();
    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                      mother_id, crisis_text, false);
    event.involved_kingdom_ids = {mother_id};
    for (size_t i = 1; i < states.size(); ++i) {
        event.involved_kingdom_ids.push_back(states[i].kingdom_id);
    }
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << crisis_text << std::endl;
    for (const ClaimantState& state : states) {
        PersonSystem::append_life_event(ctx, state.person_id, crisis_text);
    }
    return true;
}

}  // namespace

void update_government(GameContext& ctx, Kingdom& k, int turn) {
    bool has_feudal = false;
    bool has_absolutism = false;
    bool has_republican = false;
    bool has_democracy = false;
    for (TechID tid : k.tech.owned) {
        if (tid == TechID::FEUDALISM) has_feudal = true;
        else if (tid == TechID::ABSOLUTISM) has_absolutism = true;
        else if (tid == TechID::REPUBLICANISM) has_republican = true;
        else if (tid == TechID::DEMOCRACY) has_democracy = true;
    }
    GovernmentType next = GovernmentType::TRIBAL;
    if (has_feudal) next = GovernmentType::FEUDAL;
    if (has_absolutism) next = GovernmentType::ABSOLUTISM;
    if (has_republican) next = GovernmentType::REPUBLICAN;
    if (has_democracy) next = GovernmentType::DEMOCRACY;
    if (next == k.politics.gov_type) return;
    if (k.economy.treasury < 500.0) return;
    if (k.politics.stability >= 60.0) {
        k.economy.treasury -= 500.0;
        k.politics.gov_type = next;
        return;
    }
    std::uniform_real_distribution<double> prob(0.0, 1.0);
    if (prob(ctx.global_rng) >= 0.30) return;
    k.economy.treasury -= 500.0;
    k.politics.gov_type = next;
    k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 20.0);
    GameContext::InternalEvent ev;
    ev.type = InternalEventType::REVOLUTION;
    ev.kingdom_id = k.id;
    ev.target_id = -1;
    ev.value = 0.0;
    ev.turn = turn;
    ev.sub_type = 1;
    ctx.eventQueue.push(ev);
}

void update_religion(GameContext& ctx, Kingdom& k, int turn) {
    bool has_poly = false;
    bool has_mono = false;
    bool has_humanist = false;
    for (TechID tid : k.tech.owned) {
        if (tid == TechID::POLYTHEISM) has_poly = true;
        else if (tid == TechID::MONOTHEISM) has_mono = true;
        else if (tid == TechID::RENAISSANCE_HUMANISM) has_humanist = true;
    }
    ReligionType next = ReligionType::PAGAN;
    if (has_poly) next = ReligionType::POLYTHEIST;
    if (has_mono) next = ReligionType::MONOTHEIST;
    if (has_humanist) {
        if (k.politics.gov_type == GovernmentType::DEMOCRACY ||
            k.politics.gov_type == GovernmentType::REPUBLICAN) {
            next = ReligionType::HUMANIST;
        } else if (k.politics.gov_type == GovernmentType::ABSOLUTISM ||
                   k.politics.gov_type == GovernmentType::FEUDAL) {
            next = ReligionType::MONOTHEIST;
        }
    }
    if (static_cast<int>(next) < static_cast<int>(k.politics.religion_type)) {
        next = k.politics.religion_type;
    }
    bool has_local_religion = false;
    for (const Settlement& settlement : k.territory.settlements) {
        if (!settlement.local_religions.empty()) {
            has_local_religion = true;
            break;
        }
    }

    if (!has_local_religion) {
        k.politics.religion_type = next;
        if (next == ReligionType::HUMANIST) {
            k.politics.has_heresy = false;
            ReligionSystem::sync_kingdom_identity(ctx, k, turn);
            return;
        }
        if (k.politics.religion_type == ReligionType::MONOTHEIST && !k.politics.has_heresy) {
            std::uniform_real_distribution<double> prob(0.0, 1.0);
            if (prob(ctx.global_rng) < 0.05) {
                k.politics.has_heresy = true;
                k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 10.0);
                std::ostringstream oss;
                oss << k.name << " 内部爆发宗教异端运动，社会陷入动荡！";
                EventRecord event(turn, format_time(turn), EventType::RELIGIOUS, k.id, oss.str(), false);
                ctx.globalEventLog.push_back(event);
            }
        }
        ReligionSystem::sync_kingdom_identity(ctx, k, turn);
        return;
    }

    // OS2: 官方信仰不是直接赋值，而是由城市权重汇总。
    // 国家机器只能通过首都/重镇慢慢推动改宗，商业巨城可以长期保留旧信仰。
    if (next != k.politics.religion_type) {
        for (Settlement& settlement : k.territory.settlements) {
            if (!settlement.is_capital && settlement.tier < 3) continue;
            for (auto& entry : settlement.local_religions) {
                entry.second *= 0.7;
            }
            settlement.local_religions[next] += 0.3;
            CultureWeightSystem::normalize_religion_map(settlement.local_religions);
        }
    }
    CultureWeightSystem::recompute_official(k);
    if (ReligionSystem::enabled()) {
        // 改宗只迁移地方份额；国教由科技/政体进度决定，不能被地方多数反向改写。
        k.politics.religion_type = next;
    }
    if (k.politics.religion_type == ReligionType::HUMANIST) {
        k.politics.has_heresy = false;
    }
    ReligionSystem::sync_kingdom_identity(ctx, k, turn);
}

void process_garrison_mutiny(GameContext& ctx, Kingdom& k, int turn) {
    if (k.territory.settlements.empty()) return;
    const bool payroll_crisis = k.military.unpaid_turns >= 3 || k.economy.treasury < 0.0;
    const bool corrupt = k.military.corruption_penalty >= 0.18 ||
                         k.personality.greed >= 0.75;
    if (!payroll_crisis && !corrupt) return;

    for (Settlement& settlement : k.territory.settlements) {
        if (settlement.warlord_controlled) continue;
        if (settlement.mutiny_cooldown_until > turn) continue;
        const double minimum_garrison = std::max(
            15.0, static_cast<double>(settlement.population) * 0.12);
        if (settlement.garrison < minimum_garrison) continue;

        Person* leader = nullptr;
        double best_score = -1.0;
        for (Person& person : ctx.persons) {
            if (!person.is_alive || person.kingdom_id != k.id ||
                person.settlement_id != settlement.id) continue;
            double score = person.martial + person.pressure * 0.2 +
                           person.prestige * 0.5;
            bool is_commander = false;
            for (const Commander& commander : k.military.commanders) {
                if (commander.active && commander.person_id == person.id) {
                    is_commander = true;
                    break;
                }
            }
            if (is_commander) score += 25.0;
            if (!person.is_commoner) score += 8.0;
            if (score > best_score) {
                best_score = score;
                leader = &person;
            }
        }
        if (leader == nullptr) continue;

        settlement.warlord_controlled = true;
        settlement.warlord_person_id = leader->id;
        settlement.mutiny_cooldown_until = turn + 40;
        PersonSystem::push_local_issue(
            settlement, "军政府：" + leader->name + " 驱逐文官，截留地方税款");
        k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 8.0);
        k.politics.cohesion = std::max(0.0, k.politics.cohesion - 5.0);
        k.military.unpaid_turns = 0;

        std::ostringstream text;
        text << "【哗变】" << settlement.name << " 驻军因欠饷发生哗变，将领 "
             << leader->name << " 宣布建立军政府。";
        EventRecord event(turn, format_time(turn), EventType::POLITICAL, k.id,
                          text.str(), true, settlement.pos.x, settlement.pos.y);
        event.involved_kingdom_ids = {k.id};
        event.parent_event_id = settlement.siege_parent_event_id;
        ctx.push_global_event(event);
        std::cout << "[" << turn << "] " << text.str() << std::endl;
        PersonSystem::append_life_event(ctx, leader->id, text.str());
        break;
    }
}

void update_classes(GameContext& ctx, Kingdom& k, int turn) {
    auto drift = [](double& p) {
        p += (33.3 - p) * 0.01;
    };
    drift(k.politics.noble_power);
    drift(k.politics.merchant_power);
    drift(k.politics.clergy_power);

    // 政策：启蒙法令：贵族权力每回合 -2
    auto it = ctx.kingdom_policies.find(k.id);
    if (it != ctx.kingdom_policies.end() && it->second == Policy::ENLIGHTENED) {
        k.politics.noble_power -= 2.0;
    }

    switch (k.politics.gov_type) {
    case GovernmentType::FEUDAL:
    case GovernmentType::ABSOLUTISM:
        k.politics.noble_power += 0.5;
        break;
    case GovernmentType::REPUBLICAN:
        k.politics.merchant_power += 0.5;
        break;
    case GovernmentType::DEMOCRACY:
        k.politics.merchant_power += 0.3;
        k.politics.noble_power -= 0.3;
        break;
    default:
        break;
    }

    ReligionType clergy_family = k.politics.religion_type;
    if (ReligionSystem::modifiers_enabled()) {
        const ReligionInstance* official = ReligionSystem::find_instance(
            ctx, k.official_religion_id);
        if (official != nullptr) clergy_family = official->family;
    }
    switch (clergy_family) {
    case ReligionType::MONOTHEIST:
        k.politics.clergy_power += 0.5;
        break;
    case ReligionType::HUMANIST:
        k.politics.clergy_power -= 0.5;
        break;
    default:
        break;
    }

    auto clamp_power = [](double& p) {
        if (p < 0.0) p = 0.0;
        if (p > 100.0) p = 100.0;
    };
    clamp_power(k.politics.noble_power);
    clamp_power(k.politics.merchant_power);
    clamp_power(k.politics.clergy_power);

    auto preferred = [](SocialClass c, GovernmentType g) -> bool {
        switch (c) {
        case SocialClass::NOBLES:
            return g == GovernmentType::FEUDAL || g == GovernmentType::ABSOLUTISM;
        case SocialClass::MERCHANTS:
            return g == GovernmentType::REPUBLICAN || g == GovernmentType::DEMOCRACY;
        default:
            return false;
        }
    };

    struct Cand { SocialClass cls; double* power; const char* name; };
    Cand cands[3] = {
        {SocialClass::NOBLES, &k.politics.noble_power, "贵族"},
        {SocialClass::MERCHANTS, &k.politics.merchant_power, "商人"},
        {SocialClass::CLERGY, &k.politics.clergy_power, "教士"},
    };
    for (int i = 0; i < 3; ++i) {
        if (*cands[i].power <= 80.0) continue;
        if (preferred(cands[i].cls, k.politics.gov_type)) continue;

        std::uniform_real_distribution<double> pen(5.0, 10.0);
        double penalty = pen(ctx.global_rng);
        k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - penalty);

        GameContext::InternalEvent ev;
        ev.type = InternalEventType::REBELLION;
        ev.kingdom_id = k.id;
        ev.target_id = -1;
        ev.value = penalty;
        ev.turn = turn;
        ev.sub_type = static_cast<int>(cands[i].cls);
        ctx.eventQueue.push(ev);

        const std::string conflict_text = NarrativeTranslator::get_narrative_random(
            "politics.class_conflict",
            narrative_seed(turn, k.id, static_cast<int>(EventType::POLITICAL), 1),
            {{"kingdom", k.name}, {"person", cands[i].name}});
        EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                          k.id, conflict_text, false);
        ctx.globalEventLog.push_back(event);

        *cands[i].power = 50.0;
        break;
    }
}

void update_stability(GameContext& ctx, Kingdom& k, const WorldData& world, int turn) {
    // 稳定度是政治系统的核心状态量，本函数按“先算净调整、再统一应用”的顺序处理：
    // 1) 粮食：人均粮食高于 GOOD 阈值 +10，低于 BAD 阈值 -20，中间线性插值；
    // 2) 战争：每场战争扣 STABILITY_WAR_PENALTY，民主制翻倍；war.timer 越高厌战扣分越多；
    // 3) 税率：超过 STABILITY_TAX_THRESHOLD 后按超出部分扣分；
    // 4) 人口规模、文明等级、道路连通、建筑/科技效果、叛乱风险修正；
    // 5) 再按平均战争疲惫扣分，并用凝聚力修正正向/负向恢复速度；
    // 最后 clamp 到 [MIN_STABILITY, MAX_STABILITY]，异端会额外 -2。
    double adjustment = 0.0;
    WarQueryAdapter war(ctx);
    if (k.personality.greed > 0.7 && k.personality.diplomacy < 0.3) {
        k.politics.tax_rate += 0.05;
    }

    int total_pop = k.total_population();
    if (total_pop > 0) {
        double food_per_pop = k.population.food / total_pop;
        if (food_per_pop > kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_GOOD)) {
            adjustment += 10.0;
        } else if (food_per_pop < kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_BAD)) {
            adjustment -= 20.0;
        } else {
            adjustment += (food_per_pop - kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_BAD)) /
                          (kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_GOOD) - kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_BAD)) * 30.0 - 20.0;
        }
    }

    int active_wars = 0;
    for (size_t i = 0; i < static_cast<size_t>(war.kingdom_count()); ++i) {
        if (i == static_cast<size_t>(k.id)) continue;
        if (war.is_at_war(k.id, static_cast<int>(i))) {
            active_wars++;
        }
    }
    double war_pen_scale = (k.politics.gov_type == GovernmentType::DEMOCRACY) ? 2.0 : 1.0;
    adjustment -= active_wars * kBalanceDefinitions.at(BalanceKey::STABILITY_WAR_PENALTY) * war_pen_scale;

    if (k.war.timer > 0) {
        double war_exhaustion = std::min(20.0, k.war.timer * kBalanceDefinitions.at(BalanceKey::WAR_STABILITY_DECAY));
        adjustment -= war_exhaustion * war_pen_scale;
    }

    if (k.politics.tax_rate > kBalanceDefinitions.at(BalanceKey::STABILITY_TAX_THRESHOLD)) {
        double excess = k.politics.tax_rate - kBalanceDefinitions.at(BalanceKey::STABILITY_TAX_THRESHOLD);
        adjustment -= excess * kBalanceDefinitions.at(BalanceKey::STABILITY_TAX_PENALTY);
    }

    if (total_pop > 500) {
        adjustment -= 5.0;
    }

    adjustment += k.civilization.level * 2.0;

    if (FeatureToggle::ROADS) {
        int connected = 0;
        for (const auto& s : k.territory.settlements) {
            if (s.is_capital) continue;
            if (is_settlement_connected_to_capital(ctx, k, s)) {
                connected++;
            }
        }
        adjustment += std::min(5.0, static_cast<double>(connected));
    }

    for (const auto& s : k.territory.settlements) {
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt) {
                    for (const Effect& eff : bd.effects) {
                        if (eff.stat == EffectStat::STABILITY) {
                            adjustment += eff.value;
                        }
                    }
                    break;
                }
            }
        }
    }
    for (TechID tech_id : k.tech.owned) {
        for (const auto& tech : globalTechPool) {
            if (tech.id == tech_id) {
                for (const Effect& eff : tech.effects) {
                    if (eff.stat == EffectStat::STABILITY) {
                        adjustment += eff.value;
                    }
                }
                break;
            }
        }
    }

    adjustment += (1.0 - k.mods.rebellion_risk_mod) * 10.0;

    double total_exhaustion = 0.0;
    int war_count = 0;
    for (size_t j = 0; j < static_cast<size_t>(war.kingdom_count()); ++j) {
        if (j == static_cast<size_t>(k.id)) continue;
        if (war.is_at_war(k.id, static_cast<int>(j))) {
            total_exhaustion += war.war_state(k.id, static_cast<int>(j)).exhaustion;
            war_count++;
        }
    }
    if (war_count > 0) {
        double avg_exhaustion = total_exhaustion / war_count;
        double stab_penalty = std::min(2.0, avg_exhaustion * 0.01);
        adjustment -= stab_penalty;
    }

    if (adjustment > 0) adjustment *= kBalanceDefinitions.at(BalanceKey::STABILITY_RECOVERY_HALF);
    if (adjustment > 0) adjustment *= (1.0 + (k.politics.cohesion - 50.0) * kBalanceDefinitions.at(BalanceKey::COHESION_STABILITY_RECOVERY_MOD));
    if (adjustment < 0) adjustment *= (1.0 + (50.0 - k.politics.cohesion) * kBalanceDefinitions.at(BalanceKey::COHESION_STABILITY_RECOVERY_MOD));

    k.politics.stability = std::max(MIN_STABILITY, std::min(MAX_STABILITY, k.politics.stability + adjustment));
    if (k.politics.has_heresy) {
        k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 2.0);
    }
    

}
void update_personality_dynamics(GameContext& ctx, Kingdom& k) {
    if (!k.alive) return;
    PersonSystem::refresh_notable_people(ctx, k);
    ArtifactSystem::apply_kingdom_crown_effects(ctx, k, ctx.current_turn);

    const int turn = ctx.current_turn;
    const bool at_war = k.war.timer > 0;
    const bool disadvantage = k.lost_battle_this_turn ||
                              static_cast<int>(k.territory.settlements.size()) <
                                  k.turn_start_settlements;

    std::vector<int> ids;
    for (const Person& p : k.notable_people) {
        if (p.is_alive) ids.push_back(p.id);
    }

    for (int id : ids) {
        Person* p = ctx.find_person(id);
        if (p == nullptr || !p->is_alive) continue;

        const bool is_ruler = p->id == k.ruler.person_id;
        const double wealth_pref = PersonDecision::preference_value(*p, NeedType::WEALTH);
        const bool wartime_merchant = at_war && wealth_pref > 1.5;
        bool is_commander = false;
        for (const Commander& c : k.military.commanders) {
            if (c.active && c.person_id == p->id) {
                is_commander = true;
                break;
            }
        }

        double& wealth = p->satisfaction[NeedType::WEALTH];
        if (k.economy.treasury < 0.0 || k.politics.tax_rate > 0.3) {
            wealth -= 2.0;
        } else if (k.economy.treasury > 0.0 && k.won_battle_this_turn) {
            wealth += 1.0;
        }
        if (wartime_merchant) wealth -= 2.0;
        wealth = std::max(0.0, std::min(100.0, wealth));

        double& power = p->satisfaction[NeedType::POWER];
        if (is_ruler || is_commander) {
            power += 0.5;
        } else {
            power -= 1.0;
        }
        power = std::max(0.0, std::min(100.0, power));

        double& security = p->satisfaction[NeedType::SECURITY];
        if ((at_war && disadvantage) || k.population.plague_timer > 0) {
            security -= 3.0;
        } else if (!at_war) {
            security += 0.5;
        }
        if (wartime_merchant) security -= 1.5;
        security = std::max(0.0, std::min(100.0, security));

        double pressure = 0.0;
        double inertia = 0.0;
        PersonSystem::compute_pressure_inertia(
            *p, k, pressure, inertia, at_war);
        auto policy_it = ctx.kingdom_policies.find(k.id);
        if (policy_it != ctx.kingdom_policies.end()) {
            pressure += PersonSystem::policy_pressure_bonus(*p, policy_it->second);
        }
        ArtifactSystem::apply_person_effects(ctx, *p, k, turn, pressure, inertia);
        p->pressure = pressure;
        p->inertia = inertia;
        p->dangerous_rebel = pressure >= PersonDecision::kThetaMeta * inertia;

        if (!at_war) {
            p->merchant_supply_cut = false;
        } else if (wartime_merchant && pressure > inertia) {
            if (!p->merchant_supply_cut) {
                p->merchant_supply_cut = true;
                std::string text = NarrativeTranslator::get_narrative_random(
                    "war.merchant_cut",
                    narrative_seed(ctx.current_turn, p->id,
                                   static_cast<int>(EventType::POLITICAL), 9),
                    {{"name", p->name}});
                PersonSystem::append_life_event(ctx, p->id, text);
                EventRecord event(ctx.current_turn, format_time(ctx.current_turn),
                                  EventType::POLITICAL, k.id, text, false);
                ctx.globalEventLog.push_back(event);
                std::cout << "[" << ctx.current_turn << "] " << text << std::endl;
            }
            k.economy.treasury = std::max(0.0, k.economy.treasury - 4.0);
            k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 1.0);
        }
        if (p->defeat_pressure > 0.0) {
            p->defeat_pressure = std::max(0.0, p->defeat_pressure - 1.0);
        }
    }

    (void)turn;
    PersonSystem::refresh_notable_people(ctx, k);
}

void update_person_satisfaction(GameContext& ctx, Kingdom& k) {
    update_personality_dynamics(ctx, k);
}

void log_failed_coup(GameContext& ctx, Kingdom& k, int person_id, int turn,
                     const std::string& reason) {
    if (turn - k.last_failed_coup_turn < 50) return;
    k.last_failed_coup_turn = turn;
    const Person* person = ctx.find_person(person_id);
    const std::string name = person != nullptr ? person->name : "无名者";
    const std::string suppressed_text = NarrativeTranslator::get_narrative_random(
        "politics.coup_suppressed",
        narrative_seed(turn, person_id, static_cast<int>(EventType::POLITICAL), 2),
        {{"kingdom", k.name}, {"person", name}, {"reason", reason},
         {"turn", std::to_string(turn)}});
    if (person != nullptr) {
        PersonSystem::append_life_event(ctx, person_id, suppressed_text);
    }
    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                      k.id, suppressed_text, false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << suppressed_text << std::endl;
}

void handle_rebellion(GameContext& ctx, Kingdom& k, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    if (k.territory.settlements.empty()) return;

    CultureWeightSystem::recompute_official(k);
    const int heresy_index = find_heresy_rebellion_settlement(k);
    bool heresy_rebellion = false;
    int rebel_person_id = -1;
    int idx = -1;
    if (heresy_index >= 0) {
        rebel_person_id = choose_heresy_leader(
            ctx, k, k.territory.settlements[heresy_index]);
        if (rebel_person_id >= 0) {
            idx = heresy_index;
            heresy_rebellion = true;
        }
    }

    // 没有 P >= theta_meta * I 的个人，就不发生叛乱；稳定度本身不再是触发器。
    if (rebel_person_id < 0) {
        rebel_person_id = PersonSystem::find_rebel_candidate(ctx, k, kingdoms);
    }
    if (rebel_person_id < 0) return;

    if (!heresy_rebellion) {
        // 网络层已经形成共振群体时，由 NetworkSystem 统一发动集体叛乱。
        std::vector<int> resonance_members;
        if (NetworkSystem::find_resonance_group(ctx, k, resonance_members) &&
            std::find(resonance_members.begin(), resonance_members.end(), rebel_person_id) !=
                resonance_members.end()) {
            return;
        }

        std::vector<int> non_capital_indices;
        for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
            if (!k.territory.settlements[i].is_capital) {
                non_capital_indices.push_back(static_cast<int>(i));
            }
        }
        if (non_capital_indices.empty()) {
            log_failed_coup(ctx, k, rebel_person_id, turn, "没有可割据的非首都聚落");
            return;
        }
        std::uniform_int_distribution<size_t> dist(0, non_capital_indices.size() - 1);
        idx = non_capital_indices[dist(ctx.global_rng)];
    }
    Settlement& rebel_sett = k.territory.settlements[idx];
    Position rebel_pos = rebel_sett.pos;
    int rebel_pop = rebel_sett.population;
    std::string rebel_settlement_name = rebel_sett.name;
    const int rebel_tier = rebel_sett.tier;
    const double rebel_weight = CultureWeightSystem::settlement_weight(rebel_sett);
    double kingdom_weight = 0.0;
    for (const Settlement& settlement : k.territory.settlements) {
        kingdom_weight += CultureWeightSystem::settlement_weight(settlement);
    }
    const double average_weight = k.territory.settlements.empty()
        ? 0.0 : kingdom_weight / static_cast<double>(k.territory.settlements.size());
    const double rebel_heresy = CultureWeightSystem::heresy_rate(
        rebel_sett, k.politics.religion_type);
    const std::array<double, CULTURE_DIM> rebel_culture = rebel_sett.local_culture;
    const std::map<ReligionType, double> rebel_religions =
        rebel_sett.local_religions;
    int old_kingdom_id = k.id;

    if (static_cast<int>(kingdoms.size()) >= MAX_KINGDOM_COUNT) {
        log_failed_coup(ctx, k, rebel_person_id, turn, "王国数量已达上限");
        return;
    }
    int new_id = create_kingdom(ctx, kingdoms, world, rebel_pos.x, rebel_pos.y, turn);
    if (new_id < 0 || new_id >= static_cast<int>(kingdoms.size())) return;
    ctx.resize_matrices(kingdoms.size());

    Kingdom& mother = kingdoms[old_kingdom_id];
    Kingdom& rebel_kingdom = kingdoms[new_id];
    if (!PersonSystem::promote_rebel(ctx, mother, rebel_kingdom, rebel_person_id, turn)) {
        log_failed_coup(ctx, kingdoms[old_kingdom_id], rebel_person_id, turn,
                        "核心党羽临阵倒戈");
        return;
    }
    PersonSystem::purge_rebel_family(ctx, mother, rebel_person_id, turn);
    if (!rebel_kingdom.territory.settlements.empty()) {
        Settlement& rebel_city = rebel_kingdom.territory.settlements.front();
        rebel_city.name = generate_npc_settlement_name(
            ctx, rebel_kingdom, world, rebel_city.pos.x, rebel_city.pos.y, false);
        rebel_settlement_name = rebel_city.name;
        rebel_city.tier = rebel_tier;
        double culture_total = 0.0;
        for (double value : rebel_culture) culture_total += std::abs(value);
        rebel_city.local_culture = culture_total > 1e-9
            ? rebel_culture : mother.culture.values;
        rebel_city.local_religions = rebel_religions;
        if (rebel_city.local_religions.empty()) {
            rebel_city.local_religions[mother.politics.religion_type] = 1.0;
        }
        CultureWeightSystem::normalize_religion_map(rebel_city.local_religions);
    }
    CultureWeightSystem::recompute_official(rebel_kingdom);
    CultureWeightSystem::recompute_official(mother);
    const Person* rebel_person = ctx.find_person(rebel_person_id);
    std::string narrative;
    if (rebel_person != nullptr) {
        narrative = PersonDecision::rebellion_narrative(*rebel_person);
        PersonSystem::append_life_event(ctx, rebel_person_id, narrative);
    }

    int transferred_pop = std::max(Balance::MIN_SETTLEMENT_POP, rebel_pop * 80 / 100);
    rebel_kingdom.territory.settlements[0].population = transferred_pop;
    rebel_kingdom.territory.settlements[0].init_age_groups(transferred_pop, ctx);
    rebel_kingdom.politics.stability = 50.0;
    CultureWeightSystem::recompute_official(rebel_kingdom);

    int center_idx = linear_index(rebel_pos.x, rebel_pos.y, WORLD_WIDTH);
    mother.territory.tiles.erase(center_idx);
    mother.territory.settlements.erase(mother.territory.settlements.begin() + idx);

    mother.military.infantry = std::max(0.0, mother.military.infantry - 10.0);
    mother.politics.stability = std::min(MAX_STABILITY, mother.politics.stability + 15.0);
    mother.politics.cohesion = std::max(kBalanceDefinitions.at(BalanceKey::COHESION_MIN),
                                        mother.politics.cohesion - kBalanceDefinitions.at(BalanceKey::COHESION_REBELLION_PENALTY));

    if (narrative.empty()) {
        narrative = NarrativeTranslator::get_narrative_random(
            "rebellion.unnamed",
            narrative_seed(turn, rebel_person_id,
                           static_cast<int>(EventType::POLITICAL), 10),
            {{"mother", mother.name}, {"rebel", rebel_kingdom.name}});
    }

    const std::string rebel_name = rebel_person == nullptr
        ? std::string("无名者") : rebel_person->name;
    std::string rebel_cause = heresy_rebellion ? "宗教撕裂" : "苛政与饥荒";
    if (rebel_person != nullptr) {
        const std::string reason = PersonDecision::rebellion_reason(*rebel_person);
        if (reason.find("权力") != std::string::npos) rebel_cause = "权力争夺";
        else if (reason.find("欠饷") != std::string::npos) rebel_cause = "欠饷";
        else if (reason.find("战乱") != std::string::npos) rebel_cause = "战乱与瘟疫";
    }
    const std::uint64_t class_seed = narrative_seed(
        turn, rebel_person_id, static_cast<int>(EventType::POLITICAL), 11);
    std::string class_narrative = NarrativeTranslator::get_narrative_random(
        "tpl.class_rebellion", class_seed,
        {{"kingdom", mother.name},
         {"settlement", rebel_settlement_name},
         {"person", rebel_name},
         {"cause", rebel_cause},
         {"turn", std::to_string(turn)},
         {"ally_count", std::to_string(std::max(1, rebel_pop / 10))}});
    if (class_narrative.empty() || class_narrative == "An event happened.") {
        class_narrative = narrative;
    }
    if (heresy_rebellion) {
        std::ostringstream heresy_text;
        heresy_text << "【异端起义】" << rebel_settlement_name
                    << "（人口 " << rebel_pop << "，等级 " << rebel_tier
                    << "，权重 " << std::fixed << std::setprecision(1)
                    << rebel_weight << "（全国平均 " << average_weight
                    << "），异端比例 " << std::setprecision(2)
                    << rebel_heresy << "）的异端多数派拒绝国教，拥立 "
                    << rebel_name << " 建立新政权；新国家继承该城的文化与信仰。";
        class_narrative = heresy_text.str() + " " + class_narrative;
    }
    if (rebel_person != nullptr) {
        const std::string memory_clause =
            PersonSystem::memory_narrative(ctx, *rebel_person, "rebellion");
        if (!memory_clause.empty()) class_narrative += " " + memory_clause;
    }
    EventRecord event(turn, format_time(turn),
                      heresy_rebellion ? EventType::RELIGIOUS : EventType::POLITICAL,
                      mother.id, class_narrative, false, rebel_pos.x, rebel_pos.y);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << class_narrative << std::endl;
}
void check_revolution(GameContext& ctx, Kingdom& k, int turn, bool forced) {
    if (!forced) {
        if (k.politics.stability >= kBalanceDefinitions.at(BalanceKey::REVOLUTION_STABILITY_THRESHOLD)) return;

        std::uniform_real_distribution<double> prob(0.0, 1.0);
        if (prob(ctx.global_rng) >= kBalanceDefinitions.at(BalanceKey::REVOLUTION_PROB)) return;
    }

    k.name = generate_settlement_name(ctx, true) + "共和国";

    if (!k.ruler.history.empty()) {
        k.ruler.history.back().reign_end_turn = turn;
    }

    const int old_king_id = k.ruler.person_id;
    const std::string old_king_name = k.ruler.name;
    PersonSystem::retire_ruler_person(ctx, k, turn, k.ruler.name + " 被推翻。");

    std::array<double,5> old_personality = {{
            k.personality.aggression, k.personality.greed, k.personality.caution,
            k.personality.industriousness, k.personality.diplomacy
        }
    };
    generate_new_king(ctx, k, old_personality, false);
    inherit_ruler_memories(k, turn);
    KingRecord new_record(k.ruler.name, turn);
    k.ruler.history.push_back(new_record);
    PersonSystem::sync_kingdom_persons(ctx, k, turn);
    ArtifactSystem::on_usurpation(ctx, old_king_id, k.ruler.person_id,
                                  old_king_name, k.ruler.name, turn);

    k.politics.stability = 60.0;
    k.military.infantry *= 0.8;

    const std::string revolution_text = NarrativeTranslator::get_narrative_random(
        "politics.revolution",
        narrative_seed(turn, k.id, static_cast<int>(EventType::POLITICAL), 3),
        {{"kingdom", k.name}, {"ruler", k.ruler.name},
         {"turn", std::to_string(turn)}});
    EventRecord event(turn, format_time(turn),
                      EventType::POLITICAL, k.id, revolution_text, false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << revolution_text << std::endl;
}
void check_king_death(GameContext& ctx, Kingdom& k, std::vector<Kingdom>& kingdoms,
                      const WorldData& world, int turn) {
    // 国王死亡概率 = 基础衰老 + 高龄惩罚 + 战争压力 + 低稳定度压力。
    double death_prob = 0.0;
    if (k.ruler.age > kBalanceDefinitions.at(BalanceKey::KING_DEATH_AGE_BASE)) {
        int age_over = k.ruler.age - kBalanceDefinitions.at(BalanceKey::KING_DEATH_AGE_BASE);
        death_prob += age_over * kBalanceDefinitions.at(BalanceKey::KING_DEATH_AGE_PER_YEAR);
    }
    if (k.ruler.age > 80) {
        death_prob += (k.ruler.age - 80) * 0.01;
    }
    if (k.war.timer > 0) {
        death_prob += kBalanceDefinitions.at(BalanceKey::KING_DEATH_WAR_BONUS);
    }
    if (k.politics.stability < 30.0) {
        death_prob += (30.0 - k.politics.stability) / 100.0 * 0.1;
    }
    death_prob = std::min(0.95, death_prob);

    std::uniform_real_distribution<double> prob(0.0, 1.0);
    if (prob(ctx.global_rng) >= death_prob) return;
    apply_king_death(ctx, k, kingdoms, world, turn);
}

void check_king_death(GameContext& ctx, Kingdom& k, int turn) {
    std::vector<Kingdom> single;
    single.push_back(k);
    WorldData world(WORLD_WIDTH, WORLD_HEIGHT);
    check_king_death(ctx, single[0], single, world, turn);
    k = single[0];
}

void apply_king_death(GameContext& ctx, Kingdom& k, std::vector<Kingdom>& kingdoms,
                      const WorldData& world, int turn) {
    int old_age = k.ruler.age;
    std::string old_name = k.ruler.name;
    const int old_king_id = k.ruler.person_id;
    const int mother_id = k.id;
    const bool crown_lost = ArtifactSystem::crown_is_lost(ctx, k);

    std::vector<Claimant> claimants = collect_claimants(ctx, k, old_king_id);
    std::vector<Claimant> strong;
    std::vector<int> used_seats;
    for (const Claimant& c : claimants) {
        if (c.weight < 35.0 || c.seat.x < 0 || c.seat.y < 0) continue;
        if (std::find(used_seats.begin(), used_seats.end(), c.settlement_id) !=
            used_seats.end()) {
            continue;
        }
        used_seats.push_back(c.settlement_id);
        strong.push_back(c);
    }

    bool inheritance_split = false;
    if (strong.size() >= 2) {
        double max_distance = 0.0;
        double max_inertia = 0.0;
        for (size_t i = 0; i < strong.size(); ++i) {
            max_inertia = std::max(max_inertia, strong[i].inertia);
            for (size_t j = i + 1; j < strong.size(); ++j) {
                const double d = NetworkSystem::total_distance(
                    ctx, strong[i].person_id, strong[j].person_id);
                if (std::isfinite(d)) max_distance = std::max(max_distance, d);
            }
        }
        inheritance_split = max_distance >= 5.0;
        if (strong.size() == 2 && max_distance <= 4.0 && max_inertia >= 6.0) {
            inheritance_split = false;
        }
    }

    std::vector<std::string> log_lines;
    if (!k.ruler.history.empty()) {
        int reign_start = k.ruler.history.back().reign_start_turn;
        int reign_length = turn - reign_start;
        int wars_during = k.war.total_wars;
        int max_territory = k.territory.max_territory_size;
        double gold_reserve = k.economy.treasury;
        std::ostringstream gold_ss;
        gold_ss << std::fixed << gold_reserve;
        log_lines.push_back(NarrativeTranslator::get_narrative_random(
            "politics.obit",
            narrative_seed(turn, old_king_id, static_cast<int>(EventType::POLITICAL), 4),
            {{"turn", std::to_string(turn)},
             {"old", old_name},
             {"reign", std::to_string(reign_length)},
             {"wars", std::to_string(wars_during)},
             {"max_territory", std::to_string(max_territory)},
             {"gold", gold_ss.str()}}));
    }

    if (!k.ruler.history.empty()) {
        k.ruler.history.back().reign_end_turn = turn;
    }
    PersonSystem::retire_ruler_person(ctx, k, turn, old_name + " 驾崩。");

    std::array<double,5> old_personality = {{
        k.personality.aggression, k.personality.greed, k.personality.caution,
        k.personality.industriousness, k.personality.diplomacy
    }};

    if (inheritance_split &&
        split_kingdom_by_claimants(ctx, mother_id, kingdoms, world, turn,
                                   old_king_id, old_name, strong, crown_lost)) {
        GameContext::InternalEvent ev;
        ev.type = InternalEventType::KING_DEATH;
        ev.kingdom_id = mother_id;
        ev.target_id = -1;
        ev.value = old_age;
        ev.turn = turn;
        ev.sub_type = 1;
        ev.parent_event_id = ctx.current_causal_parent_event_id;
        for (size_t i = 0; i < log_lines.size(); ++i) {
            if (i) ev.extra_data += '\x1f';
            ev.extra_data += log_lines[i];
        }
        ctx.eventQueue.push(ev);
        Kingdom* mother = nullptr;
        for (Kingdom& candidate : kingdoms) {
            if (candidate.id == mother_id) { mother = &candidate; break; }
        }
        ScriptHooks::trigger_hook("hook_king_death", ctx,
                                  ctx.find_person(old_king_id), mother);
        return;
    }

    if (!strong.empty()) {
        const int chosen = strong.front().person_id;
        install_claimant_as_ruler(ctx, k, chosen, turn);
        if (!crown_lost) {
            assign_crown_to(ctx, k.id, chosen, k.id, turn);
        }
        k.politics.legitimacy = crown_lost ? -60.0 : 60.0;
        k.politics.stability = std::min(k.politics.stability, 50.0);
        std::ostringstream peaceful;
        peaceful << "[继承危机] 国王 [" << old_king_id << "] " << old_name
                 << " 死亡。检测到 " << strong.size()
                 << " 名强力宣称者；因力量对比与网络距离未越过分裂阈值，"
                 << "由 [" << k.ruler.name << "] 平稳继位。";
        log_lines.push_back(peaceful.str());
        std::cout << "[" << turn << "] " << peaceful.str() << std::endl;
    } else {
        generate_new_king(ctx, k, old_personality, false);
        inherit_ruler_memories(k, turn);
        std::uniform_int_distribution<int> age_dist(18, 40);
        k.ruler.age = age_dist(ctx.global_rng);
        KingRecord new_record(k.ruler.name, turn);
        k.ruler.history.push_back(new_record);
        std::uniform_real_distribution<double> cmd_prob(0.0, 1.0);
        if (cmd_prob(ctx.global_rng) < 0.3) {
            Commander new_cmd(generate_commander_name(ctx), 0.5, 0.5);
            k.military.commanders.push_back(new_cmd);
        }
        PersonSystem::sync_kingdom_persons(ctx, k, turn);
        ArtifactSystem::on_king_succession(ctx, old_king_id, k.ruler.person_id,
                                          old_name, k.ruler.name, turn);
        k.politics.legitimacy = crown_lost ? -60.0 : 80.0;
        log_lines.push_back(NarrativeTranslator::get_narrative_random(
            "politics.king_death",
            narrative_seed(turn, old_king_id, static_cast<int>(EventType::POLITICAL), 5),
            {{"kingdom", k.name},
             {"old", old_name},
             {"age", std::to_string(old_age)},
             {"ruler", k.ruler.name},
             {"turn", std::to_string(turn)}}));
    }

    GameContext::InternalEvent ev;
    ev.type = InternalEventType::KING_DEATH;
    ev.kingdom_id = k.id;
    ev.target_id = -1;
    ev.value = old_age;
    ev.turn = turn;
    ev.sub_type = 1;
    ev.parent_event_id = ctx.current_causal_parent_event_id;
    for (size_t i = 0; i < log_lines.size(); ++i) {
        if (i) ev.extra_data += '\x1f';
        ev.extra_data += log_lines[i];
    }
    ctx.eventQueue.push(ev);
    ScriptHooks::trigger_hook("hook_king_death", ctx,
                              ctx.find_person(k.ruler.person_id), &k);
}

void apply_king_death(GameContext& ctx, Kingdom& k, int turn) {
    std::vector<Kingdom> single;
    single.push_back(k);
    WorldData world(WORLD_WIDTH, WORLD_HEIGHT);
    apply_king_death(ctx, single[0], single, world, turn);
    k = single[0];
}

void update_civilization_level(GameContext& ctx, Kingdom& k, int turn) {
    // 文明等级由“文化健康度 + 科技 + 稳定度 + 人口 + 领土”综合评分驱动：
    // - 文化健康度目标值由文化建筑、稳定度、科技共同决定，并按 5% 平滑逼近；
    // - 评分超过升级阈值且不在降级冷却时升级，进入稳定期；
    // - 评分低于降级阈值并持续若干回合后降级；
    // - 具体阈值和冷却回合来自 BalanceTable，便于调参。
    int cultural_buildings = 0;
    for (const auto& s : k.territory.settlements) {
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt && bd.category == "culture") {
                    cultural_buildings++;
                    break;
                }
            }
        }
    }
    double building_factor = std::min(1.0, cultural_buildings / (k.territory.settlements.size() * 2.0 + 1.0));
    double stability_factor = k.politics.stability / 100.0;  // 0~1
    double tech_factor = k.tech.level / MAX_TECH_LEVEL; // 0~1
    double target_culture_health = 0.2 + 0.6 * building_factor + 0.4 * stability_factor + 0.3 * tech_factor;
    target_culture_health = std::max(0.2, std::min(1.8, target_culture_health));
    
    k.civilization.health += (target_culture_health - k.civilization.health) * 0.05;
    k.civilization.health = std::max(0.1, std::min(2.0, k.civilization.health));

    double base_score = 0.0;
    base_score += k.civilization.health * 2.0;
    base_score += k.tech.level * 0.3;
    base_score += (k.politics.stability / 100.0) * 1.5;
    int pop = k.total_population();
    base_score += std::min(1.0, pop / 200.0) * 0.8;
    base_score += std::min(1.0, k.territory.tiles.size() / 100.0) * 0.3;

    double upgrade_threshold = kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_BASE_UPGRADE_COST) + 
                                k.civilization.level * kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_PER_LEVEL_INCREMENT);
    double downgrade_threshold = upgrade_threshold;

    if (k.civilization.level < MAX_CIVILIZATION_LEVEL) {
        if (k.civilization.downgrade_timer == 0 && base_score > upgrade_threshold + kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_UPGRADE_THRESHOLD_OFFSET)) {
            k.civilization.level++;
            k.civilization.decline_timer = 0;
            k.civilization.upgrade_timer = kBalanceCounts.at(BalanceCountKey::CIV_LEVEL_STABILIZE_TURNS);
            k.civilization.downgrade_timer = 0;
            GameContext::InternalEvent ev;
            ev.type = InternalEventType::CIVILIZATION_UPGRADE;
            ev.kingdom_id = k.id;
            ev.target_id = -1;
            ev.value = k.civilization.level;
            ev.turn = turn;
            ev.sub_type = 0;
            ev.extra_data = std::to_string(k.civilization.level);
            ctx.eventQueue.push(ev);
        }
    }

    if (k.civilization.level > 0) {
        if (k.civilization.upgrade_timer == 0 && base_score < downgrade_threshold - kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_DOWNGRADE_THRESHOLD_OFFSET)) {
            k.civilization.decline_timer++;
            if (k.civilization.decline_timer > 5) {
                k.civilization.level--;
                k.civilization.decline_timer = 0;
                k.civilization.downgrade_timer = kBalanceCounts.at(BalanceCountKey::CIV_LEVEL_STABILIZE_TURNS);
                k.civilization.upgrade_timer = 0;
                GameContext::InternalEvent ev2;
                ev2.type = InternalEventType::CIVILIZATION_DOWNGRADE;
                ev2.kingdom_id = k.id;
                ev2.target_id = -1;
                ev2.value = k.civilization.level;
                ev2.turn = turn;
                ev2.sub_type = 0;
                ev2.extra_data = std::to_string(k.civilization.level);
                ctx.eventQueue.push(ev2);
            }
        } else {
            k.civilization.decline_timer = std::max(0, k.civilization.decline_timer - 1);
        }
    } else {
        k.civilization.decline_timer = 0;
    }

    if (k.civilization.upgrade_timer > 0) k.civilization.upgrade_timer--;
    if (k.civilization.downgrade_timer > 0) k.civilization.downgrade_timer--;

    double min_mod = 0.7;
    double max_mod = 1.5;
    double ratio = static_cast<double>(k.civilization.level) / MAX_CIVILIZATION_LEVEL;
    k.civilization.effect_mod = min_mod + (max_mod - min_mod) * ratio;
    k.civilization.effect_mod = std::max(0.3, std::min(2.0, k.civilization.effect_mod));
}
void check_extinction(GameContext& ctx, Kingdom& k, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    if (!k.alive) return;
    bool extinct = k.territory.tiles.empty() || k.total_population() <= 0 ||
                   (k.politics.stability <= 0.0 && k.military.army() <= 0.0);
    if (!extinct) return;

    // U2: 亡国前将深仇大恨的流亡将领托付给周边同文化/同宗教国家，仇恨得以延续
    {
        std::map<int, double> grudge;
        for (const auto& m : k.ruler.memories) grudge[m.target_kingdom_id] += m.emotion;
        for (const auto& c : k.military.commanders) {
            if (!c.active) continue;
            for (const auto& m : c.memories) grudge[m.target_kingdom_id] += m.emotion;
        }
        for (const auto& kv : grudge) {
            if (kv.second >= Balance::MEMORY_REVENGE_HATRED_THRESHOLD) continue;
            int hated_target = kv.first;
            Kingdom* host = nullptr;
            for (auto& nk : kingdoms) {
                if (!nk.alive || nk.id == k.id || nk.id == hated_target) continue;
                if (!SystemCalc::kingdoms_share_border(ctx, k, nk)) continue;
                bool same_religion = (nk.politics.religion_type == k.politics.religion_type);
                bool same_culture = cosine_similarity(nk.culture.values, k.culture.values) > 0.5;
                if (!same_religion && !same_culture) continue;
                host = &nk;
                break;
            }
            if (host == nullptr) continue;
            MemoryEvent exile_mem(turn, hated_target,
                k.name + " 的流亡将领带来的国仇家恨", Balance::EXILE_HATRED_TRANSFER);
            if (hated_target >= 0 && hated_target < static_cast<int>(kingdoms.size())) {
                exile_mem.target_name = kingdoms[hated_target].name;
            }
            host->ruler.memories.push_back(exile_mem);
            trim_ruler_memories(*host);
            for (auto& hc : host->military.commanders) {
                if (hc.active) {
                    hc.memories.push_back(exile_mem);
                    trim_commander_memories(hc);
                }
            }
            std::ostringstream eoss;
            eoss << k.name << " 的余部流亡至 " << host->name << "，将不灭的国仇家恨一并带去；";
            EventRecord eev(turn, format_time(turn), EventType::POLITICAL, host->id, eoss.str(), true);
            eev.involved_kingdom_ids = { k.id, host->id };
            ctx.globalEventLog.push_back(eev);
        }
    }

    if (k.territory.tiles.empty()) {
        k.death_reason = "领土丧失殆尽";
    } else if (k.total_population() <= 0) {
        k.death_reason = "人口灭绝";
    } else if (k.politics.stability <= 0.0 && k.military.army() <= 0.0) {
        k.death_reason = "稳定度与军队归零";
    } else {
        k.death_reason = "未知原因";
    }
    k.alive = false;
    k.death_turn = turn;
    PersonSystem::retire_kingdom_persons(ctx, k, turn, k.name + " 灭亡。");
    ArtifactSystem::on_kingdom_destroyed(ctx, k, turn, &kingdoms);
    // U2: if kingdom had deep hatred, generate rebel resistance at capital
    if (!k.territory.tiles.empty() && !k.territory.settlements.empty()) {
        int cap_idx = -1;
        for (size_t si = 0; si < k.territory.settlements.size(); ++si) {
            if (k.territory.settlements[si].is_capital) { cap_idx = si; break; }
        }
        if (cap_idx >= 0) {
            const auto& cap = k.territory.settlements[cap_idx];
            std::map<int, double> grudge_sum;
            for (const auto& mem : k.ruler.memories) {
                if (mem.emotion < Balance::MEMORY_REVENGE_HATRED_THRESHOLD)
                    grudge_sum[mem.target_kingdom_id] += mem.emotion;
            }
            for (const auto& c : k.military.commanders) {
                for (const auto& mem : c.memories) {
                    if (mem.emotion < Balance::MEMORY_REVENGE_HATRED_THRESHOLD)
                        grudge_sum[mem.target_kingdom_id] += mem.emotion;
                }
            }
            if (!grudge_sum.empty()) {
                int worst_target = -1;
                double worst_val = 0.0;
                for (const auto& kv : grudge_sum) {
                    if (kv.second < worst_val) { worst_val = kv.second; worst_target = kv.first; }
                }
                if (worst_target >= 0 && worst_target < static_cast<int>(kingdoms.size())) {
                    std::string target_name = kingdoms[worst_target].name;
                    std::ostringstream rebell_oss;
                    rebell_oss << k.name << " 的余部誓死不降，在首都附近建立根据地，时刻威胁" << target_name << "的安全。";
                    EventRecord rebell_ev(turn, format_time(turn), EventType::POLITICAL, worst_target, rebell_oss.str(), true);
                    rebell_ev.involved_kingdom_ids = { k.id, worst_target };
                    ctx.globalEventLog.push_back(rebell_ev);
                    std::cout << "[" << turn << "] " << rebell_oss.str() << std::endl;
                }
            }
        }
    }
    const int extinction_dead = k.total_population();
    std::string extinction_settlement = k.name;
    for (const Settlement& settlement : k.territory.settlements) {
        if (settlement.is_capital) {
            extinction_settlement = settlement.name;
            break;
        }
    }
    if (extinction_settlement == k.name && !k.territory.settlements.empty()) {
        extinction_settlement = k.territory.settlements.front().name;
    }
    const std::string extinction_ruler =
        k.ruler.name.empty() ? std::string("无名君主") : k.ruler.name;
    std::string extinction_text = NarrativeTranslator::get_narrative_random(
        "grammar.extinction",
        narrative_seed(turn, k.id, static_cast<int>(EventType::EXTINCTION), 6),
        {{"defender", k.name},
         {"settlement", extinction_settlement},
         {"turn", std::to_string(turn)},
         {"person", extinction_ruler},
         {"dead", std::to_string(extinction_dead)}});
    extinction_text += "（" + k.death_reason + "）";
    EventRecord event(turn, format_time(turn), EventType::EXTINCTION,
                      k.id, extinction_text, false);
    event.name = NameGenerator::generate_epic_event_name(
        extinction_ruler, extinction_settlement, "extinction");
    event.description = "【" + event.name + "】" + event.description;
    ctx.register_global_event(event);
    PersonSystem::remember_event_for_kingdom(ctx, k.id, event.id);
    PersonSystem::append_life_event(ctx, k.ruler.person_id, event.description);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << event.description << std::endl;
    for (int idx : k.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        ctx.ownerMap[y][x] = -1;
        ctx.controlMap[y][x] = 0.0;
    }
    k.territory.tiles.clear();
    k.territory.settlements.clear();
}
#include <cmath>

void update_cohesion(GameContext& ctx, Kingdom& k, const std::vector<Kingdom>& kingdoms) {
    WorldQueryAdapter world(ctx);
    double target = kBalanceDefinitions.at(BalanceKey::INITIAL_COHESION);
    target += (k.politics.stability - 50.0) * kBalanceDefinitions.at(BalanceKey::COHESION_STABILITY_FACTOR);
    double avg_happiness = 0.0;
    for (const auto& s : k.territory.settlements) avg_happiness += s.happiness;
    if (!k.territory.settlements.empty()) {
        avg_happiness /= k.territory.settlements.size();
        target += (avg_happiness - 50.0) * kBalanceDefinitions.at(BalanceKey::COHESION_HAPPINESS_FACTOR);
    }
    if (k.territory.settlements.size() > 1 && k.territory.tiles.size() > 10) {
        std::vector<std::array<double, CULTURE_DIM>> samples;
        int count = 0;
        for (int idx : k.territory.tiles) {
            if (++count % 10 != 0) continue;
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            samples.push_back(world.culture_at(x, y));
        }
        if (samples.size() > 1) {
            double total_var = 0.0;
            for (int d = 0; d < CULTURE_DIM; ++d) {
                double mean = 0.0;
                for (const auto& s : samples) mean += s[d];
                mean /= samples.size();
                double var = 0.0;
                for (const auto& s : samples) var += (s[d] - mean) * (s[d] - mean);
                var /= samples.size();
                total_var += var;
            }
            double avg_var = total_var / CULTURE_DIM;
            double penalty = kBalanceDefinitions.at(BalanceKey::COHESION_CULTURE_VARIANCE_PENALTY) * (1.0 - std::exp(-avg_var * 2.0));
            target -= penalty;
        }
    }
    target += k.civilization.level * kBalanceDefinitions.at(BalanceKey::COHESION_CIV_LEVEL_BONUS);
    target += (k.personality.diplomacy - 0.5) * kBalanceDefinitions.at(BalanceKey::COHESION_DIPLOMACY_BONUS);
    if (k.war.timer > 0) {
        target -= kBalanceDefinitions.at(BalanceKey::COHESION_WAR_PENALTY_PER_TURN) *
                  (k.war.timer / 10.0 + 1.0);
    }
    target = std::max(kBalanceDefinitions.at(BalanceKey::COHESION_MIN), std::min(kBalanceDefinitions.at(BalanceKey::COHESION_MAX), target));
    double diff = target - k.politics.cohesion;
    if (diff > kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN)) diff = kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN);
    if (diff < -kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN)) diff = -kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN);
    k.politics.cohesion += diff;
    k.politics.cohesion = std::max(kBalanceDefinitions.at(BalanceKey::COHESION_MIN), std::min(kBalanceDefinitions.at(BalanceKey::COHESION_MAX), k.politics.cohesion));
}
void apply_civilization_upgrade(GameContext& ctx, Kingdom& k, int turn) {
    std::ostringstream health_ss;
    health_ss << std::fixed << std::setprecision(2) << k.civilization.health;
    const std::string text = NarrativeTranslator::get_narrative_random(
        "politics.civ_up",
        narrative_seed(turn, k.id, static_cast<int>(EventType::CULTURAL), 7),
        {{"kingdom", k.name}, {"level", std::to_string(k.civilization.level)},
         {"health", health_ss.str()}});
    EventRecord event(turn, format_time(turn), EventType::CULTURAL,
                      k.id, text, false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << text << std::endl;
}
void apply_civilization_downgrade(GameContext& ctx, Kingdom& k, int turn) {
    std::ostringstream health_ss;
    health_ss << std::fixed << std::setprecision(2) << k.civilization.health;
    const std::string text = NarrativeTranslator::get_narrative_random(
        "politics.civ_down",
        narrative_seed(turn, k.id, static_cast<int>(EventType::POLITICAL), 8),
        {{"kingdom", k.name}, {"level", std::to_string(k.civilization.level)},
         {"health", health_ss.str()}});
    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                      k.id, text, false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << text << std::endl;
}
