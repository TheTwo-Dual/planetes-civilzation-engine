#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <array>
#include <random>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cfloat>
#include <climits>
#include <limits>
#include <queue>
#include <unordered_set>
#include <unordered_map>
#include <memory>
#include <functional>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <map>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "KingdomFactory.h"
#include "CultureData.h"
#include "CultureWeight.h"
#include "NameGenerator.h"
#include "PersonSystem.h"
#include "ArtifactSystem.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "EventSystem.h"
#include "Common.h"
#include "DataRegistry.h"
#include "contracts/ContractAdapters.h"
#include "TradeSystem.h"

namespace {

const std::vector<std::string>& noble_name_pool() {
    static const std::vector<std::string> fallback = {"无名者"};
    return NOBLE_NAMES.empty() ? fallback : NOBLE_NAMES;
}

const std::vector<std::string>& commoner_name_pool() {
    static const std::vector<std::string> fallback = {"约翰"};
    return COMMONER_NAMES.empty() ? fallback : COMMONER_NAMES;
}

const std::vector<std::string>& commoner_title_pool() {
    static const std::vector<std::string> fallback = {"铁锤"};
    return COMMONER_TITLES.empty() ? fallback : COMMONER_TITLES;
}

const std::vector<std::string>& king_title_pool() {
    static const std::vector<std::string> fallback = {"大帝"};
    return KING_TITLES.empty() ? fallback : KING_TITLES;
}

const std::vector<std::string>& commander_title_pool() {
    static const std::vector<std::string> fallback = {"将军"};
    return COMMANDER_TITLES.empty() ? fallback : COMMANDER_TITLES;
}

}  // namespace

std::string generate_settlement_name(GameContext& ctx, bool is_capital) {
    // ===== 前缀池 =====
    static const std::vector<std::string> prefix_human = {
        "新", "旧", "北", "南", "东", "西", "中", "上", "下", "大", "小",
        "白", "黑", "红", "金", "银", "铁", "铜", "石", "木", "水", "火",
        "风", "云", "星", "月", "日", "光", "明", "暗", "深", "浅", "高",
        "低", "远", "近", "内", "外", "前", "后", "青", "翠", "碧", "苍",
        "霜", "雪", "雨", "雷", "电", "霞", "虹", "雾", "林", "山", "川",
        "河", "湖", "海", "泉", "溪", "涧", "渊", "泽", "港", "湾", "峡"
    };

    // 后缀池（扩充）
    static const std::vector<std::string> suffix = {
        "城", "堡", "镇", "村", "港", "要塞", "渡", "关", "驿", "亭", "台",
        "阁", "楼", "殿", "宫", "府", "邸", "庄", "园", "圃", "苑", "林",
        "野", "原", "洲", "岛", "湾", "峡", "口", "门", "津", "泊", "泽",
        "池", "塘", "渊", "涧", "泉", "溪", "河", "江", "湖", "海", "山",
        "岭", "峰", "崖", "谷", "壑", "丘", "岗", "坪", "坝", "堰"
    };

    const std::vector<std::string>* prefixes = &prefix_human;

    std::uniform_int_distribution<size_t> dist_p(0, prefixes->size() - 1);
    std::uniform_int_distribution<size_t> dist_s(0, suffix.size() - 1);
    std::uniform_real_distribution<double> prob(0.0, 1.0);

    std::string name;
    // 双前缀概率 20%（原来是30%，适当降低）
    if (prob(ctx.global_rng) < 0.2) {
        std::string p1 = (*prefixes)[dist_p(ctx.global_rng)];
        std::string p2 = (*prefixes)[dist_p(ctx.global_rng)];
        name = p1 + p2 + suffix[dist_s(ctx.global_rng)];
    } else {
        name = (*prefixes)[dist_p(ctx.global_rng)] + suffix[dist_s(ctx.global_rng)];
    }

    // 首都特殊名称：在名称前加“首都”、“王都”等，或者改为更独特的修饰
    if (is_capital) {
        std::vector<std::string> capital_prefix = {"王都", "皇城", "京都", "圣城", "大城", "帝都", "王城"};
        std::uniform_int_distribution<size_t> dist_c(0, capital_prefix.size() - 1);
        // 将原有的前缀替换为首都前缀，或者追加？这里选择替换为“首都前缀+原名字”或“原名字+都”
        // 为保持多样性，随机选择是加前缀还是加后缀“都”
        if (prob(ctx.global_rng) < 0.5) {
            name = capital_prefix[dist_c(ctx.global_rng)] + name;
        } else {
            name = name + "都";
        }
    }

    return name;
}
std::string generate_noble_name(GameContext& ctx) {
    const std::vector<std::string>& names = noble_name_pool();
    std::uniform_int_distribution<size_t> dist_name(0, names.size() - 1);
    std::uniform_real_distribution<double> prob(0.0, 1.0);

    std::string name = names[dist_name(ctx.global_rng)];
    if (prob(ctx.global_rng) < Balance::KING_NAME_USE_PROBABILITY) {
        std::uniform_int_distribution<size_t> dist_title(0, king_title_pool().size() - 1);
        name += "·" + king_title_pool()[dist_title(ctx.global_rng)];
    }
    return name;
}

std::string generate_king_name(GameContext& ctx) {
    return generate_noble_name(ctx);
}

std::string generate_commoner_name(GameContext& ctx) {
    const std::vector<std::string>& names = commoner_name_pool();
    const std::vector<std::string>& titles = commoner_title_pool();
    std::uniform_int_distribution<size_t> dist_name(0, names.size() - 1);
    std::uniform_int_distribution<size_t> dist_title(0, titles.size() - 1);
    std::uniform_real_distribution<double> prob(0.0, 1.0);

    const std::string base = names[dist_name(ctx.global_rng)];
    if (std::find(titles.begin(), titles.end(), base) != titles.end()) {
        return base + names[dist_name(ctx.global_rng)];
    }
    if (prob(ctx.global_rng) < 0.75) {
        return titles[dist_title(ctx.global_rng)] + base;
    }
    return base;
}

std::string generate_commander_name(GameContext& ctx, bool commoner) {
    if (commoner) return generate_commoner_name(ctx);
    std::string base_name = generate_noble_name(ctx);
    std::uniform_int_distribution<size_t> dist_title(0, commander_title_pool().size() - 1);
    const std::string title = commander_title_pool()[dist_title(ctx.global_rng)];
    const size_t pos = base_name.find("·");
    if (pos != std::string::npos) {
        base_name = base_name.substr(0, pos) + "·" + title;
    } else {
        base_name += "·" + title;
    }
    return base_name;
}
std::array<double, CULTURE_DIM> generate_initial_culture(GameContext& ctx) {
    std::array<double, CULTURE_DIM> base = {{0.5, 0.5, 0.5, 0.5}};
    std::uniform_real_distribution<double> jitter(-0.1, 0.1);
    for (int i = 0; i < CULTURE_DIM; ++i) {
        base[i] = std::max(0.0, std::min(1.0, base[i] + jitter(ctx.global_rng)));
    }
    return base;
}
std::array<double, 5> generate_personality(GameContext& ctx) {
    std::array<double, 5> ideal = {{0.5, 0.5, 0.5, 0.5, 0.5}};
    std::array<double, 5> base = ideal;
    std::uniform_real_distribution<double> jitter(-0.35, 0.35);
    for (int i = 0; i < 5; ++i) {
        base[i] = std::max(0.0, std::min(1.0, base[i] + jitter(ctx.global_rng)));
        base[i] = base[i] * 0.9 + ideal[i] * 0.1; // 回归10%
    }
    return base;
}
void generate_new_king(GameContext& ctx, Kingdom& k, const std::array<double, 5>& old_personality, bool is_initial) {
    if (is_initial) {
        std::uniform_int_distribution<int> age_dist(25, 55);
        k.ruler.age = age_dist(ctx.global_rng);
    } else {
        std::uniform_int_distribution<int> age_dist(18, 30);
        k.ruler.age = age_dist(ctx.global_rng);
    }

    // ---------- 生成国王名字（带去重） ----------
    // 1. 选择贵族名字池
    const std::vector<std::string>* name_pool = &noble_name_pool();

    // 2. 建立排除名单（最近 N 任国王的基础名字，不含称号）
    std::unordered_set<std::string> exclude_set;
    // 从 ruler.recent_names 中提取基础名（去掉称号）
    for (const std::string& full_name : k.ruler.recent_names) {
        size_t pos = full_name.find("·");
        std::string base = (pos != std::string::npos) ? full_name.substr(0, pos) : full_name;
        exclude_set.insert(base);
    }

    // 3. 构建可用的名字列表（排除排除名单）
    std::vector<std::string> available_names;
    for (const std::string& name : *name_pool) {
        if (exclude_set.find(name) == exclude_set.end()) {
            available_names.push_back(name);
        }
    }
    // 如果可用列表为空（极端情况，所有名字都用过了），则回退到全部名字（允许重复）
    if (available_names.empty()) {
        available_names = *name_pool;
    }

    // 4. 随机选择基础名字
    std::uniform_int_distribution<size_t> dist_name(0, available_names.size() - 1);
    std::string base_name = available_names[dist_name(ctx.global_rng)];

    // 5. 添加称号/姓氏（概率）
    std::uniform_real_distribution<double> prob(0.0, 1.0);
    if (prob(ctx.global_rng) < Balance::KING_NAME_USE_PROBABILITY) {
        std::uniform_int_distribution<size_t> dist_title(0, king_title_pool().size() - 1);
        std::string title = king_title_pool()[dist_title(ctx.global_rng)];
        k.ruler.name = base_name + "·" + title;
    } else {
        k.ruler.name = base_name;
    }

    // ---------- 更新最近名字历史 ----------
    k.ruler.recent_names.push_back(k.ruler.name);
    if (k.ruler.recent_names.size() > Balance::KING_NAME_HISTORY_SIZE) {
        k.ruler.recent_names.erase(k.ruler.recent_names.begin());
    }

    // ---------- 原有性格生成逻辑不变 ----------
    std::array<double, 5> base_person = generate_personality(ctx);
    if (!is_initial && old_personality[0] != -1.0) {
        k.personality.aggression = std::max(0.0, std::min(1.0, old_personality[0]*0.7 + base_person[0]*0.3));
        k.personality.greed     = std::max(0.0, std::min(1.0, old_personality[1]*0.7 + base_person[1]*0.3));
        k.personality.caution   = std::max(0.0, std::min(1.0, old_personality[2]*0.7 + base_person[2]*0.3));
        k.personality.industriousness = std::max(0.0, std::min(1.0, old_personality[3]*0.7 + base_person[3]*0.3));
        k.personality.diplomacy = std::max(0.0, std::min(1.0, old_personality[4]*0.7 + base_person[4]*0.3));
    } else {
        k.personality.aggression = base_person[0];
        k.personality.greed = base_person[1];
        k.personality.caution = base_person[2];
        k.personality.industriousness = base_person[3];
        k.personality.diplomacy = base_person[4];
    }
}
void add_initial_commander(GameContext& ctx, Kingdom& k) {
    Commander cmd(generate_commander_name(ctx), 0.5, 0.5);
    k.military.commanders.push_back(cmd);
    k.active_cmd_index = 0;
}
int active_kingdom_count(const std::vector<Kingdom>& kingdoms) {
    int count = 0;
    for (const Kingdom& k : kingdoms) {
        if (k.alive) ++count;
    }
    return count;
}

int create_kingdom(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world,
                   int capital_x, int capital_y, int turn) {
    if (active_kingdom_count(kingdoms) >= MAX_KINGDOM_COUNT) return -1;
    Kingdom new_kingdom;
    new_kingdom.id = static_cast<int>(kingdoms.size());
    new_kingdom.culture.values = generate_initial_culture(ctx);
    new_kingdom.establish_turn = turn;
    new_kingdom.alive = true;
    new_kingdom.ruler.history.clear();

    new_kingdom.economy.treasury = Balance::INITIAL_GOLD;
    new_kingdom.population.food = Balance::INITIAL_FOOD;
    new_kingdom.military.infantry = Balance::INITIAL_ARMY;
    new_kingdom.politics.stability = Balance::INITIAL_STABILITY;
    new_kingdom.politics.tax_rate = Balance::INITIAL_TAX_RATE;
    new_kingdom.tech.level = Balance::INITIAL_TECH_LEVEL;

    std::array<double, 5> dummy = {{-1.0, -1.0, -1.0, -1.0, -1.0}};
    generate_new_king(ctx, new_kingdom, dummy, true);
    const std::string capital_name = generate_npc_settlement_name(
        ctx, new_kingdom, world, capital_x, capital_y, true);
    new_kingdom.name = capital_name + "王国";
    CultureData::assign_initial_culture(new_kingdom);
    KingRecord record(new_kingdom.ruler.name, turn);
    new_kingdom.ruler.history.push_back(record);
    add_initial_commander(ctx, new_kingdom);
    PersonSystem::seed_founding_people(ctx, new_kingdom, turn);
    ArtifactSystem::seed_founding_artifacts(ctx, new_kingdom, turn);

    Settlement capital(capital_x, capital_y, NEW_SETTLEMENT_INITIAL_POP,
                       true, capital_name, 0.8, 0.5);
    capital.terrain_type = static_cast<int>(
        world.get(LAYER_TERRAIN, capital_x, capital_y));
    CultureWeightSystem::initialize_settlement_culture(capital, new_kingdom);
    capital.init_age_groups(capital.population, ctx);
    capital.init_workers(ctx);
    found_settlement(ctx, capital, new_kingdom.id, turn);
    new_kingdom.territory.settlements.push_back(capital);
    CultureWeightSystem::recompute_official(new_kingdom);

    int cap_idx = linear_index(capital_x, capital_y, WORLD_WIDTH);
    ctx.ownerMap[capital_y][capital_x] = new_kingdom.id;
    ctx.controlMap[capital_y][capital_x] = 1.0;
    ctx.cultureMap[capital_y][capital_x] = new_kingdom.culture.values;
    new_kingdom.territory.tiles.insert(cap_idx);

    WorldQueryAdapter world_q(ctx);
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    for (int d = 0; d < 4; ++d) {
        int nx = capital_x + dx[d];
        int ny = capital_y + dy[d];
        if (nx >= 0 && nx < WORLD_WIDTH && ny >= 0 && ny < WORLD_HEIGHT &&
                is_habitable(world, nx, ny) && world_q.owner_at(nx, ny) == -1) {
            ctx.ownerMap[ny][nx] = new_kingdom.id;
            ctx.controlMap[ny][nx] = 0.8;
            ctx.cultureMap[ny][nx] = new_kingdom.culture.values;
            new_kingdom.territory.tiles.insert(linear_index(nx, ny, WORLD_WIDTH));
        }
    }

    kingdoms.push_back(new_kingdom);

    size_t new_size = kingdoms.size();
    ctx.resize_matrices(new_size);
    // FR-3D 6.9: 首都建立后立即把国王/贵族/指挥官的 settlement_id 对齐到新首都。
    PersonSystem::sync_kingdom_persons(ctx, kingdoms.back(), turn);

    std::ostringstream oss;
    oss << "新王国 \"" << new_kingdom.name << "\" 在 (" << capital_x << ", " << capital_y
        << ") 建立";
    EventRecord event(turn, format_time(turn),
                      EventType::FOUNDATION, new_kingdom.id, oss.str(), false,
                      capital_x, capital_y);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << oss.str() << std::endl;
    return new_kingdom.id;
}
namespace {

static std::uint64_t fr3d_mix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

static std::uint64_t fr3d_seed(int city_id, int turn, int person_id, int salt) {
    return fr3d_mix(static_cast<std::uint64_t>(city_id) ^
                    (static_cast<std::uint64_t>(turn) << 17) ^
                    (static_cast<std::uint64_t>(person_id) << 33) ^
                    static_cast<std::uint64_t>(salt));
}

}  // namespace

int create_kingdom_from_rebellion(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                                  const WorldData& world, Kingdom& original,
                                  int rebel_city_id, int rebel_leader_id, int turn) {
    (void)world;
    if (active_kingdom_count(kingdoms) >= MAX_KINGDOM_COUNT) return -1;
    Person* leader = ctx.find_person(rebel_leader_id);
    if (leader == nullptr || !leader->is_alive) return -1;

    auto city_it = std::find_if(original.territory.settlements.begin(),
                                original.territory.settlements.end(),
                                [rebel_city_id](const Settlement& s) {
                                    return s.id == rebel_city_id;
                                });
    if (city_it == original.territory.settlements.end()) return -1;

    const int new_id = static_cast<int>(kingdoms.size());
    const int original_id = original.id;
    const int original_population = original.total_population();
    const double original_food = original.population.food;
    const double original_tech = original.tech.level;
    Settlement moved = *city_it;
    const bool was_capital = moved.is_capital;
    original.territory.settlements.erase(city_it);

    // 战火洗劫：使用确定性 hash，避免改变全局 RNG 顺序。
    const int loss_percent = 10 + static_cast<int>(
        fr3d_seed(moved.id, turn, rebel_leader_id, 1) % 11);  // 10%~20%
    moved.population = std::max(
        Balance::MIN_SETTLEMENT_POP,
        moved.population * (100 - loss_percent) / 100);
    if (moved.age_groups.empty()) {
        moved.age_groups.assign(Balance::AGE_GROUP_COUNT, 0);
        moved.age_groups[3] = moved.population;
    } else {
        moved.sync_age_groups_to_population(ctx);
    }

    std::vector<BuildingType> surviving_buildings;
    surviving_buildings.reserve(moved.buildings.size());
    for (size_t i = 0; i < moved.buildings.size(); ++i) {
        const std::uint64_t roll =
            fr3d_seed(moved.id, turn, rebel_leader_id, 100 + static_cast<int>(i)) % 100;
        if (roll < static_cast<std::uint64_t>(Balance::REBELLION_SACK_BUILDING_LOSS * 100.0)) {
            BuildingType bt = moved.buildings[i];
            auto worker_it = moved.assigned_workers.find(bt);
            if (worker_it != moved.assigned_workers.end() && worker_it->second > 0) {
                --worker_it->second;
            }
        } else {
            surviving_buildings.push_back(moved.buildings[i]);
        }
    }
    moved.buildings.swap(surviving_buildings);
    moved.local_treasury *= (1.0 - Balance::REBELLION_SACK_TREASURY_LOSS);
    PersonSystem::push_local_issue(
        moved, "战火洗劫：城市在独立战中损失 " + std::to_string(loss_percent) +
                   "% 人口，建筑与地方财富受损");

    std::vector<int> city_person_ids;
    for (const Person& p : ctx.persons) {
        if (p.is_alive && p.settlement_id == moved.id) city_person_ids.push_back(p.id);
    }
    for (auto it = original.military.commanders.begin();
         it != original.military.commanders.end();) {
        if (std::find(city_person_ids.begin(), city_person_ids.end(), it->person_id) !=
            city_person_ids.end()) {
            it = original.military.commanders.erase(it);
        } else {
            ++it;
        }
    }
    if (original.active_cmd_index >= static_cast<int>(original.military.commanders.size())) {
        original.active_cmd_index = 0;
    }

    Kingdom rebel;
    rebel.id = new_id;
    rebel.name = moved.name + "王国";
    rebel.alive = true;
    rebel.establish_turn = turn;
    rebel.people_seeded = true;
    rebel.culture.values = moved.local_culture;
    rebel.culture.key = original.culture.key;
    bool has_local_culture = false;
    for (double v : rebel.culture.values) {
        if (std::abs(v) > 1e-9) { has_local_culture = true; break; }
    }
    if (!has_local_culture) rebel.culture.values = original.culture.values;
    rebel.politics.religion_type =
        CultureWeightSystem::dominant_local_religion(moved, leader->religion_type);
    rebel.politics.stability = 40.0;
    rebel.politics.legitimacy = 20.0;
    rebel.politics.tax_rate = Balance::INITIAL_TAX_RATE;
    rebel.economy.treasury = 0.0;
    rebel.population.food = original_population > 0
        ? original_food * static_cast<double>(moved.population) /
              static_cast<double>(original_population)
        : Balance::INITIAL_FOOD * 0.5;
    rebel.military.infantry = std::max(Balance::INITIAL_ARMY, moved.garrison * 0.5);
    rebel.tech.level = original_tech;
    rebel.ruler.name = leader->name;
    rebel.ruler.age = leader->age;
    rebel.ruler.person_id = leader->id;
    rebel.ruler.history.clear();
    rebel.ruler.history.push_back(KingRecord(leader->name, turn));
    rebel.ruler.recent_names.clear();
    rebel.ruler.recent_names.push_back(leader->name);
    rebel.personality.aggression = std::max(0.0, std::min(1.0,
        leader->preference[NeedType::POWER] / 2.0));
    rebel.personality.greed = std::max(0.0, std::min(1.0,
        leader->preference[NeedType::WEALTH] / 2.0));
    rebel.personality.caution = std::max(0.0, std::min(1.0,
        1.0 - leader->martial / 100.0));
    rebel.personality.industriousness = 0.5;
    rebel.personality.diplomacy = std::max(0.0, std::min(1.0,
        leader->preference[NeedType::SECURITY] / 2.0));

    moved.is_capital = true;
    moved.occupied_until_turn = -1;
    moved.former_owner_kingdom_id = -1;
    moved.occupation_resistance = 0.0;
    original.territory.tiles.erase(linear_index(moved.pos.x, moved.pos.y, WORLD_WIDTH));
    rebel.territory.settlements.push_back(moved);
    const int city_tile = linear_index(moved.pos.x, moved.pos.y, WORLD_WIDTH);
    rebel.territory.tiles.insert(city_tile);
    rebel.territory.max_territory_size = 1;

    kingdoms.push_back(rebel);
    ctx.resize_matrices(kingdoms.size());

    for (Person& p : ctx.persons) {
        if (!p.is_alive || p.settlement_id != moved.id) continue;
        p.kingdom_id = new_id;
        p.last_idle_turn = turn;
        if (p.pressure >= 50.0) {
            p.pressure = std::min(100.0, p.pressure + 10.0);
        }
    }
    leader = ctx.find_person(rebel_leader_id);
    if (leader != nullptr) {
        leader->kingdom_id = new_id;
        leader->is_alive = true;
        leader->death_turn = -1;
        leader->settlement_id = moved.id;
    }

    ctx.ownerMap[moved.pos.y][moved.pos.x] = new_id;
    ctx.controlMap[moved.pos.y][moved.pos.x] = 0.5;
    ctx.cultureMap[moved.pos.y][moved.pos.x] = rebel.culture.values;

    Kingdom& original_after = kingdoms[original_id];
    if (was_capital) {
        bool capital_set = false;
        for (const Settlement& s : original_after.territory.settlements) {
            if (s.is_capital) { capital_set = true; break; }
        }
        if (!capital_set && !original_after.territory.settlements.empty()) {
            original_after.territory.settlements.front().is_capital = true;
        }
    }
    original_after.update_cached_effects(ctx);
    kingdoms[new_id].update_cached_effects(ctx);
    CultureWeightSystem::recompute_official(original_after);
    CultureWeightSystem::recompute_official(kingdoms[new_id]);
    PersonSystem::refresh_notable_people(ctx, original_after);
    PersonSystem::refresh_notable_people(ctx, kingdoms[new_id]);
    return new_id;
}

void initialize_first_kingdom(GameContext& ctx, const WorldData& world, std::vector<Kingdom>& kingdoms) {
    std::vector<Position> candidates;
    for (int y = 0; y < WORLD_HEIGHT; ++y) {
        for (int x = 0; x < WORLD_WIDTH; ++x) {
            if (is_habitable(world, x, y)) candidates.push_back({x, y});
        }
    }
    if (candidates.empty()) {
        std::cerr << "错误：世界中没有适合建国的位置！" << std::endl;
        return;
    }
    std::uniform_int_distribution<size_t> dist(0, candidates.size() - 1);
    Position capital = candidates[dist(ctx.global_rng)];

    if (create_kingdom(ctx, kingdoms, world, capital.x, capital.y, 0) < 0) return;
}
void check_for_new_kingdoms(GameContext& ctx, int turn, const WorldData& world, std::vector<Kingdom>& kingdoms) {
    if (!FeatureToggle::DYNAMIC_KINGDOMS) return;
    if (active_kingdom_count(kingdoms) >= MAX_KINGDOM_COUNT) return;
    double prob = DYNAMIC_KINGDOM_BASE_PROB / (1.0 + 0.1 * static_cast<double>(kingdoms.size()));
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    if (dist(ctx.global_rng) > prob) return;
    std::vector<Position> capitals;
    for (const auto& k : kingdoms) {
        for (const auto& s : k.territory.settlements) {
            if (s.is_capital) {
                capitals.push_back(s.pos);
                break;
            }
        }
    }
    std::vector<Position> candidates;
    WorldQueryAdapter world_q(ctx);
    for (int y = 0; y < WORLD_HEIGHT; ++y) {
        for (int x = 0; x < WORLD_WIDTH; ++x) {
            if (world_q.owner_at(x, y) != -1) continue;
            if (!is_habitable(world, x, y)) continue;
            bool far_enough = true;
            for (const auto& cap : capitals) {
                int dist_sq = (x - cap.x) * (x - cap.x) + (y - cap.y) * (y - cap.y);
                if (dist_sq < 20 * 20) {
                    far_enough = false;
                    break;
                }
            }
            if (far_enough) candidates.push_back({x, y});
        }
    }
    if (candidates.empty()) return;
    std::uniform_int_distribution<size_t> pos_dist(0, candidates.size() - 1);
    Position pos = candidates[pos_dist(ctx.global_rng)];
    int new_id = create_kingdom(ctx, kingdoms, world, pos.x, pos.y, turn);
    if (new_id < 0) return;
    kingdoms[new_id].economy.treasury = Balance::NEW_KINGDOM_GOLD;
    kingdoms[new_id].population.food = Balance::NEW_KINGDOM_FOOD;
    kingdoms[new_id].military.infantry = Balance::NEW_KINGDOM_ARMY;
    kingdoms[new_id].politics.stability = Balance::NEW_KINGDOM_STABILITY;
    std::cout << "[" << turn << "] 动态建国：新王国 " << kingdoms[new_id].name
              << "（ID=" << new_id << "）" << std::endl;
}
