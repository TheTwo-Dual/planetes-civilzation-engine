#include "ReligionNameGenerator.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ReligionRng.h"

namespace {

struct NamePools {
    std::vector<std::string> roots;
    std::vector<std::string> epithets;
    std::vector<std::string> suffixes;
    bool from_file = false;
};

NamePools& pools() {
    static NamePools data;
    return data;
}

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

NamePools fallback_pools() {
    NamePools data;
    data.roots = {"灰烬", "静默", "晨曦", "虚空", "古橡", "星海", "赤土",
                  "白泉", "长夜", "风息", "铁誓", "月轮"};
    data.epithets = {"北地", "海畔", "高地", "荒原", "河谷", "山门", "林间"};
    data.suffixes = {"之约", "之道", "之环", "之书", "之焰", "之钟",
                     "之庭", "之誓", "之径"};
    return data;
}

bool read_file(const std::string& path, std::string& contents) {
    std::ifstream in(path.c_str());
    if (!in) return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();
    contents = buffer.str();
    return true;
}

bool load_from_path(const std::string& path, NamePools& out) {
    std::string contents;
    if (!read_file(path, contents)) return false;

    NamePools parsed;
    std::string section;
    std::istringstream lines(contents);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string text = trim(line);
        if (text.empty() || text[0] == '#') continue;
        if (text.front() == '[' && text.back() == ']') {
            section = trim(text.substr(1, text.size() - 2));
            continue;
        }
        if (section == "roots") parsed.roots.push_back(text);
        else if (section == "epithets") parsed.epithets.push_back(text);
        else if (section == "suffixes") parsed.suffixes.push_back(text);
    }
    if (parsed.roots.empty() || parsed.suffixes.empty()) return false;
    if (parsed.epithets.empty()) parsed.epithets.push_back("新");
    parsed.from_file = true;
    out = parsed;
    return true;
}

}  // namespace

namespace ReligionNameGenerator {

void load() {
    NamePools& data = pools();
    data = NamePools();

    const char* env_path = std::getenv("CIV_RELIGION_NAMES_PATH");
    std::vector<std::string> candidates;
    if (env_path != nullptr && env_path[0] != '\0') {
        candidates.push_back(env_path);
    } else {
        candidates.push_back("data/religion_names.txt");
        candidates.push_back("../data/religion_names.txt");
        candidates.push_back("Civilization/data/religion_names.txt");
    }

    for (const std::string& path : candidates) {
        if (load_from_path(path, data)) return;
    }
    data = fallback_pools();
}

void reset_for_tests() {
    pools() = NamePools();
}

std::string generate(std::uint64_t seed, const std::set<std::string>& existing) {
    if (pools().roots.empty()) load();
    const NamePools& data = pools();
    ReligionRng rng(seed);

    const std::string& root = data.roots[
        static_cast<size_t>(rng.next_u64() % data.roots.size())];
    const std::string& suffix = data.suffixes[
        static_cast<size_t>(rng.next_u64() % data.suffixes.size())];
    std::string candidate = root + suffix;
    if (existing.count(candidate) == 0) return candidate;

    const std::string& epithet = data.epithets[
        static_cast<size_t>(rng.next_u64() % data.epithets.size())];
    candidate = epithet + root + suffix;
    if (existing.count(candidate) == 0) return candidate;

    for (int index = 2; index < 10000; ++index) {
        const std::string numbered =
            candidate + "·" + std::to_string(index);
        if (existing.count(numbered) == 0) return numbered;
    }
    return candidate + "·新";
}

bool loaded_from_file() {
    return pools().from_file;
}

}  // namespace ReligionNameGenerator
