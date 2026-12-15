// ============================================================
// Types.cpp - 基础数据类型实现
// ============================================================
#include <random>
#include <algorithm>
#include <cmath>

#include "Types.h"
#include "Constants.h"
#include "GameContext.h"
#include "Kingdom.h"
#include "SystemCalc.h"
#include "contracts/ContractAdapters.h"

void Settlement::init_age_groups(int total_pop, GameContext& ctx) {
    age_groups.assign(Balance::AGE_GROUP_COUNT, 0);
    std::uniform_int_distribution<int> age_dist(0, Balance::MAX_AGE);
    for (int i = 0; i < total_pop; ++i) {
        int age = age_dist(ctx.global_rng);
        int group = std::min(Balance::AGE_GROUP_COUNT - 1, age / 10);
        age_groups[group]++;
    }
}
void Settlement::age_population() {
    std::vector<int> new_groups(Balance::AGE_GROUP_COUNT, 0);
    for (int g = 0; g < Balance::AGE_GROUP_COUNT - 1; ++g) {
        int migrate = static_cast<int>(age_groups[g] * 0.1);
        new_groups[g + 1] += migrate;
        new_groups[g] += age_groups[g] - migrate;
    }
    new_groups[Balance::AGE_GROUP_COUNT - 1] += age_groups[Balance::AGE_GROUP_COUNT - 1];
    age_groups = new_groups;
}
void Settlement::sync_age_groups_to_population(GameContext& ctx) {
    int target = std::max(0, population);
    if (age_groups.empty()) {
        if (target > 0) init_age_groups(target, ctx);
        else age_groups.assign(Balance::AGE_GROUP_COUNT, 0);
        return;
    }
    int sum = get_total_pop();
    if (sum == target) return;
    if (sum <= 0) {
        age_groups.assign(Balance::AGE_GROUP_COUNT, 0);
        age_groups[0] = target;
        return;
    }
    if (target > sum) {
        int assigned = 0;
        for (size_t g = 0; g < age_groups.size(); ++g) {
            int v = static_cast<int>(static_cast<double>(age_groups[g]) * target / sum);
            age_groups[g] = v;
            assigned += v;
        }
        age_groups[0] += target - assigned;
        return;
    }

    // 外部系统（战争/灾害/难民）直接修改 population 时，年龄组会与总人口脱节。
    // 这里把年龄组校正到 population：
    // - 人口增加：按现有年龄结构同比例放大，余数给 0-9 岁；
    // - 人口减少：儿童(0-19)与老人(60+)承担 70% 的死亡，青壮年(20-59)只承担 30%；
    //   某一类人口不足时，剩余死亡自动转给另一类；
    // - 用最大余数法保证整数死亡数精确等于目标差额，避免总人口漂移；
    // - 余数相同时按年龄组索引排序，保证跨平台确定性。
    const int n = static_cast<int>(age_groups.size());
    const int deaths = sum - target;
    auto vulnerable = [](int g) { return g <= 1 || g >= 6; };
    int vulnerable_pop = 0, working_pop = 0;
    for (int g = 0; g < n; ++g) {
        (vulnerable(g) ? vulnerable_pop : working_pop) += age_groups[g];
    }
    std::vector<double> weight(n, 0.0);
    if (vulnerable_pop > 0 && working_pop > 0) {
        for (int g = 0; g < n; ++g) {
            weight[g] = vulnerable(g)
                ? 0.70 * age_groups[g] / vulnerable_pop
                : 0.30 * age_groups[g] / working_pop;
        }
    } else if (vulnerable_pop > 0) {
        for (int g = 0; g < n; ++g) {
            if (vulnerable(g)) weight[g] = static_cast<double>(age_groups[g]) / vulnerable_pop;
        }
    } else {
        for (int g = 0; g < n; ++g) {
            if (!vulnerable(g)) weight[g] = static_cast<double>(age_groups[g]) / working_pop;
        }
    }

    std::vector<int> removed(n, 0);
    std::vector<std::pair<double, int>> remainders;
    int used = 0;
    for (int g = 0; g < n; ++g) {
        double exact = static_cast<double>(deaths) * weight[g];
        int take = std::min(age_groups[g], static_cast<int>(std::floor(exact)));
        removed[g] = take;
        used += take;
        remainders.emplace_back(exact - std::floor(exact), g);
    }
    std::sort(remainders.begin(), remainders.end(),
              [](const std::pair<double, int>& a, const std::pair<double, int>& b) {
                  if (a.first != b.first) return a.first > b.first;
                  return a.second < b.second;
              });
    int left = deaths - used;
    while (left > 0) {
        bool progressed = false;
        for (const auto& r : remainders) {
            if (left == 0) break;
            const int g = r.second;
            if (removed[g] < age_groups[g]) {
                removed[g]++;
                left--;
                progressed = true;
            }
        }
        if (!progressed) break;
    }
    for (int g = 0; g < n; ++g) age_groups[g] -= removed[g];
}

int Settlement::get_total_pop() const {
    if (age_groups.empty()) return population;
    int sum = 0; for (int v : age_groups) sum += v; return sum;
}

void Settlement::init_workers(GameContext& ctx) {
    total_workers = static_cast<int>(population * Balance::WORKER_RATIO);
    if (total_workers <= 0) return;
    assigned_workers.clear();
    for (BuildingType bt : buildings) {
        if (total_workers <= 0) break;
        int to_assign = std::min(Balance::WORKERS_PER_BUILDING, total_workers);
        assigned_workers[bt] = to_assign;
        total_workers -= to_assign;
    }
}
void Settlement::assign_worker_to_building(BuildingType bt) {
    if (total_workers <= 0) return;
    assigned_workers[bt] += Balance::WORKERS_PER_BUILDING;
    total_workers -= Balance::WORKERS_PER_BUILDING;
}
int Settlement::get_assigned_workers(BuildingType bt) const {
    auto it = assigned_workers.find(bt);
    return (it != assigned_workers.end()) ? it->second : 0;
}
void Settlement::update_total_workers() {
    total_workers = static_cast<int>(population * Balance::WORKER_RATIO);
    assigned_workers.clear();
    for (BuildingType bt : buildings) {
        if (total_workers <= 0) break;
        int to_assign = std::min(Balance::WORKERS_PER_BUILDING, total_workers);
        assigned_workers[bt] = to_assign;
        total_workers -= to_assign;
    }
}

#include <algorithm>
#include <cmath>

int Settlement::get_build_turns_for_type(BuildingType bt) const {
    int turns = Balance::BASE_BUILD_TURNS;
    double pop_factor = 1.0 + static_cast<double>(population) * Balance::BUILD_TIME_POP_WEIGHT;
    turns = static_cast<int>(turns * pop_factor);
    return std::min(turns, Balance::MAX_BUILD_TURNS);
}

void Settlement::advance_construction(bool allow_progress) {
    if (!allow_progress || construction_queue.empty()) return;
    for (size_t i = 0; i < construction_queue.size(); ++i) {
        construction_progress[i]++;
        int required = get_build_turns_for_type(construction_queue[i]);
        if (construction_progress[i] >= required) {
            BuildingType built = construction_queue[i];
            buildings.push_back(built);
            assign_worker_to_building(built); // 假设已有此函数（来自建筑工人绑定）
            construction_queue.erase(construction_queue.begin() + i);
            construction_progress.erase(construction_progress.begin() + i);
            i--;
        }
    }
}

bool Settlement::has_construction() const {
    return !construction_queue.empty();
}

void Settlement::update_happiness(const Kingdom& k, const GameContext& ctx) {
    double base = Balance::INITIAL_HAPPINESS;
    double adjustment = 0.0;
    WorldQueryAdapter world(ctx);

    // 食物
    double food_per_pop = (population > 0) ? (k.population.food / population) : 0.0;
    if (food_per_pop > Balance::HAPPINESS_FOOD_GOOD_THRESHOLD) {
        adjustment += Balance::HAPPINESS_FOOD_GOOD_BONUS;
    } else if (food_per_pop < Balance::HAPPINESS_FOOD_BAD_THRESHOLD) {
        adjustment += Balance::HAPPINESS_FOOD_BAD_PENALTY;
    } else {
        double range = Balance::HAPPINESS_FOOD_GOOD_THRESHOLD - Balance::HAPPINESS_FOOD_BAD_THRESHOLD;
        double normalized = (food_per_pop - Balance::HAPPINESS_FOOD_BAD_THRESHOLD) / range;
        double mid_value = Balance::HAPPINESS_FOOD_BAD_PENALTY + (Balance::HAPPINESS_FOOD_GOOD_BONUS - Balance::HAPPINESS_FOOD_BAD_PENALTY) * normalized;
        adjustment += mid_value;
    }

    // 驻军
    double garrison_ratio = (population > 0) ? (garrison / population) : 0.0;
    double optimal = Balance::HAPPINESS_GARRISON_OPTIMAL;
    if (garrison_ratio < optimal) {
        double deficit = (optimal - garrison_ratio) / optimal;
        adjustment -= deficit * 30.0 * Balance::HAPPINESS_GARRISON_PENALTY_RATE;
    } else if (garrison_ratio > optimal * 1.5) {
        adjustment += Balance::HAPPINESS_GARRISON_EXCESS_BONUS;
    }

    // 战争
    if (SystemCalc::kingdom_at_war(ctx, k)) {
        bool border = false;
        const int dx[4] = {1,-1,0,0};
        const int dy[4] = {0,0,1,-1};
        for (int d = 0; d < 4; ++d) {
            int nx = pos.x + dx[d];
            int ny = pos.y + dy[d];
            if (nx >= 0 && nx < WORLD_WIDTH && ny >= 0 && ny < WORLD_HEIGHT) {
                if (world.owner_at(nx, ny) != k.id && world.owner_at(nx, ny) != -1) {
                    border = true;
                    break;
                }
            }
        }
        double penalty = Balance::HAPPINESS_WAR_PENALTY;
        if (border) penalty *= Balance::HAPPINESS_WAR_BORDER_MULTIPLIER;
        adjustment += penalty;
    }

    // 建筑加成
    for (BuildingType bt : buildings) {
        if (bt == BuildingType::HOSPITAL || bt == BuildingType::BATHHOUSE ||
            bt == BuildingType::AQUEDUCT || bt == BuildingType::THEATER ||
            bt == BuildingType::TEMPLE || bt == BuildingType::CATHEDRAL ||
            bt == BuildingType::WELL) {
            adjustment += Balance::HAPPINESS_BUILDING_BONUS_PER;
        }
    }

    // 稳定度
    if (k.politics.stability < Balance::HAPPINESS_STABILITY_THRESHOLD) {
        double diff = Balance::HAPPINESS_STABILITY_THRESHOLD - k.politics.stability;
        adjustment -= diff * Balance::HAPPINESS_STABILITY_PENALTY_RATE;
    }

    // 人口密度
    if (population > Balance::HAPPINESS_POP_DENSITY_THRESHOLD) {
        double excess = population - Balance::HAPPINESS_POP_DENSITY_THRESHOLD;
        adjustment -= excess * Balance::HAPPINESS_POP_DENSITY_PENALTY_RATE;
    }

    happiness = base + adjustment;
    happiness = std::max(Balance::HAPPINESS_MIN, std::min(Balance::HAPPINESS_MAX, happiness));
}
