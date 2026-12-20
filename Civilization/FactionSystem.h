// ============================================================
// FactionSystem.h - FR-6A0 faction system entry points
//
// A1 scope: flags and trace header only. No faction formation,
// no events, no simulation effects.
// ============================================================
#ifndef CIVILIZATION_FACTIONSYSTEM_H
#define CIVILIZATION_FACTIONSYSTEM_H

#include <string>

namespace FactionSystem {

constexpr const char* kTraceFileName = "faction_trace.csv";
constexpr const char* kTraceHeader =
    "turn,faction_id,faction_name,charter,leader_id,leader_name,"
    "member_count,core_count,client_count,cohesion,legitimacy,"
    "power_share,active_action,event";

bool enabled();
bool trace_enabled();

std::string trace_path(const std::string& output_dir);
bool write_trace_header(const std::string& output_dir);

}  // namespace FactionSystem

#endif  // CIVILIZATION_FACTIONSYSTEM_H
