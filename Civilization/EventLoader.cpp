// ============================================================
// EventLoader.cpp - 极简 key=value / [event] 事件表解析器
// ============================================================
#include "EventLoader.h"

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include <unistd.h>

#include "DataRegistry.h"
#include "EventSystem.h"

namespace {

std::string trim(const std::string& text) {
    const std::string whitespace = " \t\r\n";
    const size_t first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) return "";
    const size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
}

std::string lower_ascii(const std::string& text) {
    std::string out = text;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

bool parse_double(const std::string& text, double& value) {
    if (text.empty()) return false;
    char* end = nullptr;
    errno = 0;
    const double parsed = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || errno == ERANGE || !std::isfinite(parsed)) return false;
    while (*end != '\0' && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) ++end;
    if (*end != '\0') return false;
    value = parsed;
    return true;
}

bool parse_int(const std::string& text, int& value) {
    if (text.empty()) return false;
    char* end = nullptr;
    errno = 0;
    const long parsed = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || errno == ERANGE || parsed < INT_MIN || parsed > INT_MAX) return false;
    while (*end != '\0' && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) ++end;
    if (*end != '\0') return false;
    value = static_cast<int>(parsed);
    return true;
}

bool known_condition_stat(const std::string& stat) {
    return stat == "population" || stat == "sanitation" || stat == "gold" ||
           stat == "stability" || stat == "food" || stat == "army" ||
           stat == "tech_level" || stat == "civilization_level" || stat == "tax_rate" ||
           stat == "person_pressure";
}

bool known_effect_key(const std::string& key) {
    return key == "population_pct" || key == "population" ||
           key == "pressure_bonus" || key == "research_pct" ||
           key == "sat_wealth_bonus" || key == "gold_pct" || key == "gold" ||
           key == "stability" || key == "food" || key == "sanitation" || key == "army";
}

std::string condition_op(const std::string& suffix) {
    if (suffix == "gt") return ">";
    if (suffix == "ge") return ">=";
    if (suffix == "lt") return "<";
    if (suffix == "le") return "<=";
    if (suffix == "eq") return "==";
    if (suffix == "ne") return "!=";
    return "";
}

EventType parse_event_type(const std::string& text, bool& ok) {
    const std::string t = lower_ascii(text);
    ok = true;
    if (t == "political") return EventType::POLITICAL;
    if (t == "economic") return EventType::ECONOMIC;
    if (t == "social") return EventType::SOCIAL;
    if (t == "disaster") return EventType::DISASTER;
    if (t == "international") return EventType::INTERNATIONAL;
    if (t == "war") return EventType::WAR;
    if (t == "foundation") return EventType::FOUNDATION;
    if (t == "extinction") return EventType::EXTINCTION;
    if (t == "road") return EventType::ROAD;
    if (t == "cultural") return EventType::CULTURAL;
    if (t == "technological" || t == "tech") return EventType::TECHNOLOGICAL;
    if (t == "religious") return EventType::RELIGIOUS;
    if (t == "migration") return EventType::MIGRATION;
    ok = false;
    return EventType::SOCIAL;
}

std::string executable_directory() {
    char buffer[4096];
    const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (length <= 0) return "";
    buffer[length] = '\0';
    const std::string path(buffer);
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

void append_event(EventTemplate& ev, const std::string& id, bool has_id,
                  bool has_narrative, bool has_narrative_key, int start_line,
                  std::vector<EventTemplate>& loaded,
                  std::set<std::string>& seen_ids) {
    if (!has_id || id.empty()) {
        std::cerr << "[EventLoader] line " << start_line << ": missing id; event skipped" << std::endl;
        return;
    }
    if ((!has_narrative || ev.narrative.empty()) &&
        (!has_narrative_key || ev.narrative_key.empty())) {
        std::cerr << "[EventLoader] event '" << id
                  << "': missing narrative/narrative_key; event skipped" << std::endl;
        return;
    }
    if (!ev.valid) {
        std::cerr << "[EventLoader] event '" << id << "': invalid condition/effect; event skipped" << std::endl;
        return;
    }
    if (!seen_ids.insert(id).second) {
        std::cerr << "[EventLoader] duplicate event id '" << id << "'; later definition skipped" << std::endl;
        return;
    }
    ev.id = 10000 + static_cast<int>(loaded.size());
    ev.script_id = id;
    ev.name = id;
    ev.message = ev.narrative.empty() ? ev.narrative_key : ev.narrative;
    ev.scope = "story";
    ev.probability = 1.0;
    ev.record = true;
    ev.is_story = true;
    loaded.push_back(ev);
}

bool parse_file(const std::string& path, std::vector<EventTemplate>& loaded) {
    std::ifstream input(path.c_str());
    if (!input.is_open()) return false;

    std::set<std::string> seen_ids;
    EventTemplate current;
    bool in_event = false;
    bool has_id = false;
    bool has_narrative = false;
    bool has_narrative_key = false;
    int start_line = 0;
    std::string current_id;

    auto reset_current = [&]() {
        current = EventTemplate();
        current.type = EventType::SOCIAL;
        current.probability = 1.0;
        current.scope = "story";
        current.record = true;
        has_id = false;
        has_narrative = false;
        has_narrative_key = false;
        current_id.clear();
    };

    auto finish_current = [&]() {
        if (in_event) append_event(current, current_id, has_id, has_narrative,
                                   has_narrative_key, start_line, loaded, seen_ids);
        reset_current();
    };

    std::string line;
    bool first_line = true;
    int line_no = 0;
    while (std::getline(input, line)) {
        ++line_no;
        if (first_line) {
            first_line = false;
            if (line.size() >= 3 &&
                static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB &&
                static_cast<unsigned char>(line[2]) == 0xBF) {
                line.erase(0, 3);
            }
        }
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;

        if (line == "[event]" || line == "[EVENT]") {
            finish_current();
            in_event = true;
            start_line = line_no;
            reset_current();
            continue;
        }
        if (!in_event) {
            std::cerr << "[EventLoader] line " << line_no
                      << ": key outside [event] section ignored" << std::endl;
            continue;
        }

        const size_t equals = line.find('=');
        if (equals == std::string::npos) {
            std::cerr << "[EventLoader] line " << line_no << ": missing '='; line ignored" << std::endl;
            continue;
        }
        const std::string key = lower_ascii(trim(line.substr(0, equals)));
        const std::string value = trim(line.substr(equals + 1));
        if (key.empty()) {
            std::cerr << "[EventLoader] line " << line_no << ": empty key; line ignored" << std::endl;
            continue;
        }

        if (key == "id") {
            current_id = value;
            has_id = !current_id.empty();
        } else if (key == "narrative") {
            current.narrative = value;
            has_narrative = !value.empty();
        } else if (key == "narrative_key") {
            current.narrative_key = value;
            has_narrative_key = !value.empty();
        } else if (key == "min_turn") {
            int parsed = 0;
            if (parse_int(value, parsed) && parsed >= 0) current.min_turn = parsed;
            else std::cerr << "[EventLoader] event '" << current_id
                           << "': invalid min_turn='" << value << "'; using 0" << std::endl;
        } else if (key == "cooldown") {
            int parsed = 0;
            if (parse_int(value, parsed) && parsed >= 0) current.cooldown = parsed;
            else std::cerr << "[EventLoader] event '" << current_id
                           << "': invalid cooldown='" << value << "'; using 0" << std::endl;
        } else if (key == "probability") {
            double parsed = 0.0;
            if (parse_double(value, parsed) && parsed >= 0.0 && parsed <= 1.0) {
                current.probability = parsed;
            } else {
                std::cerr << "[EventLoader] event '" << current_id
                          << "': invalid probability='" << value << "'; using 1.0" << std::endl;
            }
        } else if (key == "type") {
            bool ok = false;
            const EventType type = parse_event_type(value, ok);
            if (ok) current.type = type;
            else std::cerr << "[EventLoader] event '" << current_id
                           << "': unknown type='" << value << "'; using social" << std::endl;
        } else if (key.compare(0, 10, "condition_") == 0) {
            const std::string rest = key.substr(10);
            const size_t split = rest.rfind('_');
            const std::string stat = split == std::string::npos ? rest : rest.substr(0, split);
            const std::string op = split == std::string::npos ? "" : condition_op(rest.substr(split + 1));
            double parsed = 0.0;
            if (op.empty() || !known_condition_stat(stat) || !parse_double(value, parsed)) {
                std::cerr << "[EventLoader] event '" << current_id
                          << "': invalid condition key '" << key << "'" << std::endl;
                current.valid = false;
            } else {
                current.story_conditions.emplace_back(stat, op, parsed);
            }
        } else if (key.compare(0, 7, "effect_") == 0) {
            const std::string effect_key = key.substr(7);
            double parsed = 0.0;
            if (!known_effect_key(effect_key) || !parse_double(value, parsed)) {
                std::cerr << "[EventLoader] event '" << current_id
                          << "': invalid effect key '" << key << "'" << std::endl;
                current.valid = false;
            } else {
                current.story_effects.emplace_back(effect_key, parsed);
            }
        } else {
            std::cerr << "[EventLoader] event '" << current_id
                      << "': unknown key '" << key << "' ignored" << std::endl;
        }
    }

    finish_current();
    return true;
}

}  // namespace

void clear_story_events() {
    globalEventTemplates.erase(
        std::remove_if(globalEventTemplates.begin(), globalEventTemplates.end(),
                       [](const EventTemplate& ev) { return ev.is_story; }),
        globalEventTemplates.end());
}

bool load_story_events_file(const std::string& path) {
    clear_story_events();
    reset_event_cooldowns();

    std::vector<EventTemplate> loaded;
    if (!parse_file(path, loaded)) {
        std::cerr << "[EventLoader] cannot open events file '" << path
                  << "'; continuing without external story events" << std::endl;
        return false;
    }
    globalEventTemplates.insert(globalEventTemplates.end(), loaded.begin(), loaded.end());
    if (loaded.empty()) {
        std::cerr << "[EventLoader] '" << path
                  << "' contains no valid [event] entries" << std::endl;
    } else {
        std::cout << "[EventLoader] loaded " << loaded.size()
                  << " story event(s) from " << path << std::endl;
    }
    return true;
}

bool load_story_events_default() {
    clear_story_events();
    reset_event_cooldowns();

    std::vector<std::string> paths;
    const char* env_path = std::getenv("CIV_EVENTS_PATH");
    if (env_path != nullptr && env_path[0] != '\0') paths.push_back(env_path);
    paths.push_back("data/events.txt");
    paths.push_back("../data/events.txt");
    const std::string exe_dir = executable_directory();
    if (!exe_dir.empty()) {
        paths.push_back(exe_dir + "/data/events.txt");
        paths.push_back(exe_dir + "/../data/events.txt");
    }

    for (const std::string& path : paths) {
        std::vector<EventTemplate> loaded;
        if (!parse_file(path, loaded)) continue;
        globalEventTemplates.insert(globalEventTemplates.end(), loaded.begin(), loaded.end());
        if (loaded.empty()) {
            std::cerr << "[EventLoader] '" << path
                      << "' contains no valid [event] entries" << std::endl;
        } else {
            std::cout << "[EventLoader] loaded " << loaded.size()
                      << " story event(s) from " << path << std::endl;
        }
        return true;
    }

    std::cerr << "[EventLoader] events.txt not found; continuing without external story events"
              << std::endl;
    return false;
}
