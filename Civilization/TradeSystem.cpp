#include "TradeSystem.h"
#include "FactionSystem.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <ostream>
#include <sstream>
#include <unordered_map>
#include <vector>

#include "Constants.h"
#include "Enums.h"
#include "Common.h"
#include "MemoryUtils.h"
#include "EventSystem.h"
#include "contracts/ContractAdapters.h"

// Static helper: check if two positions are connected via roads.
static bool settlements_connected_via_roads(const Position& a, const Position& b, const std::vector<std::vector<int>>& roadMap) {
    if (a.x == b.x && a.y == b.y) return true;
    // Safely check roadMap boundaries before any access.
    if (roadMap.empty() || roadMap.size() < static_cast<size_t>(WORLD_HEIGHT)) return false;
    for (size_t i = 0; i < roadMap.size(); ++i) {
        if (roadMap[i].empty() || roadMap[i].size() < static_cast<size_t>(WORLD_WIDTH)) return false;
    }
    static std::vector<int> visited(WORLD_WIDTH * WORLD_HEIGHT, 0);
    static unsigned int visit_gen = 0;
    ++visit_gen;
    if (visit_gen == 0) {
        std::fill(visited.begin(), visited.end(), 0);
        visit_gen = 1;
    }
    static std::vector<Position> q;
    q.clear();
    q.push_back(a);
    visited[a.y * WORLD_WIDTH + a.x] = visit_gen;
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};

    for (size_t head = 0; head < q.size(); ++head) {
        Position cur = q[head];
        if (cur.x == b.x && cur.y == b.y) return true;
        for (int d = 0; d < 4; ++d) {
            int nx = cur.x + dx[d];
            int ny = cur.y + dy[d];
            if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
            if (roadMap[ny][nx] == 0) continue;
            int idx = ny * WORLD_WIDTH + nx;
            if (visited[idx] == visit_gen) continue;
            visited[idx] = visit_gen;
            q.push_back({nx, ny});
        }
    }
    return false;
}

int allocate_settlement_id(GameContext& ctx) {
    return ctx.trade.next_settlement_id++;
}

void register_settlement(GameContext& ctx, const Settlement& s, int kingdom_id, int turn) {
    SettlementRecord rec;
    rec.id = s.id;
    rec.kingdom_id = kingdom_id;
    rec.name = s.name;
    rec.pos = s.pos;
    rec.founded_turn = turn;
    rec.last_seen_turn = turn;
    rec.fallen_turn = -1;
    rec.is_hub = false;
    rec.ruined = false;
    rec.production = Goods();
    rec.last_calc_turn = -1;
    ctx.trade.records[s.id] = rec;
}

void found_settlement(GameContext& ctx, Settlement& s, int kingdom_id, int turn) {
    s.id = allocate_settlement_id(ctx);
    register_settlement(ctx, s, kingdom_id, turn);
}

void record_trade_event(TradeState& trade, int route_id, int turn,
                        TradeEventType type, InterruptReason reason) {
    TradeEvent ev;
    ev.route_id = route_id;
    ev.turn = turn;
    ev.type = type;
    ev.reason = reason;
    trade.events.push_back(ev);
    if (trade.events.size() > TradeState::kMaxEvents) {
        const size_t drop = trade.events.size() - TradeState::kMaxEvents;
        trade.events.erase(trade.events.begin(), trade.events.begin() + static_cast<std::ptrdiff_t>(drop));
    }
}

Settlement* find_settlement_by_id(Kingdom& k, int id) {
    for (auto& s : k.territory.settlements) {
        if (s.id == id) return &s;
    }
    return nullptr;
}

const Settlement* find_settlement_by_id(const Kingdom& k, int id) {
    for (const auto& s : k.territory.settlements) {
        if (s.id == id) return &s;
    }
    return nullptr;
}

void reconcile_settlements(GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn) {
    std::map<int, std::pair<int, const Settlement*>> living;
    for (const auto& k : kingdoms) {
        if (!k.alive) continue;
        for (const auto& s : k.territory.settlements) {
            if (s.id < 0) continue;
            living[s.id] = std::make_pair(k.id, &s);
        }
    }

    for (auto& kv : ctx.trade.records) {
        SettlementRecord& rec = kv.second;
        auto it = living.find(rec.id);
        if (it != living.end()) {
            const int new_kingdom = it->second.first;
            const Settlement* s = it->second.second;
            if (rec.kingdom_id != new_kingdom) {
                rec.kingdom_id = new_kingdom;
                rec.last_calc_turn = -1;
            }
            rec.last_seen_turn = turn;
            rec.name = s->name;
            rec.pos = s->pos;
            rec.fallen_turn = -1;
            rec.ruined = s->ruined;
            if (rec.ruined) {
                rec.production = Goods();
                rec.last_calc_turn = turn;
            }
        } else if (rec.fallen_turn < 0) {
            rec.fallen_turn = turn;
        }
    }
}

bool goods_are_complementary(const Goods& a, const Goods& b) {
    return (a.food > b.food) || (b.food > a.food) ||
           (a.metal > b.metal) || (b.metal > a.metal) ||
           (a.wood > b.wood) || (b.wood > a.wood);
}

const TradeLane* find_trade_route(const TradeState& trade, int a, int b) {
    for (const auto& r : trade.routes) {
        if (r.status == RouteStatus::Closed) continue;
        if ((r.from_id == a && r.to_id == b) || (r.from_id == b && r.to_id == a)) {
            return &r;
        }
    }
    return nullptr;
}

CommandResult establish_trade_route(GameContext& ctx, int from_id, int to_id, int turn) {
    if (from_id == to_id) return CommandResult::invalid("same settlement");
    auto it_from = ctx.trade.records.find(from_id);
    auto it_to = ctx.trade.records.find(to_id);
    if (it_from == ctx.trade.records.end() || it_to == ctx.trade.records.end()) {
        return CommandResult::invalid("unknown settlement");
    }
    SettlementRecord& from = it_from->second;
    SettlementRecord& to = it_to->second;
    if (from.fallen_turn >= 0 || to.fallen_turn >= 0) {
        return CommandResult::rejected("settlement fallen");
    }
    if (find_trade_route(ctx.trade, from_id, to_id) != nullptr) {
        return CommandResult::rejected("route exists");
    }
    if (!goods_are_complementary(from.production, to.production)) {
        return CommandResult::rejected("no complementary goods");
    }

    WarQueryAdapter war(ctx);
    if (war.is_at_war(from.kingdom_id, to.kingdom_id)) {
        return CommandResult::rejected("at war");
    }
    if (from.kingdom_id != to.kingdom_id) {
        DiplomacyQueryAdapter diplo(ctx);
        if (diplo.relation(from.kingdom_id, to.kingdom_id) < TradeBalance::kDiplomacyThreshold) {
            return CommandResult::rejected("diplomacy too low");
        }
    }

    // S2: Road connectivity check for trade route
    bool road_connected = settlements_connected_via_roads(from.pos, to.pos, ctx.roadMap);

    TradeLane route;
    route.id = ctx.trade.next_route_id++;
    route.from_id = from_id;
    route.to_id = to_id;
    route.from_kingdom = from.kingdom_id;
    route.to_kingdom = to.kingdom_id;
    route.established_turn = turn;
    route.last_active_turn = turn;
    route.interrupted_turn = -1;
    route.status = RouteStatus::Active;
    route.reason = InterruptReason::None;
    route.profit_multiplier = road_connected ? 1.5 : 1.0;
    ctx.trade.routes.push_back(route);
    record_trade_event(ctx.trade, route.id, turn, TradeEventType::Established, InterruptReason::None);
    return CommandResult::ok();
}

Goods compute_settlement_production(const SettlementRecord& rec,
                                    const WorldData& world,
                                    const GameContext& ctx) {
    Goods out;
    if (rec.ruined) return out;
    const int R = TradeBalance::kProdRadius;
    for (int dy = -R; dy <= R; ++dy) {
        for (int dx = -R; dx <= R; ++dx) {
            const int x = rec.pos.x + dx;
            const int y = rec.pos.y + dy;
            if (x < 0 || x >= WORLD_WIDTH || y < 0 || y >= WORLD_HEIGHT) continue;
            if (!world.inside(x, y)) continue;
            if (y >= static_cast<int>(ctx.ownerMap.size())) continue;
            if (x >= static_cast<int>(ctx.ownerMap[y].size())) continue;
            if (ctx.ownerMap[y][x] != rec.kingdom_id) continue;

            const int terrain = static_cast<int>(world.get(LAYER_TERRAIN, x, y));
            if (terrain == static_cast<int>(TerrainClass::LOW_PLAIN) ||
                terrain == static_cast<int>(TerrainClass::COASTAL_PLAIN)) {
                out.food += TradeBalance::kFoodPerPlainTile;
            }

            const int mineral = static_cast<int>(world.get(LAYER_MINERAL, x, y));
            if (mineral > 0) {
                out.metal += static_cast<double>(mineral) * TradeBalance::kMetalPerMineralUnit;
            }

            const int vegetation = static_cast<int>(world.get(LAYER_VEGETATION, x, y));
            if (vegetation == static_cast<int>(VegetationClass::FOREST) ||
                vegetation == static_cast<int>(VegetationClass::RAINFOREST) ||
                vegetation == static_cast<int>(VegetationClass::BOREAL)) {
                out.wood += TradeBalance::kWoodPerForestTile;
            }
        }
    }
    return out;
}

static bool maybe_recalc_production(GameContext& ctx, const WorldData& world, int turn) {
    bool updated = false;
    for (auto& kv : ctx.trade.records) {
        SettlementRecord& rec = kv.second;
        if (rec.fallen_turn >= 0 || rec.ruined) continue;
        const bool due = (rec.last_calc_turn < 0) ||
                         ((turn - rec.last_calc_turn) >= TradeBalance::kProdInterval);
        if (!due) continue;
        rec.production = compute_settlement_production(rec, world, ctx);
        rec.last_calc_turn = turn;
        updated = true;
    }
    return updated;
}

static InterruptReason route_block_reason(const GameContext& ctx, const TradeLane& route) {
    auto it_from = ctx.trade.records.find(route.from_id);
    auto it_to = ctx.trade.records.find(route.to_id);
    if (it_from == ctx.trade.records.end() || it_to == ctx.trade.records.end()) {
        return InterruptReason::SettlementFallen;
    }
    const SettlementRecord& from = it_from->second;
    const SettlementRecord& to = it_to->second;
    if (from.fallen_turn >= 0 || to.fallen_turn >= 0 ||
        from.ruined || to.ruined) {
        return InterruptReason::SettlementFallen;
    }

    WarQueryAdapter war(ctx);
    if (war.is_at_war(from.kingdom_id, to.kingdom_id)) {
        return InterruptReason::War;
    }
    if (from.kingdom_id != to.kingdom_id) {
        DiplomacyQueryAdapter diplo(ctx);
        if (diplo.relation(from.kingdom_id, to.kingdom_id) < TradeBalance::kDiplomacyThreshold) {
            return InterruptReason::Diplomacy;
        }
    }
    return InterruptReason::None;
}

static void reconcile_routes(GameContext& ctx, int turn) {
    for (auto& route : ctx.trade.routes) {
        if (route.status == RouteStatus::Closed) continue;
        auto it_from = ctx.trade.records.find(route.from_id);
        auto it_to = ctx.trade.records.find(route.to_id);
        if (it_from != ctx.trade.records.end()) route.from_kingdom = it_from->second.kingdom_id;
        if (it_to != ctx.trade.records.end()) route.to_kingdom = it_to->second.kingdom_id;

        const InterruptReason block = route_block_reason(ctx, route);
        if (block != InterruptReason::None) {
            if (route.status == RouteStatus::Active) {
                route.status = RouteStatus::Interrupted;
                route.reason = block;
                route.interrupted_turn = turn;
                record_trade_event(ctx.trade, route.id, turn, TradeEventType::Interrupted, block);
            } else if (route.reason != block) {
                route.reason = block;
                route.interrupted_turn = turn;
                record_trade_event(ctx.trade, route.id, turn, TradeEventType::Interrupted, block);
            }
        } else if (route.status == RouteStatus::Interrupted) {
            route.status = RouteStatus::Active;
            route.reason = InterruptReason::None;
            route.interrupted_turn = -1;
            route.last_active_turn = turn;
            record_trade_event(ctx.trade, route.id, turn, TradeEventType::Resumed, InterruptReason::None);
        }
    }
}

static Kingdom* find_kingdom_by_id(std::vector<Kingdom>& kingdoms, int id) {
    for (auto& k : kingdoms) {
        if (k.id == id) return &k;
    }
    return nullptr;
}

static double clamp_market_price(double price, double base) {
    const double lo = base * TradeBalance::kPriceFloorMul;
    const double hi = base * TradeBalance::kPriceCeilMul;
    if (price < lo) return lo;
    if (price > hi) return hi;
    return price;
}

static double target_from_supply(double base, double demand, double supply) {
    if (supply <= 0.0) return base * TradeBalance::kPriceCeilMul;
    return base * (demand / supply);
}

static double step_market_price(double current, double base, double target) {
    current += (target - current) * TradeBalance::kPriceSmooth;
    current += (base - current) * TradeBalance::kPriceMeanReversion;
    return clamp_market_price(current, base);
}

void update_market_prices(GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                          int turn) {
    // 每 50 回合评估市场周期
    if (ctx.next_market_cycle_turn <= 0) {
        // 计算全球供给和需求
        double total_supply = 0.0;
        double total_demand = 0.0;
        // 来自贸易品生产
        for (const auto& kv : ctx.trade.records) {
            const SettlementRecord& r = kv.second;
            if (r.fallen_turn >= 0) continue;
            total_supply += r.production.food;
            total_supply += r.production.metal;
            total_supply += r.production.wood;
        }
        // 需求：总人口
        for (const auto& k : kingdoms) {
            if (!k.alive) continue;
            total_demand += k.total_population();
        }
        // 决定市场周期
        MarketCycle next_cycle = MarketCycle::BALANCED;
        if (total_supply < total_demand * 0.8) {
            next_cycle = MarketCycle::SELLERS;
        } else if (total_supply > total_demand * 1.2) {
            next_cycle = MarketCycle::BUYERS;
        }
        if (next_cycle != ctx.market_cycle) {
            ctx.market_cycle = next_cycle;
            // 记录事件
            std::ostringstream oss;
            if (ctx.market_cycle == MarketCycle::SELLERS) {
                oss << "全球经济进入卖方市场（物资紧缺），物价高企，生产国占据主导。";
            } else if (ctx.market_cycle == MarketCycle::BUYERS) {
                oss << "全球经济进入买方市场（产能过剩），物价低迷，消费国占据主导。";
            }
            if (!oss.str().empty()) {
                EventRecord event(turn, format_time(turn), EventType::ECONOMIC, -1, oss.str(), true);
                ctx.globalEventLog.push_back(event);
            }
        }
        ctx.next_market_cycle_turn = 50;
    } else {
        ctx.next_market_cycle_turn--;
    }

    // -- 原有的价格更新逻辑 --
    double demand = 0.0;
    for (const auto& k : kingdoms) {
        if (!k.alive) continue;
        demand += static_cast<double>(k.total_population());
    }
    double supply_food = 0.0;
    double supply_metal = 0.0;
    double supply_wood = 0.0;
    for (const auto& kv : ctx.trade.records) {
        if (kv.second.fallen_turn >= 0) continue;
        supply_food += kv.second.production.food;
        supply_metal += kv.second.production.metal;
        supply_wood += kv.second.production.wood;
    }
    ctx.trade.price_food = step_market_price(
        ctx.trade.price_food, TradeBalance::kFoodBasePrice,
        target_from_supply(TradeBalance::kFoodBasePrice, demand, supply_food));
    ctx.trade.price_metal = step_market_price(
        ctx.trade.price_metal, TradeBalance::kMetalBasePrice,
        target_from_supply(TradeBalance::kMetalBasePrice, demand, supply_metal));
    ctx.trade.price_wood = step_market_price(
        ctx.trade.price_wood, TradeBalance::kWoodBasePrice,
        target_from_supply(TradeBalance::kWoodBasePrice, demand, supply_wood));
}

static double route_profit(const Goods& flow, const TradeState& trade) {
    const double raw = (flow.food * trade.price_food +
                        flow.metal * trade.price_metal +
                        flow.wood * trade.price_wood) * TradeBalance::kPriceScale;
    if (raw <= 0.0) return 0.0;
    return std::min(TradeBalance::kMaxProfitPerRoute, raw);
}

static void add_trade_gold(Kingdom& k, double amount) {
    k.economy.treasury += amount;
    if (k.economy.treasury > MAX_GOLD) k.economy.treasury = MAX_GOLD;
}

static bool settlement_is_besieged(const std::vector<Kingdom>& kingdoms, int settlement_id) {
    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        for (const Settlement& settlement : kingdom.territory.settlements) {
            if (settlement.id == settlement_id) return settlement.is_besieged;
        }
    }
    return false;
}

static void settle_active_routes(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    double cycle_mod = 1.0;
    if (ctx.market_cycle == MarketCycle::SELLERS) cycle_mod = 2.0;
    else if (ctx.market_cycle == MarketCycle::BUYERS) cycle_mod = 0.5;
    std::map<int, double> payout;
    for (auto& route : ctx.trade.routes) {
        if (route.status != RouteStatus::Active) continue;
        auto it_from = ctx.trade.records.find(route.from_id);
        auto it_to = ctx.trade.records.find(route.to_id);
        if (it_from == ctx.trade.records.end() || it_to == ctx.trade.records.end()) continue;
        // 围城中的城市无法与外界通商。
        if (settlement_is_besieged(kingdoms, route.from_id) ||
            settlement_is_besieged(kingdoms, route.to_id)) {
            continue;
        }

        const SettlementRecord& from = it_from->second;
        const SettlementRecord& to = it_to->second;
        Goods flow;
        flow.food = std::abs(from.production.food - to.production.food);
        flow.metal = std::abs(from.production.metal - to.production.metal);
        flow.wood = std::abs(from.production.wood - to.production.wood);
        route.last_flow = flow;
        route.last_active_turn = turn;

        const double raw_profit = route_profit(flow, ctx.trade);
        const double faction_bonus = FactionSystem::trade_pact_multiplier(
            ctx, from.kingdom_id, to.kingdom_id, turn);
        const double sanction_multiplier =
            std::min(FactionSystem::sanction_trade_multiplier(
                         ctx, from.kingdom_id, turn),
                     FactionSystem::sanction_trade_multiplier(
                         ctx, to.kingdom_id, turn));
        double profit = raw_profit * route.profit_multiplier * cycle_mod *
                        faction_bonus * sanction_multiplier;
        payout[from.kingdom_id] += profit;
        if (to.kingdom_id != from.kingdom_id) payout[to.kingdom_id] += profit;

        // U1: large cross-kingdom trade profit builds gratitude (bond) between kings
        if (to.kingdom_id != from.kingdom_id && profit >= 1.0) {
            Kingdom* from_k = find_kingdom_by_id(kingdoms, from.kingdom_id);
            Kingdom* to_k = find_kingdom_by_id(kingdoms, to.kingdom_id);
            if (from_k != nullptr && to_k != nullptr) {
                MemoryEvent fm(turn, to.kingdom_id, "与 " + to_k->name + " 的繁荣贸易", 10.0);
                MemoryEvent tm(turn, from.kingdom_id, "与 " + from_k->name + " 的繁荣贸易", 10.0);
                fm.target_name = to_k->name;
                tm.target_name = from_k->name;
                from_k->ruler.memories.push_back(fm);
                to_k->ruler.memories.push_back(tm);
                trim_ruler_memories(*from_k);
                trim_ruler_memories(*to_k);
            }
        }
    }
    for (auto& kv : payout) {
        const double amount = std::min(kv.second, TradeBalance::kMaxProfitPerKingdomTurn);
        Kingdom* k = find_kingdom_by_id(kingdoms, kv.first);
        if (k != nullptr) add_trade_gold(*k, amount);
    }
}

static const char* snapshot_token(const std::string& name) {
    return name.empty() ? "-" : name.c_str();
}

void write_trade_snapshot(std::ostream& out, const TradeState& trade) {
    out << "TRADE v1\n";
    out << "M " << trade.price_food << " " << trade.price_metal << " " << trade.price_wood << "\n";
    std::vector<int> ids;
    ids.reserve(trade.records.size());
    for (const auto& kv : trade.records) ids.push_back(kv.first);
    std::sort(ids.begin(), ids.end());
    for (int id : ids) {
        const SettlementRecord& rec = trade.records.at(id);
        out << "S " << rec.id
            << " " << rec.kingdom_id
            << " " << snapshot_token(rec.name)
            << " " << rec.pos.x << " " << rec.pos.y
            << " " << rec.founded_turn
            << " " << rec.last_seen_turn
            << " " << rec.fallen_turn
            << " " << (rec.is_hub ? 1 : 0)
            << " " << rec.production.food
            << " " << rec.production.metal
            << " " << rec.production.wood
            << " " << rec.last_calc_turn
            << "\n";
    }
    for (const auto& route : trade.routes) {
        out << "R " << route.id
            << " " << route.from_id << " " << route.to_id
            << " " << route.from_kingdom << " " << route.to_kingdom
            << " " << route.established_turn
            << " " << route.last_active_turn
            << " " << route.interrupted_turn
            << " " << static_cast<int>(route.status)
            << " " << static_cast<int>(route.reason)
            << " " << route.last_flow.food
            << " " << route.last_flow.metal
            << " " << route.last_flow.wood
            << " " << route.profit_multiplier
            << "\n";
    }
    for (const auto& ev : trade.events) {
        out << "E " << ev.route_id
            << " " << ev.turn
            << " " << static_cast<int>(ev.type)
            << " " << static_cast<int>(ev.reason)
            << "\n";
    }
}

void write_trade_file(const GameContext& ctx, const std::string& dir) {
    std::ofstream out(dir + "/trade.bin");
    if (!out) return;
    write_trade_snapshot(out, ctx.trade);
}

static void apply_market_cycle_effects(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (ctx.market_cycle == MarketCycle::SELLERS) {
        for (auto& k : kingdoms) {
            if (!k.alive) continue;
            int pop = k.total_population();
            double food_needed = pop * 0.5;
            if (k.population.food < food_needed) {
                k.population.food = 0;
                // Z21: 卖方市场只压垮最脆弱的一座城市，不再让整个王国每回合
                // 重复记录同一条“因卖方市场导致饥荒”事件。
                if (!trigger_settlement_famine(ctx, k, turn, "卖方市场")) {
                    k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 5.0);
                }
            }
        }
    } else if (ctx.market_cycle == MarketCycle::BUYERS) {
        for (auto& k : kingdoms) {
            if (!k.alive) continue;
            if (k.economy.treasury < 100.0 && k.politics.stability > 40.0) {
                k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 5.0);
                EventRecord event(turn, format_time(turn), EventType::ECONOMIC, k.id,
                                 k.name + "因买方市场导致贸易收入锐减!", false);
                ctx.globalEventLog.push_back(event);
            }
        }
    }
}

static void maybe_match_routes(GameContext& ctx, int turn, bool production_updated) {
    if ((turn % TradeBalance::kMatchInterval != 0) && !production_updated) return;

    std::vector<int> ids;
    ids.reserve(ctx.trade.records.size());
    for (const auto& kv : ctx.trade.records) {
        if (kv.second.fallen_turn >= 0 || kv.second.ruined) continue;
        ids.push_back(kv.first);
    }
    std::sort(ids.begin(), ids.end());

    std::map<int, int> active_count;
    for (const auto& route : ctx.trade.routes) {
        if (route.status != RouteStatus::Active) continue;
        active_count[route.from_id]++;
        active_count[route.to_id]++;
    }

    for (size_t i = 0; i < ids.size(); ++i) {
        for (size_t j = i + 1; j < ids.size(); ++j) {
            if (active_count[ids[i]] >= TradeBalance::kMaxActiveRoutesPerSettlement) continue;
            if (active_count[ids[j]] >= TradeBalance::kMaxActiveRoutesPerSettlement) continue;
            if (!establish_trade_route(ctx, ids[i], ids[j], turn).success()) continue;
            active_count[ids[i]]++;
            active_count[ids[j]]++;
        }
    }
}

void update_trade(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                  const WorldData& world, int turn) {
    reconcile_settlements(ctx, kingdoms, turn);
    const bool production_updated = maybe_recalc_production(ctx, world, turn);
    reconcile_routes(ctx, turn);
    maybe_match_routes(ctx, turn, production_updated);
    update_market_prices(ctx, kingdoms, turn);
    settle_active_routes(ctx, kingdoms, turn);
    apply_market_cycle_effects(ctx, kingdoms, turn);
}
