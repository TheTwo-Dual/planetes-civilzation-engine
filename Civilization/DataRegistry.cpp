#include "DataRegistry.h"
#include "Constants.h"
#include "KingdomFactory.h"
#include "NameGenerator.h"
#include "WorldData.h"
#include "Kingdom.h"
#include "GlobalState.h"
#include "Common.h"
#include "contracts/ContractAdapters.h"
#include "EventLoader.h"
#include <random>
#include <cmath>
#include <map>
#include <cerrno>
#include <climits>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <iostream>
#include <fstream>
#include <cstdlib>
#include <unistd.h>

std::vector<BuildingData> globalBuildingData;
std::vector<TechNode> globalTechPool;
std::vector<EventTemplate> globalEventTemplates;
std::vector<GlobalEvent> globalGlobalEvents;

// FR-4: external content data. These maps are initialized by
// init_enum_name_maps() before any txt loader runs.
std::map<std::string, BuildingType> g_building_name_to_enum;
std::map<std::string, TechID> g_tech_name_to_enum;
std::map<std::string, TechEra> g_era_name_to_enum;
std::map<std::string, EventType> g_event_type_to_enum;
std::map<std::string, EffectStat> g_effect_stat_to_enum;
std::map<std::string, ConditionStat> g_condition_stat_to_enum;

namespace {

const std::pair<const char*, BuildingType> kBuildingEnumNames[] = {
    {"FARM", BuildingType::FARM},
    {"GRANARY", BuildingType::GRANARY},
    {"IRRIGATION_DITCH", BuildingType::IRRIGATION_DITCH},
    {"WINDMILL", BuildingType::WINDMILL},
    {"GREENHOUSE", BuildingType::GREENHOUSE},
    {"MARKET", BuildingType::MARKET},
    {"MARKET_SQUARE", BuildingType::MARKET_SQUARE},
    {"TRADING_POST", BuildingType::TRADING_POST},
    {"MINT", BuildingType::MINT},
    {"GUILD_HALL", BuildingType::GUILD_HALL},
    {"WAREHOUSE", BuildingType::WAREHOUSE},
    {"TAVERN", BuildingType::TAVERN},
    {"BARRACKS", BuildingType::BARRACKS},
    {"TRAINING_GROUND", BuildingType::TRAINING_GROUND},
    {"ARCHERY_RANGE", BuildingType::ARCHERY_RANGE},
    {"STABLE", BuildingType::STABLE},
    {"SIEGE_WORKSHOP", BuildingType::SIEGE_WORKSHOP},
    {"WALL", BuildingType::WALL},
    {"FORTRESS", BuildingType::FORTRESS},
    {"WATCHTOWER", BuildingType::WATCHTOWER},
    {"MOAT", BuildingType::MOAT},
    {"ACADEMY", BuildingType::ACADEMY},
    {"LIBRARY", BuildingType::LIBRARY},
    {"UNIVERSITY", BuildingType::UNIVERSITY},
    {"OBSERVATORY", BuildingType::OBSERVATORY},
    {"SAGE_HALL", BuildingType::SAGE_HALL},
    {"TEMPLE", BuildingType::TEMPLE},
    {"CATHEDRAL", BuildingType::CATHEDRAL},
    {"THEATER", BuildingType::THEATER},
    {"ARENA", BuildingType::ARENA},
    {"MONUMENT", BuildingType::MONUMENT},
    {"HOSPITAL", BuildingType::HOSPITAL},
    {"ORPHANAGE", BuildingType::ORPHANAGE},
    {"BATHHOUSE", BuildingType::BATHHOUSE},
    {"AQUEDUCT", BuildingType::AQUEDUCT},
    {"WELL", BuildingType::WELL},
    {"HARBOR", BuildingType::HARBOR},
    {"SHIPYARD", BuildingType::SHIPYARD},
    {"LIGHTHOUSE", BuildingType::LIGHTHOUSE},
    {"FISHERY", BuildingType::FISHERY},
    {"MINE", BuildingType::MINE},
    {"GREAT_PYRAMID", BuildingType::GREAT_PYRAMID},
    {"GRAND_LIBRARY", BuildingType::GRAND_LIBRARY},
    {"COLOSSUS", BuildingType::COLOSSUS},
    {"GREAT_WALL", BuildingType::GREAT_WALL},
};

const std::pair<const char*, TechEra> kTechEraNames[] = {
    {"ANCIENT", TechEra::ANCIENT},
    {"CLASSICAL", TechEra::CLASSICAL},
    {"MEDIEVAL", TechEra::MEDIEVAL},
    {"RENAISSANCE", TechEra::RENAISSANCE},
};

const std::pair<const char*, TechID> kTechIdNames[] = {
    {"ORAL_TRADITION", TechID::ORAL_TRADITION},
    {"PRIMITIVE_COUNTING", TechID::PRIMITIVE_COUNTING},
    {"WRITING", TechID::WRITING},
    {"MATHEMATICS", TechID::MATHEMATICS},
    {"PHILOSOPHY", TechID::PHILOSOPHY},
    {"LOGIC", TechID::LOGIC},
    {"RHETORIC", TechID::RHETORIC},
    {"EDUCATION", TechID::EDUCATION},
    {"SLASH_BURN", TechID::SLASH_BURN},
    {"PLOUGH_AND_DRAUGHT", TechID::PLOUGH_AND_DRAUGHT},
    {"TERRACE_FARMING", TechID::TERRACE_FARMING},
    {"THREE_FIELD_SYSTEM", TechID::THREE_FIELD_SYSTEM},
    {"FERTILIZER_APPLICATION", TechID::FERTILIZER_APPLICATION},
    {"AGRICULTURAL_REVOLUTION", TechID::AGRICULTURAL_REVOLUTION},
    {"VINEYARD_CULTIVATION", TechID::VINEYARD_CULTIVATION},
    {"OLIVE_CULTIVATION", TechID::OLIVE_CULTIVATION},
    {"STONEWORKING", TechID::STONEWORKING},
    {"ARCH_STRUCTURE", TechID::ARCH_STRUCTURE},
    {"WATER_MILL", TechID::WATER_MILL},
    {"BLAST_FURNACE", TechID::BLAST_FURNACE},
    {"PRECISION_CLOCKWORK", TechID::PRECISION_CLOCKWORK},
    {"MINING_TECHNIQUES", TechID::MINING_TECHNIQUES},
    {"METALLURGY", TechID::METALLURGY},
    {"MACHINERY", TechID::MACHINERY},
    {"TRIBAL_WARRIORS", TechID::TRIBAL_WARRIORS},
    {"BRONZE_WEAPONS", TechID::BRONZE_WEAPONS},
    {"MILITARY_DRILL", TechID::MILITARY_DRILL},
    {"IRON_WEAPONS", TechID::IRON_WEAPONS},
    {"CAVALRY_TAMING", TechID::CAVALRY_TAMING},
    {"SIEGE_ENGINEERING", TechID::SIEGE_ENGINEERING},
    {"GUNPOWDER", TechID::GUNPOWDER},
    {"PROFESSIONAL_ARMY", TechID::PROFESSIONAL_ARMY},
    {"FORTIFICATION_TECHNIQUE", TechID::FORTIFICATION_TECHNIQUE},
    {"NAVAL_WARFARE", TechID::NAVAL_WARFARE},
    {"CANOE", TechID::CANOE},
    {"LATEEN_SAIL", TechID::LATEEN_SAIL},
    {"ASTRONOMICAL_NAVIGATION", TechID::ASTRONOMICAL_NAVIGATION},
    {"CARAVEL", TechID::CARAVEL},
    {"PORT_HARBOR_TECH", TechID::PORT_HARBOR_TECH},
    {"DEEP_SEA_FISHING", TechID::DEEP_SEA_FISHING},
    {"COMPASS", TechID::COMPASS},
    {"BARTER", TechID::BARTER},
    {"WEIGHTED_CURRENCY", TechID::WEIGHTED_CURRENCY},
    {"COINAGE", TechID::COINAGE},
    {"EARLY_BANKING", TechID::EARLY_BANKING},
    {"GUILD_SYSTEM", TechID::GUILD_SYSTEM},
    {"CHARTER_COMPANY", TechID::CHARTER_COMPANY},
    {"MERCANTILISM", TechID::MERCANTILISM},
    {"FREE_TRADE", TechID::FREE_TRADE},
    {"ACCOUNTING", TechID::ACCOUNTING},
    {"TOTEMISM", TechID::TOTEMISM},
    {"POLYTHEISM", TechID::POLYTHEISM},
    {"MONOTHEISM", TechID::MONOTHEISM},
    {"SCRIPTURE", TechID::SCRIPTURE},
    {"RENAISSANCE_HUMANISM", TechID::RENAISSANCE_HUMANISM},
    {"ART_PATRONAGE", TechID::ART_PATRONAGE},
    {"EPIC_POETRY", TechID::EPIC_POETRY},
    {"TRIBAL_COUNCIL", TechID::TRIBAL_COUNCIL},
    {"CUSTOMARY_LAW", TechID::CUSTOMARY_LAW},
    {"STATUTORY_LAW", TechID::STATUTORY_LAW},
    {"BUREAUCRACY", TechID::BUREAUCRACY},
    {"CENTRALIZATION", TechID::CENTRALIZATION},
    {"FEUDALISM", TechID::FEUDALISM},
    {"REPUBLICANISM", TechID::REPUBLICANISM},
    {"ABSOLUTISM", TechID::ABSOLUTISM},
    {"NATIONALISM", TechID::NATIONALISM},
    {"CONSTITUTIONALISM", TechID::CONSTITUTIONALISM},
    {"DEMOCRACY", TechID::DEMOCRACY},
    {"IMPERIAL_ADMINISTRATION", TechID::IMPERIAL_ADMINISTRATION},
    {"HERBALISM", TechID::HERBALISM},
    {"PUBLIC_SANITATION", TechID::PUBLIC_SANITATION},
    {"ANATOMY", TechID::ANATOMY},
    {"SURGERY", TechID::SURGERY},
    {"EPIDEMIOLOGY", TechID::EPIDEMIOLOGY},
    {"PHARMACOPOEIA", TechID::PHARMACOPOEIA},
    {"ALCHEMY", TechID::ALCHEMY},
    {"PRINTING_PRESS", TechID::PRINTING_PRESS},
};

const std::pair<const char*, EventType> kEventTypeNames[] = {
    {"POLITICAL", EventType::POLITICAL},
    {"ECONOMIC", EventType::ECONOMIC},
    {"SOCIAL", EventType::SOCIAL},
    {"DISASTER", EventType::DISASTER},
    {"INTERNATIONAL", EventType::INTERNATIONAL},
    {"WAR", EventType::WAR},
    {"FOUNDATION", EventType::FOUNDATION},
    {"EXTINCTION", EventType::EXTINCTION},
    {"ROAD", EventType::ROAD},
    {"CULTURAL", EventType::CULTURAL},
    {"TECHNOLOGICAL", EventType::TECHNOLOGICAL},
    {"RELIGIOUS", EventType::RELIGIOUS},
    {"MIGRATION", EventType::MIGRATION},
};

const std::pair<const char*, EffectStat> kEffectStatNames[] = {
    {"FOOD", EffectStat::FOOD},
    {"GOLD", EffectStat::GOLD},
    {"STABILITY", EffectStat::STABILITY},
    {"POPULATION", EffectStat::POPULATION},
    {"ARMY", EffectStat::ARMY},
    {"RESEARCH_POINTS", EffectStat::RESEARCH_POINTS},
    {"FOOD_MOD", EffectStat::FOOD_MOD},
    {"GOLD_MOD", EffectStat::GOLD_MOD},
    {"MILITARY_POWER_MOD", EffectStat::MILITARY_POWER_MOD},
    {"DEFENSE_BONUS", EffectStat::DEFENSE_BONUS},
    {"ATTACK_BONUS", EffectStat::ATTACK_BONUS},
    {"TECH_MOD", EffectStat::TECH_MOD},
    {"GROWTH_MOD", EffectStat::GROWTH_MOD},
    {"TAX_MOD", EffectStat::TAX_MOD},
    {"BUILDING_COST_MOD", EffectStat::BUILDING_COST_MOD},
    {"ROAD_SPEED_MOD", EffectStat::ROAD_SPEED_MOD},
    {"REBELLION_RISK_MOD", EffectStat::REBELLION_RISK_MOD},
    {"WAR_EXHAUSTION_MOD", EffectStat::WAR_EXHAUSTION_MOD},
    {"CULTURE_CHANGE_MOD", EffectStat::CULTURE_CHANGE_MOD},
    {"TRADE_MOD", EffectStat::TRADE_MOD},
    {"WAR_LOOT_MOD", EffectStat::WAR_LOOT_MOD},
    {"MAINTENANCE_MOD", EffectStat::MAINTENANCE_MOD},
    {"POPULATION_CAP_MOD", EffectStat::POPULATION_CAP_MOD},
    {"ARMY_MAINTENANCE_MOD", EffectStat::ARMY_MAINTENANCE_MOD},
    {"STABILITY_REGEN_MOD", EffectStat::STABILITY_REGEN_MOD},
    {"RESEARCH_RATE_MOD", EffectStat::RESEARCH_RATE_MOD},
    {"EXPANSION_COST_MOD", EffectStat::EXPANSION_COST_MOD},
    {"SETTLEMENT_COST_MOD", EffectStat::SETTLEMENT_COST_MOD},
    {"UNLOCK_FLAG", EffectStat::UNLOCK_FLAG},
    {"TRIGGER_EVENT", EffectStat::TRIGGER_EVENT},
    {"DIPLOMACY", EffectStat::DIPLOMACY},
    {"SOIL_DEGRADE_PROB", EffectStat::SOIL_DEGRADE_PROB},
    {"MORTALITY_MOD", EffectStat::MORTALITY_MOD},
};

const std::pair<const char*, ConditionStat> kConditionStatNames[] = {
    {"FOOD", ConditionStat::FOOD},
    {"GOLD", ConditionStat::GOLD},
    {"POPULATION", ConditionStat::POPULATION},
    {"ARMY", ConditionStat::ARMY},
    {"STABILITY", ConditionStat::STABILITY},
    {"TECH_LEVEL", ConditionStat::TECH_LEVEL},
    {"FOOD_PER_POP", ConditionStat::FOOD_PER_POP},
    {"AT_PEACE", ConditionStat::AT_PEACE},
    {"AT_WAR", ConditionStat::AT_WAR},
    {"HAS_BUILDING", ConditionStat::HAS_BUILDING},
    {"HAS_TECH", ConditionStat::HAS_TECH},
    {"CULTURE_SIMILARITY", ConditionStat::CULTURE_SIMILARITY},
    {"CIVILIZATION_LEVEL", ConditionStat::CIVILIZATION_LEVEL},
    {"TURN", ConditionStat::TURN},
    {"TAX_RATE", ConditionStat::TAX_RATE},
    {"HAS_FLAG", ConditionStat::HAS_FLAG},
};



std::string data_trim(const std::string& text) {
    const std::string whitespace = " \t\r\n";
    const size_t first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) return "";
    const size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
}

std::string data_lower(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
}

std::string data_upper(std::string text) {
    for (char& c : text) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return text;
}

bool data_parse_double(const std::string& text, double& value) {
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

bool data_parse_int(const std::string& text, int& value) {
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

bool data_parse_bool(const std::string& text, bool& value) {
    const std::string t = data_lower(data_trim(text));
    if (t == "true" || t == "1" || t == "yes" || t == "on") { value = true; return true; }
    if (t == "false" || t == "0" || t == "no" || t == "off") { value = false; return true; }
    return false;
}

std::string data_executable_directory() {
    char buffer[4096];
    const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (length <= 0) return "";
    buffer[length] = '\0';
    const std::string path(buffer);
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

struct DataTextLine {
    int line_no = 0;
    std::string key;
    std::string value;
};

struct DataTextBlock {
    std::string section;
    int start_line = 0;
    std::vector<DataTextLine> lines;
};

bool data_read_blocks(const std::string& path, std::vector<DataTextBlock>& blocks) {
    std::ifstream input(path.c_str());
    if (!input.is_open()) return false;

    blocks.clear();
    DataTextBlock current;
    bool in_block = false;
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
        line = data_trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;

        if (line.front() == '[' && line.back() == ']') {
            if (in_block) blocks.push_back(current);
            current = DataTextBlock();
            current.section = data_lower(data_trim(line.substr(1, line.size() - 2)));
            current.start_line = line_no;
            in_block = true;
            continue;
        }
        if (!in_block) {
            std::cerr << "[DataRegistry] " << path << ":" << line_no
                      << ": key outside a section ignored" << std::endl;
            continue;
        }
        const size_t equals = line.find('=');
        if (equals == std::string::npos) {
            std::cerr << "[DataRegistry] " << path << ":" << line_no
                      << ": missing '='; line ignored" << std::endl;
            continue;
        }
        DataTextLine entry;
        entry.line_no = line_no;
        entry.key = data_lower(data_trim(line.substr(0, equals)));
        entry.value = data_trim(line.substr(equals + 1));
        current.lines.push_back(entry);
    }
    if (in_block) blocks.push_back(current);
    return !blocks.empty();
}

std::vector<std::string> data_candidate_paths(const char* env_name, const char* filename) {
    std::vector<std::string> paths;
    const char* env_path = std::getenv(env_name);
    if (env_path != nullptr && env_path[0] != '\0') paths.push_back(env_path);
    paths.push_back(std::string("data/") + filename);
    paths.push_back(std::string("../data/") + filename);
    const std::string exe_dir = data_executable_directory();
    if (!exe_dir.empty()) {
        paths.push_back(exe_dir + "/data/" + filename);
        paths.push_back(exe_dir + "/../data/" + filename);
    }
    return paths;
}

bool data_load_blocks(const std::string& path, const char* env_name, const char* filename,
                      std::vector<DataTextBlock>& blocks, std::string& used_path) {
    if (!path.empty()) {
        if (data_read_blocks(path, blocks)) {
            used_path = path;
            return true;
        }
        return false;
    }
    for (const std::string& candidate : data_candidate_paths(env_name, filename)) {
        if (data_read_blocks(candidate, blocks)) {
            used_path = candidate;
            return true;
        }
    }
    return false;
}

template <typename Enum>
bool data_lookup_enum(const std::map<std::string, Enum>& map, const std::string& text, Enum& out) {
    const std::string key = data_upper(data_trim(text));
    typename std::map<std::string, Enum>::const_iterator it = map.find(key);
    if (it == map.end()) return false;
    out = it->second;
    return true;
}

bool data_split_fields(const std::string& text, std::map<std::string, std::string>& fields) {
    fields.clear();
    size_t start = 0;
    while (start <= text.size()) {
        const size_t comma = text.find(',', start);
        const std::string token = data_trim(
            comma == std::string::npos ? text.substr(start) : text.substr(start, comma - start));
        if (!token.empty()) {
            const size_t equals = token.find('=');
            if (equals == std::string::npos) return false;
            const std::string key = data_lower(data_trim(token.substr(0, equals)));
            if (key.empty()) return false;
            fields[key] = data_trim(token.substr(equals + 1));
        }
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return true;
}

bool data_parse_effect(const std::string& text, Effect& out) {
    std::map<std::string, std::string> fields;
    if (!data_split_fields(text, fields)) return false;

    EffectStat stat;
    std::map<std::string, std::string>::const_iterator stat_it = fields.find("stat");
    if (stat_it == fields.end() || !data_lookup_enum(g_effect_stat_to_enum, stat_it->second, stat)) {
        return false;
    }

    double value = 0.0;
    std::map<std::string, std::string>::const_iterator it = fields.find("value");
    if (it != fields.end() && !data_parse_double(it->second, value)) return false;

    int duration = 0;
    it = fields.find("duration");
    if (it != fields.end() && !data_parse_int(it->second, duration)) return false;

    std::string target = "self";
    it = fields.find("target");
    if (it != fields.end()) target = it->second;

    double chance = 1.0;
    it = fields.find("chance");
    if (it != fields.end() && !data_parse_double(it->second, chance)) return false;

    std::string tag;
    it = fields.find("tag");
    if (it != fields.end()) tag = it->second;

    out = Effect(stat, value, duration, target, chance, tag);
    return true;
}

bool data_parse_condition(const std::string& text, Condition& out) {
    std::map<std::string, std::string> fields;
    if (!data_split_fields(text, fields)) return false;

    ConditionStat stat;
    std::map<std::string, std::string>::const_iterator stat_it = fields.find("stat");
    if (stat_it == fields.end() || !data_lookup_enum(g_condition_stat_to_enum, stat_it->second, stat)) {
        return false;
    }
    std::map<std::string, std::string>::const_iterator op_it = fields.find("op");
    if (op_it == fields.end()) return false;
    const std::string op = data_trim(op_it->second);
    if (op != ">" && op != "<" && op != ">=" && op != "<=" && op != "==" && op != "!=") {
        return false;
    }

    std::map<std::string, std::string>::const_iterator it = fields.find("value_num");
    if (it != fields.end()) {
        double value = 0.0;
        if (!data_parse_double(it->second, value)) return false;
        out = Condition(stat, op, value);
        return true;
    }
    it = fields.find("value_bool");
    if (it != fields.end()) {
        bool value = false;
        if (!data_parse_bool(it->second, value)) return false;
        out = Condition(stat, op, value);
        return true;
    }
    it = fields.find("value_str");
    if (it != fields.end()) {
        out = Condition(stat, op, it->second);
        return true;
    }
    return false;
}

} // namespace

static void init_enum_name_maps() {
    g_building_name_to_enum.clear();
    g_tech_name_to_enum.clear();
    g_era_name_to_enum.clear();
    g_event_type_to_enum.clear();
    g_effect_stat_to_enum.clear();
    g_condition_stat_to_enum.clear();

    for (const auto& entry : kBuildingEnumNames) g_building_name_to_enum[entry.first] = entry.second;
    for (const auto& entry : kTechEraNames) g_era_name_to_enum[entry.first] = entry.second;
    for (const auto& entry : kTechIdNames) g_tech_name_to_enum[entry.first] = entry.second;
    for (const auto& entry : kEventTypeNames) g_event_type_to_enum[entry.first] = entry.second;
    for (const auto& entry : kEffectStatNames) g_effect_stat_to_enum[entry.first] = entry.second;
    for (const auto& entry : kConditionStatNames) g_condition_stat_to_enum[entry.first] = entry.second;
}

static void ensure_enum_name_maps() {
    if (g_building_name_to_enum.empty()) init_enum_name_maps();
}

bool load_buildings_from_txt(const std::string& path, std::vector<BuildingData>& out) {
    ensure_enum_name_maps();
    std::vector<DataTextBlock> blocks;
    std::string used_path;
    if (!data_load_blocks(path, "CIV_BUILDINGS_PATH", "buildings.txt", blocks, used_path)) {
        std::cerr << "[DataRegistry] buildings.txt not found; falling back to built-in table" << std::endl;
        return false;
    }

    std::vector<BuildingData> loaded;
    for (const DataTextBlock& block : blocks) {
        if (block.section != "building") continue;

        BuildingData bd;
        bd.cost = 0.0;
        bd.maintenance = 0.0;
        bd.max_per_settlement = 1;
        bd.is_wonder = false;
        std::vector<Effect> effects;
        std::vector<std::string> required_flags;
        bool has_id = false;
        bool has_name = false;
        bool valid = true;

        for (const DataTextLine& entry : block.lines) {
            if (entry.key == "id") {
                if (!data_lookup_enum(g_building_name_to_enum, entry.value, bd.type)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": unknown building id '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                } else {
                    has_id = true;
                }
            } else if (entry.key == "name") {
                bd.name = entry.value;
                has_name = !bd.name.empty();
            } else if (entry.key == "category") {
                bd.category = entry.value;
            } else if (entry.key == "cost") {
                if (!data_parse_double(entry.value, bd.cost)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid building cost '" << entry.value << "'" << std::endl;
                    valid = false;
                }
            } else if (entry.key == "maintenance") {
                if (!data_parse_double(entry.value, bd.maintenance)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid building maintenance '" << entry.value << "'" << std::endl;
                    valid = false;
                }
            } else if (entry.key == "max_per_settlement") {
                if (!data_parse_int(entry.value, bd.max_per_settlement)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid max_per_settlement '" << entry.value << "'" << std::endl;
                    valid = false;
                }
            } else if (entry.key == "effect") {
                Effect effect;
                if (!data_parse_effect(entry.value, effect)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid building effect '" << entry.value << "'" << std::endl;
                    valid = false;
                } else {
                    effects.push_back(effect);
                }
            } else if (entry.key == "required_flag") {
                if (!entry.value.empty()) required_flags.push_back(entry.value);
            } else if (entry.key == "is_wonder") {
                if (!data_parse_bool(entry.value, bd.is_wonder)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid is_wonder '" << entry.value << "'" << std::endl;
                    valid = false;
                }
            } else {
                std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                          << ": unknown building key '" << entry.key << "' ignored" << std::endl;
            }
        }

        if (!valid || !has_id || !has_name) {
            std::cerr << "[DataRegistry] " << used_path << ":" << block.start_line
                      << ": invalid building entry skipped" << std::endl;
            continue;
        }
        bd.effects = effects;
        bd.required_flags = required_flags;
        loaded.push_back(bd);
    }

    if (loaded.empty()) {
        std::cerr << "[DataRegistry] '" << used_path
                  << "' contains no valid [building] entries; falling back to built-in table" << std::endl;
        return false;
    }
    out.swap(loaded);
    std::cout << "[DataRegistry] loaded " << out.size()
              << " building(s) from " << used_path << std::endl;
    return true;
}


bool load_techs_from_txt(const std::string& path, std::vector<TechNode>& out) {
    ensure_enum_name_maps();
    std::vector<DataTextBlock> blocks;
    std::string used_path;
    if (!data_load_blocks(path, "CIV_TECHS_PATH", "techs.txt", blocks, used_path)) {
        std::cerr << "[DataRegistry] techs.txt not found; falling back to built-in tech tree" << std::endl;
        return false;
    }

    std::vector<TechNode> loaded;
    for (const DataTextBlock& block : blocks) {
        if (block.section != "tech") continue;

        TechID id = TechID::ORAL_TRADITION;
        std::string name;
        std::string domain = "General";
        TechEra era = TechEra::ANCIENT;
        double weight = 1.0;
        std::vector<TechID> prerequisites;
        std::vector<TechID> conflicts;
        std::vector<std::string> required_flags;
        std::vector<Effect> effects;
        bool has_id = false;
        bool has_name = false;
        bool valid = true;

        for (const DataTextLine& entry : block.lines) {
            if (entry.key == "id") {
                if (!data_lookup_enum(g_tech_name_to_enum, entry.value, id)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": unknown tech id '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                } else {
                    has_id = true;
                }
            } else if (entry.key == "name") {
                name = entry.value;
                has_name = !name.empty();
            } else if (entry.key == "domain") {
                domain = entry.value;
            } else if (entry.key == "era") {
                if (!data_lookup_enum(g_era_name_to_enum, entry.value, era)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": unknown tech era '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                }
            } else if (entry.key == "weight") {
                if (!data_parse_double(entry.value, weight)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid tech weight '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                }
            } else if (entry.key == "prerequisite") {
                TechID prerequisite;
                if (!data_lookup_enum(g_tech_name_to_enum, entry.value, prerequisite)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": unknown prerequisite '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                } else {
                    prerequisites.push_back(prerequisite);
                }
            } else if (entry.key == "conflict") {
                TechID conflict;
                if (!data_lookup_enum(g_tech_name_to_enum, entry.value, conflict)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": unknown conflict '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                } else {
                    conflicts.push_back(conflict);
                }
            } else if (entry.key == "required_flag") {
                if (!entry.value.empty()) required_flags.push_back(entry.value);
            } else if (entry.key == "effect") {
                Effect effect;
                if (!data_parse_effect(entry.value, effect)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid tech effect '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                } else {
                    effects.push_back(effect);
                }
            } else if (entry.key == "globally_discovered" || entry.key == "first_discovered_kingdom") {
                std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                          << ": runtime tech field '" << entry.key << "' ignored" << std::endl;
            } else {
                std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                          << ": unknown tech key '" << entry.key << "' ignored" << std::endl;
            }
        }

        if (!valid || !has_id || !has_name) {
            std::cerr << "[DataRegistry] " << used_path << ":" << block.start_line
                      << ": invalid tech entry skipped" << std::endl;
            continue;
        }
        loaded.emplace_back(id, name, domain, prerequisites, era, weight, effects,
                            conflicts, false, -1, required_flags);
    }

    if (loaded.empty()) {
        std::cerr << "[DataRegistry] '" << used_path
                  << "' contains no valid [tech] entries; falling back to built-in tech tree" << std::endl;
        return false;
    }
    out.swap(loaded);
    std::cout << "[DataRegistry] loaded " << out.size()
              << " tech(s) from " << used_path << std::endl;
    return true;
}


static std::vector<BuildingData> create_building_data() {
    std::vector<BuildingData> data;
    if (load_buildings_from_txt("", data)) return data;
    auto add_common = [&](BuildingType type, const std::string& name, const std::string& cat,
                          double cost, double maint, int max_per_sett,
    std::vector<Effect> effects, std::vector<std::string> required_flags = {}) {
        data.emplace_back(type, name, cat, cost, maint, max_per_sett,
                          effects, std::vector<std::string> {}, required_flags);
    };

    // 农业
    add_common(BuildingType::FARM, "农场", "agriculture", 30.0, 0.2, 3,
    { Effect(EffectStat::FOOD, 4.0) });
    add_common(BuildingType::GRANARY, "谷仓", "agriculture", 40.0, 0.3, 1,
    { Effect(EffectStat::FOOD, 3.0), Effect(EffectStat::FOOD_MOD, 0.05) });
    add_common(BuildingType::IRRIGATION_DITCH, "灌溉渠", "agriculture", 50.0, 0.4, 1,
    { Effect(EffectStat::FOOD_MOD, 0.15) });
    add_common(BuildingType::WINDMILL, "风车磨坊", "agriculture", 60.0, 0.5, 1,
    { Effect(EffectStat::FOOD, 4.0), Effect(EffectStat::FOOD_MOD, 0.05) });
    add_common(BuildingType::GREENHOUSE, "温室", "agriculture", 70.0, 0.6, 1,
    {   Effect(EffectStat::FOOD, 5.0), Effect(EffectStat::FOOD_MOD, 0.05),
        Effect(EffectStat::STABILITY, 1.0)
    });

    // 经济
    add_common(BuildingType::MARKET, "市场", "economy", 35.0, 0.3, 2,
    { Effect(EffectStat::GOLD, 3.0) });
    add_common(BuildingType::MARKET_SQUARE, "市场广场", "economy", 50.0, 0.5, 1,
    { Effect(EffectStat::GOLD, 5.0), Effect(EffectStat::TRADE_MOD, 0.05) });
    add_common(BuildingType::TRADING_POST, "商栈", "economy", 45.0, 0.4, 1,
    { Effect(EffectStat::GOLD, 3.0), Effect(EffectStat::TRADE_MOD, 0.10) });
    add_common(BuildingType::MINT, "铸币厂", "economy", 60.0, 0.6, 1,
    { Effect(EffectStat::GOLD, 3.0), Effect(EffectStat::TAX_MOD, 0.10) }, {"banking"});
    add_common(BuildingType::GUILD_HALL, "商会", "economy", 80.0, 0.8, 1,
    {   Effect(EffectStat::GOLD, 5.0), Effect(EffectStat::TRADE_MOD, 0.15),
        Effect(EffectStat::STABILITY, 1.0)
    }, {"banking"});
    add_common(BuildingType::WAREHOUSE, "仓库", "economy", 30.0, 0.2, 2,
    { Effect(EffectStat::FOOD, 2.0), Effect(EffectStat::GOLD, 1.0) });
    add_common(BuildingType::TAVERN, "酒馆", "economy", 25.0, 0.2, 2,
    { Effect(EffectStat::GOLD, 3.0), Effect(EffectStat::STABILITY, 1.0) });

    // 军事
    add_common(BuildingType::BARRACKS, "兵营", "military", 40.0, 0.4, 2,
    {   Effect(EffectStat::MILITARY_POWER_MOD, 0.05),
        Effect(EffectStat::ARMY_MAINTENANCE_MOD, -0.05)
    });
    add_common(BuildingType::TRAINING_GROUND, "训练场", "military", 50.0, 0.5, 1,
    { Effect(EffectStat::MILITARY_POWER_MOD, 0.08) });
    add_common(BuildingType::ARCHERY_RANGE, "靶场", "military", 45.0, 0.4, 1,
    {   Effect(EffectStat::MILITARY_POWER_MOD, 0.05),
        Effect(EffectStat::ATTACK_BONUS, 0.1)
    });
    add_common(BuildingType::STABLE, "马厩", "military", 55.0, 0.5, 1,
    {   Effect(EffectStat::MILITARY_POWER_MOD, 0.05),
        Effect(EffectStat::ROAD_SPEED_MOD, 0.10)
    });
    add_common(BuildingType::SIEGE_WORKSHOP, "攻城工坊", "military", 70.0, 0.7, 1,
    {   Effect(EffectStat::MILITARY_POWER_MOD, 0.10),
        Effect(EffectStat::ATTACK_BONUS, 0.15)
    }, {"gunpowder"});

    // 防御
    add_common(BuildingType::WALL, "城墙", "defense", 50.0, 0.5, 1,
    { Effect(EffectStat::DEFENSE_BONUS, 0.5) });
    add_common(BuildingType::FORTRESS, "要塞", "defense", 80.0, 0.8, 1,
    {   Effect(EffectStat::DEFENSE_BONUS, 1.0),
        Effect(EffectStat::STABILITY, 2.0)
    });
    add_common(BuildingType::WATCHTOWER, "瞭望塔", "defense", 20.0, 0.2, 3,
    { Effect(EffectStat::DEFENSE_BONUS, 0.2) });
    add_common(BuildingType::MOAT, "护城河", "defense", 60.0, 0.6, 1,
    {   Effect(EffectStat::DEFENSE_BONUS, 0.4),
        Effect(EffectStat::STABILITY, 1.0)
    });

    // 科技
    add_common(BuildingType::ACADEMY, "学院", "tech", 60.0, 0.6, 2,
    { Effect(EffectStat::RESEARCH_POINTS, 0.02) });
    add_common(BuildingType::LIBRARY, "图书馆", "tech", 50.0, 0.5, 2,
    { Effect(EffectStat::RESEARCH_POINTS, 0.03) });
    add_common(BuildingType::UNIVERSITY, "大学", "tech", 100.0, 1.0, 1,
    {   Effect(EffectStat::RESEARCH_POINTS, 0.05),
        Effect(EffectStat::STABILITY, 2.0)
    }, {"printing"});
    add_common(BuildingType::OBSERVATORY, "天文台", "tech", 80.0, 0.8, 1,
    { Effect(EffectStat::RESEARCH_POINTS, 0.03) }, {"astronomy"});
    add_common(BuildingType::SAGE_HALL, "贤者厅", "tech", 90.0, 0.9, 1,
    {   Effect(EffectStat::RESEARCH_POINTS, 0.03),
        Effect(EffectStat::STABILITY, 3.0)
    });

    // 文化
    add_common(BuildingType::TEMPLE, "神庙", "culture", 40.0, 0.4, 3,
    { Effect(EffectStat::STABILITY, 3.0) });
    add_common(BuildingType::CATHEDRAL, "大教堂", "culture", 80.0, 0.8, 1,
    {   Effect(EffectStat::STABILITY, 5.0),
        Effect(EffectStat::CULTURE_CHANGE_MOD, 0.05)
    });
    add_common(BuildingType::THEATER, "剧院", "culture", 70.0, 0.7, 1,
    {   Effect(EffectStat::STABILITY, 4.0),
        Effect(EffectStat::CULTURE_CHANGE_MOD, 0.03)
    });
    add_common(BuildingType::ARENA, "竞技场", "culture", 65.0, 0.6, 1,
    {   Effect(EffectStat::STABILITY, 3.0),
        Effect(EffectStat::GOLD, 5.0)
    });
    add_common(BuildingType::MONUMENT, "纪念碑", "culture", 55.0, 0.5, 2,
    {   Effect(EffectStat::STABILITY, 2.0),
        Effect(EffectStat::CULTURE_CHANGE_MOD, 0.02)
    });

    // 民生/福利
    add_common(BuildingType::HOSPITAL, "医院", "welfare", 70.0, 0.7, 1,
    {   Effect(EffectStat::GROWTH_MOD, 0.10),
        Effect(EffectStat::STABILITY, 2.0)
    });
    add_common(BuildingType::ORPHANAGE, "孤儿院", "welfare", 40.0, 0.4, 1,
    {   Effect(EffectStat::STABILITY, 2.0),
        Effect(EffectStat::GROWTH_MOD, 0.05)
    });
    add_common(BuildingType::BATHHOUSE, "浴场", "welfare", 45.0, 0.4, 1,
    {   Effect(EffectStat::STABILITY, 2.0),
        Effect(EffectStat::GOLD, 3.0)
    });
    add_common(BuildingType::AQUEDUCT, "水渠", "welfare", 60.0, 0.6, 1,
    {   Effect(EffectStat::FOOD_MOD, 0.05),
        Effect(EffectStat::GROWTH_MOD, 0.05)
    }, {"sanitation"});
    add_common(BuildingType::WELL, "水井", "welfare", 15.0, 0.1, 5,
    {   Effect(EffectStat::FOOD_MOD, 0.02),
        Effect(EffectStat::GROWTH_MOD, 0.02)
    });

    // 航海
    add_common(BuildingType::HARBOR, "港口", "naval", 55.0, 0.5, 1,
    {   Effect(EffectStat::GOLD, 10.0),
        Effect(EffectStat::TRADE_MOD, 0.05)
    });
    add_common(BuildingType::SHIPYARD, "船坞", "naval", 60.0, 0.6, 1,
    {   Effect(EffectStat::GOLD, 5.0),
        Effect(EffectStat::TRADE_MOD, 0.10),
        Effect(EffectStat::ROAD_SPEED_MOD, 0.05)
    });
    add_common(BuildingType::LIGHTHOUSE, "灯塔", "naval", 50.0, 0.5, 1,
    {   Effect(EffectStat::GOLD, 4.0),
        Effect(EffectStat::STABILITY, 1.0)
    });
    add_common(BuildingType::FISHERY, "渔场", "naval", 30.0, 0.3, 2,
    { Effect(EffectStat::FOOD, 6.0) });

    // 通用矿场
    add_common(BuildingType::MINE, "矿场", "economy", 40.0, 0.5, 1,
    { Effect(EffectStat::GOLD, 5.0) });

    // 奇观（全服唯一）
    auto add_wonder = [&](BuildingType type, const std::string& name, double cost,
                          std::vector<Effect> effects, std::vector<std::string> required_flags = {}) {
        data.emplace_back(type, name, "wonder", cost, 0.0, 1, effects,
                          std::vector<std::string> {}, required_flags);
        data.back().is_wonder = true;
    };
    add_wonder(BuildingType::GREAT_PYRAMID, "大金字塔", Balance::WONDER_PYRAMID_COST,
    { Effect(EffectStat::STABILITY, Balance::WONDER_PYRAMID_STABILITY_BONUS) }, {"geometry"});
    add_wonder(BuildingType::GRAND_LIBRARY, "大图书馆", Balance::WONDER_LIBRARY_COST,
    { Effect(EffectStat::RESEARCH_RATE_MOD, Balance::WONDER_LIBRARY_RESEARCH_MOD) }, {"literate"});
    add_wonder(BuildingType::COLOSSUS, "巨像", Balance::WONDER_COLOSSUS_COST,
    { Effect(EffectStat::GOLD, Balance::WONDER_COLOSSUS_GOLD) }, {"lateen_sail"});
    add_wonder(BuildingType::GREAT_WALL, "长城", Balance::WONDER_WALL_COST,
    { Effect(EffectStat::DEFENSE_BONUS, Balance::WONDER_WALL_DEFENSE_BONUS) }, {"fortified"});

    return data;
}

static void init_tech_pool() {
    globalTechPool.clear();
    if (load_techs_from_txt("", globalTechPool)) return;

    // ========================================================================
    // 通用基础 (General)
    // ========================================================================

    globalTechPool.emplace_back(
        TechID::ORAL_TRADITION, "口头传统", "General",
        std::vector<TechID>{}, TechEra::ANCIENT, 1.2,
        std::vector<Effect>{ Effect(EffectStat::STABILITY, 2.0), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "oral_tradition") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::PRIMITIVE_COUNTING, "原始计数", "General",
        std::vector<TechID>{}, TechEra::ANCIENT, 1.1,
        std::vector<Effect>{ Effect(EffectStat::TAX_MOD, 0.02), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "counting") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::WRITING, "文字", "General",
        std::vector<TechID>{TechID::PRIMITIVE_COUNTING}, TechEra::CLASSICAL, 1.5,
        std::vector<Effect>{ Effect(EffectStat::RESEARCH_RATE_MOD, 0.10), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "literate") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::MATHEMATICS, "数学", "General",
        std::vector<TechID>{TechID::WRITING}, TechEra::CLASSICAL, 1.3,
        std::vector<Effect>{ Effect(EffectStat::BUILDING_COST_MOD, -0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "geometry") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::PHILOSOPHY, "哲学", "General",
        std::vector<TechID>{TechID::WRITING}, TechEra::CLASSICAL, 1.4,
        std::vector<Effect>{ Effect(EffectStat::RESEARCH_RATE_MOD, 0.08), Effect(EffectStat::STABILITY, 3.0) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::LOGIC, "逻辑学", "General",
        std::vector<TechID>{TechID::MATHEMATICS, TechID::PHILOSOPHY}, TechEra::MEDIEVAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::RESEARCH_RATE_MOD, 0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "logical_reasoning") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::RHETORIC, "修辞学", "General",
        std::vector<TechID>{TechID::WRITING}, TechEra::CLASSICAL, 1.0,
        std::vector<Effect>{ Effect(EffectStat::DIPLOMACY, 0.10), Effect(EffectStat::STABILITY, 2.0) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::EDUCATION, "教育体系", "General",
        std::vector<TechID>{TechID::WRITING, TechID::PHILOSOPHY}, TechEra::MEDIEVAL, 1.3,
        std::vector<Effect>{ Effect(EffectStat::RESEARCH_RATE_MOD, 0.15), Effect(EffectStat::GROWTH_MOD, 0.05) },
        std::vector<TechID>{},
        false, -1
    );

    // ========================================================================
    // 农业 (Agriculture)
    // ========================================================================

    globalTechPool.emplace_back(
        TechID::SLASH_BURN, "刀耕火种", "Agriculture",
        std::vector<TechID>{}, TechEra::ANCIENT, 1.2,
        std::vector<Effect>{ Effect(EffectStat::FOOD, 2.0) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::PLOUGH_AND_DRAUGHT, "犁与畜力", "Agriculture",
        std::vector<TechID>{TechID::SLASH_BURN}, TechEra::CLASSICAL, 1.4,
        std::vector<Effect>{ Effect(EffectStat::FOOD_MOD, 0.15), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "heavy_plow") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::TERRACE_FARMING, "梯田", "Agriculture",
        std::vector<TechID>{TechID::PLOUGH_AND_DRAUGHT}, TechEra::CLASSICAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::FOOD_MOD, 0.08), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "terrace_farming") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::THREE_FIELD_SYSTEM, "三圃轮作", "Agriculture",
        std::vector<TechID>{TechID::TERRACE_FARMING}, TechEra::MEDIEVAL, 1.5,
        std::vector<Effect>{ Effect(EffectStat::FOOD_MOD, 0.20), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "crop_rotation") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::FERTILIZER_APPLICATION, "肥料应用", "Agriculture",
        std::vector<TechID>{TechID::THREE_FIELD_SYSTEM}, TechEra::RENAISSANCE, 1.3,
        std::vector<Effect>{ Effect(EffectStat::FOOD_MOD, 0.15), Effect(EffectStat::SOIL_DEGRADE_PROB, -0.5) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::AGRICULTURAL_REVOLUTION, "农业革命", "Agriculture",
        std::vector<TechID>{TechID::FERTILIZER_APPLICATION, TechID::WATER_MILL}, TechEra::RENAISSANCE, 1.6,
        std::vector<Effect>{ Effect(EffectStat::FOOD_MOD, 0.25), Effect(EffectStat::POPULATION_CAP_MOD, 0.30), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "agrarian") },
        std::vector<TechID>{},
        false, -1,
        std::vector<std::string>{"crop_rotation"}
    );
    globalTechPool.emplace_back(
        TechID::VINEYARD_CULTIVATION, "葡萄栽培", "Agriculture",
        std::vector<TechID>{TechID::PLOUGH_AND_DRAUGHT}, TechEra::CLASSICAL, 0.9,
        std::vector<Effect>{ Effect(EffectStat::FOOD, 3.0), Effect(EffectStat::GOLD, 2.0) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::OLIVE_CULTIVATION, "橄榄栽培", "Agriculture",
        std::vector<TechID>{TechID::PLOUGH_AND_DRAUGHT}, TechEra::CLASSICAL, 0.9,
        std::vector<Effect>{ Effect(EffectStat::FOOD, 2.0), Effect(EffectStat::GOLD, 3.0) },
        std::vector<TechID>{},
        false, -1
    );

    // ========================================================================
    // 工业与工程 (Industry)
    // ========================================================================

    globalTechPool.emplace_back(
        TechID::STONEWORKING, "石工技术", "Industry",
        std::vector<TechID>{}, TechEra::CLASSICAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::BUILDING_COST_MOD, -0.05) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::ARCH_STRUCTURE, "拱券结构", "Industry",
        std::vector<TechID>{TechID::STONEWORKING}, TechEra::CLASSICAL, 1.3,
        std::vector<Effect>{ Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "arches") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::WATER_MILL, "水力机械", "Industry",
        std::vector<TechID>{TechID::ARCH_STRUCTURE, TechID::MATHEMATICS}, TechEra::MEDIEVAL, 1.4,
        std::vector<Effect>{ Effect(EffectStat::FOOD_MOD, 0.10), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "water_mill") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::BLAST_FURNACE, "冶铁高炉", "Industry",
        std::vector<TechID>{TechID::IRON_WEAPONS, TechID::ARCH_STRUCTURE}, TechEra::MEDIEVAL, 1.5,
        std::vector<Effect>{ Effect(EffectStat::GOLD_MOD, 0.08), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "bloomery") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::PRECISION_CLOCKWORK, "精密钟表", "Industry",
        std::vector<TechID>{TechID::MACHINERY, TechID::MATHEMATICS}, TechEra::RENAISSANCE, 1.3,
        std::vector<Effect>{ Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "precision") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::MINING_TECHNIQUES, "采矿技术", "Industry",
        std::vector<TechID>{TechID::STONEWORKING}, TechEra::CLASSICAL, 1.1,
        std::vector<Effect>{ Effect(EffectStat::GOLD_MOD, 0.05) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::METALLURGY, "冶金术", "Industry",
        std::vector<TechID>{TechID::MINING_TECHNIQUES, TechID::BRONZE_WEAPONS}, TechEra::CLASSICAL, 1.3,
        std::vector<Effect>{ Effect(EffectStat::GOLD_MOD, 0.05), Effect(EffectStat::MILITARY_POWER_MOD, 0.05) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::MACHINERY, "机械", "Industry",
        std::vector<TechID>{TechID::METALLURGY, TechID::MATHEMATICS}, TechEra::MEDIEVAL, 1.4,
        std::vector<Effect>{ Effect(EffectStat::BUILDING_COST_MOD, -0.08), Effect(EffectStat::FOOD_MOD, 0.03) },
        std::vector<TechID>{},
        false, -1
    );

    // ========================================================================
    // 军事 (Military)
    // ========================================================================

    globalTechPool.emplace_back(
        TechID::TRIBAL_WARRIORS, "部落勇士", "Military",
        std::vector<TechID>{}, TechEra::ANCIENT, 1.3,
        std::vector<Effect>{ Effect(EffectStat::ARMY, 5.0) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::BRONZE_WEAPONS, "青铜兵器", "Military",
        std::vector<TechID>{TechID::MINING_TECHNIQUES}, TechEra::CLASSICAL, 1.4,
        std::vector<Effect>{ Effect(EffectStat::ATTACK_BONUS, 0.10) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::MILITARY_DRILL, "军事训练", "Military",
        std::vector<TechID>{TechID::BRONZE_WEAPONS}, TechEra::CLASSICAL, 1.3,
        std::vector<Effect>{ Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "drilled") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::IRON_WEAPONS, "铁器兵器", "Military",
        std::vector<TechID>{TechID::BRONZE_WEAPONS, TechID::METALLURGY}, TechEra::CLASSICAL, 1.5,
        std::vector<Effect>{ Effect(EffectStat::ATTACK_BONUS, 0.15), Effect(EffectStat::DEFENSE_BONUS, 0.05) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::CAVALRY_TAMING, "骑兵驯化", "Military",
        std::vector<TechID>{TechID::PLOUGH_AND_DRAUGHT, TechID::MILITARY_DRILL}, TechEra::CLASSICAL, 1.4,
        std::vector<Effect>{ Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "cavalry") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::SIEGE_ENGINEERING, "攻城工程", "Military",
        std::vector<TechID>{TechID::MATHEMATICS, TechID::IRON_WEAPONS}, TechEra::MEDIEVAL, 1.5,
        std::vector<Effect>{ Effect(EffectStat::ATTACK_BONUS, 0.10), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "siege_engineering") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::GUNPOWDER, "火药", "Military",
        std::vector<TechID>{TechID::ALCHEMY, TechID::BLAST_FURNACE}, TechEra::RENAISSANCE, 1.8,
        std::vector<Effect>{ Effect(EffectStat::ATTACK_BONUS, 0.25), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "gunpowder") },
        std::vector<TechID>{},
        false, -1,
        std::vector<std::string>{"alchemy"}
    );
    globalTechPool.emplace_back(
        TechID::PROFESSIONAL_ARMY, "军事职业化", "Military",
        std::vector<TechID>{TechID::GUNPOWDER, TechID::CENTRALIZATION}, TechEra::RENAISSANCE, 1.6,
        std::vector<Effect>{ Effect(EffectStat::MILITARY_POWER_MOD, 0.30), Effect(EffectStat::ARMY_MAINTENANCE_MOD, 0.20), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "professional_army") },
        std::vector<TechID>{TechID::FEUDALISM},
        false, -1,
        std::vector<std::string>{"drilled"}
    );
    globalTechPool.emplace_back(
        TechID::FORTIFICATION_TECHNIQUE, "防御工事技术", "Military",
        std::vector<TechID>{TechID::ARCH_STRUCTURE}, TechEra::MEDIEVAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::DEFENSE_BONUS, 0.15), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "fortified") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::NAVAL_WARFARE, "海战战术", "Military",
        std::vector<TechID>{TechID::LATEEN_SAIL, TechID::BRONZE_WEAPONS}, TechEra::CLASSICAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::ATTACK_BONUS, 0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "naval_warfare") },
        std::vector<TechID>{},
        false, -1
    );


    // ========================================================================
    // 航海与探索 (Naval)
    // ========================================================================
    globalTechPool.emplace_back(
        TechID::CANOE, "独木舟", "Naval",
        std::vector<TechID>{}, TechEra::ANCIENT, 1.1,
        std::vector<Effect>{ Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "canoe") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::LATEEN_SAIL, "三角帆", "Naval",
        std::vector<TechID>{TechID::CANOE}, TechEra::CLASSICAL, 1.3,
        std::vector<Effect>{ Effect(EffectStat::TRADE_MOD, 0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "lateen_sail") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::ASTRONOMICAL_NAVIGATION, "天文导航", "Naval",
        std::vector<TechID>{TechID::LATEEN_SAIL, TechID::MATHEMATICS}, TechEra::MEDIEVAL, 1.5,
        std::vector<Effect>{ Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "astronomy") },
        std::vector<TechID>{},
        false, -1,
        std::vector<std::string>{"lateen_sail"}
    );
    globalTechPool.emplace_back(
        TechID::CARAVEL, "远洋大帆船", "Naval",
        std::vector<TechID>{TechID::ASTRONOMICAL_NAVIGATION, TechID::PORT_HARBOR_TECH}, TechEra::RENAISSANCE, 1.6,
        std::vector<Effect>{ Effect(EffectStat::TRADE_MOD, 0.15), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "caravel") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::PORT_HARBOR_TECH, "港口技术", "Naval",
        std::vector<TechID>{TechID::LATEEN_SAIL}, TechEra::CLASSICAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::GOLD_MOD, 0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "harbor_tech") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::DEEP_SEA_FISHING, "远洋渔业", "Naval",
        std::vector<TechID>{TechID::CARAVEL}, TechEra::RENAISSANCE, 1.1,
        std::vector<Effect>{ Effect(EffectStat::FOOD_MOD, 0.10) },
        std::vector<TechID>{},
        false, -1,
        std::vector<std::string>{"caravel"}
    );
    globalTechPool.emplace_back(
        TechID::COMPASS, "指南针", "Naval",
        std::vector<TechID>{TechID::ASTRONOMICAL_NAVIGATION}, TechEra::MEDIEVAL, 1.3,
        std::vector<Effect>{ Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "compass") },
        std::vector<TechID>{},
        false, -1
    );

    // ========================================================================
    // 经济与商业 (Economy)
    // ========================================================================
    globalTechPool.emplace_back(
        TechID::BARTER, "物物交换", "Economy",
        std::vector<TechID>{}, TechEra::ANCIENT, 1.0,
        std::vector<Effect>{ Effect(EffectStat::TRADE_MOD, 0.02) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::WEIGHTED_CURRENCY, "称量货币", "Economy",
        std::vector<TechID>{TechID::PRIMITIVE_COUNTING}, TechEra::CLASSICAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::TAX_MOD, 0.05) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::COINAGE, "铸币", "Economy",
        std::vector<TechID>{TechID::WEIGHTED_CURRENCY, TechID::METALLURGY}, TechEra::CLASSICAL, 1.4,
        std::vector<Effect>{ Effect(EffectStat::TAX_MOD, 0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "coinage") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::EARLY_BANKING, "早期银行业", "Economy",
        std::vector<TechID>{TechID::COINAGE, TechID::WRITING}, TechEra::MEDIEVAL, 1.5,
        std::vector<Effect>{ Effect(EffectStat::GOLD_MOD, 0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "banking") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::GUILD_SYSTEM, "行会制度", "Economy",
        std::vector<TechID>{TechID::COINAGE}, TechEra::MEDIEVAL, 1.3,
        std::vector<Effect>{ Effect(EffectStat::BUILDING_COST_MOD, -0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "guilds") },
        std::vector<TechID>{TechID::MERCANTILISM},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::CHARTER_COMPANY, "公司特许状", "Economy",
        std::vector<TechID>{TechID::GUILD_SYSTEM, TechID::CARAVEL}, TechEra::RENAISSANCE, 1.6,
        std::vector<Effect>{ Effect(EffectStat::TRADE_MOD, 0.20), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "capitalism") },
        std::vector<TechID>{TechID::MERCANTILISM},
        false, -1,
        std::vector<std::string>{"banking"}
    );
    globalTechPool.emplace_back(
        TechID::MERCANTILISM, "重商主义", "Economy",
        std::vector<TechID>{TechID::CARAVEL, TechID::COINAGE}, TechEra::RENAISSANCE, 1.5,
        std::vector<Effect>{ Effect(EffectStat::TRADE_MOD, 0.10), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "mercantilism") },
        std::vector<TechID>{TechID::CHARTER_COMPANY, TechID::FREE_TRADE, TechID::GUILD_SYSTEM},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::FREE_TRADE, "自由贸易", "Economy",
        std::vector<TechID>{TechID::CHARTER_COMPANY}, TechEra::RENAISSANCE, 1.5,
        std::vector<Effect>{ Effect(EffectStat::TRADE_MOD, 0.25), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "free_trade") },
        std::vector<TechID>{TechID::MERCANTILISM},
        false, -1,
        std::vector<std::string>{"banking"}
    );
    globalTechPool.emplace_back(
        TechID::ACCOUNTING, "会计学", "Economy",
        std::vector<TechID>{TechID::WRITING, TechID::MATHEMATICS}, TechEra::MEDIEVAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::TAX_MOD, 0.05), Effect(EffectStat::GOLD_MOD, 0.03) },
        std::vector<TechID>{},
        false, -1
    );

    // ========================================================================
    // 文化与宗教 (Culture)
    // ========================================================================
    globalTechPool.emplace_back(
        TechID::TOTEMISM, "图腾崇拜", "Culture",
        std::vector<TechID>{}, TechEra::ANCIENT, 1.1,
        std::vector<Effect>{ Effect(EffectStat::STABILITY, 2.0), Effect(EffectStat::CULTURE_CHANGE_MOD, 0.02) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::POLYTHEISM, "多神教", "Culture",
        std::vector<TechID>{TechID::PHILOSOPHY}, TechEra::CLASSICAL, 1.3,
        std::vector<Effect>{ Effect(EffectStat::CULTURE_CHANGE_MOD, 0.05), Effect(EffectStat::STABILITY, 2.0) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::MONOTHEISM, "一神教", "Culture",
        std::vector<TechID>{TechID::POLYTHEISM}, TechEra::CLASSICAL, 1.4,
        std::vector<Effect>{ Effect(EffectStat::STABILITY, 5.0), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "organized_religion") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::SCRIPTURE, "宗教经典", "Culture",
        std::vector<TechID>{TechID::MONOTHEISM, TechID::WRITING}, TechEra::MEDIEVAL, 1.3,
        std::vector<Effect>{ Effect(EffectStat::CULTURE_CHANGE_MOD, 0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "scripture") },
        std::vector<TechID>{TechID::RENAISSANCE_HUMANISM},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::RENAISSANCE_HUMANISM, "文艺复兴人文主义", "Culture",
        std::vector<TechID>{TechID::PHILOSOPHY, TechID::ART_PATRONAGE}, TechEra::RENAISSANCE, 1.7,
        std::vector<Effect>{ Effect(EffectStat::RESEARCH_RATE_MOD, 0.20), Effect(EffectStat::STABILITY, 5.0), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "humanism") },
        std::vector<TechID>{TechID::SCRIPTURE},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::ART_PATRONAGE, "艺术赞助", "Culture",
        std::vector<TechID>{TechID::COINAGE, TechID::EPIC_POETRY}, TechEra::MEDIEVAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::STABILITY, 3.0), Effect(EffectStat::CULTURE_CHANGE_MOD, 0.03) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::EPIC_POETRY, "史诗诗歌", "Culture",
        std::vector<TechID>{TechID::ORAL_TRADITION, TechID::WRITING}, TechEra::CLASSICAL, 1.1,
        std::vector<Effect>{ Effect(EffectStat::STABILITY, 2.0), Effect(EffectStat::CULTURE_CHANGE_MOD, 0.02) },
        std::vector<TechID>{},
        false, -1
    );

    // ========================================================================
    // 政治与治理 (Politics)
    // ========================================================================
    globalTechPool.emplace_back(
        TechID::TRIBAL_COUNCIL, "部落议事", "Politics",
        std::vector<TechID>{}, TechEra::ANCIENT, 1.1,
        std::vector<Effect>{ Effect(EffectStat::STABILITY, 2.0) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::CUSTOMARY_LAW, "习惯法", "Politics",
        std::vector<TechID>{TechID::ORAL_TRADITION}, TechEra::CLASSICAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::STABILITY, 3.0) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::STATUTORY_LAW, "成文法", "Politics",
        std::vector<TechID>{TechID::CUSTOMARY_LAW, TechID::WRITING}, TechEra::CLASSICAL, 1.4,
        std::vector<Effect>{ Effect(EffectStat::STABILITY, 5.0), Effect(EffectStat::REBELLION_RISK_MOD, -0.05) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::BUREAUCRACY, "官僚制", "Politics",
        std::vector<TechID>{TechID::STATUTORY_LAW, TechID::EDUCATION}, TechEra::MEDIEVAL, 1.5,
        std::vector<Effect>{ Effect(EffectStat::TAX_MOD, 0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "bureaucracy") },
        std::vector<TechID>{TechID::FEUDALISM},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::CENTRALIZATION, "中央集权", "Politics",
        std::vector<TechID>{TechID::BUREAUCRACY}, TechEra::MEDIEVAL, 1.6,
        std::vector<Effect>{ Effect(EffectStat::TAX_MOD, 0.10), Effect(EffectStat::REBELLION_RISK_MOD, -0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "centralized") },
        std::vector<TechID>{TechID::FEUDALISM},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::FEUDALISM, "封建制", "Politics",
        std::vector<TechID>{TechID::CAVALRY_TAMING, TechID::CUSTOMARY_LAW}, TechEra::MEDIEVAL, 1.5,
        std::vector<Effect>{ Effect(EffectStat::ARMY_MAINTENANCE_MOD, -0.20), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "feudal") },
        std::vector<TechID>{TechID::CENTRALIZATION, TechID::PROFESSIONAL_ARMY, TechID::BUREAUCRACY, TechID::IMPERIAL_ADMINISTRATION},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::REPUBLICANISM, "共和主义", "Politics",
        std::vector<TechID>{TechID::PHILOSOPHY, TechID::STATUTORY_LAW}, TechEra::RENAISSANCE, 1.6,
        std::vector<Effect>{ Effect(EffectStat::RESEARCH_RATE_MOD, 0.15), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "republic") },
        std::vector<TechID>{TechID::ABSOLUTISM, TechID::IMPERIAL_ADMINISTRATION},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::ABSOLUTISM, "君主专制", "Politics",
        std::vector<TechID>{TechID::CENTRALIZATION}, TechEra::RENAISSANCE, 1.5,
        std::vector<Effect>{ Effect(EffectStat::STABILITY, 5.0), Effect(EffectStat::MILITARY_POWER_MOD, 0.10), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "absolutism") },
        std::vector<TechID>{TechID::REPUBLICANISM, TechID::CONSTITUTIONALISM, TechID::DEMOCRACY},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::NATIONALISM, "民族主义", "Politics",
        std::vector<TechID>{TechID::EPIC_POETRY, TechID::STATUTORY_LAW}, TechEra::RENAISSANCE, 1.7,
        std::vector<Effect>{ Effect(EffectStat::STABILITY, 5.0), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "nationalism") },
        std::vector<TechID>{},
        false, -1,
        std::vector<std::string>{"literate"}
    );
    globalTechPool.emplace_back(
        TechID::CONSTITUTIONALISM, "宪政主义", "Politics",
        std::vector<TechID>{TechID::STATUTORY_LAW, TechID::PHILOSOPHY}, TechEra::RENAISSANCE, 1.6,
        std::vector<Effect>{ Effect(EffectStat::REBELLION_RISK_MOD, -0.10), Effect(EffectStat::STABILITY_REGEN_MOD, 0.20), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "constitutional") },
        std::vector<TechID>{TechID::ABSOLUTISM},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::DEMOCRACY, "民主制度", "Politics",
        std::vector<TechID>{TechID::CONSTITUTIONALISM, TechID::REPUBLICANISM}, TechEra::RENAISSANCE, 1.8,
        std::vector<Effect>{ Effect(EffectStat::STABILITY_REGEN_MOD, 0.30), Effect(EffectStat::REBELLION_RISK_MOD, -0.15), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "democracy") },
        std::vector<TechID>{TechID::ABSOLUTISM},
        false, -1,
        std::vector<std::string>{"humanism"}
    );
    globalTechPool.emplace_back(
        TechID::IMPERIAL_ADMINISTRATION, "帝国行政", "Politics",
        std::vector<TechID>{TechID::CENTRALIZATION, TechID::BUREAUCRACY}, TechEra::RENAISSANCE, 1.5,
        std::vector<Effect>{ Effect(EffectStat::TAX_MOD, 0.08), Effect(EffectStat::EXPANSION_COST_MOD, -0.15), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "imperial") },
        std::vector<TechID>{TechID::REPUBLICANISM, TechID::FEUDALISM},
        false, -1,
        std::vector<std::string>{"centralized"}
    );

    // ========================================================================
    // 医学与卫生 (Medicine)
    // ========================================================================
    globalTechPool.emplace_back(
        TechID::HERBALISM, "草药学", "Medicine",
        std::vector<TechID>{}, TechEra::CLASSICAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::GROWTH_MOD, 0.03), Effect(EffectStat::STABILITY, 1.0) },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::PUBLIC_SANITATION, "公共卫生", "Medicine",
        std::vector<TechID>{TechID::HERBALISM, TechID::ARCH_STRUCTURE}, TechEra::MEDIEVAL, 1.4,
        std::vector<Effect>{ Effect(EffectStat::GROWTH_MOD, 0.08), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "sanitation") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::ANATOMY, "解剖学", "Medicine",
        std::vector<TechID>{TechID::HERBALISM, TechID::RENAISSANCE_HUMANISM}, TechEra::RENAISSANCE, 1.5,
        std::vector<Effect>{ Effect(EffectStat::GROWTH_MOD, 0.10), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "anatomy") },
        std::vector<TechID>{},
        false, -1,
        std::vector<std::string>{"sanitation"}
    );
    globalTechPool.emplace_back(
        TechID::SURGERY, "外科手术", "Medicine",
        std::vector<TechID>{TechID::ANATOMY}, TechEra::RENAISSANCE, 1.4,
        std::vector<Effect>{ Effect(EffectStat::GROWTH_MOD, 0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "surgery") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::EPIDEMIOLOGY, "流行病学", "Medicine",
        std::vector<TechID>{TechID::PUBLIC_SANITATION}, TechEra::RENAISSANCE, 1.3,
        std::vector<Effect>{ Effect(EffectStat::GROWTH_MOD, 0.05), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "epidemiology") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::PHARMACOPOEIA, "药典", "Medicine",
        std::vector<TechID>{TechID::HERBALISM, TechID::WRITING}, TechEra::MEDIEVAL, 1.2,
        std::vector<Effect>{ Effect(EffectStat::STABILITY, 2.0), Effect(EffectStat::GROWTH_MOD, 0.03) },
        std::vector<TechID>{},
        false, -1
    );

    // ========================================================================
    // 补充与交叉 (Cross)
    // ========================================================================
    globalTechPool.emplace_back(
        TechID::ALCHEMY, "炼金术", "Industry",
        std::vector<TechID>{TechID::METALLURGY, TechID::PHILOSOPHY}, TechEra::MEDIEVAL, 1.3,
        std::vector<Effect>{ Effect(EffectStat::RESEARCH_RATE_MOD, 0.03), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "alchemy") },
        std::vector<TechID>{},
        false, -1
    );
    globalTechPool.emplace_back(
        TechID::PRINTING_PRESS, "印刷术", "Culture",
        std::vector<TechID>{TechID::WRITING, TechID::MACHINERY}, TechEra::RENAISSANCE, 1.6,
        std::vector<Effect>{ Effect(EffectStat::RESEARCH_RATE_MOD, 0.20), Effect(EffectStat::UNLOCK_FLAG, 0.0, 0, "self", 1.0, "printing") },
        std::vector<TechID>{},
        false, -1,
        std::vector<std::string>{"logical_reasoning"}
    );

    std::cout << "[INFO] 科技树初始化完成，共 " << globalTechPool.size() << " 个科技节点。" << std::endl;
}

bool load_event_templates_from_txt(const std::string& path, std::vector<EventTemplate>& out) {
    ensure_enum_name_maps();
    std::vector<DataTextBlock> blocks;
    std::string used_path;
    if (!data_load_blocks(path, "CIV_EVENT_TEMPLATES_PATH", "event_templates.txt", blocks, used_path)) {
        std::cerr << "[DataRegistry] event_templates.txt not found; falling back to built-in templates" << std::endl;
        return false;
    }

    std::vector<EventTemplate> loaded;
    for (const DataTextBlock& block : blocks) {
        if (block.section != "event_template") continue;

        EventTemplate ev;
        ev.id = 0;
        ev.type = EventType::SOCIAL;
        ev.probability = 1.0;
        ev.scope = "domestic";
        ev.cooldown = 0;
        ev.last_triggered_turn = -1;
        ev.record = true;
        ev.is_international = false;
        ev.is_story = false;
        ev.valid = true;
        bool has_id = false;
        bool has_name = false;
        bool valid = true;

        for (const DataTextLine& entry : block.lines) {
            if (entry.key == "id") {
                if (!data_parse_int(entry.value, ev.id) || ev.id < 0) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid event template id '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                } else {
                    has_id = true;
                }
            } else if (entry.key == "name") {
                ev.name = entry.value;
                has_name = !ev.name.empty();
            } else if (entry.key == "type") {
                if (!data_lookup_enum(g_event_type_to_enum, entry.value, ev.type)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": unknown event type '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                }
            } else if (entry.key == "probability") {
                if (!data_parse_double(entry.value, ev.probability) ||
                    ev.probability < 0.0 || ev.probability > 1.0) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid event probability '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                }
            } else if (entry.key == "scope") {
                ev.scope = entry.value;
            } else if (entry.key == "cooldown") {
                if (!data_parse_int(entry.value, ev.cooldown) || ev.cooldown < 0) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid event cooldown '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                }
            } else if (entry.key == "record") {
                if (!data_parse_bool(entry.value, ev.record)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid event record flag '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                }
            } else if (entry.key == "is_international") {
                if (!data_parse_bool(entry.value, ev.is_international)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid is_international flag '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                }
            } else if (entry.key == "message") {
                ev.message = entry.value;
            } else if (entry.key == "condition") {
                Condition condition;
                if (!data_parse_condition(entry.value, condition)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid event condition '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                } else {
                    ev.conditions.push_back(condition);
                }
            } else if (entry.key == "effect") {
                Effect effect;
                if (!data_parse_effect(entry.value, effect)) {
                    std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                              << ": invalid event effect '" << entry.value << "'; entry skipped" << std::endl;
                    valid = false;
                } else {
                    ev.effects.push_back(effect);
                }
            } else if (entry.key == "last_triggered_turn") {
                std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                          << ": runtime event field 'last_triggered_turn' ignored" << std::endl;
            } else {
                std::cerr << "[DataRegistry] " << used_path << ":" << entry.line_no
                          << ": unknown event key '" << entry.key << "' ignored" << std::endl;
            }
        }

        if (!valid || !has_id || !has_name) {
            std::cerr << "[DataRegistry] " << used_path << ":" << block.start_line
                      << ": invalid event template entry skipped" << std::endl;
            continue;
        }
        loaded.push_back(ev);
    }

    if (loaded.empty()) {
        std::cerr << "[DataRegistry] '" << used_path
                  << "' contains no valid [event_template] entries; falling back to built-in templates" << std::endl;
        return false;
    }
    out.swap(loaded);
    std::cout << "[DataRegistry] loaded " << out.size()
              << " event template(s) from " << used_path << std::endl;
    return true;
}


static void init_event_templates() {
    globalEventTemplates.clear();
    if (load_event_templates_from_txt("", globalEventTemplates)) return;

    // ==================== 国内显性事件 ====================
    // 政治类
    globalEventTemplates.emplace_back(1, "贵族内斗", EventType::POLITICAL, 0.008, "domestic",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::STABILITY, -8.0}, {EffectStat::GOLD, -30.0} },
    true, false, "{kingdom} 爆发贵族内斗，朝堂陷入混乱。");
    globalEventTemplates.emplace_back(2, "国王改革", EventType::POLITICAL, 0.005, "domestic",
    std::vector<Condition> { {ConditionStat::STABILITY, ">", 60.0} },
    std::vector<Effect> { {EffectStat::STABILITY, 5.0}, {EffectStat::TAX_MOD, 0.05} },
    true, false, "{kingdom} 的国王推行改革，国力有所增强。");
    globalEventTemplates.emplace_back(3, "宫廷政变", EventType::POLITICAL, 0.003, "domestic",
    std::vector<Condition> { {ConditionStat::STABILITY, "<", 40.0} },
    std::vector<Effect> { {EffectStat::STABILITY, -15.0}, {EffectStat::ARMY, -10.0} },
    true, false, "{kingdom} 发生宫廷政变，王位易主。");
    globalEventTemplates.emplace_back(4, "地方自治", EventType::POLITICAL, 0.006, "domestic",
    std::vector<Condition> { {ConditionStat::STABILITY, "<", 50.0} },
    std::vector<Effect> { {EffectStat::STABILITY, -5.0}, {EffectStat::REBELLION_RISK_MOD, 0.1} },
    true, false, "{kingdom} 的地方贵族要求更多自治权。");

    // 经济类
    globalEventTemplates.emplace_back(5, "贸易繁荣", EventType::ECONOMIC, 0.01, "domestic",
    std::vector<Condition> { {ConditionStat::GOLD, ">", 100.0} },
    std::vector<Effect> { {EffectStat::GOLD, 80.0} },
    true, false, "{kingdom} 贸易繁荣，国库充盈。");
    globalEventTemplates.emplace_back(6, "商人捐献", EventType::ECONOMIC, 0.008, "domestic",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::GOLD, 40.0}, {EffectStat::STABILITY, 2.0} },
    true, false, "{kingdom} 的商人向王国捐献巨款。");
    globalEventTemplates.emplace_back(7, "虫害", EventType::ECONOMIC, 0.006, "domestic",
    std::vector<Condition> { {ConditionStat::FOOD_PER_POP, "<", 1.2} },
    std::vector<Effect> { {EffectStat::FOOD, -60.0} },
    true, false, "{kingdom} 遭遇大规模虫害，粮食歉收。");
    globalEventTemplates.emplace_back(8, "经济危机", EventType::ECONOMIC, 0.004, "domestic",
    std::vector<Condition> { {ConditionStat::GOLD, "<", 200.0} },
    std::vector<Effect> { {EffectStat::GOLD, -100.0}, {EffectStat::STABILITY, -10.0} },
    true, false, "{kingdom} 陷入经济危机，民生凋敝。");
    globalEventTemplates.emplace_back(9, "大丰收", EventType::ECONOMIC, 0.012, "domestic",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::FOOD, 100.0}, {EffectStat::STABILITY, 5.0} },
    true, false, "{kingdom} 迎来前所未有的大丰收。");

    // 社会类
    globalEventTemplates.emplace_back(10, "农民请愿", EventType::SOCIAL, 0.01, "domestic",
    std::vector<Condition> { {ConditionStat::TAX_RATE, ">", 0.3} },
    std::vector<Effect> { {EffectStat::STABILITY, -5.0} },
    true, false, "{kingdom} 农民请愿减税，否则将暴动。");
    globalEventTemplates.emplace_back(11, "商人请愿减税", EventType::SOCIAL, 0.008, "domestic",
    std::vector<Condition> { {ConditionStat::TAX_RATE, ">", 0.25} },
    std::vector<Effect> { {EffectStat::STABILITY, -3.0} },
    true, false, "{kingdom} 商人团体请求降低税率。");
    globalEventTemplates.emplace_back(12, "民间建神庙", EventType::SOCIAL, 0.006, "domestic",
    std::vector<Condition> { {ConditionStat::STABILITY, ">", 50.0} },
    std::vector<Effect> { {EffectStat::STABILITY, 3.0} },
    true, false, "{kingdom} 民间自发修建神庙，信仰更加虔诚。");
    globalEventTemplates.emplace_back(13, "医院救治", EventType::SOCIAL, 0.005, "domestic",
    std::vector<Condition> { {ConditionStat::POPULATION, ">", 500.0} },
    std::vector<Effect> { {EffectStat::POPULATION, 0.01}, {EffectStat::STABILITY, 2.0} },
    true, false, "{kingdom} 医院救治了许多病患，人口增长。");

    // ==================== 隐性事件（不记录） ====================
    // 农业
    globalEventTemplates.emplace_back(100, "土壤自然改良", EventType::ECONOMIC, 0.02, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::FOOD_MOD, 0.02} },
    false, false, "");
    globalEventTemplates.emplace_back(101, "秘密灌溉", EventType::ECONOMIC, 0.015, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::FOOD_MOD, 0.05} },
    false, false, "");
    globalEventTemplates.emplace_back(102, "猎人丰收", EventType::ECONOMIC, 0.02, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::FOOD, 20.0} },
    false, false, "");
    globalEventTemplates.emplace_back(103, "作物病害", EventType::ECONOMIC, 0.01, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::FOOD, -30.0} },
    false, false, "");

    // 经济
    globalEventTemplates.emplace_back(104, "黑市交易", EventType::ECONOMIC, 0.02, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::GOLD, 15.0}, {EffectStat::STABILITY, -2.0} },
    false, false, "");
    globalEventTemplates.emplace_back(105, "资源浪费", EventType::ECONOMIC, 0.015, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::GOLD, -20.0} },
    false, false, "");
    globalEventTemplates.emplace_back(106, "税收调整", EventType::ECONOMIC, 0.02, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::TAX_MOD, 0.02} },
    false, false, "");

    // 军事
    globalEventTemplates.emplace_back(107, "边境巡逻加强", EventType::WAR, 0.02, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::DEFENSE_BONUS, 0.05} },
    false, false, "");
    globalEventTemplates.emplace_back(108, "士兵逃役", EventType::WAR, 0.015, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::ARMY, -5.0} },
    false, false, "");
    globalEventTemplates.emplace_back(109, "武器改进", EventType::WAR, 0.01, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::MILITARY_POWER_MOD, 0.03} },
    false, false, "");

    // 科技
    globalEventTemplates.emplace_back(110, "意外发现", EventType::TECHNOLOGICAL, 0.02, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::RESEARCH_POINTS, 0.02} },
    false, false, "");
    globalEventTemplates.emplace_back(111, "学者争论", EventType::TECHNOLOGICAL, 0.015, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::RESEARCH_POINTS, -0.01} },
    false, false, "");

    // 文化
    globalEventTemplates.emplace_back(112, "民间艺术繁荣", EventType::CULTURAL, 0.02, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::STABILITY, 2.0} },
    false, false, "");
    globalEventTemplates.emplace_back(113, "传统节日", EventType::CULTURAL, 0.03, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::STABILITY, 3.0} },
    false, false, "");

    // 人口
    globalEventTemplates.emplace_back(114, "婴儿潮", EventType::SOCIAL, 0.02, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::POPULATION, 0.03} },
    false, false, "");
    globalEventTemplates.emplace_back(115, "瘟疫苗头", EventType::SOCIAL, 0.01, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::POPULATION, -0.02} },
    false, false, "");

    // 环境
    globalEventTemplates.emplace_back(116, "河流改道", EventType::DISASTER, 0.005, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::FOOD, -20.0} },
    false, false, "");
    globalEventTemplates.emplace_back(117, "森林恢复", EventType::DISASTER, 0.01, "hidden",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::FOOD_MOD, 0.02} },
    false, false, "");

    // ==================== 自然灾害（显性） ====================
    globalEventTemplates.emplace_back(200, "火山爆发", EventType::DISASTER, 0.001, "domestic",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::STABILITY, -20.0}, {EffectStat::ARMY, -15.0},
        {EffectStat::POPULATION, -0.1}, {EffectStat::GOLD, -100.0}
    },
    true, false, "{kingdom} 发生火山爆发，造成巨大灾难！");
    globalEventTemplates.back().cooldown = 40;
    globalEventTemplates.emplace_back(201, "地震", EventType::DISASTER, 0.002, "domestic",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::STABILITY, -15.0}, {EffectStat::GOLD, -80.0},
        {EffectStat::POPULATION, -0.05}
    },
    true, false, "{kingdom} 遭遇强烈地震，房屋倒塌。");
    globalEventTemplates.back().cooldown = 50;
    globalEventTemplates.emplace_back(202, "洪水", EventType::DISASTER, 0.003, "domestic",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::FOOD, -50.0}, {EffectStat::STABILITY, -10.0},
        {EffectStat::POPULATION, -0.03}
    },
    true, false, "{kingdom} 洪水泛滥，农田被淹。");
    globalEventTemplates.back().cooldown = 30;
    globalEventTemplates.emplace_back(203, "干旱", EventType::DISASTER, 0.004, "domestic",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::FOOD, -80.0}, {EffectStat::STABILITY, -12.0} },
    true, false, "{kingdom} 长期干旱，庄稼枯死。");
    globalEventTemplates.back().cooldown = 40;
    globalEventTemplates.emplace_back(204, "瘟疫", EventType::DISASTER, 0.002, "domestic",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::POPULATION, -0.15}, {EffectStat::STABILITY, -15.0} },
    true, false, "{kingdom} 爆发瘟疫，人口锐减。");
    globalEventTemplates.back().cooldown = 120;
    globalEventTemplates.emplace_back(205, "暴风雪", EventType::DISASTER, 0.002, "domestic",
                                      std::vector<Condition> {},
    std::vector<Effect> { {EffectStat::FOOD, -30.0}, {EffectStat::STABILITY, -8.0} },
    true, false, "{kingdom} 遭遇罕见暴风雪，交通中断。");
    globalEventTemplates.back().cooldown = 30;
}

void init_global_events(GameContext& ctx) {
    globalGlobalEvents.clear();

    // 1. 黑死病大瘟疫
    // 条件：至少存在 5 个王国，全球平均人口 > 200，世界总回合 > 100，且至少一个王国稳定度 < 40
    globalGlobalEvents.emplace_back(
        1001, "黑死病大瘟疫",
        "一场致命的瘟疫席卷全球，各国人口锐减，经济崩溃。",
        [&](const std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) -> bool {
            if (turn < 100) return false;
            int alive = 0;
            int total_pop = 0;
            int unstable = 0;
            for (const auto& k : kingdoms) {
                if (!k.alive) continue;
                alive++;
                total_pop += k.total_population();
                if (k.politics.stability < 40.0) unstable++;
            }
            if (alive < 5) return false;
            double avg_pop = static_cast<double>(total_pop) / alive;
            if (avg_pop < 200.0) return false;
            if (unstable < 1) return false;
            return true;
        },
        std::vector<Effect>{
            {EffectStat::POPULATION, -0.15},   // 人口减少15%
            {EffectStat::GOLD, -200.0},
            {EffectStat::STABILITY, -15.0},
            {EffectStat::FOOD, -100.0}
        },
        100,   // 全局冷却100回合
        true  // 仅触发一次
    );

    // 2. 黄金时代
    // 条件：存在至少3个王国，全球平均科技 > 5，平均稳定度 > 70，且至少一个王国文明等级 >= 5
    globalGlobalEvents.emplace_back(
        1002, "全球黄金时代",
        "世界进入前所未有的繁荣时期，科技、文化、经济全面腾飞。",
        [&](const std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) -> bool {
            if (turn < 50) return false;
            int alive = 0;
            double sum_tech = 0.0;
            double sum_stab = 0.0;
            int high_civ = 0;
            for (const auto& k : kingdoms) {
                if (!k.alive) continue;
                alive++;
                sum_tech += k.tech.level;
                sum_stab += k.politics.stability;
                if (k.civilization.level >= 5) high_civ++;
            }
            if (alive < 3) return false;
            if (sum_tech / alive < 5.0) return false;
            if (sum_stab / alive < 70.0) return false;
            if (high_civ < 1) return false;
            return true;
        },
        std::vector<Effect>{
            {EffectStat::GOLD, 300.0},
            {EffectStat::STABILITY, 10.0},
            {EffectStat::RESEARCH_POINTS, 0.3},
            {EffectStat::FOOD, 200.0}
        },
        80,
        true
    );

    // 3. 世界战争浪潮
    // 条件：存在至少4个王国，至少有两对战争，且总战争数 >= 3，平均稳定度 < 50
    globalGlobalEvents.emplace_back(
        1003, "世界战争浪潮",
        "多国陷入战争泥潭，全球陷入动荡。",
        [&](const std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) -> bool {
            if (turn < 30) return false;
            WarQueryAdapter war(ctx);
            int alive = 0;
            int war_pairs = 0;
            double sum_stab = 0.0;
            for (const auto& k : kingdoms) {
                if (!k.alive) continue;
                alive++;
                sum_stab += k.politics.stability;
                for (const auto& other : kingdoms) {
                    if (!other.alive || other.id <= k.id) continue;
                    if (war.is_at_war(k.id, other.id)) war_pairs++;
                }
            }
            if (alive < 4) return false;
            if (war_pairs < 2) return false;
            if (sum_stab / alive > 50.0) return false;
            return true;
        },
        std::vector<Effect>{
            {EffectStat::STABILITY, -10.0},
            {EffectStat::GOLD, -100.0},
            {EffectStat::FOOD, -50.0},
            {EffectStat::ARMY, -20.0}
        },
        60,
        true
    );

    // 4. 大规模移民潮
    // 条件：至少有 3 个王国，其中一个领土过大（>300格）且人口密度低（<0.5人/格），另一个人口密度高（>2人/格）
    globalGlobalEvents.emplace_back(
        1005, "大规模移民潮",
        "人口从拥挤地区涌向地广人稀之地，改变世界人口分布。",
        [&](const std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) -> bool {
            if (turn < 60) return false;
            int alive = 0;
            bool has_sparse = false, has_dense = false;
            for (const auto& k : kingdoms) {
                if (!k.alive) continue;
                alive++;
                double area = static_cast<double>(k.territory.tiles.size());
                if (area < 10) continue;
                double pop = static_cast<double>(k.total_population());
                double density = pop / area;
                if (area > 300 && density < 0.5) has_sparse = true;
                if (density > 2.0) has_dense = true;
            }
            if (alive < 3) return false;
            if (!has_sparse || !has_dense) return false;
            return true;
        },
        std::vector<Effect>{
            {EffectStat::POPULATION, 0.05},   // 每个王国人口增长5%
            {EffectStat::STABILITY, -5.0},
            {EffectStat::FOOD, -30.0}
        },
        40,
        false
    );
}

std::vector<std::string> HUMAN_NAMES = {
    "阿尔弗雷德", "爱德华", "威廉", "亨利", "理查德", "罗伯特", "威廉明娜", "伊莎贝拉",
    "乔治", "查理", "菲利普", "路易", "弗朗西斯", "约翰", "托马斯", "詹姆斯",
    "玛丽", "安妮", "凯瑟琳", "伊丽莎白", "维多利亚", "亚瑟", "埃德蒙", "奥利弗"
};

std::vector<std::string> NOBLE_NAMES = {
    "阿尔弗雷德", "爱德华", "威廉", "亨利", "理查德", "罗伯特", "威廉明娜", "伊莎贝拉",
    "乔治", "查理", "菲利普", "路易", "弗朗西斯", "詹姆斯",
    "玛丽", "安妮", "凯瑟琳", "伊丽莎白", "维多利亚", "亚瑟", "埃德蒙", "奥利弗"
};

std::vector<std::string> COMMONER_NAMES = {
    "约翰", "托马斯", "杰克", "汤姆", "格里高利", "汉斯", "皮埃尔", "米格尔",
    "阿里", "伊万", "彼得", "马丁", "西蒙", "雅各布", "卢卡", "若望"
};

std::vector<std::string> COMMONER_TITLES = {
    "铁锤", "瘸腿", "独眼", "赤脚", "大嗓门", "老狼", "铁匠", "牧羊人",
    "酒鬼", "灰狗", "秃头", "长臂", "石匠", "渔夫", "屠夫", "拾荒者"
};

std::vector<std::string> KING_TITLES = {
    "大帝", "征服者", "智者", "公正者", "勇者", "铁腕", "仁王", "雄狮",
    "鹰眼", "圣王", "大公", "元帅", "炼金术师", "龙裔", "星行者", "暗影",
    "银手", "金鬃", "霜狼", "炎心", "风行者", "山岭之王"
};

std::vector<std::string> COMMANDER_TITLES = {
    "将军", "统领", "勇士", "领主", "队长", "铁卫", "先锋", "统帅",
    "元帅", "骑士", "剑圣", "弩手", "骑兵", "射手", "旗手", "战歌"
};

namespace {

std::string trim_name_line(const std::string& text) {
    const std::string whitespace = " \t\r\n";
    const size_t first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) return "";
    const size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
}

std::string name_executable_directory() {
    char buffer[4096];
    const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (length <= 0) return "";
    buffer[length] = '\0';
    const std::string path(buffer);
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

bool load_name_file(const std::string& path) {
    std::ifstream input(path.c_str());
    if (!input.is_open()) return false;

    std::vector<std::string> nobles;
    std::vector<std::string> commoners;
    std::vector<std::string> commoner_titles;
    std::vector<std::string> kings;
    std::vector<std::string> commanders;
    std::vector<std::string>* current = nullptr;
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
        line = trim_name_line(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            const std::string section = line.substr(1, line.size() - 2);
            if (section == "human_names" || section == "noble_names") current = &nobles;
            else if (section == "commoner_names") current = &commoners;
            else if (section == "commoner_titles") current = &commoner_titles;
            else if (section == "king_titles") current = &kings;
            else if (section == "commander_titles") current = &commanders;
            else current = nullptr;
            continue;
        }
        if (current != nullptr) current->push_back(line);
    }

    if (!nobles.empty()) {
        NOBLE_NAMES = nobles;
        HUMAN_NAMES = nobles;
    }
    if (!commoners.empty()) COMMONER_NAMES = commoners;
    if (!commoner_titles.empty()) COMMONER_TITLES = commoner_titles;
    if (!kings.empty()) KING_TITLES = kings;
    if (!commanders.empty()) COMMANDER_TITLES = commanders;
    return true;
}

}  // namespace

void load_name_registry(const std::string& path) {
    if (!path.empty()) {
        load_name_file(path);
        return;
    }
    const char* env_path = std::getenv("CIV_NAMES_PATH");
    if (env_path != nullptr && env_path[0] != '\0' && load_name_file(env_path)) return;
    if (load_name_file("data/names.txt")) return;
    if (load_name_file("../data/names.txt")) return;
    const std::string exe_dir = name_executable_directory();
    if (!exe_dir.empty()) {
        if (load_name_file(exe_dir + "/data/names.txt")) return;
        if (load_name_file(exe_dir + "/../data/names.txt")) return;
    }
}

void init_data_registry() {
    init_enum_name_maps();
    globalBuildingData = create_building_data();
    init_tech_pool();
    init_event_templates();
    load_story_events_default();
    load_name_registry();
    NameGenerator::load();
}
