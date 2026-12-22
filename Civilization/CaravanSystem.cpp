#include "CaravanSystem.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "Common.h"
#include "Constants.h"
#include "FactionSystem.h"
#include "MemoryUtils.h"
#include "DiplomacySystem.h"
#include "NameGenerator.h"
#include "PersonSystem.h"
#include "ScriptHooks.h"
#include "TradeState.h"
#include "contracts/ContractAdapters.h"

namespace {

constexpr double kCargoLossFactor = 0.55;
constexpr double kCargoProfitFactor = 0.35;
constexpr double kBaseRaidChance = 0.018;
constexpr double kWarZoneRaidChance = 0.09;
constexpr double kRebelRaidChance = 0.012;
constexpr double kTreatyPartnerRaidChance = 0.035;

Kingdom* find_kingdom(std::vector<Kingdom>& kingdoms, int id) {
    for (Kingdom& kingdom : kingdoms) {
        if (kingdom.id == id) return &kingdom;
    }
    return nullptr;
}

const SettlementRecord* settlement_record(const GameContext& ctx, int id) {
    auto it = ctx.trade.records.find(id);
    return it == ctx.trade.records.end() ? nullptr : &it->second;
}

TradeRoute* find_physical_route(GameContext& ctx, int city_a, int city_b) {
    for (TradeRoute& route : ctx.trade_routes) {
        if ((route.city_a == city_a && route.city_b == city_b) ||
            (route.city_a == city_b && route.city_b == city_a)) {
            return &route;
        }
    }
    return nullptr;
}

const TradeLane* find_lane(const TradeState& trade, int city_a, int city_b) {
    for (const TradeLane& lane : trade.routes) {
        if ((lane.from_id == city_a && lane.to_id == city_b) ||
            (lane.from_id == city_b && lane.to_id == city_a)) {
            return &lane;
        }
    }
    return nullptr;
}

std::string dominant_good(const TradeLane& lane,
                          const SettlementRecord& from,
                          const SettlementRecord& to) {
    const double food = std::max(lane.last_flow.food,
                                 std::abs(from.production.food - to.production.food));
    const double metal = std::max(lane.last_flow.metal,
                                  std::abs(from.production.metal - to.production.metal));
    const double wood = std::max(lane.last_flow.wood,
                                 std::abs(from.production.wood - to.production.wood));
    if (metal >= food && metal >= wood && metal > 0.0) return "metal";
    if (wood >= food && wood > 0.0) return "wood";
    if (food > 0.0) return "food";
    return "trade";
}

double lane_wealth(const TradeLane& lane,
                   const SettlementRecord& from,
                   const SettlementRecord& to) {
    const double flow = lane.last_flow.food + lane.last_flow.metal + lane.last_flow.wood;
    const double delta = std::abs(from.production.food - to.production.food) +
                         std::abs(from.production.metal - to.production.metal) +
                         std::abs(from.production.wood - to.production.wood);
    return std::min(100.0, std::max(1.0, std::max(flow, delta)));
}

int route_owner(const GameContext& ctx, const TradeRoute& route) {
    const SettlementRecord* a = settlement_record(ctx, route.city_a);
    if (a != nullptr && a->fallen_turn < 0) return a->kingdom_id;
    const SettlementRecord* b = settlement_record(ctx, route.city_b);
    if (b != nullptr && b->fallen_turn < 0) return b->kingdom_id;
    return -1;
}

std::string caravan_name(const TradeRoute& route, int caravan_id) {
    return route.name + "商队" + (caravan_id >= 0 ? "·" + std::to_string(caravan_id) : "");
}

bool path_touches_kingdom(const GameContext& ctx, const TradeRoute& route,
                          int progress, int kingdom_id) {
    const SettlementRecord* a = settlement_record(ctx, route.city_a);
    const SettlementRecord* b = settlement_record(ctx, route.city_b);
    if (a == nullptr || b == nullptr || kingdom_id < 0) return false;
    const int start = std::max(0, progress - 8);
    const int end = std::min(100, progress + 8);
    for (int p = start; p <= end; p += 4) {
        const int x = a->pos.x + (b->pos.x - a->pos.x) * p / 100;
        const int y = a->pos.y + (b->pos.y - a->pos.y) * p / 100;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = x + dx;
                const int ny = y + dy;
                if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
                if (ny >= static_cast<int>(ctx.ownerMap.size())) continue;
                if (nx >= static_cast<int>(ctx.ownerMap[ny].size())) continue;
                if (ctx.ownerMap[ny][nx] == kingdom_id) return true;
            }
        }
    }
    return false;
}

void start_war_after_raid(GameContext& ctx, Kingdom& attacker, Kingdom& victim, int turn) {
    WarQueryAdapter war(ctx);
    if (war.is_at_war(attacker.id, victim.id)) return;
    if (attacker.id < 0 || victim.id < 0 ||
        attacker.id >= static_cast<int>(ctx.warMatrix.size()) ||
        victim.id >= static_cast<int>(ctx.warMatrix.size())) {
        return;
    }
    break_treaties_for_war(ctx, attacker, victim, turn);
    ctx.warMatrix[attacker.id][victim.id] = 1;
    ctx.warMatrix[victim.id][attacker.id] = 1;
    ctx.warStateMatrix[attacker.id][victim.id].start_turn = turn;
    ctx.warStateMatrix[victim.id][attacker.id].start_turn = turn;
    ctx.warStateMatrix[attacker.id][victim.id].exhaustion = 0.0;
    ctx.warStateMatrix[victim.id][attacker.id].exhaustion = 0.0;
    ctx.warStateMatrix[attacker.id][victim.id].offered_peace = false;
    ctx.warStateMatrix[victim.id][attacker.id].offered_peace = false;
    ctx.warStateMatrix[attacker.id][victim.id].campaign_progress = 0.0;
    ctx.warStateMatrix[victim.id][attacker.id].campaign_progress = 0.0;
    attacker.war.timer = 0;
    victim.war.timer = 0;
    attacker.war.peace_timer = 0;
    victim.war.peace_timer = 0;
    attacker.war.total_wars++;
    victim.war.total_wars++;

    PersonSystem::prepare_war(ctx, attacker, victim, turn);
    const std::string text = "【商路血仇】" + attacker.name + " 的军队劫掠商队后，" +
                             attacker.name + " 向 " + victim.name + " 宣战。";
    EventRecord event(turn, format_time(turn), EventType::WAR, attacker.id, text, true);
    event.involved_kingdom_ids = {attacker.id, victim.id};
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << text << std::endl;
}

void record_raid_memory(GameContext& ctx, Kingdom& victim, int attacker_kingdom,
                        const std::string& attacker_label,
                        const EventRecord& event, int turn) {
    MemoryEvent memory(turn, attacker_kingdom, event.description, -100.0);
    memory.target_name = attacker_label;
    victim.ruler.memories.push_back(memory);
    trim_ruler_memories(victim);
    for (Commander& commander : victim.military.commanders) {
        if (commander.active) {
            commander.memories.push_back(memory);
            trim_commander_memories(commander);
        }
    }
    for (Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != victim.id) continue;
        PersonSystem::remember_event(ctx, person.id, event.id);
        if (attacker_kingdom >= 0) {
            person.kingdom_relations[attacker_kingdom] = -100.0;
        }
        person.pressure += 6.0;
        person.loyalty = std::max(0.0, person.loyalty - 8.0);
        person.satisfaction[NeedType::SECURITY] =
            std::max(0.0, person.satisfaction[NeedType::SECURITY] - 8.0);
        PersonSystem::add_trauma(ctx, person.id, "商队被盟国劫掠", 12, turn,
                                 event.description);
    }
    PersonSystem::append_life_event(ctx, victim.ruler.person_id, event.description);
}

}  // namespace

namespace CaravanSystem {

Position caravan_position(const GameContext& ctx, const TradeRoute& route, int progress) {
    const SettlementRecord* a = settlement_record(ctx, route.city_a);
    const SettlementRecord* b = settlement_record(ctx, route.city_b);
    if (a == nullptr && b == nullptr) return Position(0, 0);
    if (a == nullptr) return b->pos;
    if (b == nullptr) return a->pos;
    const int p = std::max(0, std::min(100, progress));
    return Position(a->pos.x + (b->pos.x - a->pos.x) * p / 100,
                    a->pos.y + (b->pos.y - a->pos.y) * p / 100);
}

std::string route_location_name(const GameContext& ctx, const TradeRoute& route,
                                int progress) {
    const SettlementRecord* a = settlement_record(ctx, route.city_a);
    const SettlementRecord* b = settlement_record(ctx, route.city_b);
    const SettlementRecord* near = progress < 50 ? a : b;
    if (near != nullptr) return near->name + "附近";
    if (a != nullptr) return a->name + "附近";
    if (b != nullptr) return b->name + "附近";
    return "边境";
}

int caravan_speed_for_season(Season season) {
    return season == Season::WINTER ? kCaravanWinterSpeed : kCaravanSpeed;
}

bool caravan_blizzard_lost(Season season, int turn, int caravan_id,
                           int route_id, int owner_id) {
    if (season != Season::WINTER) return false;
    const std::uint64_t seed =
        static_cast<std::uint64_t>(turn) * 131u +
        static_cast<std::uint64_t>(caravan_id + 1) * 17u +
        static_cast<std::uint64_t>(route_id + 1) * 31u +
        static_cast<std::uint64_t>(owner_id + 1) * 7u;
    std::mt19937 blizzard_rng(static_cast<std::uint32_t>(seed));
    std::uniform_real_distribution<double> blizzard(0.0, 1.0);
    return blizzard(blizzard_rng) < Balance::CARAVAN_BLIZZARD_CHANCE;
}

void sync_trade_routes(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    (void)kingdoms;
    (void)turn;

    for (const TradeLane& lane : ctx.trade.routes) {
        if (lane.status != RouteStatus::Active) continue;
        const SettlementRecord* from = settlement_record(ctx, lane.from_id);
        const SettlementRecord* to = settlement_record(ctx, lane.to_id);
        if (from == nullptr || to == nullptr ||
            from->fallen_turn >= 0 || to->fallen_turn >= 0) {
            continue;
        }
        TradeRoute* route = find_physical_route(ctx, lane.from_id, lane.to_id);
        const double wealth = lane_wealth(lane, *from, *to);
        if (wealth < kRouteWealthThreshold) continue;
        if (route == nullptr) {
            if (ctx.trade_routes.size() >= static_cast<size_t>(kMaxPhysicalRoutes)) continue;
            TradeRoute fresh;
            fresh.id = ctx.next_trade_route_id++;
            fresh.city_a = lane.from_id;
            fresh.city_b = lane.to_id;
            fresh.wealth = wealth;
            fresh.is_active = true;
            fresh.name = NameGenerator::generate_trade_route_name(
                from->name, to->name, dominant_good(lane, *from, *to));
            ctx.trade_routes.push_back(fresh);
        } else {
            route->wealth = wealth;
            route->is_active = true;
        }
    }

    // 已存在但对应贸易线中断/消失的实体商路不再发车。
    for (TradeRoute& route : ctx.trade_routes) {
        const TradeLane* lane = find_lane(ctx.trade, route.city_a, route.city_b);
        const SettlementRecord* a = settlement_record(ctx, route.city_a);
        const SettlementRecord* b = settlement_record(ctx, route.city_b);
        route.is_active = lane != nullptr && lane->status == RouteStatus::Active &&
                          a != nullptr && b != nullptr &&
                          a->fallen_turn < 0 && b->fallen_turn < 0;
    }
}

void update_caravans(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                     const WorldData& world, int turn) {
    (void)world;
    sync_trade_routes(ctx, kingdoms, turn);

    // 定期从活跃商路两端发车。
    if (turn % kCaravanDepartureInterval == 0) {
        for (const TradeRoute& route : ctx.trade_routes) {
            if (!route.is_active) continue;
            int per_route = 0;
            for (const Caravan& caravan : ctx.active_caravans) {
                if (caravan.route_id == route.id) ++per_route;
            }
            if (per_route >= kMaxCaravansPerRoute) continue;
            if (ctx.active_caravans.size() >= static_cast<size_t>(kMaxActiveCaravans)) break;
            const int owner_id = route_owner(ctx, route);
            Kingdom* owner = find_kingdom(kingdoms, owner_id);
            if (owner == nullptr || !owner->alive) continue;
            std::uniform_real_distribution<double> dist(0.5, 1.3);
            Caravan caravan;
            caravan.id = ctx.next_caravan_id++;
            caravan.route_id = route.id;
            caravan.owner_kingdom = owner_id;
            caravan.cargo_value = std::max(1.0, route.wealth * dist(ctx.global_rng));
            caravan.progress = 0;
            ctx.active_caravans.push_back(caravan);
        }
    }

    for (size_t i = 0; i < ctx.active_caravans.size();) {
        Caravan& caravan = ctx.active_caravans[i];
        TradeRoute* route = nullptr;
        for (TradeRoute& candidate : ctx.trade_routes) {
            if (candidate.id == caravan.route_id) {
                route = &candidate;
                break;
            }
        }
        Kingdom* owner = find_kingdom(kingdoms, caravan.owner_kingdom);
        if (route == nullptr || owner == nullptr || !owner->alive) {
            ctx.active_caravans.erase(ctx.active_caravans.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }

        caravan.progress += caravan_speed_for_season(ctx.current_season);

        // CR-8: 冬季暴风雪用局部确定性 RNG，不触碰 global_rng 序列。
        if (caravan.progress < 100 &&
            caravan_blizzard_lost(ctx.current_season, turn, caravan.id,
                                  caravan.route_id, owner->id)) {
                const Position pos = caravan_position(ctx, *route, caravan.progress);
                const std::string location =
                    route_location_name(ctx, *route, caravan.progress);
                std::ostringstream text;
                text << "【暴风雪失联】" << owner->name << " 的 "
                     << caravan_name(*route, caravan.id) << " 在 " << location
                     << " 遭遇暴风雪，货物全损，商队失联。";
                EventRecord event(turn, format_time(turn), EventType::ECONOMIC,
                                  owner->id, text.str(), true, pos.x, pos.y);
                event.involved_kingdom_ids = {owner->id};
                ctx.push_global_event(event);
                std::cout << "[" << turn << "] " << text.str() << std::endl;
                caravan.cargo_value = 0.0;
                ctx.active_caravans.erase(
                    ctx.active_caravans.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
        }

        if (caravan.progress >= 100) {
            const double profit = caravan.cargo_value * kCargoProfitFactor;
            owner->economy.treasury = std::min(MAX_GOLD, owner->economy.treasury + profit);
            ctx.active_caravans.erase(ctx.active_caravans.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }

        // 交战区优先；没有敌军时再检查本国叛乱区。
        WarQueryAdapter war(ctx);
        Kingdom* raider = nullptr;
        bool in_war_zone = false;
        for (Kingdom& candidate : kingdoms) {
            if (!candidate.alive || candidate.id == owner->id) continue;
            if (!war.is_at_war(owner->id, candidate.id)) continue;
            if (raider == nullptr) raider = &candidate;
            if (path_touches_kingdom(ctx, *route, caravan.progress, candidate.id)) {
                raider = &candidate;
                in_war_zone = true;
                break;
            }
        }

        std::uniform_real_distribution<double> chance(0.0, 1.0);
        bool treaty_partner = false;
        bool rival_raider = false;
        if (raider == nullptr) {
            // 低外交值的条约伙伴可能假扮盗匪劫掠商队，借此撕毁条约。
            for (Kingdom& candidate : kingdoms) {
                if (!candidate.alive || candidate.id == owner->id) continue;
                const Treaty* treaty = ctx.find_active_treaty(owner->id, candidate.id);
                if (treaty == nullptr) continue;
                if (candidate.id >= static_cast<int>(ctx.diplomacyMatrix.size()) ||
                    owner->id >= static_cast<int>(ctx.diplomacyMatrix.size())) {
                    continue;
                }
                if (ctx.diplomacyMatrix[owner->id][candidate.id] >= 60.0) continue;
                raider = &candidate;
                treaty_partner = true;
                break;
            }
        }
        if (raider == nullptr) {
            // 边境军阀可能冒充盗匪；没有条约时，这会直接成为战争导火索。
            for (Kingdom& candidate : kingdoms) {
                if (!candidate.alive || candidate.id == owner->id) continue;
                if (candidate.military.army() <= 0.0) continue;
                if (raider == nullptr ||
                    candidate.military.army() > raider->military.army()) {
                    raider = &candidate;
                    rival_raider = true;
                }
            }
        }
        if (raider != nullptr) {
            const double protection =
                FactionSystem::convoy_raid_multiplier(ctx, owner->id, turn);
            const double raid_chance =
                (treaty_partner
                     ? kTreatyPartnerRaidChance
                     : (rival_raider
                            ? kBaseRaidChance
                            : (in_war_zone ? kWarZoneRaidChance
                                           : kBaseRaidChance))) *
                protection;
            if (chance(ctx.global_rng) < raid_chance) {
                raid_caravan(ctx, kingdoms, caravan, *route, raider->id,
                             raider->name, turn);
                ctx.active_caravans.erase(ctx.active_caravans.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
        } else {
            Person* rebel = nullptr;
            for (Person& person : ctx.persons) {
                if (!person.is_alive || person.kingdom_id != owner->id) continue;
                if (!person.dangerous_rebel || person.pressure < person.inertia) continue;
                if (rebel == nullptr || person.pressure > rebel->pressure) rebel = &person;
            }
            const double rebel_protection =
                FactionSystem::convoy_raid_multiplier(ctx, owner->id, turn);
            if (rebel != nullptr &&
                chance(ctx.global_rng) < kRebelRaidChance * rebel_protection) {
                raid_caravan(ctx, kingdoms, caravan, *route, -1,
                             rebel->name + "的叛军", turn);
                ctx.active_caravans.erase(ctx.active_caravans.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
        }
        ++i;
    }
}

bool raid_caravan(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                  Caravan& caravan, TradeRoute& route, int attacker_kingdom,
                  const std::string& attacker_label, int turn) {
    Kingdom* victim = find_kingdom(kingdoms, caravan.owner_kingdom);
    if (victim == nullptr || !victim->alive) return false;
    Kingdom* attacker = attacker_kingdom >= 0
        ? find_kingdom(kingdoms, attacker_kingdom) : nullptr;

    const Position pos = caravan_position(ctx, route, caravan.progress);
    const std::string location = route_location_name(ctx, route, caravan.progress);
    const std::string victim_caravan = caravan_name(route, caravan.id);
    std::ostringstream text;
    text << "【商路被劫】" << attacker_label;
    if (attacker != nullptr) text << " 的军队";
    text << "在 " << location << " 截获了 " << victim->name << " 的 "
         << victim_caravan << "，价值连城的货物化为灰烬，两国的关系彻底破裂。";

    EventRecord event(turn, format_time(turn), EventType::ECONOMIC, victim->id,
                      text.str(), true, pos.x, pos.y);
    event.name = route.name + "大劫案";
    if (attacker != nullptr) event.involved_kingdom_ids = {victim->id, attacker->id};
    else event.involved_kingdom_ids = {victim->id};
    ctx.register_global_event(event);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << event.description << std::endl;

    victim->economy.treasury = std::max(0.0, victim->economy.treasury -
                                         caravan.cargo_value * kCargoLossFactor);
    victim->politics.stability = std::max(MIN_STABILITY, victim->politics.stability - 3.0);
    if (attacker != nullptr) {
        attacker->economy.treasury = std::min(
            MAX_GOLD, attacker->economy.treasury + caravan.cargo_value * kCargoLossFactor);
    }
    if (attacker != nullptr && victim->id >= 0 && attacker->id >= 0 &&
        victim->id < static_cast<int>(ctx.diplomacyMatrix.size()) &&
        attacker->id < static_cast<int>(ctx.diplomacyMatrix.size())) {
        ctx.diplomacyMatrix[victim->id][attacker->id] = 0.0;
        ctx.diplomacyMatrix[attacker->id][victim->id] = 0.0;
    }
    record_raid_memory(ctx, *victim, attacker_kingdom, attacker_label, event, turn);

    if (attacker != nullptr) {
        const Treaty* active = ctx.find_active_treaty(victim->id, attacker->id);
        if (active != nullptr) {
            Treaty* treaty = ctx.find_treaty(active->id);
            WarQueryAdapter war(ctx);
            if (treaty != nullptr) {
                break_treaty(ctx, *treaty, *attacker, *victim, turn,
                             !war.is_at_war(victim->id, attacker->id));
            }
        } else {
            start_war_after_raid(ctx, *attacker, *victim, turn);
        }
    }

    caravan.cargo_value = 0.0;
    caravan.progress = 100;

    Person* hook_person = ctx.find_person(victim->ruler.person_id);
    ScriptHooks::trigger_hook("hook_caravan_raid", ctx, hook_person, victim);
    return true;
}

void write_caravan_file(const GameContext& ctx, const std::string& dir) {
    std::ofstream out(dir + "/trade_routes.txt");
    if (!out) return;
    out << "========================================\n";
    out << "[Trade Routes]\n";
    out << "========================================\n";
    int active = 0;
    for (const TradeRoute& route : ctx.trade_routes) {
        if (route.is_active) ++active;
        out << (route.is_active ? "[ACTIVE] " : "[INACTIVE] ")
            << route.name << " | " << route.city_a << "-" << route.city_b
            << " | wealth=" << route.wealth << "\n";
    }
    out << "routes=" << ctx.trade_routes.size() << " active=" << active << "\n";
    out << "\n[Caravans]\n";
    for (const Caravan& caravan : ctx.active_caravans) {
        const TradeRoute* route = nullptr;
        for (const TradeRoute& candidate : ctx.trade_routes) {
            if (candidate.id == caravan.route_id) {
                route = &candidate;
                break;
            }
        }
        const Position pos = route != nullptr
            ? caravan_position(ctx, *route, caravan.progress) : Position(0, 0);
        out << "caravan=" << caravan.id << " route=" << caravan.route_id
            << " owner=" << caravan.owner_kingdom
            << " cargo=" << caravan.cargo_value
            << " progress=" << caravan.progress
            << " pos=" << pos.x << "," << pos.y << "\n";
    }
    out << "caravans=" << ctx.active_caravans.size() << "\n";
}

}  // namespace CaravanSystem
