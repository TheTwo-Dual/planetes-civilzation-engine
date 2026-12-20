// ============================================================
// StateSerializers.h - ISerializable adapters for the System States
//
// Consistent with the Query side, each State keeps its plain struct
// shape and a small adapter moves it through a SnapshotWriter /
// SnapshotReader. This keeps serialization out of the state types
// themselves while every State still satisfies the ISerializable
// contract under its owning system.
// ============================================================
#ifndef CIVILIZATION_STATESERIALIZERS_H
#define CIVILIZATION_STATESERIALIZERS_H

#include <algorithm>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "contracts/ISerializable.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "MemoryUtils.h"

namespace snapshot_detail {

inline void write_int_vector(SnapshotWriter& out, const std::vector<int>& values) {
    out.write_u32(static_cast<uint32_t>(values.size()));
    for (int value : values) out.write_i64(value);
}

inline void read_int_vector(SnapshotReader& in, std::vector<int>& values) {
    values.clear();
    uint32_t count = in.read_u32();
    for (uint32_t i = 0; i < count; ++i) values.push_back(static_cast<int>(in.read_i64()));
}

inline void write_double_vector(SnapshotWriter& out, const std::vector<double>& values) {
    out.write_u32(static_cast<uint32_t>(values.size()));
    for (double value : values) out.write_double(value);
}

inline void read_double_vector(SnapshotReader& in, std::vector<double>& values) {
    values.clear();
    uint32_t count = in.read_u32();
    for (uint32_t i = 0; i < count; ++i) values.push_back(in.read_double());
}

inline void write_string_vector(SnapshotWriter& out, const std::vector<std::string>& values) {
    out.write_u32(static_cast<uint32_t>(values.size()));
    for (const std::string& value : values) out.write_string(value);
}

inline void read_string_vector(SnapshotReader& in, std::vector<std::string>& values) {
    values.clear();
    uint32_t count = in.read_u32();
    for (uint32_t i = 0; i < count; ++i) values.push_back(in.read_string());
}

inline void write_string_double_map(
    SnapshotWriter& out, const std::unordered_map<std::string, double>& values) {
    std::vector<std::pair<std::string, double>> sorted(values.begin(), values.end());
    std::sort(sorted.begin(), sorted.end(),
              [](const std::pair<std::string, double>& a,
                 const std::pair<std::string, double>& b) {
                  return a.first < b.first;
              });
    out.write_u32(static_cast<uint32_t>(sorted.size()));
    for (const auto& entry : sorted) {
        out.write_string(entry.first);
        out.write_double(entry.second);
    }
}

inline void read_string_double_map(
    SnapshotReader& in, std::unordered_map<std::string, double>& values) {
    values.clear();
    uint32_t count = in.read_u32();
    for (uint32_t i = 0; i < count; ++i) {
        const std::string key = in.read_string();
        values[key] = in.read_double();
    }
}

inline void write_string_double_map(
    SnapshotWriter& out, const std::map<std::string, double>& values) {
    out.write_u32(static_cast<uint32_t>(values.size()));
    for (const auto& entry : values) {
        out.write_string(entry.first);
        out.write_double(entry.second);
    }
}

inline void read_string_double_map(
    SnapshotReader& in, std::map<std::string, double>& values) {
    values.clear();
    uint32_t count = in.read_u32();
    for (uint32_t i = 0; i < count; ++i) {
        const std::string key = in.read_string();
        values[key] = in.read_double();
    }
}

inline void write_religion_map(
    SnapshotWriter& out, const std::map<ReligionType, double>& values) {
    std::vector<std::pair<int, double>> sorted;
    sorted.reserve(values.size());
    for (const auto& entry : values) {
        sorted.push_back(std::make_pair(static_cast<int>(entry.first), entry.second));
    }
    std::sort(sorted.begin(), sorted.end());
    out.write_u32(static_cast<uint32_t>(sorted.size()));
    for (const auto& entry : sorted) {
        out.write_i64(entry.first);
        out.write_double(entry.second);
    }
}

inline void read_religion_map(SnapshotReader& in,
                              std::map<ReligionType, double>& values) {
    values.clear();
    uint32_t count = in.read_u32();
    for (uint32_t i = 0; i < count; ++i) {
        const int key = static_cast<int>(in.read_i64());
        values[static_cast<ReligionType>(key)] = in.read_double();
    }
}

template <typename Enum>
inline void write_enum_vector(SnapshotWriter& out, const std::vector<Enum>& values) {
    out.write_u32(static_cast<uint32_t>(values.size()));
    for (Enum value : values) out.write_i64(static_cast<int64_t>(static_cast<int>(value)));
}

template <typename Enum>
inline void read_enum_vector(SnapshotReader& in, std::vector<Enum>& values) {
    values.clear();
    uint32_t count = in.read_u32();
    for (uint32_t i = 0; i < count; ++i)
        values.push_back(static_cast<Enum>(static_cast<int>(in.read_i64())));
}

inline void write_position(SnapshotWriter& out, const Position& pos) {
    out.write_i64(pos.x);
    out.write_i64(pos.y);
}

inline Position read_position(SnapshotReader& in) {
    int x = static_cast<int>(in.read_i64());
    int y = static_cast<int>(in.read_i64());
    return Position(x, y);
}

inline void write_memory_event(SnapshotWriter& out, const MemoryEvent& m) {
    out.write_i64(m.turn);
    out.write_i64(m.target_kingdom_id);
    out.write_string(m.target_name);
    out.write_string(m.description);
    out.write_double(m.emotion);
}

inline MemoryEvent read_memory_event(SnapshotReader& in) {
    MemoryEvent m;
    m.turn = static_cast<int>(in.read_i64());
    m.target_kingdom_id = static_cast<int>(in.read_i64());
    m.target_name = in.read_string();
    m.description = in.read_string();
    m.emotion = in.read_double();
    return m;
}

inline void write_commander(SnapshotWriter& out, const Commander& c) {
    out.write_string(c.name);
    out.write_i64(c.person_id);
    out.write_double(c.aggression);
    out.write_double(c.caution);
    out.write_i64(c.wins);
    out.write_i64(c.losses);
    out.write_u32(c.active ? 1u : 0u);
    out.write_i64(c.birth_turn);
    out.write_i64(c.death_turn);
    out.write_string(c.epithet);
    out.write_i64(c.battles_won);
    out.write_u32(static_cast<uint32_t>(c.memories.size()));
    for (const MemoryEvent& m : c.memories)
        write_memory_event(out, m);
    out.write_u32(c.is_commoner ? 1u : 0u);
}

inline Commander read_commander(SnapshotReader& in) {
    Commander c;
    c.name = in.read_string();
    c.person_id = static_cast<int>(in.read_i64());
    c.aggression = in.read_double();
    c.caution = in.read_double();
    c.wins = static_cast<int>(in.read_i64());
    c.losses = static_cast<int>(in.read_i64());
    c.active = in.read_u32() != 0;
    c.birth_turn = static_cast<int>(in.read_i64());
    c.death_turn = static_cast<int>(in.read_i64());
    c.epithet = in.read_string();
    c.battles_won = static_cast<int>(in.read_i64());
    c.memories.clear();
    uint32_t mem_count = in.read_u32();
    for (uint32_t i = 0; i < mem_count; ++i)
        c.memories.push_back(read_memory_event(in));
    trim_commander_memories(c);
    c.is_commoner = in.read_u32() != 0;
    return c;
}

inline void write_int_int_map(SnapshotWriter& out,
                              const std::map<int, int>& values) {
    out.write_u32(static_cast<uint32_t>(values.size()));
    for (const auto& entry : values) {
        out.write_i64(entry.first);
        out.write_i64(entry.second);
    }
}

inline void read_int_int_map(SnapshotReader& in, std::map<int, int>& values) {
    values.clear();
    uint32_t count = in.read_u32();
    for (uint32_t i = 0; i < count; ++i) {
        int key = static_cast<int>(in.read_i64());
        values[key] = static_cast<int>(in.read_i64());
    }
}

inline void write_int_double_map(SnapshotWriter& out,
                                 const std::map<int, double>& values) {
    std::vector<std::pair<int, double>> sorted(values.begin(), values.end());
    std::sort(sorted.begin(), sorted.end(),
              [](const std::pair<int, double>& a, const std::pair<int, double>& b) {
                  return a.first < b.first;
              });
    out.write_u32(static_cast<uint32_t>(sorted.size()));
    for (const auto& kv : sorted) {
        out.write_i64(kv.first);
        out.write_double(kv.second);
    }
}

inline void read_int_double_map(SnapshotReader& in,
                                std::map<int, double>& values) {
    values.clear();
    uint32_t count = in.read_u32();
    for (uint32_t i = 0; i < count; ++i) {
        int key = static_cast<int>(in.read_i64());
        values[key] = in.read_double();
    }
}

inline void write_need_double_map(SnapshotWriter& out,
                                 const std::map<NeedType, double>& values) {
    std::vector<std::pair<int, double>> items;
    items.reserve(values.size());
    for (const auto& kv : values) {
        items.push_back(std::make_pair(static_cast<int>(kv.first), kv.second));
    }
    std::sort(items.begin(), items.end(),
              [](const std::pair<int, double>& a, const std::pair<int, double>& b) {
                  return a.first < b.first;
              });
    out.write_u32(static_cast<uint32_t>(items.size()));
    for (const auto& item : items) {
        out.write_i64(item.first);
        out.write_double(item.second);
    }
}

inline void read_need_double_map(SnapshotReader& in,
                                std::map<NeedType, double>& values) {
    values.clear();
    uint32_t count = in.read_u32();
    for (uint32_t i = 0; i < count; ++i) {
        NeedType key = static_cast<NeedType>(static_cast<int>(in.read_i64()));
        values[key] = in.read_double();
    }
}

inline void write_person(SnapshotWriter& out, const Person& p) {
    out.write_i64(p.id);
    out.write_string(p.name);
    out.write_i64(p.kingdom_id);
    out.write_i64(p.age);
    out.write_u32(p.is_alive ? 1u : 0u);
    out.write_i64(p.birth_turn);
    out.write_i64(p.death_turn);
    write_need_double_map(out, p.satisfaction);
    write_need_double_map(out, p.preference);
    out.write_double(p.martial);
    out.write_double(p.education);
    out.write_double(p.pressure);
    out.write_double(p.inertia);
    out.write_u32(p.dangerous_rebel ? 1u : 0u);
    out.write_u32(p.merchant_supply_cut ? 1u : 0u);
    out.write_double(p.defeat_pressure);
    write_int_double_map(out, p.relations);
    write_int_double_map(out, p.kingdom_relations);
    out.write_u32(static_cast<uint32_t>(p.life_events.size()));
    for (const std::string& event : p.life_events) out.write_string(event);
    out.write_i64(p.father_id);
    out.write_i64(p.mother_id);
    out.write_u32(static_cast<uint32_t>(p.children_ids.size()));
    for (int child_id : p.children_ids) out.write_i64(child_id);
    out.write_i64(p.last_idle_turn);
    out.write_i64(p.last_action_turn);
    out.write_u32(p.adulthood_processed ? 1u : 0u);
    out.write_i64(p.settlement_id);
    out.write_i64(static_cast<int>(p.religion_type));
    out.write_double(p.loyalty);
    out.write_double(p.pref_raid);
    out.write_u32(static_cast<uint32_t>(p.memory_event_ids.size()));
    for (int event_id : p.memory_event_ids) out.write_i64(event_id);
    out.write_double(p.private_wealth);
    out.write_double(p.led_troops);
    out.write_i64(p.army_source_settlement_id);
    out.write_double(p.research_skill);
    out.write_u32(p.is_scholar ? 1u : 0u);
    write_string_vector(out, p.hidden_secrets);
    // CR-1: representative metadata appended after the legacy payload.
    out.write_u32(p.is_commoner_representative ? 1u : 0u);
    out.write_string(p.occupation);
    out.write_i64(p.family_size);
    // CR-2: psychology payload appended after the CR-1 metadata.
    out.write_i64(p.mood);
    write_string_vector(out, p.traumas);
    write_string_double_map(out, p.values);
    // CR-4: hidden revanchist pressure survives snapshots.
    out.write_double(p.revanchism);
    out.write_double(p.prestige);
    out.write_u32(p.is_commoner ? 1u : 0u);
    // FR-5A3: concrete religion identity appended after the legacy payload.
    out.write_i64(p.religion_id);
}

inline Person read_person(SnapshotReader& in) {
    Person p;
    p.id = static_cast<int>(in.read_i64());
    p.name = in.read_string();
    p.kingdom_id = static_cast<int>(in.read_i64());
    p.age = static_cast<int>(in.read_i64());
    p.is_alive = in.read_u32() != 0;
    p.birth_turn = static_cast<int>(in.read_i64());
    p.death_turn = static_cast<int>(in.read_i64());
    read_need_double_map(in, p.satisfaction);
    read_need_double_map(in, p.preference);
    p.martial = in.read_double();
    p.education = in.read_double();
    p.pressure = in.read_double();
    p.inertia = in.read_double();
    p.dangerous_rebel = in.read_u32() != 0;
    p.merchant_supply_cut = in.read_u32() != 0;
    p.defeat_pressure = in.read_double();
    read_int_double_map(in, p.relations);
    read_int_double_map(in, p.kingdom_relations);
    p.life_events.clear();
    uint32_t event_count = in.read_u32();
    for (uint32_t i = 0; i < event_count; ++i)
        p.life_events.push_back(in.read_string());
    p.father_id = static_cast<int>(in.read_i64());
    p.mother_id = static_cast<int>(in.read_i64());
    p.children_ids.clear();
    uint32_t child_count = in.read_u32();
    for (uint32_t i = 0; i < child_count; ++i)
        p.children_ids.push_back(static_cast<int>(in.read_i64()));
    p.last_idle_turn = static_cast<int>(in.read_i64());
    p.last_action_turn = static_cast<int>(in.read_i64());
    p.adulthood_processed = in.read_u32() != 0;
    p.settlement_id = static_cast<int>(in.read_i64());
    p.religion_type = static_cast<ReligionType>(in.read_i64());
    p.loyalty = in.read_double();
    p.pref_raid = in.read_double();
    p.memory_event_ids.clear();
    uint32_t memory_count = in.read_u32();
    for (uint32_t i = 0; i < memory_count; ++i)
        p.memory_event_ids.push_back(static_cast<int>(in.read_i64()));
    p.private_wealth = in.read_double();
    p.led_troops = in.read_double();
    p.army_source_settlement_id = static_cast<int>(in.read_i64());
    p.research_skill = in.read_double();
    p.is_scholar = in.read_u32() != 0;
    read_string_vector(in, p.hidden_secrets);
    p.is_commoner_representative = in.read_u32() != 0;
    p.occupation = in.read_string();
    p.family_size = static_cast<int>(in.read_i64());
    p.mood = static_cast<int>(in.read_i64());
    read_string_vector(in, p.traumas);
    read_string_double_map(in, p.values);
    p.revanchism = in.read_double();
    p.prestige = in.read_double();
    p.is_commoner = in.read_u32() != 0;
    p.religion_id = static_cast<int>(in.read_i64());
    return p;
}

inline void write_religion_instance(SnapshotWriter& out,
                                    const ReligionInstance& instance) {
    out.write_i64(instance.id);
    out.write_string(instance.name);
    out.write_string(instance.archetype_id);
    out.write_u32(static_cast<uint32_t>(instance.family));
    for (double value : instance.doctrine) out.write_double(value);
    for (double value : instance.birth_doctrine) out.write_double(value);
    out.write_i64(instance.parent_id);
    out.write_i64(instance.born_turn);
    out.write_i64(instance.founder_person_id);
    out.write_i64(instance.origin_city_id);
    out.write_i64(instance.origin_kingdom_id);
    out.write_u32(instance.is_heresy ? 1u : 0u);
    out.write_u32(instance.is_reform ? 1u : 0u);
    out.write_i64(instance.schism_pressure);
}

inline ReligionInstance read_religion_instance(SnapshotReader& in) {
    ReligionInstance instance;
    instance.id = static_cast<int>(in.read_i64());
    instance.name = in.read_string();
    instance.archetype_id = in.read_string();
    instance.family = static_cast<ReligionType>(in.read_u32());
    for (double& value : instance.doctrine) value = in.read_double();
    for (double& value : instance.birth_doctrine) value = in.read_double();
    instance.parent_id = static_cast<int>(in.read_i64());
    instance.born_turn = static_cast<int>(in.read_i64());
    instance.founder_person_id = static_cast<int>(in.read_i64());
    instance.origin_city_id = static_cast<int>(in.read_i64());
    instance.origin_kingdom_id = static_cast<int>(in.read_i64());
    instance.is_heresy = in.read_u32() != 0;
    instance.is_reform = in.read_u32() != 0;
    instance.schism_pressure = static_cast<int>(in.read_i64());
    return instance;
}

inline void write_faction_member(SnapshotWriter& out,
                                 const FactionMember& member) {
    out.write_i64(member.kingdom_id);
    out.write_u32(static_cast<uint32_t>(member.role));
    out.write_i64(member.joined_turn);
    out.write_double(member.loyalty);
    out.write_double(member.contribution);
    out.write_i64(member.last_vote_turn);
    out.write_i64(member.exit_cooldown_until);
    out.write_u32(member.suspended ? 1u : 0u);
    out.write_i64(member.exit_eval_count);
    out.write_i64(member.challenge_eval_count);
}

inline FactionMember read_faction_member(SnapshotReader& in) {
    FactionMember member;
    member.kingdom_id = static_cast<int>(in.read_i64());
    member.role = static_cast<FactionRole>(in.read_u32());
    member.joined_turn = static_cast<int>(in.read_i64());
    member.loyalty = in.read_double();
    member.contribution = in.read_double();
    member.last_vote_turn = static_cast<int>(in.read_i64());
    member.exit_cooldown_until = static_cast<int>(in.read_i64());
    member.suspended = in.read_u32() != 0;
    member.exit_eval_count = static_cast<int>(in.read_i64());
    member.challenge_eval_count = static_cast<int>(in.read_i64());
    return member;
}

inline void write_faction(SnapshotWriter& out, const Faction& faction) {
    out.write_i64(faction.id);
    out.write_string(faction.name);
    out.write_u32(static_cast<uint32_t>(faction.charter));
    out.write_u32(static_cast<uint32_t>(faction.status));
    out.write_i64(faction.founded_turn);
    out.write_i64(faction.dissolved_turn);
    out.write_i64(faction.leader_kingdom_id);
    out.write_u32(static_cast<uint32_t>(faction.members.size()));
    for (const FactionMember& member : faction.members) {
        write_faction_member(out, member);
    }
    for (double value : faction.culture_centroid) out.write_double(value);
    write_int_double_map(out, faction.religion_profile);
    out.write_double(faction.cohesion);
    out.write_double(faction.legitimacy);
    out.write_i64(faction.last_eval_turn);
    out.write_i64(faction.last_action_turn);
    out.write_i64(faction.active_action_id);
    out.write_i64(faction.dissolve_eval_count);
    out.write_u32(static_cast<uint32_t>(faction.recent_exit_turns.size()));
    for (int exit_turn : faction.recent_exit_turns) out.write_i64(exit_turn);
    out.write_string(faction.dissolution_reason);
}

inline Faction read_faction(SnapshotReader& in) {
    Faction faction;
    faction.id = static_cast<int>(in.read_i64());
    faction.name = in.read_string();
    faction.charter = static_cast<FactionCharter>(in.read_u32());
    faction.status = static_cast<FactionStatus>(in.read_u32());
    faction.founded_turn = static_cast<int>(in.read_i64());
    faction.dissolved_turn = static_cast<int>(in.read_i64());
    faction.leader_kingdom_id = static_cast<int>(in.read_i64());
    const uint32_t member_count = in.read_u32();
    faction.members.clear();
    faction.members.reserve(member_count);
    for (uint32_t i = 0; i < member_count; ++i) {
        faction.members.push_back(read_faction_member(in));
    }
    for (double& value : faction.culture_centroid) value = in.read_double();
    read_int_double_map(in, faction.religion_profile);
    faction.cohesion = in.read_double();
    faction.legitimacy = in.read_double();
    faction.last_eval_turn = static_cast<int>(in.read_i64());
    faction.last_action_turn = static_cast<int>(in.read_i64());
    faction.active_action_id = static_cast<int>(in.read_i64());
    faction.dissolve_eval_count = static_cast<int>(in.read_i64());
    faction.recent_exit_turns.clear();
    const uint32_t exit_count = in.read_u32();
    for (uint32_t i = 0; i < exit_count; ++i) {
        faction.recent_exit_turns.push_back(static_cast<int>(in.read_i64()));
    }
    faction.dissolution_reason = in.read_string();
    return faction;
}

inline void write_faction_action(SnapshotWriter& out,
                                 const FactionCommonAction& action) {
    out.write_i64(action.id);
    out.write_i64(action.faction_id);
    out.write_u32(static_cast<uint32_t>(action.type));
    out.write_u32(static_cast<uint32_t>(action.status));
    out.write_i64(action.proposer_kingdom_id);
    out.write_i64(action.target_kingdom_id);
    out.write_i64(action.start_turn);
    out.write_i64(action.expire_turn);
    out.write_double(action.support);
    out.write_double(action.cost);
    out.write_string(action.outcome);
}

inline FactionCommonAction read_faction_action(SnapshotReader& in) {
    FactionCommonAction action;
    action.id = static_cast<int>(in.read_i64());
    action.faction_id = static_cast<int>(in.read_i64());
    action.type = static_cast<FactionActionType>(in.read_u32());
    action.status = static_cast<FactionActionStatus>(in.read_u32());
    action.proposer_kingdom_id = static_cast<int>(in.read_i64());
    action.target_kingdom_id = static_cast<int>(in.read_i64());
    action.start_turn = static_cast<int>(in.read_i64());
    action.expire_turn = static_cast<int>(in.read_i64());
    action.support = in.read_double();
    action.cost = in.read_double();
    action.outcome = in.read_string();
    return action;
}

inline void write_artifact(SnapshotWriter& out, const Artifact& artifact) {
    out.write_i64(artifact.id);
    out.write_string(artifact.name);
    out.write_string(artifact.type);
    out.write_i64(artifact.current_owner_id);
    out.write_i64(artifact.creator_id);
    out.write_i64(artifact.kingdom_id);
    out.write_double(artifact.legitimacy_bonus);
    out.write_i64(artifact.blood_soaked);
    out.write_u32(artifact.is_destroyed ? 1u : 0u);
    out.write_u32(static_cast<uint32_t>(artifact.lore_events.size()));
    for (const std::string& event : artifact.lore_events) out.write_string(event);
}

inline Artifact read_artifact(SnapshotReader& in) {
    Artifact artifact;
    artifact.id = static_cast<int>(in.read_i64());
    artifact.name = in.read_string();
    artifact.type = in.read_string();
    artifact.current_owner_id = static_cast<int>(in.read_i64());
    artifact.creator_id = static_cast<int>(in.read_i64());
    artifact.kingdom_id = static_cast<int>(in.read_i64());
    artifact.legitimacy_bonus = in.read_double();
    artifact.blood_soaked = static_cast<int>(in.read_i64());
    artifact.is_destroyed = in.read_u32() != 0;
    artifact.lore_events.clear();
    uint32_t event_count = in.read_u32();
    for (uint32_t i = 0; i < event_count; ++i)
        artifact.lore_events.push_back(in.read_string());
    return artifact;
}

inline void write_cultural_work(SnapshotWriter& out, const CulturalWork& work) {
    out.write_i64(work.id);
    out.write_u32(static_cast<uint32_t>(work.type));
    out.write_string(work.title);
    out.write_i64(work.creator_id);
    out.write_i64(work.origin_kingdom_id);
    out.write_i64(work.city_id);
    out.write_i64(work.turn_created);
    out.write_double(work.cultural_weight);
    out.write_u32(work.is_destroyed ? 1u : 0u);
    out.write_i64(work.owner_kingdom_id);
    out.write_u32(static_cast<uint32_t>(work.origin_religion));
    out.write_string(work.origin_culture_key);
    write_int_vector(out, work.known_kingdom_ids);
    out.write_string(work.destruction_reason);
    out.write_string(work.city_name);
}

inline CulturalWork read_cultural_work(SnapshotReader& in) {
    CulturalWork work;
    work.id = static_cast<int>(in.read_i64());
    work.type = static_cast<WorkType>(in.read_u32());
    work.title = in.read_string();
    work.creator_id = static_cast<int>(in.read_i64());
    work.origin_kingdom_id = static_cast<int>(in.read_i64());
    work.city_id = static_cast<int>(in.read_i64());
    work.turn_created = static_cast<int>(in.read_i64());
    work.cultural_weight = in.read_double();
    work.is_destroyed = in.read_u32() != 0;
    work.owner_kingdom_id = static_cast<int>(in.read_i64());
    work.origin_religion = static_cast<ReligionType>(in.read_u32());
    work.origin_culture_key = in.read_string();
    read_int_vector(in, work.known_kingdom_ids);
    work.destruction_reason = in.read_string();
    work.city_name = in.read_string();
    return work;
}

inline void write_settlement(SnapshotWriter& out, const Settlement& s) {
    out.write_i64(s.id);
    write_position(out, s.pos);
    out.write_i64(s.population);
    out.write_i64(s.tier);  // 新增聚落等级
    out.write_u32(s.is_capital ? 1u : 0u);
    out.write_string(s.name);
    out.write_double(s.political_weight);
    out.write_double(s.military_weight);
    out.write_double(s.garrison);
    out.write_i64(s.support_arrival_turn);
    out.write_i64(s.support_source_settlement_id);
    write_enum_vector(out, s.buildings);
    write_int_vector(out, s.age_groups);

    std::vector<std::pair<int, int>> workers;
    workers.reserve(s.assigned_workers.size());
    for (const auto& kv : s.assigned_workers)
        workers.push_back(std::make_pair(static_cast<int>(kv.first), kv.second));
    std::sort(workers.begin(), workers.end());
    out.write_u32(static_cast<uint32_t>(workers.size()));
    for (const auto& kv : workers) {
        out.write_i64(kv.first);
        out.write_i64(kv.second);
    }

    out.write_i64(s.total_workers);
    write_enum_vector(out, s.construction_queue);
    write_int_vector(out, s.construction_progress);
    out.write_double(s.happiness);
    out.write_double(s.sanitation);
    out.write_i64(s.plague_timer);
    out.write_i64(s.plague_cooldown_until);
    out.write_i64(s.famine_cooldown_until);
    out.write_double(s.local_treasury);
    write_string_vector(out, s.local_issues);
    for (int i = 0; i < CULTURE_DIM; ++i) out.write_double(s.local_culture[i]);
    write_religion_map(out, s.local_religions);
    out.write_i64(s.culture_clash_cooldown_until);
    out.write_i64(s.last_action_turn);
    out.write_u32(s.is_besieged ? 1u : 0u);
    out.write_i64(s.besieged_by_kingdom_id);
    out.write_i64(s.siege_start_turn);
    out.write_i64(s.siege_parent_event_id);
    out.write_i64(s.siege_turns);
    out.write_i64(s.siege_initial_population);
    out.write_double(s.siege_remaining_food);
    out.write_i64(s.siege_last_tick_turn);
    out.write_u32(s.warlord_controlled ? 1u : 0u);
    out.write_i64(s.warlord_person_id);
    out.write_i64(s.mutiny_cooldown_until);
    out.write_u32(s.ruined ? 1u : 0u);
    out.write_double(s.rebuild_cost);
    out.write_i64(s.terrain_type);
    out.write_i64(s.occupied_until_turn);
    out.write_i64(s.former_owner_kingdom_id);
    out.write_double(s.occupation_resistance);
    out.write_i64(s.dominant_religion_id);
}

inline Settlement read_settlement(SnapshotReader& in) {
    Settlement s;
    s.id = static_cast<int>(in.read_i64());
    s.pos = read_position(in);
    s.population = static_cast<int>(in.read_i64());
    s.tier = static_cast<int>(in.read_i64());  // 新增聚落等级
    s.is_capital = in.read_u32() != 0;
    s.name = in.read_string();
    s.political_weight = in.read_double();
    s.military_weight = in.read_double();
    s.garrison = in.read_double();
    s.support_arrival_turn = static_cast<int>(in.read_i64());
    s.support_source_settlement_id = static_cast<int>(in.read_i64());
    read_enum_vector(in, s.buildings);
    read_int_vector(in, s.age_groups);

    s.assigned_workers.clear();
    uint32_t worker_count = in.read_u32();
    for (uint32_t i = 0; i < worker_count; ++i) {
        int key = static_cast<int>(in.read_i64());
        int value = static_cast<int>(in.read_i64());
        s.assigned_workers[static_cast<BuildingType>(key)] = value;
    }

    s.total_workers = static_cast<int>(in.read_i64());
    read_enum_vector(in, s.construction_queue);
    read_int_vector(in, s.construction_progress);
    s.happiness = in.read_double();
    s.sanitation = in.read_double();
    s.plague_timer = static_cast<int>(in.read_i64());
    s.plague_cooldown_until = static_cast<int>(in.read_i64());
    s.famine_cooldown_until = static_cast<int>(in.read_i64());
    s.local_treasury = in.read_double();
    read_string_vector(in, s.local_issues);
    for (int i = 0; i < CULTURE_DIM; ++i) s.local_culture[i] = in.read_double();
    read_religion_map(in, s.local_religions);
    s.culture_clash_cooldown_until = static_cast<int>(in.read_i64());
    s.last_action_turn = static_cast<int>(in.read_i64());
    s.is_besieged = in.read_u32() != 0;
    s.besieged_by_kingdom_id = static_cast<int>(in.read_i64());
    s.siege_start_turn = static_cast<int>(in.read_i64());
    s.siege_parent_event_id = static_cast<int>(in.read_i64());
    s.siege_turns = static_cast<int>(in.read_i64());
    s.siege_initial_population = static_cast<int>(in.read_i64());
    s.siege_remaining_food = in.read_double();
    s.siege_last_tick_turn = static_cast<int>(in.read_i64());
    s.warlord_controlled = in.read_u32() != 0;
    s.warlord_person_id = static_cast<int>(in.read_i64());
    s.mutiny_cooldown_until = static_cast<int>(in.read_i64());
    s.ruined = in.read_u32() != 0;
    s.rebuild_cost = in.read_double();
    s.terrain_type = static_cast<int>(in.read_i64());
    s.occupied_until_turn = static_cast<int>(in.read_i64());
    s.former_owner_kingdom_id = static_cast<int>(in.read_i64());
    s.occupation_resistance = in.read_double();
    s.dominant_religion_id = static_cast<int>(in.read_i64());
    return s;
}

inline void write_int_set(SnapshotWriter& out, const std::set<int>& values) {
    std::vector<int> sorted(values.begin(), values.end());
    std::sort(sorted.begin(), sorted.end());
    write_int_vector(out, sorted);
}

inline void read_int_set(SnapshotReader& in, std::set<int>& values) {
    std::vector<int> sorted;
    read_int_vector(in, sorted);
    values.clear();
    for (int value : sorted) values.insert(value);
}

inline void write_trade_route(SnapshotWriter& out, const TradeRoute& route) {
    out.write_i64(route.id);
    out.write_i64(route.city_a);
    out.write_i64(route.city_b);
    out.write_string(route.name);
    out.write_double(route.wealth);
    out.write_u32(route.is_active ? 1u : 0u);
}

inline TradeRoute read_trade_route(SnapshotReader& in) {
    TradeRoute route;
    route.id = static_cast<int>(in.read_i64());
    route.city_a = static_cast<int>(in.read_i64());
    route.city_b = static_cast<int>(in.read_i64());
    route.name = in.read_string();
    route.wealth = in.read_double();
    route.is_active = in.read_u32() != 0;
    return route;
}

inline void write_caravan(SnapshotWriter& out, const Caravan& caravan) {
    out.write_i64(caravan.id);
    out.write_i64(caravan.route_id);
    out.write_i64(caravan.owner_kingdom);
    out.write_double(caravan.cargo_value);
    out.write_i64(caravan.progress);
}

inline Caravan read_caravan(SnapshotReader& in) {
    Caravan caravan;
    caravan.id = static_cast<int>(in.read_i64());
    caravan.route_id = static_cast<int>(in.read_i64());
    caravan.owner_kingdom = static_cast<int>(in.read_i64());
    caravan.cargo_value = in.read_double();
    caravan.progress = static_cast<int>(in.read_i64());
    return caravan;
}

} // namespace snapshot_detail

class ScriptVarStateSerializer : public ISerializable {
public:
    explicit ScriptVarStateSerializer(std::map<std::string, double>& state)
        : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        snapshot_detail::write_string_double_map(out, state_);
    }

    void deserialize_from(SnapshotReader& in) override {
        snapshot_detail::read_string_double_map(in, state_);
    }

private:
    std::map<std::string, double>& state_;
};

class PopulationStateSerializer : public ISerializable {
public:
    explicit PopulationStateSerializer(PopulationState& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_double(state_.food);
        out.write_i64(state_.max_population);
        out.write_double(state_.sanitation);
        out.write_i64(state_.plague_timer);
        out.write_double(state_.literacy);  // 新增识字率
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.food = in.read_double();
        state_.max_population = static_cast<int>(in.read_i64());
        state_.sanitation = in.read_double();
        state_.plague_timer = static_cast<int>(in.read_i64());
        state_.literacy = in.read_double();  // 新增识字率
    }

private:
    PopulationState& state_;
};

class EconomyStateSerializer : public ISerializable {
public:
    explicit EconomyStateSerializer(EconomyState& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_double(state_.treasury);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.treasury = in.read_double();
    }

private:
    EconomyState& state_;
};

class PoliticsStateSerializer : public ISerializable {
public:
    explicit PoliticsStateSerializer(PoliticsState& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_double(state_.stability);
        out.write_double(state_.tax_rate);
        out.write_double(state_.cohesion);
        out.write_double(state_.legitimacy);
        out.write_u32(static_cast<uint32_t>(state_.gov_type));
        out.write_u32(static_cast<uint32_t>(state_.religion_type));
        out.write_u32(state_.has_heresy ? 1u : 0u);
        out.write_double(state_.noble_power);
        out.write_double(state_.merchant_power);
        out.write_double(state_.clergy_power);
        out.write_double(state_.counter_intel);
        out.write_double(state_.pending_tax_rate);
        out.write_double(state_.pending_tax_old_rate);
        out.write_i64(state_.pending_tax_turns);
        out.write_i64(state_.pending_tax_required);
        out.write_i64(state_.pending_policy);
        out.write_i64(state_.pending_policy_old);
        out.write_i64(state_.pending_policy_turns);
        out.write_i64(state_.pending_policy_required);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.stability = in.read_double();
        state_.tax_rate = in.read_double();
        state_.cohesion = in.read_double();
        state_.legitimacy = in.read_double();
        state_.gov_type = static_cast<GovernmentType>(in.read_u32());
        state_.religion_type = static_cast<ReligionType>(in.read_u32());
        state_.has_heresy = in.read_u32() != 0;
        state_.noble_power = in.read_double();
        state_.merchant_power = in.read_double();
        state_.clergy_power = in.read_double();
        state_.counter_intel = in.read_double();
        state_.pending_tax_rate = in.read_double();
        state_.pending_tax_old_rate = in.read_double();
        state_.pending_tax_turns = static_cast<int>(in.read_i64());
        state_.pending_tax_required = static_cast<int>(in.read_i64());
        state_.pending_policy = static_cast<int>(in.read_i64());
        state_.pending_policy_old = static_cast<int>(in.read_i64());
        state_.pending_policy_turns = static_cast<int>(in.read_i64());
        state_.pending_policy_required = static_cast<int>(in.read_i64());
    }

private:
    PoliticsState& state_;
};

class KingdomReligionStateSerializer : public ISerializable {
public:
    explicit KingdomReligionStateSerializer(Kingdom& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_i64(state_.official_religion_id);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.official_religion_id = static_cast<int>(in.read_i64());
    }

private:
    Kingdom& state_;
};

class WarDomainStateSerializer : public ISerializable {
public:
    explicit WarDomainStateSerializer(WarDomainState& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_i64(state_.timer);
        out.write_i64(state_.peace_timer);
        out.write_i64(state_.total_wars);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.timer = static_cast<int>(in.read_i64());
        state_.peace_timer = static_cast<int>(in.read_i64());
        state_.total_wars = static_cast<int>(in.read_i64());
    }

private:
    WarDomainState& state_;
};

class DiplomacyStateSerializer : public ISerializable {
public:
    explicit DiplomacyStateSerializer(DiplomacyState& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        snapshot_detail::write_int_vector(out, state_.allies);
        out.write_double(state_.espionage_points);
    }

    void deserialize_from(SnapshotReader& in) override {
        snapshot_detail::read_int_vector(in, state_.allies);
        state_.espionage_points = in.read_double();
    }

private:
    DiplomacyState& state_;
};

class CultureStateSerializer : public ISerializable {
public:
    explicit CultureStateSerializer(CultureState& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        for (double value : state_.values) out.write_double(value);
    }

    void deserialize_from(SnapshotReader& in) override {
        for (size_t i = 0; i < state_.values.size(); ++i)
            state_.values[i] = in.read_double();
    }

private:
    CultureState& state_;
};

class TechStateSerializer : public ISerializable {
public:
    explicit TechStateSerializer(TechState& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_double(state_.level);
        snapshot_detail::write_enum_vector(out, state_.owned);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.level = in.read_double();
        snapshot_detail::read_enum_vector(in, state_.owned);
    }

private:
    TechState& state_;
};

class MilitaryStateSerializer : public ISerializable {
public:
    explicit MilitaryStateSerializer(MilitaryState& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_double(state_.infantry);
        out.write_double(state_.cavalry);
        out.write_double(state_.archers);
        out.write_u32(static_cast<uint32_t>(state_.commanders.size()));
        for (const Commander& c : state_.commanders)
            snapshot_detail::write_commander(out, c);
        out.write_double(state_.corruption_penalty);
        out.write_i64(state_.unpaid_turns);
        out.write_double(state_.morale);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.infantry = in.read_double();
        state_.cavalry = in.read_double();
        state_.archers = in.read_double();
        state_.commanders.clear();
        uint32_t count = in.read_u32();
        for (uint32_t i = 0; i < count; ++i)
            state_.commanders.push_back(snapshot_detail::read_commander(in));
        state_.corruption_penalty = in.read_double();
        state_.unpaid_turns = static_cast<int>(in.read_i64());
        state_.morale = in.read_double();
    }

private:
    MilitaryState& state_;
};

class TerritoryStateSerializer : public ISerializable {
public:
    explicit TerritoryStateSerializer(TerritoryState& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_u32(static_cast<uint32_t>(state_.settlements.size()));
        for (const Settlement& s : state_.settlements)
            snapshot_detail::write_settlement(out, s);
        snapshot_detail::write_int_set(out, state_.tiles);
        out.write_i64(state_.max_territory_size);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.settlements.clear();
        uint32_t count = in.read_u32();
        for (uint32_t i = 0; i < count; ++i)
            state_.settlements.push_back(snapshot_detail::read_settlement(in));
        snapshot_detail::read_int_set(in, state_.tiles);
        state_.max_territory_size = static_cast<int>(in.read_i64());
    }

private:
    TerritoryState& state_;
};

class PersonSerializer : public ISerializable {
public:
    explicit PersonSerializer(Person& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        snapshot_detail::write_person(out, state_);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_ = snapshot_detail::read_person(in);
    }

private:
    Person& state_;
};

class PersonRegistrySerializer : public ISerializable {
public:
    explicit PersonRegistrySerializer(std::vector<Person>& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_u32(static_cast<uint32_t>(state_.size()));
        for (const Person& person : state_) snapshot_detail::write_person(out, person);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.clear();
        uint32_t count = in.read_u32();
        for (uint32_t i = 0; i < count; ++i)
            state_.push_back(snapshot_detail::read_person(in));
    }

private:
    std::vector<Person>& state_;
};

class ReligionInstanceSerializer : public ISerializable {
public:
    explicit ReligionInstanceSerializer(ReligionInstance& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        snapshot_detail::write_religion_instance(out, state_);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_ = snapshot_detail::read_religion_instance(in);
    }

private:
    ReligionInstance& state_;
};

class ReligionInstanceRegistrySerializer : public ISerializable {
public:
    explicit ReligionInstanceRegistrySerializer(
        std::vector<ReligionInstance>& state)
        : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_u32(static_cast<uint32_t>(state_.size()));
        for (const ReligionInstance& instance : state_) {
            snapshot_detail::write_religion_instance(out, instance);
        }
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.clear();
        uint32_t count = in.read_u32();
        for (uint32_t i = 0; i < count; ++i) {
            state_.push_back(snapshot_detail::read_religion_instance(in));
        }
    }

private:
    std::vector<ReligionInstance>& state_;
};

class ReligionContextSerializer : public ISerializable {
public:
    explicit ReligionContextSerializer(GameContext& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_i64(state_.next_religion_id);
        out.write_u32(static_cast<uint32_t>(state_.religion_instances.size()));
        for (const ReligionInstance& instance : state_.religion_instances) {
            snapshot_detail::write_religion_instance(out, instance);
        }
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.next_religion_id = static_cast<int>(in.read_i64());
        state_.religion_instances.clear();
        uint32_t count = in.read_u32();
        for (uint32_t i = 0; i < count; ++i) {
            state_.religion_instances.push_back(
                snapshot_detail::read_religion_instance(in));
        }
    }

private:
    GameContext& state_;
};

class FactionContextSerializer : public ISerializable {
public:
    explicit FactionContextSerializer(GameContext& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_i64(state_.next_faction_id);
        out.write_u32(static_cast<uint32_t>(state_.factions.size()));
        for (const Faction& faction : state_.factions) {
            snapshot_detail::write_faction(out, faction);
        }
        out.write_i64(state_.next_faction_action_id);
        out.write_u32(static_cast<uint32_t>(state_.faction_actions.size()));
        for (const FactionCommonAction& action : state_.faction_actions) {
            snapshot_detail::write_faction_action(out, action);
        }
        snapshot_detail::write_int_int_map(out, state_.faction_join_cooldown_until);
    }

    void deserialize_from(SnapshotReader& in) override {
        deserialize_from_version(in, kSnapshotSchemaVersion);
    }

    // Schema 40 has no faction payload. Reading an old snapshot yields an
    // empty faction context instead of trying to consume bytes that are absent.
    void deserialize_from_version(SnapshotReader& in, uint32_t version) {
        if (version < 41u) {
            state_.factions.clear();
            state_.next_faction_id = 1;
            state_.faction_actions.clear();
            state_.next_faction_action_id = 1;
            state_.faction_join_cooldown_until.clear();
            return;
        }
        state_.next_faction_id = static_cast<int>(in.read_i64());
        state_.factions.clear();
        uint32_t faction_count = in.read_u32();
        for (uint32_t i = 0; i < faction_count; ++i) {
            state_.factions.push_back(snapshot_detail::read_faction(in));
        }
        state_.next_faction_action_id = static_cast<int>(in.read_i64());
        state_.faction_actions.clear();
        uint32_t action_count = in.read_u32();
        for (uint32_t i = 0; i < action_count; ++i) {
            state_.faction_actions.push_back(
                snapshot_detail::read_faction_action(in));
        }
        snapshot_detail::read_int_int_map(in, state_.faction_join_cooldown_until);
    }

private:
    GameContext& state_;
};

class ArtifactSerializer : public ISerializable {
public:
    explicit ArtifactSerializer(Artifact& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        snapshot_detail::write_artifact(out, state_);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_ = snapshot_detail::read_artifact(in);
    }

private:
    Artifact& state_;
};

class ArtifactRegistrySerializer : public ISerializable {
public:
    explicit ArtifactRegistrySerializer(std::vector<Artifact>& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_u32(static_cast<uint32_t>(state_.size()));
        for (const Artifact& artifact : state_)
            snapshot_detail::write_artifact(out, artifact);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.clear();
        uint32_t count = in.read_u32();
        for (uint32_t i = 0; i < count; ++i)
            state_.push_back(snapshot_detail::read_artifact(in));
    }

private:
    std::vector<Artifact>& state_;
};

class CulturalWorkSerializer : public ISerializable {
public:
    explicit CulturalWorkSerializer(CulturalWork& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        snapshot_detail::write_cultural_work(out, state_);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_ = snapshot_detail::read_cultural_work(in);
    }

private:
    CulturalWork& state_;
};

class CulturalWorkRegistrySerializer : public ISerializable {
public:
    explicit CulturalWorkRegistrySerializer(std::vector<CulturalWork>& state)
        : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_u32(static_cast<uint32_t>(state_.size()));
        for (const CulturalWork& work : state_)
            snapshot_detail::write_cultural_work(out, work);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.clear();
        uint32_t count = in.read_u32();
        for (uint32_t i = 0; i < count; ++i)
            state_.push_back(snapshot_detail::read_cultural_work(in));
    }

private:
    std::vector<CulturalWork>& state_;
};

class TradeRouteRegistrySerializer : public ISerializable {
public:
    explicit TradeRouteRegistrySerializer(std::vector<TradeRoute>& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_u32(static_cast<uint32_t>(state_.size()));
        for (const TradeRoute& route : state_) snapshot_detail::write_trade_route(out, route);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.clear();
        uint32_t count = in.read_u32();
        for (uint32_t i = 0; i < count; ++i) state_.push_back(snapshot_detail::read_trade_route(in));
    }

private:
    std::vector<TradeRoute>& state_;
};

namespace snapshot_detail {

inline void write_event(SnapshotWriter& out, const EventRecord& event) {
    out.write_i64(event.id);
    out.write_i64(event.event_id);
    out.write_i64(event.parent_event_id);
    out.write_string(event.name);
    out.write_i64(event.turn);
    out.write_string(event.timestamp);
    out.write_u32(static_cast<uint32_t>(event.type));
    out.write_i64(event.primary_kingdom_id);
    write_int_vector(out, event.involved_kingdom_ids);
    out.write_string(event.description);
    out.write_u32(event.is_international ? 1u : 0u);
    out.write_i64(event.x);
    out.write_i64(event.y);
}

inline EventRecord read_event(SnapshotReader& in) {
    EventRecord event;
    event.id = static_cast<int>(in.read_i64());
    event.event_id = static_cast<int>(in.read_i64());
    event.parent_event_id = static_cast<int>(in.read_i64());
    event.name = in.read_string();
    event.turn = static_cast<int>(in.read_i64());
    event.timestamp = in.read_string();
    event.type = static_cast<EventType>(in.read_u32());
    event.primary_kingdom_id = static_cast<int>(in.read_i64());
    read_int_vector(in, event.involved_kingdom_ids);
    event.description = in.read_string();
    event.is_international = in.read_u32() != 0;
    event.x = static_cast<int>(in.read_i64());
    event.y = static_cast<int>(in.read_i64());
    return event;
}

}  // namespace snapshot_detail

class EventLogSerializer : public ISerializable {
public:
    explicit EventLogSerializer(std::vector<EventRecord>& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_u32(static_cast<uint32_t>(state_.size()));
        for (const EventRecord& event : state_) snapshot_detail::write_event(out, event);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.clear();
        uint32_t count = in.read_u32();
        for (uint32_t i = 0; i < count; ++i) {
            state_.push_back(snapshot_detail::read_event(in));
        }
    }

private:
    std::vector<EventRecord>& state_;
};

class CaravanRegistrySerializer : public ISerializable {
public:
    explicit CaravanRegistrySerializer(std::vector<Caravan>& state) : state_(state) {}

    uint32_t schema_version() const override { return kSnapshotSchemaVersion; }

    void serialize_into(SnapshotWriter& out) const override {
        out.write_u32(static_cast<uint32_t>(state_.size()));
        for (const Caravan& caravan : state_) snapshot_detail::write_caravan(out, caravan);
    }

    void deserialize_from(SnapshotReader& in) override {
        state_.clear();
        uint32_t count = in.read_u32();
        for (uint32_t i = 0; i < count; ++i) state_.push_back(snapshot_detail::read_caravan(in));
    }

private:
    std::vector<Caravan>& state_;
};

#endif // CIVILIZATION_STATESERIALIZERS_H
