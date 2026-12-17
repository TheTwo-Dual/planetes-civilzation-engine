#include "CultureData.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "Common.h"
#include "Kingdom.h"

namespace {

std::vector<CultureDefinition> g_cultures;

std::string trim(const std::string& value) {
    size_t begin = 0;
    while (begin < value.size() && std::isspace(static_cast<unsigned char>(value[begin]))) ++begin;
    size_t end = value.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) --end;
    return value.substr(begin, end - begin);
}

double parse_double(const std::string& text, double fallback) {
    try {
        size_t used = 0;
        const double value = std::stod(text, &used);
        return used == 0 ? fallback : value;
    } catch (...) {
        return fallback;
    }
}

std::vector<std::string> split_list(const std::string& text) {
    std::vector<std::string> result;
    std::string item;
    std::stringstream stream(text);
    while (std::getline(stream, item, ',')) {
        item = trim(item);
        if (!item.empty()) result.push_back(item);
    }
    return result;
}

std::array<double, CULTURE_DIM> parse_values(const std::string& text) {
    std::array<double, CULTURE_DIM> values{{0.5, 0.5, 0.5, 0.5}};
    std::string normalized = text;
    std::replace(normalized.begin(), normalized.end(), ',', ' ');
    std::stringstream stream(normalized);
    for (int i = 0; i < CULTURE_DIM; ++i) {
        double value = 0.5;
        if (!(stream >> value)) break;
        values[i] = std::max(0.0, std::min(1.0, value));
    }
    return values;
}

std::string resolve_path(const std::string& requested) {
    if (!requested.empty()) return requested;
    const char* env_path = std::getenv("CIV_CULTURES_PATH");
    if (env_path != nullptr && env_path[0] != '\0') return env_path;
    return "data/cultures.txt";
}

bool file_exists(const std::string& path) {
    std::ifstream stream(path.c_str());
    return stream.good();
}

std::uint64_t stable_hash(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ULL;
    for (unsigned char c : text) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

}  // namespace

namespace CultureData {

void reset() {
    g_cultures.clear();
}

void load(const std::string& path) {
    reset();
    std::string selected = resolve_path(path);
    const std::string candidates[] = {
        selected,
        "../" + selected,
        "Civilization/" + selected,
    };
    bool found = false;
    for (const std::string& candidate : candidates) {
        if (file_exists(candidate)) {
            selected = candidate;
            found = true;
            break;
        }
    }
    if (!found) return;

    std::ifstream input(selected.c_str());
    if (!input.is_open()) return;

    CultureDefinition current;
    bool in_section = false;
    auto flush = [&]() {
        if (!in_section || current.id.empty()) return;
        if (current.name.empty()) current.name = current.id;
        g_cultures.erase(
            std::remove_if(g_cultures.begin(), g_cultures.end(),
                           [&](const CultureDefinition& def) { return def.id == current.id; }),
            g_cultures.end());
        g_cultures.push_back(current);
        current = CultureDefinition();
        in_section = false;
    };

    std::string line;
    while (std::getline(input, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            flush();
            const std::string header = line.substr(1, line.size() - 2);
            if (header.compare(0, 8, "culture:") == 0) {
                current.id = trim(header.substr(8));
                in_section = !current.id.empty();
            }
            continue;
        }
        if (!in_section) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq));
        const std::string value = trim(line.substr(eq + 1));
        if (key == "name") current.name = value;
        else if (key == "description") current.description = value;
        else if (key == "values") current.values = parse_values(value);
        else if (key == "food_mod") current.food_mod = parse_double(value, current.food_mod);
        else if (key == "gold_mod") current.gold_mod = parse_double(value, current.gold_mod);
        else if (key == "military_mod") current.military_mod = parse_double(value, current.military_mod);
        else if (key == "research_mod") current.research_mod = parse_double(value, current.research_mod);
        else if (key == "growth_mod") current.growth_mod = parse_double(value, current.growth_mod);
        else if (key == "diplomacy_mod") current.diplomacy_mod = parse_double(value, current.diplomacy_mod);
        else if (key == "culture_change_mod") current.culture_change_mod = parse_double(value, current.culture_change_mod);
        else if (key == "traits") current.traits = split_list(value);
    }
    flush();
}

const std::vector<CultureDefinition>& all() {
    return g_cultures;
}

const CultureDefinition* find(const std::string& id) {
    for (const CultureDefinition& def : g_cultures) {
        if (def.id == id) return &def;
    }
    return nullptr;
}

std::string display_name(const std::string& id) {
    const CultureDefinition* def = find(id);
    return def == nullptr ? id : def->name;
}

std::string trait_line(const std::string& id) {
    const CultureDefinition* def = find(id);
    if (def == nullptr) return std::string();
    std::string result;
    for (size_t i = 0; i < def->traits.size(); ++i) {
        if (i > 0) result += "、";
        result += def->traits[i];
    }
    return result;
}

bool assign_initial_culture(Kingdom& kingdom) {
    if (!optional_feature_enabled("CIV_NAMED_CULTURES") || g_cultures.empty()) {
        return false;
    }
    const std::uint64_t hash = stable_hash(
        kingdom.name + "|" + std::to_string(kingdom.id));
    const CultureDefinition& def = g_cultures[hash % g_cultures.size()];
    kingdom.culture.key = def.id;
    kingdom.culture.values = def.values;
    return true;
}

}  // namespace CultureData
