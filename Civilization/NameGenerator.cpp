#include "NameGenerator.h"

#include <cstdlib>
#include <cstdint>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <unistd.h>

#include "Enums.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "Types.h"
#include "WorldData.h"

namespace {

struct ToponymyData {
    std::vector<std::string> noble_prefixes;
    std::vector<std::string> commoner_prefixes;
    std::vector<std::string> terrain_suffixes;
    std::vector<std::string> war_suffixes;
    std::vector<std::string> disaster_suffixes;
    std::vector<std::string> extinction_suffixes;
    std::vector<std::string> world_famine_suffixes;
    std::vector<std::string> world_plague_suffixes;
    std::vector<std::string> collapse_suffixes;
    std::vector<std::string> golden_age_suffixes;
    std::vector<std::string> faith_suffixes;
    std::vector<std::string> migration_suffixes;
    std::vector<std::string> tech_suffixes;
    std::vector<std::string> peace_suffixes;
    std::vector<std::string> boom_suffixes;
    std::vector<std::string> depression_suffixes;
    std::vector<std::string> renaissance_suffixes;
    std::vector<std::string> schism_suffixes;
    std::vector<std::string> unification_suffixes;
    std::vector<std::string> warlord_suffixes;
    std::vector<std::string> population_boom_suffixes;
    std::vector<std::string> population_collapse_suffixes;
    std::vector<std::string> urban_suffixes;
    std::vector<std::string> stagnation_suffixes;
    std::vector<std::string> mercenary_suffixes;
    std::vector<std::string> climate_suffixes;
    std::vector<std::string> aftermath_suffixes;
    std::vector<std::string> religious_war_suffixes;
    std::vector<std::string> succession_war_suffixes;
    std::vector<std::string> trade_war_suffixes;
    std::vector<std::string> independence_war_suffixes;
    std::vector<std::string> extinction_war_suffixes;
    std::vector<std::string> unification_war_suffixes;
};

ToponymyData g_data;
bool g_loaded = false;
unsigned long long g_geo_counter = 0;
std::set<std::string> g_epic_names;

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
    const char* env_path = std::getenv("CIV_TOPONYMY_PATH");
    if (env_path != nullptr && env_path[0] != '\0') paths.push_back(env_path);
    paths.push_back("data/toponymy.txt");
    paths.push_back("../data/toponymy.txt");
    const std::string exe_dir = executable_directory();
    if (!exe_dir.empty()) {
        paths.push_back(exe_dir + "/data/toponymy.txt");
        paths.push_back(exe_dir + "/../data/toponymy.txt");
    }
    return paths;
}

ToponymyData fallback_data() {
    ToponymyData data;
    data.noble_prefixes = {"圣光", "皇家", "白银", "苍鹰"};
    data.commoner_prefixes = {"血斧", "铁锤", "黑沼", "断头"};
    data.terrain_suffixes = {"平原", "山脉", "河谷", "要塞"};
    data.war_suffixes = {"血战", "大屠杀", "围城战", "大捷"};
    data.disaster_suffixes = {"黑色瘟疫", "大饥荒", "天火"};
    data.extinction_suffixes = {"亡国", "覆灭", "末日"};
    data.world_famine_suffixes = {"饥年", "空仓之年", "饿殍之春"};
    data.world_plague_suffixes = {"黑色瘟疫", "无声之疫", "白喉之冬"};
    data.collapse_suffixes = {"文明断层", "黑暗时代", "大崩坏"};
    data.golden_age_suffixes = {"黄金时代", "盛世", "复兴年代"};
    data.faith_suffixes = {"信仰大一统", "圣城时代", "万神殿"};
    data.migration_suffixes = {"大迁徙", "流民潮", "离散时代"};
    data.tech_suffixes = {"技术革命", "蒸汽前夜", "学院时代"};
    data.peace_suffixes = {"长和平", "停战年代", "刀剑入鞘"};
    data.boom_suffixes = {"大繁荣", "黄金商路", "满载之年"};
    data.depression_suffixes = {"大萧条", "空库之年", "铜臭寒冬"};
    data.renaissance_suffixes = {"文化复兴", "群星年代", "手稿之春"};
    data.schism_suffixes = {"信仰裂痕", "异端时代", "分裂的钟声"};
    data.unification_suffixes = {"帝国统一", "一统之年", "单冠时代"};
    data.warlord_suffixes = {"军阀时代", "群雄割据", "刀锋王座"};
    data.population_boom_suffixes = {"人口爆炸", "婴儿潮", "人烟鼎盛"};
    data.population_collapse_suffixes = {"人口崩溃", "空城时代", "十室九空"};
    data.urban_suffixes = {"城市革命", "石墙时代", "万城之国"};
    data.stagnation_suffixes = {"技术停滞", "长夜学院", "停滞年代"};
    data.mercenary_suffixes = {"佣兵时代", "刀口讨薪", "战争商人"};
    data.climate_suffixes = {"气候灾变", "长冬", "焦土之夏"};
    data.aftermath_suffixes = {"余波", "重建年代", "灰烬之后"};
    data.religious_war_suffixes = {"圣战年代", "祭坛与刀剑", "正信之役"};
    data.succession_war_suffixes = {"王冠之争", "继承者之战", "空王座年代"};
    data.trade_war_suffixes = {"商路争夺", "港口战争", "关税之役"};
    data.independence_war_suffixes = {"独立烽火", "断枷之年", "自由战争"};
    data.extinction_war_suffixes = {"灭国之战", "焦土年代", "最后一面王旗"};
    data.unification_war_suffixes = {"统一战争", "同族之役", "单冠之路"};
    return data;
}

bool load_file(const std::string& path, ToponymyData& data) {
    std::ifstream input(path.c_str());
    if (!input.is_open()) return false;

    std::map<std::string, std::vector<std::string>> sections;
    std::string current;
    std::string line;
    while (std::getline(input, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            current = line.substr(1, line.size() - 2);
            sections[current];
            continue;
        }
        if (!current.empty()) sections[current].push_back(line);
    }

    auto assign = [&](const char* name, std::vector<std::string>& target) {
        auto it = sections.find(name);
        if (it != sections.end() && !it->second.empty()) target = it->second;
    };
    data = fallback_data();
    assign("geo_noble_prefix", data.noble_prefixes);
    assign("geo_commoner_prefix", data.commoner_prefixes);
    assign("geo_terrain_suffix", data.terrain_suffixes);
    assign("event_war_suffix", data.war_suffixes);
    assign("event_disaster_suffix", data.disaster_suffixes);
    assign("event_extinction_suffix", data.extinction_suffixes);
    assign("event_world_famine_suffix", data.world_famine_suffixes);
    assign("event_world_plague_suffix", data.world_plague_suffixes);
    assign("event_collapse_suffix", data.collapse_suffixes);
    assign("event_golden_age_suffix", data.golden_age_suffixes);
    assign("event_faith_suffix", data.faith_suffixes);
    assign("event_migration_suffix", data.migration_suffixes);
    assign("event_tech_suffix", data.tech_suffixes);
    assign("event_peace_suffix", data.peace_suffixes);
    assign("event_boom_suffix", data.boom_suffixes);
    assign("event_depression_suffix", data.depression_suffixes);
    assign("event_renaissance_suffix", data.renaissance_suffixes);
    assign("event_schism_suffix", data.schism_suffixes);
    assign("event_unification_suffix", data.unification_suffixes);
    assign("event_warlord_suffix", data.warlord_suffixes);
    assign("event_population_boom_suffix", data.population_boom_suffixes);
    assign("event_population_collapse_suffix", data.population_collapse_suffixes);
    assign("event_urban_suffix", data.urban_suffixes);
    assign("event_stagnation_suffix", data.stagnation_suffixes);
    assign("event_mercenary_suffix", data.mercenary_suffixes);
    assign("event_climate_suffix", data.climate_suffixes);
    assign("event_aftermath_suffix", data.aftermath_suffixes);
    assign("event_religious_war_suffix", data.religious_war_suffixes);
    assign("event_succession_war_suffix", data.succession_war_suffixes);
    assign("event_trade_war_suffix", data.trade_war_suffixes);
    assign("event_independence_war_suffix", data.independence_war_suffixes);
    assign("event_extinction_war_suffix", data.extinction_war_suffixes);
    assign("event_unification_war_suffix", data.unification_war_suffixes);
    return true;
}

void ensure_loaded() {
    if (g_loaded) return;
    NameGenerator::load();
}

std::uint64_t stable_hash(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ULL;
    for (unsigned char c : text) {
        hash ^= static_cast<std::uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

const std::string& pick(const std::vector<std::string>& values,
                        std::uint64_t seed) {
    static const std::string empty;
    if (values.empty()) return empty;
    return values[static_cast<size_t>(seed % values.size())];
}

}  // namespace

void NameGenerator::load(const std::string& path) {
    g_loaded = true;
    g_geo_counter = 0;
    g_epic_names.clear();
    g_data = fallback_data();
    if (!path.empty()) {
        load_file(path, g_data);
        return;
    }
    for (const std::string& candidate : candidate_paths()) {
        if (load_file(candidate, g_data)) return;
    }
}

void NameGenerator::reset() {
    g_data = fallback_data();
    g_loaded = true;
    g_geo_counter = 0;
    g_epic_names.clear();
}

std::string NameGenerator::generate_geo_name(bool is_commoner,
                                             const std::string& terrain) {
    ensure_loaded();
    const std::vector<std::string>& prefixes =
        is_commoner ? g_data.commoner_prefixes : g_data.noble_prefixes;
    const std::string& prefix = pick(prefixes, stable_hash(
        terrain + "|" + std::to_string(g_geo_counter++)));
    const std::string suffix = terrain.empty()
        ? pick(g_data.terrain_suffixes, stable_hash(prefix + "|" + terrain))
        : terrain;
    if (prefix.empty() && suffix.empty()) return terrain.empty() ? "无名地" : terrain;
    if (prefix.empty()) return suffix;
    if (suffix.empty()) return prefix;
    return prefix + suffix;
}

std::string NameGenerator::generate_epic_event_name(const std::string& attacker,
                                                    const std::string& settlement,
                                                    const std::string& type) {
    ensure_loaded();
    const std::vector<std::string>* suffixes = &g_data.war_suffixes;
    if (type == "disaster" || type == "plague" || type == "famine") {
        suffixes = &g_data.disaster_suffixes;
    } else if (type == "world_famine") {
        suffixes = &g_data.world_famine_suffixes;
    } else if (type == "world_plague") {
        suffixes = &g_data.world_plague_suffixes;
    } else if (type == "extinction" || type == "fall") {
        suffixes = &g_data.extinction_suffixes;
    } else if (type == "collapse") {
        suffixes = &g_data.collapse_suffixes;
    } else if (type == "golden") {
        suffixes = &g_data.golden_age_suffixes;
    } else if (type == "faith") {
        suffixes = &g_data.faith_suffixes;
    } else if (type == "migration") {
        suffixes = &g_data.migration_suffixes;
    } else if (type == "tech") {
        suffixes = &g_data.tech_suffixes;
    } else if (type == "peace") {
        suffixes = &g_data.peace_suffixes;
    } else if (type == "boom") {
        suffixes = &g_data.boom_suffixes;
    } else if (type == "depression") {
        suffixes = &g_data.depression_suffixes;
    } else if (type == "renaissance") {
        suffixes = &g_data.renaissance_suffixes;
    } else if (type == "schism") {
        suffixes = &g_data.schism_suffixes;
    } else if (type == "unification") {
        suffixes = &g_data.unification_suffixes;
    } else if (type == "warlord") {
        suffixes = &g_data.warlord_suffixes;
    } else if (type == "population_boom") {
        suffixes = &g_data.population_boom_suffixes;
    } else if (type == "population_collapse") {
        suffixes = &g_data.population_collapse_suffixes;
    } else if (type == "urban") {
        suffixes = &g_data.urban_suffixes;
    } else if (type == "stagnation") {
        suffixes = &g_data.stagnation_suffixes;
    } else if (type == "mercenary") {
        suffixes = &g_data.mercenary_suffixes;
    } else if (type == "climate") {
        suffixes = &g_data.climate_suffixes;
    } else if (type == "aftermath") {
        suffixes = &g_data.aftermath_suffixes;
    } else if (type == "war_religious") {
        suffixes = &g_data.religious_war_suffixes;
    } else if (type == "war_succession") {
        suffixes = &g_data.succession_war_suffixes;
    } else if (type == "war_trade") {
        suffixes = &g_data.trade_war_suffixes;
    } else if (type == "war_independence") {
        suffixes = &g_data.independence_war_suffixes;
    } else if (type == "war_extinction") {
        suffixes = &g_data.extinction_war_suffixes;
    } else if (type == "war_unification") {
        suffixes = &g_data.unification_war_suffixes;
    }
    const std::string& suffix = pick(*suffixes,
                                     stable_hash(attacker + "|" + settlement + "|" + type));
    const std::string place = settlement.empty() ? "无名之地" : settlement;
    std::string base;
    if (attacker.empty() && settlement.empty()) {
        base = suffix;
    } else if (attacker.empty()) {
        base = place + "_" + suffix;
    } else {
        base = attacker + "_" + place + "_" + suffix;
    }
    if (g_epic_names.insert(base).second) return base;
    for (int suffix_index = 2; ; ++suffix_index) {
        const std::string candidate = base + "·" + std::to_string(suffix_index);
        if (g_epic_names.insert(candidate).second) return candidate;
    }
}

std::string NameGenerator::generate_trade_route_name(const std::string& city_a,
                                                     const std::string& city_b,
                                                     const std::string& good) {
    ensure_loaded();
    std::vector<std::string> suffixes;
    if (good == "food") {
        suffixes = {"粮道", "丰饶商路", "谷物之路"};
    } else if (good == "metal") {
        suffixes = {"铁流商道", "铜铁之路", "矿脉商路"};
    } else if (good == "wood") {
        suffixes = {"林海商路", "木材之道", "青木商路"};
    } else {
        suffixes = {"贸易线", "商道", "通商之路"};
    }
    const std::string a = city_a.empty() ? "无名城" : city_a;
    const std::string b = city_b.empty() ? "无名城" : city_b;
    const std::string& suffix = pick(suffixes, stable_hash(a + "|" + b + "|" + good));
    return a + "-" + b + suffix;
}

std::string NameGenerator::terrain_suffix_from_class(int terrain_class,
                                                     bool is_capital) {
    ensure_loaded();
    const TerrainClass terrain = static_cast<TerrainClass>(terrain_class);
    if (is_capital) return "要塞";
    if (terrain == TerrainClass::MOUNTAIN || terrain == TerrainClass::HIGH_MOUNTAIN) {
        return "山脉";
    }
    if (terrain == TerrainClass::HILL || terrain == TerrainClass::PLATEAU) {
        return "高地";
    }
    if (terrain == TerrainClass::COASTAL_PLAIN) return "港口";
    return "平原";
}

std::string generate_npc_settlement_name(GameContext& ctx, const Kingdom& kingdom,
                                         const WorldData& world, int x, int y,
                                         bool is_capital) {
    bool is_commoner = false;
    for (const Commander& commander : kingdom.military.commanders) {
        if (commander.active && commander.is_commoner) {
            is_commoner = true;
            break;
        }
    }
    const Person* ruler = ctx.find_person(kingdom.ruler.person_id);
    if (!is_commoner && ruler != nullptr) is_commoner = ruler->is_commoner;
    const int terrain_class = static_cast<int>(world.get(LAYER_TERRAIN, x, y));
    const std::string terrain =
        NameGenerator::terrain_suffix_from_class(terrain_class, is_capital);
    return NameGenerator::generate_geo_name(is_commoner, terrain);
}
