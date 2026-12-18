#include "ReligionData.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr double kMatchMargin = 0.04;

std::string trim(const std::string& text) {
    size_t begin = 0;
    while (begin < text.size() &&
           std::isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    size_t end = text.size();
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(begin, end - begin);
}

std::string upper(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return text;
}

std::vector<std::string> split_csv(const std::string& text) {
    std::vector<std::string> out;
    std::stringstream stream(text);
    std::string part;
    while (std::getline(stream, part, ',')) out.push_back(trim(part));
    return out;
}

bool parse_values(const std::string& text,
                  std::array<double, RELIGION_DOCTRINE_DIM>& values) {
    const std::vector<std::string> parts = split_csv(text);
    if (parts.size() != RELIGION_DOCTRINE_DIM) return false;
    for (int i = 0; i < RELIGION_DOCTRINE_DIM; ++i) {
        try {
            values[i] = std::stod(parts[i]);
        } catch (...) {
            return false;
        }
        if (!std::isfinite(values[i]) || values[i] < 0.0 || values[i] > 1.0) {
            return false;
        }
    }
    return true;
}

std::vector<ReligionArchetype> fallback_archetypes() {
    return {
        {"dawnfire", "晨曦火教", "唯一神、火葬、末世论、传教",
         ReligionType::MONOTHEIST, {0.88, 0.82, 0.55, 0.72, 0.45, 0.85}, 0.16},
        {"voidwalkers", "虚空行者", "虚空冥想、苦修、静默、祖先",
         ReligionType::PAGAN, {0.78, 0.25, 0.20, 0.15, 0.85, 0.20}, 0.16},
        {"old_oak", "古橡教团", "古树、自然节律、地方祭坛、血缘",
         ReligionType::PAGAN, {0.22, 0.20, 0.25, 0.15, 0.35, 0.15}, 0.16},
        {"reason_seekers", "求真会", "理性、辩论、教育、怀疑",
         ReligionType::HUMANIST, {0.18, 0.35, 0.30, 0.12, 0.30, 0.65}, 0.16},
        {"eternal_flame", "永恒之火", "火祭、祭司等级、护教、多神",
         ReligionType::POLYTHEIST, {0.65, 0.55, 0.70, 0.60, 0.50, 0.55}, 0.16},
    };
}

bool read_file(const std::string& path, std::string& contents) {
    std::ifstream in(path.c_str());
    if (!in) return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();
    contents = buffer.str();
    return true;
}

bool load_from_path(const std::string& path, std::vector<ReligionArchetype>& out) {
    std::string contents;
    if (!read_file(path, contents)) return false;

    std::vector<ReligionArchetype> parsed;
    ReligionArchetype current;
    bool in_block = false;
    bool block_valid = false;

    auto finish_block = [&]() {
        if (in_block && block_valid && !current.id.empty() &&
            !current.name.empty()) {
            ReligionData::clamp_doctrine(current.values);
            parsed.push_back(current);
        }
        current = ReligionArchetype();
        in_block = false;
        block_valid = false;
    };

    std::istringstream lines(contents);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string text = trim(line);
        if (text.empty() || text[0] == '#') continue;
        if (text.front() == '[' && text.back() == ']') {
            finish_block();
            in_block = true;
            block_valid = true;
            std::string header = text.substr(1, text.size() - 2);
            const size_t colon = header.find(':');
            if (colon != std::string::npos) {
                current.id = trim(header.substr(colon + 1));
            } else {
                current.id = trim(header);
            }
            continue;
        }
        if (!in_block) continue;
        const size_t eq = text.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(text.substr(0, eq));
        const std::string value = trim(text.substr(eq + 1));
        if (key == "id") {
            if (!value.empty()) current.id = value;
        } else if (key == "name") {
            current.name = value;
        } else if (key == "family") {
            if (!ReligionData::parse_family(value, current.family)) {
                block_valid = false;
            }
        } else if (key == "values") {
            if (!parse_values(value, current.values)) block_valid = false;
        } else if (key == "match_radius") {
            try {
                current.match_radius = std::stod(value);
            } catch (...) {
                block_valid = false;
            }
            if (!std::isfinite(current.match_radius) ||
                current.match_radius < 0.0 || current.match_radius > 1.0) {
                block_valid = false;
            }
        } else if (key == "traits") {
            current.traits = value;
        }
    }
    finish_block();

    if (parsed.empty()) return false;
    out.swap(parsed);
    return true;
}

std::vector<ReligionArchetype>& storage() {
    static std::vector<ReligionArchetype> data;
    return data;
}

}  // namespace

namespace ReligionData {

void load() {
    std::vector<ReligionArchetype>& data = storage();
    data.clear();

    const char* env_path = std::getenv("CIV_RELIGIONS_PATH");
    std::vector<std::string> candidates;
    if (env_path != nullptr && env_path[0] != '\0') {
        candidates.push_back(env_path);
    } else {
        candidates.push_back("data/religions.txt");
        candidates.push_back("../data/religions.txt");
        candidates.push_back("Civilization/data/religions.txt");
    }

    for (const std::string& path : candidates) {
        if (load_from_path(path, data)) return;
    }
    data = fallback_archetypes();
}

void reset_for_tests() {
    storage().clear();
}

const std::vector<ReligionArchetype>& archetypes() {
    if (storage().empty()) load();
    return storage();
}

const ReligionArchetype* find(const std::string& id) {
    for (const ReligionArchetype& archetype : archetypes()) {
        if (archetype.id == id) return &archetype;
    }
    return nullptr;
}

double distance(const std::array<double, RELIGION_DOCTRINE_DIM>& a,
                const std::array<double, RELIGION_DOCTRINE_DIM>& b) {
    double total = 0.0;
    for (int i = 0; i < RELIGION_DOCTRINE_DIM; ++i) {
        total += std::abs(a[i] - b[i]);
    }
    return total / static_cast<double>(RELIGION_DOCTRINE_DIM);
}

double clamp_value(double value) {
    return std::max(0.1, std::min(0.9, value));
}

void clamp_doctrine(std::array<double, RELIGION_DOCTRINE_DIM>& doctrine) {
    for (double& value : doctrine) value = clamp_value(value);
}

ReligionMatchResult match(
    const std::array<double, RELIGION_DOCTRINE_DIM>& doctrine) {
    ReligionMatchResult result;
    const std::vector<ReligionArchetype>& all = archetypes();
    if (all.empty()) return result;

    const ReligionArchetype* nearest = nullptr;
    const ReligionArchetype* second = nullptr;
    for (const ReligionArchetype& archetype : all) {
        const double d = distance(doctrine, archetype.values);
        if (nearest == nullptr || d < result.nearest_distance ||
            (d == result.nearest_distance && archetype.id < nearest->id)) {
            second = nearest;
            result.second_distance = result.nearest_distance;
            nearest = &archetype;
            result.nearest_distance = d;
        } else if (second == nullptr || d < result.second_distance ||
                   (d == result.second_distance && archetype.id < second->id)) {
            second = &archetype;
            result.second_distance = d;
        }
    }
    if (nearest == nullptr) return result;
    if (result.second_distance >= 1.0e8) result.second_distance = 1.0e9;

    const double margin = result.second_distance - result.nearest_distance;
    if (result.nearest_distance <= nearest->match_radius &&
        margin >= kMatchMargin) {
        result.matched = true;
        result.archetype_id = nearest->id;
        result.name = nearest->name;
    }
    return result;
}

const char* family_name(ReligionType family) {
    switch (family) {
        case ReligionType::POLYTHEIST: return "POLYTHEIST";
        case ReligionType::MONOTHEIST: return "MONOTHEIST";
        case ReligionType::HUMANIST: return "HUMANIST";
        default: return "PAGAN";
    }
}

bool parse_family(const std::string& text, ReligionType& out) {
    const std::string key = upper(trim(text));
    if (key == "PAGAN") {
        out = ReligionType::PAGAN;
        return true;
    }
    if (key == "POLYTHEIST") {
        out = ReligionType::POLYTHEIST;
        return true;
    }
    if (key == "MONOTHEIST") {
        out = ReligionType::MONOTHEIST;
        return true;
    }
    if (key == "HUMANIST") {
        out = ReligionType::HUMANIST;
        return true;
    }
    return false;
}

}  // namespace ReligionData
