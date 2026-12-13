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
#include "NameGenerator.h"
#include "TerritorySystem.h"
#include "CultureWeight.h"
#include "GlobalState.h"
#include "BuildingData.h"
#include "Common.h"
#include "EventSystem.h"
#include "KingdomFactory.h"
#include "contracts/ContractAdapters.h"
#include "TradeSystem.h"

std::vector<Ruin> global_ruins;

void expand_territory(GameContext& ctx, Kingdom& k, const WorldData& world, int turn) {
    // ---------- 1. 计算基础扩张能力（基于军队） ----------
    double base_expand = k.military.army() * 0.05;
    int base_max = static_cast<int>(std::floor(base_expand));
    if (base_max <= 0) return;

    // ---------- 2. 计算效率递减因子（方案A） ----------
    double territory_size = static_cast<double>(k.territory.tiles.size());
    double efficiency = 1.0 / (1.0 + territory_size / Balance::EXPANSION_EFFICIENCY_DECAY_RATE);
    efficiency = std::max(0.05, efficiency);

    // ---------- 3. 计算最终可扩张格数 ----------
    int max_expand = static_cast<int>(std::floor(base_max * efficiency));
    max_expand = std::max(1, max_expand);
    max_expand = std::min(max_expand, MAX_EXPANSION_PER_TURN);

    // ---------- 4. 构建候选格子列表 ----------
    std::vector<Position> candidates;
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    std::unordered_set<int> candidate_set;
    WorldQueryAdapter world_q(ctx);

    for (int idx : k.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        for (int d = 0; d < 4; ++d) {
            int nx = x + dx[d];
            int ny = y + dy[d];
            if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
            if (!is_land(world, nx, ny)) continue;
            if (world_q.owner_at(nx, ny) != -1) continue;
            int nidx = linear_index(nx, ny, WORLD_WIDTH);
            if (candidate_set.find(nidx) != candidate_set.end()) continue;
            candidate_set.insert(nidx);
            candidates.push_back({nx, ny});
        }
    }

    if (candidates.empty()) return;

    // ---------- 5. 随机打乱候选顺序 ----------
    std::shuffle(candidates.begin(), candidates.end(), ctx.global_rng);

    // ---------- 6. 执行扩张（使用指数成本） ----------
    int expanded = 0;
    for (const Position& pos : candidates) {
        if (expanded >= max_expand) break;

        // ===== 方案B：指数级成本计算 =====
        // 计算领土规模倍率： (territory_size / BASE) ^ EXPONENT
        double size_ratio = territory_size / Balance::EXPANSION_COST_EXPONENT_BASE;
        double size_multiplier = std::pow(size_ratio, Balance::EXPANSION_COST_EXPONENT);
        // 确保至少为1
        size_multiplier = std::max(Balance::EXPANSION_COST_MIN_MULTIPLIER, size_multiplier);

        // 如果当前格是沿海或特殊地形，可适当调整（可选，但暂不实现）
        // 基础成本 * 指数倍率
        double gold_cost = Balance::EXPAND_COST_GOLD * size_multiplier;
        double food_cost = Balance::EXPAND_COST_FOOD * size_multiplier;

        // 检查资源是否足够
        if (k.economy.treasury < gold_cost || k.population.food < food_cost) break;  // 资源不足停止扩张

        // 扣除资源
        k.economy.treasury -= gold_cost;
        k.population.food -= food_cost;

        // 占领格子
        int idx = linear_index(pos.x, pos.y, WORLD_WIDTH);
        ctx.ownerMap[pos.y][pos.x] = k.id;
        ctx.controlMap[pos.y][pos.x] = Balance::EXPAND_CONTROL_INIT;
        ctx.cultureMap[pos.y][pos.x] = k.culture.values;
        k.territory.tiles.insert(idx);

        expanded++;
        // 注意：每次扩张后领土大小变化，但为了性能，我们不在循环内更新 territory_size，因为成本基于扩张前的领土大小计算，这更简单且对玩家有利（不会因扩张而立刻涨价）。但更真实的应该是动态更新，我们可以考虑在每次扩张后更新 territory_size，但那样会显著增加计算复杂度。为了保持简洁，我们使用扩张前的领土大小作为基准。
        // 不过，如果希望更动态，可以在循环内每次更新 territory_size = k.territory.tiles.size();
        // 这里我们选择不更新，以保持稳定。
    }
}
void build_new_settlement(GameContext& ctx, Kingdom& k, const WorldData& world, int turn) {
    // ---------- 基础条件检查 ----------
    if (k.territory.settlements.size() >= MAX_SETTLEMENTS_PER_KINGDOM) return;
    if (k.economy.treasury < Balance::NEW_SETTLEMENT_COST) return;
    if (k.personality.greed <= 0.05) return;

    // 找到首都位置
    Position capital_pos(-1, -1);
    for (const auto& s : k.territory.settlements) {
        if (s.is_capital) {
            capital_pos = s.pos;
            break;
        }
    }
    if (capital_pos.x == -1) return;

    // ---------- 计算定居点相关指标 ----------
    double territory_per_settlement = k.territory.tiles.size() / std::max(1.0, static_cast<double>(k.territory.settlements.size()));
    double pop_per_settlement = k.total_population() / std::max(1.0, static_cast<double>(k.territory.settlements.size()));

    // ---------- 检查自动建城条件（已调整阈值） ----------
    bool auto_settle = (territory_per_settlement > Balance::AUTO_SETTLE_TERRITORY_PER_SETTLEMENT_THRESHOLD) ||
                       (pop_per_settlement > Balance::AUTO_SETTLE_POP_PER_SETTLEMENT_THRESHOLD);

    // ---------- 处理自动建城 ----------
    if (auto_settle) {
        // 1. 冷却检查
        if (turn - k.last_auto_settlement_turn < Balance::AUTO_SETTLE_COOLDOWN_TURNS) {
            return;  // 冷却中，禁止自动建城
        }

        // 2. 查找最佳候选位置（即使评分低也要建）
        Position best_pos(-1, -1);
        double best_score = -1000.0;
        std::unordered_set<int> settlement_positions;
        for (const auto& s : k.territory.settlements) {
            settlement_positions.insert(linear_index(s.pos.x, s.pos.y, WORLD_WIDTH));
        }

        for (int idx : k.territory.tiles) {
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            if (settlement_positions.find(idx) != settlement_positions.end()) continue;
            if (!is_habitable(world, x, y)) continue;

            // 评分：距离首都越近越好，土壤越肥沃越好，并考虑已有定居点密度
            double dist_to_cap = std::sqrt((x - capital_pos.x) * (x - capital_pos.x) +
                                           (y - capital_pos.y) * (y - capital_pos.y));
            double score = -dist_to_cap * 0.1 + world.get(LAYER_SOIL_FERT, x, y) * 2.0;
            // 额外惩罚：周围已有定居点过多则降低评分（避免挤在一起）
            int nearby_settlements = 0;
            for (const auto& s : k.territory.settlements) {
                double d = std::sqrt((x - s.pos.x)*(x - s.pos.x) + (y - s.pos.y)*(y - s.pos.y));
                if (d < 10.0) nearby_settlements++;
            }
            score -= nearby_settlements * 1.5;
            if (score > best_score) {
                best_score = score;
                best_pos = {x, y};
            }
        }

        if (best_pos.x == -1) return;

        // 3. 计算建城成本（基础费用 + 额外消耗）
        double total_gold_cost = Balance::NEW_SETTLEMENT_COST + Balance::AUTO_SETTLE_EXTRA_COST_GOLD;
        double total_food_cost = Balance::NEW_SETTLEMENT_COST * 0.8 + Balance::AUTO_SETTLE_EXTRA_COST_FOOD;
        if (k.economy.treasury < total_gold_cost || k.population.food < total_food_cost) return;

        // 4. 扣除资源
        k.economy.treasury -= total_gold_cost;
        k.population.food -= total_food_cost;

        // 5. 计算新定居点的人口（动态：基础50 + 随机偏移0~50，且与领土密度正相关，但不超过100）
        int base_pop = Balance::NEW_SETTLEMENT_POP;
        int random_offset = std::uniform_int_distribution<int>(0, 50)(ctx.global_rng);
        double density_factor = std::min(1.0, territory_per_settlement / 100.0);  // 领土密度越高，人口越多
        int extra_pop = static_cast<int>(base_pop * 0.3 * density_factor);
        int final_pop = std::max(30, std::min(100, base_pop + random_offset + extra_pop));

        // 6. 创建定居点
        Settlement new_sett(best_pos.x, best_pos.y, final_pop,
                            false,
                            generate_npc_settlement_name(ctx, k, world,
                                                         best_pos.x, best_pos.y, false),
                            0.3, 0.4);
        new_sett.terrain_type = static_cast<int>(
            world.get(LAYER_TERRAIN, best_pos.x, best_pos.y));
        CultureWeightSystem::initialize_new_settlement_culture(new_sett, k);
        new_sett.init_workers(ctx);
        new_sett.init_age_groups(new_sett.population, ctx);
        found_settlement(ctx, new_sett, k.id, turn);
        k.territory.settlements.push_back(new_sett);
        CultureWeightSystem::recompute_official(k);
        k.update_cached_effects(ctx);

        // 7. 记录冷却回合
        k.last_auto_settlement_turn = turn;

        // 8. 记录事件
        std::string reason;
        if (territory_per_settlement > Balance::AUTO_SETTLE_TERRITORY_PER_SETTLEMENT_THRESHOLD &&
            pop_per_settlement > Balance::AUTO_SETTLE_POP_PER_SETTLEMENT_THRESHOLD) {
            reason = "领土过大且人口过多";
        } else if (territory_per_settlement > Balance::AUTO_SETTLE_TERRITORY_PER_SETTLEMENT_THRESHOLD) {
            reason = "领土过大（" + std::to_string((int)territory_per_settlement) + "格/定居点）";
        } else {
            reason = "人口过多（" + std::to_string((int)pop_per_settlement) + "人/定居点）";
        }

        std::ostringstream oss;
        oss << k.name << " 因" << reason << "在 (" << best_pos.x << ", " << best_pos.y 
            << ") 自动建立了新居住区 " << new_sett.name << "，人口 " << final_pop;
        EventRecord event(turn, format_time(turn),
                          EventType::SOCIAL, k.id, oss.str(), false, best_pos.x, best_pos.y);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
        return;
    }

    // ---------- 原逻辑：正常评分建城（评分阈值仍为1.5，但增加人口动态） ----------
    struct CandidateSettlement {
        Position pos;
        double score;
    };
    std::vector<CandidateSettlement> candidates;
    std::unordered_set<int> settlement_positions;
    for (const auto& s : k.territory.settlements) {
        settlement_positions.insert(linear_index(s.pos.x, s.pos.y, WORLD_WIDTH));
    }

    WorldQueryAdapter world_q(ctx);

    for (int idx : k.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        if (settlement_positions.find(idx) != settlement_positions.end()) continue;
        if (!is_habitable(world, x, y)) continue;

        double score = 0.0;
        double dist_to_cap = std::sqrt((x - capital_pos.x) * (x - capital_pos.x) +
                                       (y - capital_pos.y) * (y - capital_pos.y));
        score -= dist_to_cap * 0.3;

        double soil = world.get(LAYER_SOIL_FERT, x, y);
        score += soil * 2.0;

        int mineral = static_cast<int>(world.get(LAYER_MINERAL, x, y));
        if (mineral > 0) score += 3.0;

        bool coastal = false;
        const int dx[8] = {1,1,0,-1,-1,-1,0,1};
        const int dy[8] = {0,1,1,1,0,-1,-1,-1};
        for (int d = 0; d < 8; ++d) {
            int nx = x + dx[d];
            int ny = y + dy[d];
            if (nx >= 0 && nx < WORLD_WIDTH && ny >= 0 && ny < WORLD_HEIGHT) {
                if (world.get(LAYER_ELEVATION, nx, ny) <= 0.0) {
                    coastal = true;
                    break;
                }
            }
        }
        if (coastal) score += 2.0;

        double groundwater = world.get(LAYER_GROUNDWATER, x, y);
        score += groundwater * 1.5;

        int wildlife = static_cast<int>(world.get(LAYER_WILDLIFE, x, y));
        score += wildlife * 0.5;

        bool border = false;
        const int dx4[4] = {1,-1,0,0};
        const int dy4[4] = {0,0,1,-1};
        for (int d = 0; d < 4; ++d) {
            int nx = x + dx4[d];
            int ny = y + dy4[d];
            if (nx >= 0 && nx < WORLD_WIDTH && ny >= 0 && ny < WORLD_HEIGHT) {
                if (world_q.owner_at(nx, ny) == -1) {
                    border = true;
                    break;
                }
            }
        }
        if (border) score += k.personality.aggression * 1.5;

        double slope = world.get(LAYER_SLOPE, x, y);
        score -= slope * 0.5;

        candidates.push_back({ {x, y}, score });
    }

    if (candidates.empty()) return;

    std::sort(candidates.begin(), candidates.end(),
              [&](const CandidateSettlement& a, const CandidateSettlement& b) {
                  return a.score > b.score;
              });

    CandidateSettlement best = candidates.front();

    // 强制建城条件（保留但放宽）
    bool force_settle = false;
    if (k.territory.tiles.size() > 50 && k.territory.settlements.size() < 3) force_settle = true;
    if (k.territory.tiles.size() > 80 && k.territory.settlements.size() < 5) force_settle = true;
    if (k.total_population() > 300 && k.territory.settlements.size() < 3) force_settle = true;

    if (!force_settle && best.score <= 1.5) {
        return;
    }
    if (force_settle && best.score < -20.0) {
        return;
    }

    // 扣除基础费用
    k.economy.treasury -= Balance::NEW_SETTLEMENT_COST;

    // 计算评分建城的人口（同样动态，但比自动建城略低）
    int base_pop = Balance::NEW_SETTLEMENT_POP;
    int random_offset = std::uniform_int_distribution<int>(-10, 30)(ctx.global_rng);
    int final_pop = std::max(30, std::min(80, base_pop + random_offset));

    Settlement new_sett(best.pos.x, best.pos.y, final_pop,
                        false,
                        generate_npc_settlement_name(ctx, k, world,
                                                     best.pos.x, best.pos.y, false),
                        0.3, 0.4);
    new_sett.terrain_type = static_cast<int>(
        world.get(LAYER_TERRAIN, best.pos.x, best.pos.y));
    CultureWeightSystem::initialize_new_settlement_culture(new_sett, k);
    new_sett.init_workers(ctx);
    new_sett.init_age_groups(new_sett.population, ctx);
    found_settlement(ctx, new_sett, k.id, turn);
    k.territory.settlements.push_back(new_sett);
    CultureWeightSystem::recompute_official(k);
    k.update_cached_effects(ctx);

    std::ostringstream oss;
    oss << k.name << " 在 (" << best.pos.x << ", " << best.pos.y << ") 建立了新居住区 "
        << new_sett.name << "，人口 " << final_pop;
    EventRecord event(turn, format_time(turn),
                      EventType::SOCIAL, k.id, oss.str(), false, best.pos.x, best.pos.y);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << oss.str() << std::endl;
}
void generate_ruins(GameContext& ctx, const WorldData& world, int count) {
    if (!FeatureToggle::RUINS) return;
    WorldQueryAdapter world_q(ctx);
    std::uniform_real_distribution<double> prob(0.0, 1.0);
    for (int i = 0; i < count; ++i) {
        int x = std::uniform_int_distribution<int>(0, WORLD_WIDTH - 1)(ctx.global_rng);
        int y = std::uniform_int_distribution<int>(0, WORLD_HEIGHT - 1)(ctx.global_rng);
        if (is_habitable(world, x, y) && world_q.owner_at(x, y) == -1) {
            double danger = prob(ctx.global_rng);
            double wealth = 50.0 + prob(ctx.global_rng) * 200.0;
            global_ruins.emplace_back(x, y, danger, wealth, "远古遗迹");
        }
    }
}
void explore_ruins(GameContext& ctx, Kingdom& k, int turn) {
    if (!FeatureToggle::RUINS) return;
    WorldQueryAdapter world(ctx);
    std::uniform_real_distribution<double> prob(0.0, 1.0);
    for (auto it = global_ruins.begin(); it != global_ruins.end(); ) {
        Ruin& r = *it;
        if (world.owner_at(r.x, r.y) == k.id) {
            if (prob(ctx.global_rng) < 0.05) {
                double success = 1.0 - r.danger;
                if (prob(ctx.global_rng) < success) {
                    k.economy.treasury += r.wealth;
                    std::ostringstream oss;
                    oss << k.name << " 探索遗迹，获得财富 " << r.wealth << " 金币！";
                    EventRecord event(turn, format_time(turn), EventType::CULTURAL, k.id, oss.str(), false, r.x, r.y);
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                it = global_ruins.erase(it);
                continue;
            }
        }
        ++it;
    }
}
