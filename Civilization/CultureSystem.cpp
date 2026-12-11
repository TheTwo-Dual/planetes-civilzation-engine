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
#include "CultureSystem.h"
#include "CultureWeight.h"
#include "ScriptHooks.h"
#include "GlobalState.h"
#include "Common.h"
#include "contracts/ContractAdapters.h"

namespace {

bool has_local_culture(const Settlement& settlement) {
    double total = 0.0;
    for (double value : settlement.local_culture) total += std::abs(value);
    return total > 1e-9;
}

const Settlement* nearest_settlement(const Kingdom& kingdom, int x, int y) {
    const Settlement* nearest = nullptr;
    int best_distance = 0x7fffffff;
    for (const Settlement& settlement : kingdom.territory.settlements) {
        const int distance = std::abs(settlement.pos.x - x) + std::abs(settlement.pos.y - y);
        if (distance < best_distance) {
            best_distance = distance;
            nearest = &settlement;
        }
    }
    return nearest;
}

void blend_religion_map(std::unordered_map<ReligionType, double>& target,
                        const std::unordered_map<ReligionType, double>& source,
                        double rate) {
    for (const auto& entry : source) {
        const auto it = target.find(entry.first);
        const double current = it == target.end() ? 0.0 : it->second;
        target[entry.first] = current * (1.0 - rate) + entry.second * rate;
    }
    CultureWeightSystem::normalize_religion_map(target);
}

void spread_between_settlements(Kingdom& kingdom) {
    if (kingdom.territory.settlements.size() < 2) return;
    constexpr double RADIUS = 50.0;
    for (size_t i = 0; i < kingdom.territory.settlements.size(); ++i) {
        Settlement& source = kingdom.territory.settlements[i];
        const double source_weight = CultureWeightSystem::settlement_weight(source);
        for (size_t j = 0; j < kingdom.territory.settlements.size(); ++j) {
            if (i == j) continue;
            Settlement& target = kingdom.territory.settlements[j];
            const double target_weight = CultureWeightSystem::settlement_weight(target);
            if (source_weight <= target_weight) continue;
            const double distance =
                std::abs(source.pos.x - target.pos.x) + std::abs(source.pos.y - target.pos.y);
            if (distance >= RADIUS) continue;
            const double rate = 0.006 * std::min(2.0, source_weight / std::max(1.0, target_weight)) *
                                (1.0 - distance / RADIUS);
            const std::array<double, CULTURE_DIM> source_culture =
                has_local_culture(source) ? source.local_culture : kingdom.culture.values;
            if (!has_local_culture(target)) target.local_culture = source_culture;
            for (int c = 0; c < CULTURE_DIM; ++c) {
                target.local_culture[c] += (source_culture[c] - target.local_culture[c]) * rate;
            }
            if (source.local_religions.empty()) {
                source.local_religions[kingdom.politics.religion_type] = 1.0;
            }
            if (target.local_religions.empty()) {
                target.local_religions = source.local_religions;
            } else {
                blend_religion_map(target.local_religions, source.local_religions, rate);
            }
        }
    }
}

void add_city_pressure(GameContext& ctx, const Kingdom& kingdom,
                       const Settlement& settlement, double amount) {
    for (Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != kingdom.id ||
            person.settlement_id != settlement.id) continue;
        person.pressure = std::min(100.0, person.pressure + amount);
    }
}

}  // namespace

void spread_culture(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    if (turn % CULTURE_SPREAD_INTERVAL != 0) return;

    WorldQueryAdapter world_q(ctx);

    constexpr double INTERNAL_COHESION_RATE = 0.02;
    constexpr double FOREIGN_INFLUENCE_RATE = 0.05;
    constexpr double REVERSE_INFLUENCE_RATE = 0.025;

    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};

    for (auto& k : kingdoms) {
        if (k.alive) CultureWeightSystem::recompute_official(k);
    }

    // 第一步：城市之间传播。人口多、tier 高的城市对附近小城影响更强。
    for (auto& k : kingdoms) {
        if (!k.alive) continue;
        spread_between_settlements(k);
        CultureWeightSystem::recompute_official(k);
    }

    // 第二步：领土内部文化统一。每个格子优先受最近城市的地方文化影响。
    for (auto& k : kingdoms) {
        if (!k.alive) continue;
        // 建筑/科技的文化变迁修正：加快或减慢本王国领土内的文化同化
        double change_mod = 1.0 + k.mods.culture_change_mod;
        for (int idx : k.territory.tiles) {
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            if (x < 0 || x >= WORLD_WIDTH || y < 0 || y >= WORLD_HEIGHT) continue;
            const Settlement* source = nearest_settlement(k, x, y);
            const std::array<double, CULTURE_DIM> source_culture =
                source != nullptr && has_local_culture(*source)
                    ? source->local_culture : k.culture.values;
            auto& cell_culture = ctx.cultureMap[y][x];
            for (int c = 0; c < CULTURE_DIM; ++c) {
                cell_culture[c] += (source_culture[c] - cell_culture[c]) *
                                   INTERNAL_COHESION_RATE * change_mod;
            }
        }
    }

    // 第二步：边境文化渗透
    for (auto& k : kingdoms) {
        if (!k.alive) continue;
        double change_mod = 1.0 + k.mods.culture_change_mod;
        for (int idx : k.territory.tiles) {
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            if (x < 0 || x >= WORLD_WIDTH || y < 0 || y >= WORLD_HEIGHT) continue;

            for (int d = 0; d < 4; ++d) {
                int nx = x + dx[d];
                int ny = y + dy[d];
                if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
                if (!is_land(world, nx, ny)) continue;

                int neighbor_owner = world_q.owner_at(nx, ny);
                if (neighbor_owner == k.id) continue;

                // 邻格文化受当前王国影响
                auto& neighbor_culture = ctx.cultureMap[ny][nx];
                for (int c = 0; c < CULTURE_DIM; ++c) {
                    neighbor_culture[c] += (k.culture.values[c] - neighbor_culture[c]) * FOREIGN_INFLUENCE_RATE * change_mod;
                }

                // 若邻格属于其他王国，反向影响
                if (neighbor_owner >= 0 && neighbor_owner < static_cast<int>(kingdoms.size())) {
                    Kingdom& neighbor_kingdom = kingdoms[neighbor_owner];
                    if (neighbor_kingdom.alive) {
                        double reverse_mod = 1.0 + neighbor_kingdom.mods.culture_change_mod;
                        auto& cur_culture = ctx.cultureMap[y][x];
                        for (int c = 0; c < CULTURE_DIM; ++c) {
                            cur_culture[c] += (neighbor_kingdom.culture.values[c] - cur_culture[c]) * REVERSE_INFLUENCE_RATE * reverse_mod;
                        }
                    }
                }
            }
        }
    }

    process_culture_tension(ctx, kingdoms, turn);
}

void process_culture_tension(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    for (Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        const double separatist_threshold = culture_weight_separatist_threshold(kingdom);
        double total_weight = 0.0;
        for (const Settlement& city : kingdom.territory.settlements) {
            total_weight += CultureWeightSystem::settlement_weight(city);
        }
        const double average_weight = kingdom.territory.settlements.empty()
            ? 0.0 : total_weight / static_cast<double>(kingdom.territory.settlements.size());
        CultureWeightSystem::recompute_official(kingdom);
        for (Settlement& settlement : kingdom.territory.settlements) {
            const double weight = CultureWeightSystem::settlement_weight(settlement);
            const double heresy = CultureWeightSystem::heresy_rate(
                settlement, kingdom.politics.religion_type);
            if (heresy <= 0.5) continue;
            const double diff = CultureWeightSystem::culture_diff_to_capital(
                kingdom, settlement);

            if (weight < separatist_threshold) {
                if (settlement.local_issues.size() < 6) {
                    settlement.local_issues.push_back(
                        "异端聚落：" + settlement.name + " 拒绝国教，暗中积蓄怨气");
                }
                add_city_pressure(ctx, kingdom, settlement, 5.0);
                continue;
            }

            if (diff <= 0.25 || settlement.culture_clash_cooldown_until > turn) continue;

            std::ostringstream oss;
            oss << "【文化冲突】" << settlement.name << "（权重 " << std::fixed
                << std::setprecision(1) << weight << "，全国平均 " << average_weight
                << "）与首都文化撕裂（差异 " << std::setprecision(2)
                << diff << "，异端比例 " << heresy << "），地方精英公开质疑正统。";
            EventRecord event(turn, format_time(turn), EventType::RELIGIOUS, kingdom.id,
                              oss.str(), false, settlement.pos.x, settlement.pos.y);
            event.name = settlement.name + "文化冲突";
            event.involved_kingdom_ids = {kingdom.id};
            ctx.register_global_event(event);
            ctx.globalEventLog.push_back(event);
            std::cout << "[" << turn << "] " << event.description << std::endl;

            add_city_pressure(ctx, kingdom, settlement, 15.0);
            settlement.culture_clash_cooldown_until = turn + 30;
            if (settlement.local_issues.size() < 6) {
                settlement.local_issues.push_back(
                    "文化撕裂：" + settlement.name + " 与首都正统冲突");
            }

            Person* representative = nullptr;
            for (Person& person : ctx.persons) {
                if (person.is_alive && person.kingdom_id == kingdom.id &&
                    person.settlement_id == settlement.id) {
                    representative = &person;
                    if (!person.is_commoner) break;
                }
            }
            if (representative != nullptr) {
                ScriptHooks::trigger_hook("hook_city_culture_clash", ctx,
                                          representative, &kingdom);
            }
        }
    }
}

void recover_control(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    WorldQueryAdapter world(ctx);
    // 王国领土格控制度恢复
    for (auto& k : kingdoms) {
        if (!k.alive) continue;
        for (int idx : k.territory.tiles) {
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            if (x < 0 || x >= WORLD_WIDTH || y < 0 || y >= WORLD_HEIGHT) continue;
            if (world.owner_at(x, y) == k.id && world.control_at(x, y) < 1.0) {
                ctx.controlMap[y][x] = std::min(1.0, world.control_at(x, y) + CONTROL_RECOVERY_RATE);
            }
        }
    }

    // 无主格控制度衰减
    for (int y = 0; y < WORLD_HEIGHT; ++y) {
        for (int x = 0; x < WORLD_WIDTH; ++x) {
            if (world.owner_at(x, y) == -1 && world.control_at(x, y) > 0.0) {
                ctx.controlMap[y][x] = std::max(0.0, world.control_at(x, y) - CONTROL_RECOVERY_RATE);
            }
        }
    }
}
