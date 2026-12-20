// ============================================================
// GameContext.cpp - 鍏ㄥ眬杩愯?屾椂鐘舵?佸皝瑁呭疄鐜?
// 鎷嗗垎鑷?鏂囨槑妯℃嫙鍣? 2.0.0锛圕++14锛夛紝闆堕?昏緫鍙樻洿
// ============================================================
#include "GameContext.h"

#include <algorithm>
#include <utility>

GameContext::GameContext() : global_rng(SIMULATION_RANDOM_SEED) {}

int GameContext::add_person(Person person) {
    if (person.id < 0) {
        person.id = next_person_id++;
    } else if (person.id >= next_person_id) {
        next_person_id = person.id + 1;
    }
    persons.push_back(std::move(person));
    person_index.emplace(persons.back().id, persons.size() - 1);
    person_pressure_cache_valid = false;
    return persons.back().id;
}

void GameContext::remove_person(int id) {
    persons.erase(std::remove_if(persons.begin(), persons.end(),
                                 [id](const Person& p) { return p.id == id; }),
                  persons.end());
    person_index.clear();
    for (size_t i = 0; i < persons.size(); ++i) {
        person_index.emplace(persons[i].id, i);
    }
    person_pressure_cache_valid = false;
}

Person* GameContext::find_person(int id) {
    if (id < 0) return nullptr;
    const auto found = person_index.find(id);
    if (found != person_index.end() && found->second < persons.size() &&
        persons[found->second].id == id) {
        return &persons[found->second];
    }
    // Repair a stale index if a caller populated persons directly.
    for (size_t i = 0; i < persons.size(); ++i) {
        if (persons[i].id == id) {
            person_index[id] = i;
            return &persons[i];
        }
    }
    return nullptr;
}

void GameContext::rebuild_person_pressure_cache() const {
    person_pressure_by_city.clear();
    for (const Person& person : persons) {
        if (!person.is_alive) continue;
        auto& entry = person_pressure_by_city[person.settlement_id];
        entry.first += std::max(0.0, person.pressure);
        ++entry.second;
    }
    person_pressure_cache_valid = true;
}

const std::map<int, std::pair<double, int>>&
GameContext::person_pressure_cache() const {
    if (!person_pressure_cache_valid) rebuild_person_pressure_cache();
    return person_pressure_by_city;
}

const Person* GameContext::find_person(int id) const {
    if (id < 0) return nullptr;
    const auto found = person_index.find(id);
    if (found != person_index.end() && found->second < persons.size() &&
        persons[found->second].id == id) {
        return &persons[found->second];
    }
    for (size_t i = 0; i < persons.size(); ++i) {
        if (persons[i].id == id) {
            person_index[id] = i;
            return &persons[i];
        }
    }
    return nullptr;
}

int GameContext::add_artifact(Artifact artifact) {
    if (artifact.id < 0) {
        artifact.id = next_artifact_id++;
    } else if (artifact.id >= next_artifact_id) {
        next_artifact_id = artifact.id + 1;
    }
    artifacts.push_back(std::move(artifact));
    return artifacts.back().id;
}

Artifact* GameContext::find_artifact(int id) {
    if (id < 0) return nullptr;
    for (Artifact& artifact : artifacts) {
        if (artifact.id == id) return &artifact;
    }
    return nullptr;
}

const Artifact* GameContext::find_artifact(int id) const {
    if (id < 0) return nullptr;
    for (const Artifact& artifact : artifacts) {
        if (artifact.id == id) return &artifact;
    }
    return nullptr;
}

int GameContext::add_cultural_work(CulturalWork work) {
    if (work.id < 0) {
        work.id = next_cultural_work_id++;
    } else if (work.id >= next_cultural_work_id) {
        next_cultural_work_id = work.id + 1;
    }
    cultural_works.push_back(std::move(work));
    return cultural_works.back().id;
}

CulturalWork* GameContext::find_cultural_work(int id) {
    if (id < 0) return nullptr;
    for (CulturalWork& work : cultural_works) {
        if (work.id == id) return &work;
    }
    return nullptr;
}

const CulturalWork* GameContext::find_cultural_work(int id) const {
    if (id < 0) return nullptr;
    for (const CulturalWork& work : cultural_works) {
        if (work.id == id) return &work;
    }
    return nullptr;
}

int GameContext::register_global_event(EventRecord& event) {
    int existing_id = event.event_id >= 0 ? event.event_id : event.id;
    if (existing_id >= 0 && find_event(existing_id) == nullptr) {
        event.id = existing_id;
        event.event_id = existing_id;
        if (event.parent_event_id < 0) {
            event.parent_event_id = current_causal_parent_event_id;
        }
        if (existing_id >= next_event_id) next_event_id = existing_id + 1;
        if (existing_id >= next_global_event_id) next_global_event_id = existing_id + 1;
        global_event_index[existing_id] = globalEventLog.size();
        return existing_id;
    }
    int candidate = next_event_id;
    while (find_event(candidate) != nullptr) ++candidate;
    event.id = candidate;
    event.event_id = candidate;
    if (event.parent_event_id < 0) {
        event.parent_event_id = current_causal_parent_event_id;
    }
    next_event_id = candidate + 1;
    next_global_event_id = next_event_id;
    global_event_index[candidate] = globalEventLog.size();
    return candidate;
}

int GameContext::push_global_event(EventRecord& event) {
    const int id = register_global_event(event);
    globalEventLog.push_back(event);
    global_event_index[id] = globalEventLog.size() - 1;
    return id;
}
void GameContext::ensure_event_ids() {
    global_event_index.clear();
    for (EventRecord& event : globalEventLog) {
        if (event.event_id >= 0) {
            if (event.id < 0) event.id = event.event_id;
            if (event.event_id >= next_event_id) next_event_id = event.event_id + 1;
            continue;
        }
        if (event.id >= 0) {
            event.event_id = event.id;
            if (event.event_id >= next_event_id) next_event_id = event.event_id + 1;
            continue;
        }
        event.event_id = next_event_id++;
        event.id = event.event_id;
    }
    for (size_t i = 0; i < globalEventLog.size(); ++i) {
        const EventRecord& event = globalEventLog[i];
        if (event.id >= 0) global_event_index.emplace(event.id, i);
        if (event.event_id >= 0) global_event_index.emplace(event.event_id, i);
    }
    next_global_event_id = next_event_id;
}

EventRecord* GameContext::find_event(int id) {
    if (id < 0) return nullptr;
    auto it = global_event_index.find(id);
    if (it != global_event_index.end() && it->second < globalEventLog.size()) {
        EventRecord& event = globalEventLog[it->second];
        if (event.id == id || event.event_id == id) return &event;
    }
    for (size_t i = 0; i < globalEventLog.size(); ++i) {
        EventRecord& event = globalEventLog[i];
        if (event.id == id || event.event_id == id) {
            global_event_index[id] = i;
            return &event;
        }
    }
    return nullptr;
}

const EventRecord* GameContext::find_event(int id) const {
    if (id < 0) return nullptr;
    auto it = global_event_index.find(id);
    if (it != global_event_index.end() && it->second < globalEventLog.size()) {
        const EventRecord& event = globalEventLog[it->second];
        if (event.id == id || event.event_id == id) return &event;
    }
    for (const EventRecord& event : globalEventLog) {
        if (event.id == id || event.event_id == id) return &event;
    }
    return nullptr;
}

int GameContext::add_treaty(Treaty treaty) {
    if (treaty.id < 0) {
        int candidate = next_treaty_id;
        while (find_treaty(candidate) != nullptr) ++candidate;
        treaty.id = candidate;
        next_treaty_id = candidate + 1;
    }
    active_treaties.push_back(treaty);
    return treaty.id;
}

Treaty* GameContext::find_treaty(int id) {
    if (id < 0) return nullptr;
    for (Treaty& treaty : active_treaties) {
        if (treaty.id == id) return &treaty;
    }
    return nullptr;
}

const Treaty* GameContext::find_treaty(int id) const {
    if (id < 0) return nullptr;
    for (const Treaty& treaty : active_treaties) {
        if (treaty.id == id) return &treaty;
    }
    return nullptr;
}

const Treaty* GameContext::find_active_treaty(int party_a, int party_b) const {
    if (party_a < 0 || party_b < 0 || party_a == party_b) return nullptr;
    for (const Treaty& treaty : active_treaties) {
        if (treaty.breaker_id >= 0) continue;
        if (treaty.expire_turn >= 0 && current_turn >= treaty.expire_turn) continue;
        const bool forward = treaty.party_a == party_a && treaty.party_b == party_b;
        const bool reverse = treaty.party_a == party_b && treaty.party_b == party_a;
        if (forward || reverse) return &treaty;
    }
    return nullptr;
}

const Treaty* GameContext::find_active_treaty(int party_a, int party_b,
                                             TreatyType type) const {
    if (party_a < 0 || party_b < 0 || party_a == party_b) return nullptr;
    for (const Treaty& treaty : active_treaties) {
        if (treaty.type != type || treaty.breaker_id >= 0) continue;
        if (treaty.expire_turn >= 0 && current_turn >= treaty.expire_turn) continue;
        const bool forward = treaty.party_a == party_a && treaty.party_b == party_b;
        const bool reverse = treaty.party_a == party_b && treaty.party_b == party_a;
        if (forward || reverse) return &treaty;
    }
    return nullptr;
}

void GameContext::init_maps(int width, int height) {
    ownerMap.assign(height, std::vector<int>(width, -1));
    controlMap.assign(height, std::vector<double>(width, 0.0));
    std::array<double, CULTURE_DIM> zero_culture = {0.0, 0.0, 0.0, 0.0};
    cultureMap.assign(height, std::vector<std::array<double, CULTURE_DIM>>(width, zero_culture));
    roadMap.assign(height, std::vector<int>(width, 0));

    warMatrix.clear();
    warStateMatrix.clear();
    allianceMatrix.clear();
    diplomacyMatrix.clear();

    globalEventLog.clear();
    global_event_index.clear();
    next_global_event_id = 0;
    next_event_id = 0;
    current_causal_parent_event_id = -1;
    eventQueue = std::queue<InternalEvent>();

    active_treaties.clear();
    betrayal_history.clear();
    next_treaty_id = 0;

    trade = TradeState();
    trade_routes.clear();
    next_trade_route_id = 0;
    active_caravans.clear();
    next_caravan_id = 0;

    factions.clear();
    next_faction_id = 1;
    faction_actions.clear();
    next_faction_action_id = 1;
    faction_join_cooldown_until.clear();
    faction_trace_dir.clear();

    persons.clear();
    person_index.clear();
    person_pressure_by_city.clear();
    person_pressure_cache_valid = false;
    next_person_id = 0;

    artifacts.clear();
    next_artifact_id = 0;
    cultural_works.clear();
    next_cultural_work_id = 0;
    active_cultural_work_id = -1;

    network_distance.clear();
    script_vars.clear();
    kingdom_policies.clear();

    climate_epoch = ClimateEpoch::NORMAL;
    market_cycle = MarketCycle::BALANCED;
    next_policy_turn = 20;
    next_market_cycle_turn = 50;
    current_turn = 0;
    current_season = Season::SPRING;
}

void GameContext::resize_matrices(size_t new_size) {
    for (auto& row : warMatrix) row.resize(new_size, 0);
    warMatrix.resize(new_size, std::vector<int>(new_size, 0));
    for (auto& row : allianceMatrix) row.resize(new_size, false);
    allianceMatrix.resize(new_size, std::vector<bool>(new_size, false));
    for (auto& row : warStateMatrix) row.resize(new_size, WarState());
    warStateMatrix.resize(new_size, std::vector<WarState>(new_size, WarState()));
    for (auto& row : diplomacyMatrix) row.resize(new_size, Balance::DEFAULT_DIPLOMACY);
    diplomacyMatrix.resize(new_size, std::vector<double>(new_size, Balance::DEFAULT_DIPLOMACY));
}
