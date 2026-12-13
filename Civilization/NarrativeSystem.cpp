#include "NarrativeSystem.h"

#include <cstdlib>
#include <fstream>
#include <cstdint>
#include <set>
#include <unordered_map>
#include <vector>

#include <unistd.h>

namespace NarrativeTranslator {
namespace {

std::unordered_map<std::string, std::vector<std::string>> g_templates;
bool g_loaded = false;

std::string trim(const std::string& text) {
    const std::string whitespace = " \t\r\n";
    const size_t first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) return "";
    const size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
}

std::string executable_directory() {
    char buffer[4096];
    const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (length <= 0) return "";
    buffer[length] = '\0';
    std::string path(buffer);
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

std::vector<std::string> candidate_paths() {
    std::vector<std::string> paths;
    const char* env_path = std::getenv("CIV_NARRATIVE_PATH");
    if (env_path != nullptr && env_path[0] != '\0') paths.push_back(env_path);
    paths.push_back("data/narrative.txt");
    paths.push_back("../data/narrative.txt");
    const std::string exe_dir = executable_directory();
    if (!exe_dir.empty()) {
        paths.push_back(exe_dir + "/data/narrative.txt");
        paths.push_back(exe_dir + "/../data/narrative.txt");
    }
    return paths;
}

bool load_file(const std::string& path) {
    std::ifstream input(path.c_str());
    if (!input.is_open()) return false;

    std::string line;
    bool first_line = true;
    while (std::getline(input, line)) {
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
        if (line.empty() || line[0] == '#') continue;
        const size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string key = trim(line.substr(0, equals));
        const std::string value = trim(line.substr(equals + 1));
        if (!key.empty()) g_templates[key].push_back(value);
    }
    return true;
}

void ensure_loaded() {
    if (g_loaded) return;
    g_loaded = true;
    for (const std::string& path : candidate_paths()) {
        if (load_file(path)) return;
    }
}

}  // namespace

void load_narrative_file(const std::string& path) {
    g_templates.clear();
    g_loaded = true;
    load_file(path);
}

namespace {

std::string apply_args(const std::string& input,
                       const std::map<std::string, std::string>& args) {
    std::string text = input;
    for (const auto& arg : args) {
        const std::string token = "{" + arg.first + "}";
        size_t pos = 0;
        while ((pos = text.find(token, pos)) != std::string::npos) {
            text.replace(pos, token.size(), arg.second);
            pos += arg.second.size();
        }
    }
    return text;
}

std::uint64_t stable_hash(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ULL;
    for (unsigned char c : text) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

bool is_nested_template(const std::string& name) {
    return name.rfind("grammar.", 0) == 0 ||
           name.rfind("action.", 0) == 0 ||
           name.rfind("tpl.", 0) == 0;
}

std::string resolve_nested_templates(std::string text, std::uint64_t hash_seed,
                                     int depth, std::set<std::string>& active) {
    if (depth > 16) return text;

    size_t pos = 0;
    while ((pos = text.find('{', pos)) != std::string::npos) {
        const size_t end = text.find('}', pos);
        if (end == std::string::npos) break;
        const std::string name = text.substr(pos + 1, end - pos - 1);
        if (!is_nested_template(name)) {
            pos = end + 1;
            continue;
        }

        auto it = g_templates.find(name);
        if (it == g_templates.end() || it->second.empty() ||
            active.find(name) != active.end()) {
            pos = end + 1;
            continue;
        }

        const std::uint64_t child_seed =
            hash_seed ^ stable_hash(name) ^
            (static_cast<std::uint64_t>(depth + 1) * 0x9E3779B97F4A7C15ULL);
        const std::string& variant =
            it->second[static_cast<std::size_t>(child_seed % it->second.size())];
        active.insert(name);
        const std::string resolved = resolve_nested_templates(
            variant, child_seed, depth + 1, active);
        active.erase(name);
        text.replace(pos, end - pos + 1, resolved);
        pos += resolved.size();
    }
    return text;
}

}  // namespace

std::string get_narrative(const std::string& key,
                          const std::map<std::string, std::string>& args) {
    ensure_loaded();
    auto it = g_templates.find(key);
    if (it == g_templates.end() || it->second.empty()) return "An event happened.";
    std::set<std::string> active;
    return apply_args(resolve_nested_templates(it->second.front(), 0, 0, active), args);
}

std::string get_narrative_random(const std::string& key, std::uint64_t hash_seed,
                                 const std::map<std::string, std::string>& args) {
    ensure_loaded();
    auto it = g_templates.find(key);
    if (it == g_templates.end() || it->second.empty()) return "An event happened.";
    const std::size_t index = static_cast<std::size_t>(hash_seed % it->second.size());
    std::set<std::string> active;
    return apply_args(resolve_nested_templates(it->second[index], hash_seed, 0, active), args);
}

}  // namespace NarrativeTranslator
