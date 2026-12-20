#include "FactionSystem.h"

#include <fstream>

#include "Common.h"

namespace FactionSystem {

bool enabled() {
    return optional_feature_enabled("CIV_FACTIONS");
}

bool trace_enabled() {
    return enabled() && optional_feature_enabled("CIV_FACTION_TRACE");
}

std::string trace_path(const std::string& output_dir) {
    if (output_dir.empty()) return kTraceFileName;
    return output_dir + "/" + kTraceFileName;
}

bool write_trace_header(const std::string& output_dir) {
    if (!trace_enabled()) return false;
    std::ofstream out(trace_path(output_dir), std::ios::out | std::ios::trunc);
    if (!out) return false;
    out << kTraceHeader << "\n";
    out.flush();
    return out.good();
}

}  // namespace FactionSystem
