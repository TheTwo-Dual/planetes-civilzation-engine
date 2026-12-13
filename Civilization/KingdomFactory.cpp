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
int create_kingdom(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world,
                   int capital_x, int capital_y, int turn) {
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

    create_kingdom(ctx, kingdoms, world, capital.x, capital.y, 0);
}
void check_for_new_kingdoms(GameContext& ctx, int turn, const WorldData& world, std::vector<Kingdom>& kingdoms) {
    if (!FeatureToggle::DYNAMIC_KINGDOMS) return;
    if (static_cast<int>(kingdoms.size()) >= MAX_KINGDOM_COUNT) return;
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
    kingdoms[new_id].economy.treasury = Balance::NEW_KINGDOM_GOLD;
    kingdoms[new_id].population.food = Balance::NEW_KINGDOM_FOOD;
    kingdoms[new_id].military.infantry = Balance::NEW_KINGDOM_ARMY;
    kingdoms[new_id].politics.stability = Balance::NEW_KINGDOM_STABILITY;
    std::cout << "[" << turn << "] 动态建国：新王国 " << kingdoms[new_id].name
              << "（ID=" << new_id << "）" << std::endl;
}
