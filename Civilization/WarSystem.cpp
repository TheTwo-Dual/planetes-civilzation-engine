#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <array>
#include <random>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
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
#include "contracts/BalanceTable.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "MemoryUtils.h"
#include "AIDecision.h"
#include "WarSystem.h"
#include "CultureWeight.h"
#include "GlobalState.h"
#include "TechSystem.h"
#include "EventSystem.h"
#include "Common.h"
#include "SystemCalc.h"
#include "PoliticsSystem.h"
#include "ReligionSystem.h"
#include "PersonSystem.h"
#include "PersonDecisionSystem.h"
#include "ScriptHooks.h"
#include "NarrativeSystem.h"
#include "NameGenerator.h"
#include "ArtifactSystem.h"
#include "RoadSystem.h"
#include "contracts/ContractAdapters.h"
#include "war/AttackCalc.h"
#include "war/DefenseCalc.h"
#include "war/CombatResolver.h"
#include "war/CasualtyCalc.h"
#include "war/ExhaustionUpdater.h"
#include "TradeSystem.h"
#include "PopulationSystem.h"

std::vector<int> get_enemy_border_tiles(GameContext& ctx, const Kingdom& attacker, const Kingdom& defender) {
    std::vector<int> enemy_tiles;
    WorldQueryAdapter world(ctx);
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    for (int idx : defender.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        for (int d = 0; d < 4; ++d) {
            int nx = x + dx[d];
            int ny = y + dy[d];
            if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
            if (world.owner_at(nx, ny) == attacker.id) {
                enemy_tiles.push_back(idx);
                break;
            }
        }
    }
    return enemy_tiles;
}
static Settlement* find_city(Kingdom& kingdom, int settlement_id) {
    if (settlement_id < 0) return nullptr;
    for (Settlement& settlement : kingdom.territory.settlements) {
        if (settlement.id == settlement_id) return &settlement;
    }
    return nullptr;
}

static const Settlement* find_city(const Kingdom& kingdom, int settlement_id) {
    if (settlement_id < 0) return nullptr;
    for (const Settlement& settlement : kingdom.territory.settlements) {
        if (settlement.id == settlement_id) return &settlement;
    }
    return nullptr;
}

static bool kingdom_has_city_garrisons(const Kingdom& kingdom) {
    for (const Settlement& settlement : kingdom.territory.settlements) {
        if (settlement.garrison > 1e-9) return true;
    }
    return false;
}

static double city_wall_bonus(const Settlement& settlement) {
    double bonus = 0.0;
    for (BuildingType bt : settlement.buildings) {
        if (bt == BuildingType::WALL) bonus += 0.15;
        else if (bt == BuildingType::FORTRESS) bonus += 0.35;
        else if (bt == BuildingType::MOAT) bonus += 0.10;
        else if (bt == BuildingType::WATCHTOWER) bonus += 0.05;
    }
    return std::min(0.8, bonus);
}

static Settlement* choose_army_source(Kingdom& kingdom, const Settlement* target) {
    Settlement* best = nullptr;
    double best_score = -1e18;
    for (Settlement& settlement : kingdom.territory.settlements) {
        if (settlement.is_besieged) continue;
        if (settlement.garrison <= 5.0) continue;
        double score = settlement.garrison;
        if (target != nullptr) {
            const double dist = std::abs(settlement.pos.x - target->pos.x) +
                                std::abs(settlement.pos.y - target->pos.y);
            score -= dist * 2.0;
        }
        if (score > best_score) {
            best_score = score;
            best = &settlement;
        }
    }
    return best;
}

static double mobilize_army(Kingdom& kingdom, Person& leader, const Settlement* target) {
    if (leader.led_troops > 1e-9) return leader.led_troops;
    Settlement* source = choose_army_source(kingdom, target);
    if (source == nullptr) return 0.0;
    const double available = source->garrison - 5.0;
    if (available <= 0.0) return 0.0;
    const double take = std::min(available, std::max(10.0, source->garrison * 0.6));
    source->garrison -= take;
    leader.led_troops = take;
    leader.army_source_settlement_id = source->id;
    return take;
}

static void return_led_troops(Kingdom& kingdom, Person& leader) {
    if (leader.led_troops <= 1e-9) return;
    Settlement* source = find_city(kingdom, leader.army_source_settlement_id);
    if (source == nullptr) {
        for (Settlement& settlement : kingdom.territory.settlements) {
            if (settlement.is_capital) {
                source = &settlement;
                break;
            }
        }
    }
    if (source == nullptr && !kingdom.territory.settlements.empty()) {
        source = &kingdom.territory.settlements.front();
    }
    if (source != nullptr) source->garrison += leader.led_troops;
    leader.led_troops = 0.0;
    leader.army_source_settlement_id = -1;
}

static Person* city_representative(GameContext& ctx, const Kingdom& kingdom,
                                   const Settlement& settlement) {
    Person* fallback = nullptr;
    for (Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != kingdom.id ||
            person.settlement_id != settlement.id) continue;
        if (!person.is_commoner) return &person;
        if (fallback == nullptr) fallback = &person;
    }
    return fallback;
}

static void add_city_issue(Settlement& settlement, const std::string& issue) {
    PersonSystem::push_local_issue(settlement, issue);
}

static void begin_siege(Kingdom& attacker, Settlement& target, int turn) {
    if (target.is_besieged && target.besieged_by_kingdom_id == attacker.id) return;
    target.is_besieged = true;
    target.besieged_by_kingdom_id = attacker.id;
    target.siege_start_turn = turn;
    target.siege_turns = 0;
    target.siege_initial_population = target.population;
    target.siege_remaining_food = std::max(
        20.0, static_cast<double>(target.population) * 2.5 + target.garrison * 2.0);
    target.siege_last_tick_turn = -1;
    add_city_issue(target, "围城：" + attacker.name + " 的军队切断了商路与粮道");
}

static void lift_siege(Settlement& settlement) {
    settlement.is_besieged = false;
    settlement.besieged_by_kingdom_id = -1;
    settlement.siege_start_turn = -1;
    settlement.siege_parent_event_id = -1;
    settlement.siege_turns = 0;
    settlement.siege_initial_population = 0;
    settlement.siege_remaining_food = 0.0;
    settlement.siege_last_tick_turn = -1;
}

// CR-5: 士气与溃逃判定。所有函数都不消耗 RNG，保持既有抽取顺序。
bool should_rout(double army_before, double losses, double morale) {
    if (army_before <= 1e-9) return false;
    return losses / army_before >= Balance::ROUT_CASUALTY_RATIO ||
           morale < Balance::ROUT_MORALE_THRESHOLD;
}

bool should_last_stand(double defender_morale, double attacker_army,
                       double defender_army) {
    if (defender_army <= 1e-9) return false;
    return defender_morale >= Balance::LAST_STAND_MORALE &&
           defender_army <= attacker_army * Balance::LAST_STAND_MAX_RATIO;
}

double season_march_speed(Season season) {
    return season == Season::WINTER ? Balance::WINTER_MARCH_SPEED_MULT : 1.0;
}

double war_progress_step(Season season, double base_step) {
    return std::max(0.0, base_step * season_march_speed(season));
}

void update_army_morale(GameContext& ctx, Kingdom& kingdom, int turn) {
    (void)turn;
    if (ctx.current_season == Season::WINTER &&
        SystemCalc::kingdom_at_war(ctx, kingdom)) {
        kingdom.military.morale = std::max(
            0.0, kingdom.military.morale - Balance::WINTER_MORALE_DRAIN);
    }
    bool besieged = false;
    for (const Settlement& city : kingdom.territory.settlements) {
        if (city.is_besieged) {
            besieged = true;
            break;
        }
    }
    const bool bankrupt = kingdom.economy.treasury < 0.0 ||
                          kingdom.military.unpaid_turns > 0;
    if (besieged || bankrupt) {
        kingdom.military.morale = std::max(
            0.0, kingdom.military.morale - Balance::MORALE_SIEGE_LOSS);
        return;
    }

    const Person* commander = nullptr;
    if (kingdom.active_cmd_index >= 0 &&
        kingdom.active_cmd_index <
            static_cast<int>(kingdom.military.commanders.size())) {
        const Commander& cmd =
            kingdom.military.commanders[kingdom.active_cmd_index];
        if (cmd.active) commander = ctx.find_person(cmd.person_id);
    }
    if (commander == nullptr) {
        for (const Commander& cmd : kingdom.military.commanders) {
            if (!cmd.active) continue;
            commander = ctx.find_person(cmd.person_id);
            if (commander != nullptr && commander->is_alive) break;
            commander = nullptr;
        }
    }
    double recovery = 0.2;
    if (commander != nullptr && commander->is_alive) {
        recovery = Balance::MORALE_RECOVERY_BASE +
                   commander->martial * Balance::MORALE_RECOVERY_MARTIAL +
                   std::max(0.0, 100.0 - commander->pressure) *
                       Balance::MORALE_RECOVERY_CALM;
    }
    kingdom.military.morale = std::min(
        100.0, kingdom.military.morale + recovery);
}

void ensure_capital_after_loss(GameContext& ctx, Kingdom& loser,
                               std::vector<Kingdom>* kingdoms, int turn) {
    if (loser.territory.settlements.empty()) {
        if (kingdoms != nullptr) {
            WorldData world(WORLD_WIDTH, WORLD_HEIGHT);
            check_extinction(ctx, loser, *kingdoms, world, turn);
        } else {
            loser.death_reason = "领土丧失殆尽";
        }
        return;
    }
    Settlement* best = nullptr;
    for (Settlement& settlement : loser.territory.settlements) {
        if (settlement.is_capital) return;
        if (settlement.ruined) continue;
        if (best == nullptr || settlement.population > best->population) {
            best = &settlement;
        }
    }
    if (best == nullptr) {
        // All remaining settlements are ruins; keep a seat so the kingdom is
        // not left without a capital until check_extinction evaluates it.
        best = &loser.territory.settlements.front();
    }
    best->is_capital = true;
}

static void capture_city_by_rout(GameContext& ctx, Kingdom& owner,
                                 Kingdom& winner, Settlement& city, int turn,
                                 std::vector<Kingdom>* kingdoms) {
    const int city_id = city.id;
    const Position pos = city.pos;
    const int parent_event_id = city.siege_parent_event_id;
    auto it = std::find_if(owner.territory.settlements.begin(),
                           owner.territory.settlements.end(),
                           [city_id](const Settlement& s) {
                               return s.id == city_id;
                           });
    if (it == owner.territory.settlements.end()) return;

    Settlement moved = *it;
    lift_siege(moved);
    moved.is_capital = false;
    moved.garrison = std::max(0.0, moved.garrison * 0.25);
    owner.territory.settlements.erase(it);
    winner.territory.settlements.push_back(moved);

    const int tile = linear_index(pos.x, pos.y, WORLD_WIDTH);
    if (owner.territory.tiles.erase(tile) > 0) {
        winner.territory.tiles.insert(tile);
        ctx.ownerMap[pos.y][pos.x] = winner.id;
        ctx.controlMap[pos.y][pos.x] = 0.5;
        ctx.cultureMap[pos.y][pos.x] = winner.culture.values;
    }
    ensure_capital_after_loss(ctx, owner, kingdoms, turn);
    owner.update_cached_effects(ctx);
    winner.update_cached_effects(ctx);
    CultureWeightSystem::recompute_official(owner);
    CultureWeightSystem::recompute_official(winner);
    sync_military_from_garrisons(ctx, owner);
    sync_military_from_garrisons(ctx, winner);
    PersonSystem::add_trauma_to_city(ctx, city_id, "城破", 20, turn,
                                     moved.name + " 的守军在溃逃中失城");

    EventRecord event(turn, format_time(turn), EventType::WAR, winner.id,
                      "【溃逃失城】" + moved.name + " 的守军士气崩溃，" +
                          winner.name + " 接管了城市。",
                      true, pos.x, pos.y);
    event.involved_kingdom_ids = {owner.id, winner.id};
    event.parent_event_id = parent_event_id;
    ctx.push_global_event(event);
    std::cout << "[" << turn << "] " << event.description << std::endl;
}

static bool capture_commander_by_rout(GameContext& ctx, Kingdom& routed,
                                      Kingdom& victor, int person_id,
                                      int turn) {
    if (person_id < 0 || person_id == routed.ruler.person_id) return false;
    Person* person = ctx.find_person(person_id);
    if (person == nullptr || !person->is_alive) return false;
    for (Commander& commander : routed.military.commanders) {
        if (commander.person_id != person_id) continue;
        commander.active = false;
        commander.death_turn = turn;
    }
    person->led_troops = 0.0;
    person->army_source_settlement_id = -1;
    person->kingdom_id = -1;
    person->settlement_id = -1;
    PersonSystem::append_life_event(
        ctx, person->id,
        "第 " + std::to_string(turn) + " 年，兵败被 " + victor.name + " 俘虏。");
    if (routed.id >= 0 && victor.id >= 0 &&
        static_cast<size_t>(routed.id) < ctx.warStateMatrix.size() &&
        static_cast<size_t>(victor.id) < ctx.warStateMatrix[routed.id].size()) {
        ctx.warStateMatrix[routed.id][victor.id].commander_person_id = -1;
    }
    PersonSystem::refresh_notable_people(ctx, routed);
    return true;
}

static bool city_touches_kingdom(const GameContext& ctx, const Settlement& city, int kingdom_id) {
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    for (int d = 0; d < 4; ++d) {
        const int nx = city.pos.x + dx[d];
        const int ny = city.pos.y + dy[d];
        if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
        if (ctx.ownerMap[ny][nx] == kingdom_id) return true;
    }
    return false;
}

static void apply_city_pop_loss(Kingdom& kingdom, int settlement_id, int loss) {
    if (loss <= 0) return;
    Settlement* city = find_city(kingdom, settlement_id);
    if (city != nullptr) {
        city->population = std::max(
            kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP), city->population - loss);
        return;
    }
    if (kingdom.territory.settlements.empty()) return;
    const double ratio = std::min(
        0.2, static_cast<double>(loss) / std::max(1, kingdom.total_population()));
    for (Settlement& settlement : kingdom.territory.settlements) {
        settlement.population = std::max(
            kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP),
            settlement.population - static_cast<int>(settlement.population * ratio));
    }
}

static void apply_city_garrison_loss(Kingdom& kingdom, int settlement_id, double loss) {
    if (loss <= 0.0) return;
    Settlement* city = find_city(kingdom, settlement_id);
    if (city != nullptr) {
        city->garrison = std::max(0.0, city->garrison - loss);
    } else if (kingdom.territory.settlements.empty()) {
        kingdom.military.infantry = std::max(0.0, kingdom.military.infantry - loss);
    }
}

static bool capital_has_wonder(const Kingdom& k) {
    for (const auto& s : k.territory.settlements) {
        if (!s.is_capital) continue;
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt && bd.is_wonder) return true;
            }
        }
    }
    return false;
}

static bool kingdom_has_wonder(const Kingdom& k) {
    for (const auto& s : k.territory.settlements) {
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt && bd.is_wonder) return true;
            }
        }
        for (BuildingType bt : s.construction_queue) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt && bd.is_wonder) return true;
            }
        }
    }
    return false;
}



static bool maybe_kill_enemy_commander(GameContext& ctx, Kingdom& winner, Kingdom& loser,
                                        int winner_person_id, int loser_person_id,
                                        int turn) {
    if (winner_person_id < 0 || loser_person_id < 0 ||
        winner_person_id == loser_person_id) return false;
    Person* victim = ctx.find_person(loser_person_id);
    if (victim == nullptr || !victim->is_alive ||
        loser_person_id == loser.ruler.person_id) return false;

    // 名将并非每战必死；只有胜方有斩杀机会时才消耗一次随机数。
    std::uniform_real_distribution<double> death_roll(0.0, 1.0);
    if (death_roll(ctx.global_rng) >= Balance::COMMANDER_DEATH_PROB) return false;

    for (Commander& commander : loser.military.commanders) {
        if (commander.person_id != loser_person_id) continue;
        commander.active = false;
        commander.death_turn = turn;
    }
    ArtifactSystem::on_commander_killed(ctx, winner, loser, winner_person_id,
                                        loser_person_id, turn);
    PersonSystem::mark_person_dead(ctx, loser_person_id, turn, "战死沙场。");
    if (loser.id >= 0 && winner.id >= 0 &&
        static_cast<size_t>(loser.id) < ctx.warStateMatrix.size() &&
        static_cast<size_t>(winner.id) < ctx.warStateMatrix[loser.id].size()) {
        ctx.warStateMatrix[loser.id][winner.id].commander_person_id = -1;
    }
    PersonSystem::refresh_notable_people(ctx, loser);
    return true;
}

static std::uint64_t narrative_seed(int turn, int person_id, int event_type, int salt = 0) {
    return static_cast<std::uint64_t>(turn) * 31u +
           static_cast<std::uint64_t>(person_id + 1) * 17u +
           static_cast<std::uint64_t>(event_type) * 7u +
           static_cast<std::uint64_t>(salt);
}

void record_war_declaration(GameContext& ctx, int aggressor_id,
                            const std::string& aggressor_name,
                            const std::string& target_name,
                            const std::string& text, int turn) {
    if (!optional_feature_enabled("CIV_AGGREGATE_WAR_DECLARATIONS")) {
        std::cout << "[" << turn << "] " << text << std::endl;
        return;
    }
    auto it = std::find_if(
        ctx.pending_war_declarations.begin(), ctx.pending_war_declarations.end(),
        [&](const PendingWarDeclaration& pending) {
            return pending.turn == turn && pending.aggressor_id == aggressor_id;
        });
    if (it == ctx.pending_war_declarations.end()) {
        PendingWarDeclaration pending;
        pending.turn = turn;
        pending.aggressor_id = aggressor_id;
        pending.aggressor_name = aggressor_name;
        pending.first_text = text;
        pending.target_names.push_back(target_name);
        ctx.pending_war_declarations.push_back(pending);
    } else if (std::find(it->target_names.begin(), it->target_names.end(), target_name) ==
               it->target_names.end()) {
        it->target_names.push_back(target_name);
    }
}

static std::string battlefield_name(const Kingdom& attacker, const Kingdom& defender,
                                   int x, int y) {
    const Kingdom* sides[2] = {&attacker, &defender};
    for (const Kingdom* side : sides) {
        for (const Settlement& settlement : side->territory.settlements) {
            if (settlement.pos.x == x && settlement.pos.y == y) return settlement.name;
        }
    }
    std::ostringstream oss;
    oss << "(" << x << ", " << y << ") 边境";
    return oss.str();
}

static void report_rout(GameContext& ctx, Kingdom& routed, Kingdom& victor,
                        int commander_id, int source_city_id,
                        double routed_army, int turn, int x, int y,
                        bool commander_captured) {
    const std::string place = battlefield_name(routed, victor, x, y);
    std::string commander_name;
    const Person* commander = ctx.find_person(commander_id);
    if (commander != nullptr && !commander->name.empty()) {
        commander_name = commander->name;
    }
    if (commander_name.empty()) {
        for (const Commander& c : routed.military.commanders) {
            if (c.person_id == commander_id && !c.name.empty()) {
                commander_name = c.name;
                break;
            }
        }
    }
    if (commander_name.empty()) commander_name = "无名将领";

    const int deserters = std::max(
        1, static_cast<int>(routed_army * Balance::ROUT_DESERTER_RATIO));
    apply_city_pop_loss(routed, source_city_id, deserters);
    routed.military.morale = std::max(0.0, routed.military.morale - 5.0);

    std::string text = "【溃逃】" + commander_name + " 的军队在 " + place +
                       " 遭遇惨败，士气崩溃，士兵四散奔逃。";
    if (commander_captured) text += " " + commander_name + " 本人被俘。";
    EventRecord event(turn, format_time(turn), EventType::WAR, routed.id,
                      text, true, x, y);
    event.involved_kingdom_ids = {routed.id, victor.id};
    ctx.push_global_event(event);
    std::cout << "[" << turn << "] " << text << std::endl;
    if (commander != nullptr) {
        PersonSystem::append_life_event(ctx, commander->id, text);
        PersonSystem::add_trauma(ctx, commander->id, "溃败", 18, turn,
                                 "军队在 " + place + " 士气崩溃");
    }
}

static void apply_bloody_battle_feedback(GameContext& ctx, Kingdom& attacker,
                                         Kingdom& defender, int atk_id,
                                         int def_id, int total_deaths,
                                         int turn, int x, int y) {
    if (total_deaths < Balance::BLOODY_BATTLE_DEATHS) return;
    auto boost = [&](int person_id) {
        Person* person = ctx.find_person(person_id);
        if (person == nullptr || !person->is_alive) return;
        person->prestige = std::min(
            100.0, person->prestige + Balance::BLOODY_BATTLE_PRESTIGE);
        person->satisfaction[NeedType::POWER] = std::min(
            100.0, person->satisfaction[NeedType::POWER] + 10.0);
        PersonSystem::add_trauma(ctx, person->id, "尸山血海",
                                 Balance::BLOODY_BATTLE_TRAUMA_MOOD, turn,
                                 "亲历死伤超过千人的惨烈战役");
        PersonSystem::append_life_event(
            ctx, person->id,
            "第 " + std::to_string(turn) + " 年，百战余生，威望大涨。");
    };
    boost(atk_id);
    boost(def_id);

    const std::string place = battlefield_name(attacker, defender, x, y);
    EventRecord event(turn, format_time(turn), EventType::WAR, attacker.id,
                      "【百战余生】" + place + " 一战死伤超过千人，幸存将领威望暴涨。",
                      true, x, y);
    event.involved_kingdom_ids = {attacker.id, defender.id};
    ctx.push_global_event(event);
    std::cout << "[" << turn << "] " << event.description << std::endl;
}

static void report_battle_deaths(GameContext& ctx, const Kingdom& attacker,
                                 const Kingdom& defender,
                                 const war::CasualtyResult& casualties,
                                 bool attacker_won, bool commander_killed,
                                 int victim_person_id, int turn, int x, int y) {
    const int attacker_deaths = static_cast<int>(std::llround(
        casualties.attacker_loss + casualties.attacker_percent_loss));
    const int defender_deaths = static_cast<int>(std::llround(
        casualties.defender_loss + casualties.defender_percent_loss));
    if (attacker_deaths <= 0 && defender_deaths <= 0) return;

    const std::string place = battlefield_name(attacker, defender, x, y);
    const int primary_id = attacker_won ? attacker.id : defender.id;
    const std::uint64_t seed = narrative_seed(
        turn, primary_id, static_cast<int>(EventType::WAR));
    std::string commander_clause;
    if (commander_killed) {
        const Person* victim = ctx.find_person(victim_person_id);
        std::string victim_name;
        if (victim != nullptr) victim_name = victim->name;
        if (victim_name.empty()) {
            const Kingdom& victim_side = attacker_won ? defender : attacker;
            for (const Commander& commander : victim_side.military.commanders) {
                if (commander.person_id == victim_person_id && !commander.name.empty()) {
                    victim_name = commander.name;
                    break;
                }
            }
        }
        if (victim_name.empty()) victim_name = "无名将领";
        commander_clause = NarrativeTranslator::get_narrative_random(
            "war.commander_killed", seed + 1, {{"victim", victim_name}});
    }
    const int total_deaths = attacker_deaths + defender_deaths;
    std::string commander_name = attacker.ruler.name;
    const Person* commander_person = ctx.find_person(attacker.ruler.person_id);
    if (commander_person != nullptr && !commander_person->name.empty()) {
        commander_name = commander_person->name;
    } else if (!attacker.military.commanders.empty()) {
        commander_name = attacker.military.commanders.front().name;
    }
    std::string report = "【战报】" + NarrativeTranslator::get_narrative_random(
        "tpl.war_battle", seed,
        {{"turn", std::to_string(turn)},
         {"attacker", attacker.name},
         {"defender", defender.name},
         {"settlement", place},
         {"kingdom", defender.name},
         {"person", commander_name},
         {"dead", std::to_string(total_deaths)}});
    if (!commander_clause.empty()) report += commander_clause;
    const Person* defender_ruler = ctx.find_person(defender.ruler.person_id);
    if (defender_ruler != nullptr) {
        const std::string memory_clause =
            PersonSystem::memory_narrative(ctx, *defender_ruler, "war");
        if (!memory_clause.empty()) report += " " + memory_clause;
    }

    EventRecord event(turn, format_time(turn), EventType::WAR,
                      primary_id, report, true);
    event.involved_kingdom_ids = {attacker.id, defender.id};
    event.x = x;
    event.y = y;
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << report << std::endl;

    if (total_deaths >= Balance::EPIC_WAR_DEATH_THRESHOLD) {
        std::string epic_place = place;
        if (epic_place.find("边境") != std::string::npos) epic_place = "边境";
        const std::string epic_name = NameGenerator::generate_epic_event_name(
            commander_name, epic_place, "war");
        const std::string epic_text = NarrativeTranslator::get_narrative_random(
            "epic.war", seed + 3,
            {{"name", epic_name},
             {"attacker", attacker.name},
             {"defender", defender.name},
             {"settlement", epic_place},
             {"person", commander_name},
             {"dead", std::to_string(total_deaths)},
             {"turn", std::to_string(turn)}});
        EventRecord epic(turn, format_time(turn), EventType::WAR,
                         primary_id, epic_text, true);
        epic.name = epic_name;
        epic.involved_kingdom_ids = {attacker.id, defender.id};
        epic.x = x;
        epic.y = y;
        ctx.register_global_event(epic);
        ctx.globalEventLog.push_back(epic);
        std::cout << "[" << turn << "] " << epic.description << std::endl;

        PersonSystem::remember_event(ctx, attacker.ruler.person_id, epic.id);
        PersonSystem::remember_event(ctx, defender.ruler.person_id, epic.id);
        for (const Commander& commander : attacker.military.commanders) {
            if (commander.active) PersonSystem::remember_event(ctx, commander.person_id, epic.id);
        }
        for (const Commander& commander : defender.military.commanders) {
            if (commander.active) PersonSystem::remember_event(ctx, commander.person_id, epic.id);
        }
        PersonSystem::append_life_event(ctx, attacker.ruler.person_id, epic.description);
        PersonSystem::append_life_event(ctx, defender.ruler.person_id, epic.description);
    }

    if (optional_feature_enabled("CIV_EPIC_WAR_RECORDS") &&
        total_deaths > ctx.deadliest_battle_deaths) {
        std::string record_place = place;
        if (record_place.find("边境") != std::string::npos) record_place = "边境";
        ctx.deadliest_battle_deaths = total_deaths;
        ctx.deadliest_battle_name = "绞肉机·" + record_place;
        std::string record_text = NarrativeTranslator::get_narrative_random(
            "epic.deadliest", seed + 7,
            {{"name", ctx.deadliest_battle_name},
             {"attacker", attacker.name},
             {"defender", defender.name},
             {"settlement", record_place},
             {"person", commander_name},
             {"dead", std::to_string(total_deaths)},
             {"turn", std::to_string(turn)}});
        if (record_text == "An event happened.") {
            record_text = "【绞肉机】" + record_place + " 一战死亡 " +
                          std::to_string(total_deaths) + " 人，超过此前所有战役；后世称之为“" +
                          ctx.deadliest_battle_name + "”。";
        }
        EventRecord record(turn, format_time(turn), EventType::WAR,
                           primary_id, record_text, true, x, y);
        record.name = ctx.deadliest_battle_name;
        record.involved_kingdom_ids = {attacker.id, defender.id};
        ctx.register_global_event(record);
        ctx.globalEventLog.push_back(record);
        std::cout << "[" << turn << "] " << record.description << std::endl;
    }
}

namespace {

static bool is_loser_commander(const Kingdom& loser, int person_id) {
    for (const Commander& c : loser.military.commanders) {
        if (c.person_id == person_id) return true;
    }
    return false;
}

static void transfer_settlement_to_winner(GameContext& ctx, Kingdom& loser,
                                          Kingdom& winner, Settlement& city,
                                          std::vector<Kingdom>* kingdoms, int turn) {
    const int city_id = city.id;
    const Position city_pos = city.pos;
    const bool was_capital = city.is_capital;
    auto it = std::find_if(loser.territory.settlements.begin(),
                           loser.territory.settlements.end(),
                           [city_id, city_pos](const Settlement& s) {
                               return s.id == city_id && s.pos.x == city_pos.x &&
                                      s.pos.y == city_pos.y;
                           });
    if (it == loser.territory.settlements.end()) return;

    Settlement moved = *it;
    loser.territory.settlements.erase(it);
    moved.is_capital = winner.get_capital_position().x == -1;
    moved.occupied_until_turn = turn + Balance::OCCUPATION_TURNS;
    moved.former_owner_kingdom_id = loser.id;
    moved.occupation_resistance = 50.0;
    PersonSystem::push_local_issue(
        moved, "被占领：" + loser.name + " 的故土被 " + winner.name + " 接管");

    for (Person& p : ctx.persons) {
        if (!p.is_alive || p.settlement_id != city_id) continue;
        if (p.id == loser.ruler.person_id || is_loser_commander(loser, p.id)) {
            p.kingdom_id = loser.id;
            continue;
        }
        p.kingdom_id = winner.id;
        p.kingdom_relations[loser.id] =
            std::max(30.0, p.kingdom_relations[loser.id]);
        p.pressure = std::min(100.0, p.pressure + Balance::OCCUPATION_PRESSURE_BOOST);
    }
    PersonSystem::add_trauma_to_city(
        ctx, city_id, "失去祖国", Balance::OCCUPATION_TRAUMA_MOOD_LOSS, turn,
        loser.name + " 将 " + moved.name + " 割让给 " + winner.name);
    winner.territory.settlements.push_back(moved);

    if (was_capital) ensure_capital_after_loss(ctx, loser, kingdoms, turn);
    loser.update_cached_effects(ctx);
    winner.update_cached_effects(ctx);
    CultureWeightSystem::recompute_official(loser);
    // 胜者官方文化不因一次割让立刻被新城市改写；占领反抗需要对照原官方文化。
}

static double occupation_culture_similarity(const Settlement& city, const Kingdom& owner) {
    double total = 0.0;
    for (double v : city.local_culture) total += std::abs(v);
    if (total < 1e-9) return 1.0;
    return std::max(0.0, std::min(1.0,
        cosine_similarity(city.local_culture, owner.culture.values)));
}

}  // namespace

void apply_surrender(GameContext& ctx, Kingdom& loser, Kingdom& winner, int turn,
                     std::vector<Kingdom>* kingdoms) {
    // 战争状态即将被清空，先保留战败方统帅供微观结算。
    const int defeated_commander_id =
        ctx.warStateMatrix[loser.id][winner.id].commander_person_id;
    const int winning_commander_id =
        ctx.warStateMatrix[winner.id][loser.id].commander_person_id;
    Person* defeated_leader = ctx.find_person(defeated_commander_id);
    if (defeated_leader != nullptr && defeated_leader->is_alive) {
        return_led_troops(loser, *defeated_leader);
    }
    Person* winning_leader = ctx.find_person(winning_commander_id);
    if (winning_leader != nullptr && winning_leader->is_alive) {
        return_led_troops(winner, *winning_leader);
    }
    // 立即结束战争并完成割地/赔款，避免双方在回合剩余阶段继续按“交战”处理。
    ctx.warMatrix[loser.id][winner.id] = 0;
    ctx.warMatrix[winner.id][loser.id] = 0;
    ctx.warStateMatrix[loser.id][winner.id] = WarState();
    ctx.warStateMatrix[winner.id][loser.id] = WarState();

    // 战败方割让 10% 领土，由胜方随机挑选；这里的 shuffle 必须在判定当场消耗，
    // 不能推迟到回合末，否则后续所有 RNG 序列都会偏移。
    int tiles_to_lose = static_cast<int>(loser.territory.tiles.size() * 0.1);
    if (tiles_to_lose > 0) {
        std::vector<int> tiles(loser.territory.tiles.begin(), loser.territory.tiles.end());
        std::shuffle(tiles.begin(), tiles.end(), ctx.global_rng);
        for (int i = 0; i < tiles_to_lose && i < (int)tiles.size(); ++i) {
            int idx = tiles[i];
            int x = idx % WORLD_WIDTH, y = idx / WORLD_WIDTH;
            ctx.ownerMap[y][x] = winner.id;
            ctx.controlMap[y][x] = 0.5;
            ctx.cultureMap[y][x] = winner.culture.values;
            loser.territory.tiles.erase(idx);
            winner.territory.tiles.insert(idx);
            for (Settlement& city : loser.territory.settlements) {
                if (city.pos.x == x && city.pos.y == y) {
                    transfer_settlement_to_winner(ctx, loser, winner, city, kingdoms, turn);
                    break;
                }
            }
        }
    }
    if (loser.alive) {
        ensure_capital_after_loss(ctx, loser, kingdoms, turn);
    }
    double transfer_gold = std::min(100.0, loser.economy.treasury);
    loser.economy.treasury -= transfer_gold;
    winner.economy.treasury += transfer_gold;
    loser.politics.stability = std::min(MAX_STABILITY, loser.politics.stability + 15.0);
    CultureWeightSystem::recompute_official(loser);
    // 胜者官方文化在占领期结束后再吸收新城市，避免割让瞬间抹平反抗。
    sync_military_from_garrisons(ctx, loser);
    sync_military_from_garrisons(ctx, winner);

    Person* defeated = ctx.find_person(defeated_commander_id);
    if (defeated != nullptr && defeated->is_alive) {
        defeated->satisfaction[NeedType::POWER] =
            std::max(0.0, defeated->satisfaction[NeedType::POWER] - 20.0);
        defeated->satisfaction[NeedType::WEALTH] =
            std::max(0.0, defeated->satisfaction[NeedType::WEALTH] - 15.0);
        defeated->martial = std::max(0.0, defeated->martial - 3.0);
        PersonSystem::append_life_event(
            ctx, defeated->id,
            NarrativeTranslator::get_narrative_random(
                "war.defeat_life",
                narrative_seed(turn, defeated->id, static_cast<int>(EventType::WAR), 2),
                {{"kingdom", loser.name}}));
        PersonSystem::add_trauma(ctx, defeated->id, "战败之耻", 15, turn,
                                 loser.name + " 战败割地");
    }
    for (Person& p : ctx.persons) {
        if (!p.is_alive || p.kingdom_id != loser.id || p.id == defeated_commander_id) continue;
        const double power_pref = p.preference[NeedType::POWER];
        if (power_pref > 1.5) {
            p.defeat_pressure += 3.0;
            PersonSystem::append_life_event(
                ctx, p.id,
                NarrativeTranslator::get_narrative_random(
                    "war.defeat_opportunity",
                    narrative_seed(turn, p.id, static_cast<int>(EventType::WAR), 3)));
        }
    }

    std::ostringstream tiles_ss;
    tiles_ss << tiles_to_lose;
    std::ostringstream gold_ss;
    gold_ss << transfer_gold;
    const std::string surrender_text = NarrativeTranslator::get_narrative_random(
        "war.surrender",
        narrative_seed(turn, loser.id, static_cast<int>(EventType::WAR), 4),
        {{"loser", loser.name}, {"winner", winner.name},
         {"tiles", tiles_ss.str()}, {"gold", gold_ss.str()}});
    std::string penalty = apply_surrender_diplomatic_penalty(ctx, loser, winner, turn);

    // 投降已经生效；队列事件只携带两条日志，由回合末统一输出。
    GameContext::InternalEvent ev;
    ev.type = InternalEventType::SURRENDER;
    ev.kingdom_id = loser.id;
    ev.target_id = winner.id;
    ev.value = tiles_to_lose;
    ev.turn = turn;
    ev.sub_type = 2;  // 2 = 状态已执行，仅打印投降日志
    ev.extra_data = surrender_text;
    if (!penalty.empty()) {
        ev.extra_data += '\x1f';
        ev.extra_data += penalty;
    }
    ctx.eventQueue.push(ev);
}

void process_occupations(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    for (Kingdom& owner : kingdoms) {
        if (!owner.alive) continue;
        for (Settlement& city : owner.territory.settlements) {
            if (city.occupied_until_turn < 0) continue;
            if (turn >= city.occupied_until_turn) {
                city.occupied_until_turn = -1;
                city.former_owner_kingdom_id = -1;
                city.occupation_resistance = 0.0;
                city.local_issues.erase(
                    std::remove_if(city.local_issues.begin(), city.local_issues.end(),
                        [](const std::string& issue) {
                            return issue.rfind("被占领：", 0) == 0 ||
                                   issue.rfind("占领区", 0) == 0;
                        }),
                    city.local_issues.end());
                CultureWeightSystem::recompute_official(owner);
                continue;
            }

            const Kingdom* former = nullptr;
            if (city.former_owner_kingdom_id >= 0 &&
                city.former_owner_kingdom_id < static_cast<int>(kingdoms.size())) {
                former = &kingdoms[city.former_owner_kingdom_id];
            }

            const double culture_gap = 1.0 - occupation_culture_similarity(city, owner);
            double religion_gap = 0.0;
            if (ReligionSystem::war_enabled() &&
                city.dominant_religion_id >= 0 &&
                owner.official_religion_id >= 0) {
                religion_gap = ReligionSystem::same_faith(
                    ctx, city.dominant_religion_id,
                    owner.official_religion_id) ? 0.0 : 1.0;
            } else if (!city.local_religions.empty()) {
                religion_gap =
                    CultureWeightSystem::dominant_local_religion(
                        city, owner.politics.religion_type) ==
                            owner.politics.religion_type ? 0.0 : 1.0;
            }

            double homeland = 0.0;
            double pressure_sum = 0.0;
            int resident_count = 0;
            Person* highest_pressure = nullptr;
            for (Person& p : ctx.persons) {
                if (!p.is_alive || p.settlement_id != city.id) continue;
                ++resident_count;
                pressure_sum += p.pressure;
                if (highest_pressure == nullptr || p.pressure > highest_pressure->pressure) {
                    highest_pressure = &p;
                }
                if (former != nullptr && former->alive) {
                    double relation = 0.0;
                    auto it = p.kingdom_relations.find(former->id);
                    if (it != p.kingdom_relations.end()) relation = it->second;
                    homeland += std::max(0.0, std::min(1.0, relation / 40.0));
                    p.kingdom_relations[former->id] = std::max(20.0, relation);
                }
            }
            if (resident_count > 0) {
                homeland /= static_cast<double>(resident_count);
                pressure_sum /= static_cast<double>(resident_count);
            }

            const double happiness_gap =
                std::max(0.0, std::min(1.0, (100.0 - city.happiness) / 100.0));
            const double pressure_gap =
                std::max(0.0, std::min(1.0, pressure_sum / 100.0));
            const double resistance = 100.0 * (
                0.28 * culture_gap +
                0.18 * religion_gap +
                0.22 * homeland +
                0.16 * happiness_gap +
                0.16 * pressure_gap);
            city.occupation_resistance =
                std::max(0.0, std::min(100.0, resistance));

            if (city.occupation_resistance >= Balance::OCCUPATION_RESISTANCE_THRESHOLD) {
                const std::string issue =
                    city.occupation_resistance >= Balance::OCCUPATION_RIOT_THRESHOLD
                        ? "占领区暴动：市民拒绝新政权，地方秩序失控"
                        : "占领区动荡：文化、宗教与故国记忆持续发酵";
                PersonSystem::push_local_issue(city, issue);
                if (highest_pressure != nullptr) {
                    highest_pressure->pressure =
                        std::min(100.0, highest_pressure->pressure + 6.0);
                }
            }
        }
    }
}

void check_surrender(GameContext& ctx, Kingdom& a, Kingdom& b, int turn,
                     std::vector<Kingdom>* kingdoms) {
    // 战争可能已在本回合更早的 process_wars 中结束；避免重复割地/赔款。
    // 单测可能只构造两个王国而没有初始化完整矩阵，因此先做边界检查。
    if (a.id < 0 || b.id < 0 ||
        a.id >= static_cast<int>(ctx.warMatrix.size()) ||
        b.id >= static_cast<int>(ctx.warMatrix.size())) return;
    if (ctx.warMatrix[a.id][b.id] == 0) return;

    WorldQueryAdapter world(ctx);
    WarQueryAdapter war(ctx);

    // 任一方满足以下任一条件即考虑投降：
    // 1) 军队 < 5 且稳定度 < 20；2) 首都已被对方占领；
    // 3) 战争疲惫 > 90。谨慎度低或首都拥有奇观的一方拒绝投降。
    bool a_surrender = false;
    if (a.military.army() < 5.0 && a.politics.stability < 20.0) a_surrender = true;
    Position cap_a = a.get_capital_position();
    if (cap_a.x != -1 && world.owner_at(cap_a.x, cap_a.y) == b.id) a_surrender = true;
    if (war.war_state(a.id, b.id).exhaustion > 90.0) a_surrender = true;
    if (a.personality.caution < 0.4 || capital_has_wonder(a)) a_surrender = false;

    if (a_surrender) {
        // 立即执行，避免 b 在 a 已经投降后仍按战争状态行动。
        apply_surrender(ctx, a, b, turn, kingdoms);
        return;
    }

    bool b_surrender = false;
    if (b.military.army() < 5.0 && b.politics.stability < 20.0) b_surrender = true;
    Position cap_b = b.get_capital_position();
    if (cap_b.x != -1 && world.owner_at(cap_b.x, cap_b.y) == a.id) b_surrender = true;
    if (war.war_state(b.id, a.id).exhaustion > 90.0) b_surrender = true;
    if (b.personality.caution < 0.4 || capital_has_wonder(b)) b_surrender = false;

    if (b_surrender) {
        apply_surrender(ctx, b, a, turn, kingdoms);
    }
}
void process_support_arrivals(GameContext& ctx, Kingdom& k, int turn) {
    for (auto& s : k.territory.settlements) {
        if (s.support_arrival_turn == turn && s.support_source_settlement_id >= 0) {
            int src_id = s.support_source_settlement_id;
            Settlement* src_ptr = find_settlement_by_id(k, src_id);
            if (src_ptr != nullptr) {
                Settlement& src = *src_ptr;
                double transfer = src.garrison * kBalanceDefinitions.at(BalanceKey::SUPPORT_TRANSFER_RATIO);
                transfer = std::min(transfer, src.garrison - kBalanceDefinitions.at(BalanceKey::GARRISON_SOURCE_MIN));
                if (transfer > 0.1) {
                    src.garrison -= transfer;
                    s.garrison += transfer;
                    std::ostringstream troops_ss;
                    troops_ss << std::fixed << std::setprecision(0) << transfer;
                    const std::string support_text = NarrativeTranslator::get_narrative_random(
                        "war.support_arrival",
                        narrative_seed(turn, k.id, static_cast<int>(EventType::WAR), 6),
                        {{"kingdom", k.name}, {"settlement", s.name},
                         {"source", src.name}, {"troops", troops_ss.str()}});
                    EventRecord event(turn, format_time(turn), EventType::WAR,
                                      k.id, support_text, false, s.pos.x, s.pos.y);
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << support_text << std::endl;
                }
            }
            s.support_arrival_turn = -1;
            s.support_source_settlement_id = -1;
        }
    }
}
static const char* dominant_troop_name(double inf, double cav, double arc) {
    if (inf >= cav && inf >= arc) return "infantry";
    if (cav >= arc) return "cavalry";
    return "archers";
}
static const char* religion_display_name(ReligionType t) {
    switch (t) {
        case ReligionType::POLYTHEIST: return "多神教";
        case ReligionType::MONOTHEIST: return "一神教";
        case ReligionType::HUMANIST: return "人文主义";
        default: return "泛灵论";
    }
}

static void append_court_war_report(GameContext& ctx, const Kingdom& k, int turn) {
    const Person* merchant = nullptr;
    double best_pref = 1.5;
    for (const Person& p : ctx.persons) {
        if (!p.is_alive || p.kingdom_id != k.id) continue;
        const double pref = PersonDecision::preference_value(p, NeedType::WEALTH);
        if (pref > best_pref) {
            best_pref = pref;
            merchant = &p;
        }
    }
    if (merchant == nullptr) return;

    const std::string text = NarrativeTranslator::get_narrative_random(
        "war.court", narrative_seed(turn, merchant->id, static_cast<int>(EventType::POLITICAL), 5),
        {{"name", merchant->name}});
    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                      k.id, text, false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << text << std::endl;
}

namespace {

int active_trade_route_count(const GameContext& ctx) {
    int active = 0;
    for (const TradeRoute& route : ctx.trade_routes) {
        if (route.is_active) ++active;
    }
    return active;
}

bool is_weak_kingdom(const Kingdom& victim, const Kingdom& attacker) {
    return victim.territory.settlements.size() <= 1 &&
           victim.total_population() <= 120 &&
           attacker.military.army() >= victim.military.army() * 1.5 + 1.0;
}

}  // namespace

WarType classify_war_type(const GameContext& ctx, const Kingdom& aggressor,
                          const Kingdom& target) {
    if ((aggressor.is_vassal && aggressor.overlord_kingdom_id == target.id) ||
        (target.is_vassal && target.overlord_kingdom_id == aggressor.id)) {
        return WarType::INDEPENDENCE;
    }
    if (is_weak_kingdom(target, aggressor) || is_weak_kingdom(aggressor, target)) {
        return WarType::EXTINCTION;
    }
    const bool identity_religion =
        ReligionSystem::war_enabled() &&
        aggressor.official_religion_id >= 0 &&
        target.official_religion_id >= 0;
    bool same_faith = false;
    bool same_family = false;
    if (identity_religion) {
        same_faith = ReligionSystem::same_faith(
            ctx, aggressor.official_religion_id,
            target.official_religion_id);
        same_family = ReligionSystem::same_family(
            ctx, aggressor.official_religion_id,
            target.official_religion_id);
        if (!same_faith) {
            const double gap = ReligionSystem::doctrine_distance(
                ctx, aggressor.official_religion_id,
                target.official_religion_id);
            const double orth = ReligionSystem::orthodoxy(
                ctx, aggressor.official_religion_id,
                target.official_religion_id);
            // "Heresy is worse than heathenry": same family, different id
            // is always a religious war when the identity layer is active.
            if (same_family) return WarType::RELIGIOUS;
            if (gap >= 0.10 && orth >= 0.45) return WarType::RELIGIOUS;
        }
    } else {
        const bool different_religion =
            aggressor.politics.religion_type != target.politics.religion_type;
        if (different_religion &&
            (aggressor.politics.has_heresy || target.politics.has_heresy ||
             aggressor.politics.clergy_power >= 45.0 ||
             target.politics.clergy_power >= 45.0)) {
            return WarType::RELIGIOUS;
        }
    }
    if (active_trade_route_count(ctx) >= 5 &&
        aggressor.politics.merchant_power >= 30.0 &&
        target.politics.merchant_power >= 30.0 &&
        (aggressor.economy.treasury >= 300.0 || target.economy.treasury >= 300.0)) {
        return WarType::TRADE;
    }
    const bool same_religion_for_unification = identity_religion
        ? same_faith
        : aggressor.politics.religion_type == target.politics.religion_type;
    if (same_religion_for_unification &&
        cosine_similarity(aggressor.culture.values, target.culture.values) >= 0.85 &&
        (aggressor.territory.settlements.size() <= 2 ||
         target.territory.settlements.size() <= 2)) {
        return WarType::UNIFICATION;
    }
    if (aggressor.politics.legitimacy < 45.0 || target.politics.legitimacy < 45.0) {
        return WarType::SUCCESSION;
    }
    return WarType::CONQUEST;
}

const char* war_type_key(WarType type) {
    switch (type) {
        case WarType::RELIGIOUS: return "war_religious";
        case WarType::SUCCESSION: return "war_succession";
        case WarType::TRADE: return "war_trade";
        case WarType::INDEPENDENCE: return "war_independence";
        case WarType::EXTINCTION: return "war_extinction";
        case WarType::UNIFICATION: return "war_unification";
        case WarType::CONQUEST: return "war";
    }
    return "war";
}

const char* war_type_label(WarType type) {
    switch (type) {
        case WarType::RELIGIOUS: return "宗教战争";
        case WarType::SUCCESSION: return "继承战争";
        case WarType::TRADE: return "商业战争";
        case WarType::INDEPENDENCE: return "独立战争";
        case WarType::EXTINCTION: return "灭绝战争";
        case WarType::UNIFICATION: return "统一战争";
        case WarType::CONQUEST: return "征服战争";
    }
    return "征服战争";
}

bool declare_war(GameContext& ctx, Kingdom& aggressor, Kingdom& target, int turn,
                 int parent_event_id) {
    if (!aggressor.alive || !target.alive || aggressor.id < 0 || target.id < 0 ||
        aggressor.id == target.id) {
        return false;
    }
    const int max_id = std::max(aggressor.id, target.id);
    if (static_cast<int>(ctx.warMatrix.size()) <= max_id) {
        ctx.resize_matrices(static_cast<size_t>(max_id + 1));
    }
    if (ctx.warMatrix[aggressor.id][target.id] != 0) return false;

    ctx.warMatrix[aggressor.id][target.id] = 1;
    ctx.warMatrix[target.id][aggressor.id] = 1;
    WarState& forward = ctx.warStateMatrix[aggressor.id][target.id];
    WarState& reverse = ctx.warStateMatrix[target.id][aggressor.id];
    forward.start_turn = turn;
    reverse.start_turn = turn;
    forward.exhaustion = 0.0;
    reverse.exhaustion = 0.0;
    forward.offered_peace = false;
    reverse.offered_peace = false;
    forward.parent_event_id = parent_event_id;
    reverse.parent_event_id = parent_event_id;
    forward.campaign_progress = 0.0;
    reverse.campaign_progress = 0.0;

    aggressor.war.timer = 0;
    target.war.timer = 0;
    aggressor.war.peace_timer = 0;
    target.war.peace_timer = 0;
    aggressor.war.total_wars++;
    target.war.total_wars++;

    PersonSystem::WarLeader leader = PersonSystem::prepare_war(
        ctx, aggressor, target, turn);
    const WarType type = classify_war_type(ctx, aggressor, target);
    std::string text = PersonSystem::war_declaration_text(
        aggressor, target, leader, type);
    if (type == WarType::RELIGIOUS && ReligionSystem::war_enabled()) {
        text = ReligionSystem::religious_war_text(
            ctx, aggressor, target, leader.name);
    }
    EventRecord event(turn, format_time(turn), EventType::WAR, aggressor.id, text, true);
    event.parent_event_id = parent_event_id;
    event.involved_kingdom_ids = {aggressor.id, target.id};
    ctx.push_global_event(event);
    record_war_declaration(ctx, aggressor.id, aggressor.name, target.name, text, turn);
    return true;
}

void flush_war_declarations(GameContext& ctx, int turn) {
    if (!optional_feature_enabled("CIV_AGGREGATE_WAR_DECLARATIONS")) return;
    for (const PendingWarDeclaration& pending : ctx.pending_war_declarations) {
        if (pending.turn != turn) continue;
        if (pending.target_names.size() <= 1) {
            std::cout << "[" << turn << "] " << pending.first_text << std::endl;
            continue;
        }
        std::ostringstream targets;
        for (size_t i = 0; i < pending.target_names.size(); ++i) {
            if (i > 0) targets << "、";
            targets << pending.target_names[i];
        }
        const std::uint64_t seed = narrative_seed(
            turn, pending.aggressor_id, static_cast<int>(EventType::WAR), 11);
        std::string text = NarrativeTranslator::get_narrative_random(
            "war.multi_declaration", seed,
            {{"aggressor", pending.aggressor_name},
             {"targets", targets.str()},
             {"count", std::to_string(pending.target_names.size())}});
        if (text == "An event happened.") {
            text = pending.aggressor_name + " 接连对 " + targets.str() + " 宣战！！！";
        }
        std::cout << "[" << turn << "] " << text << std::endl;
    }
    ctx.pending_war_declarations.erase(
        std::remove_if(ctx.pending_war_declarations.begin(),
                       ctx.pending_war_declarations.end(),
                       [turn](const PendingWarDeclaration& pending) {
                           return pending.turn == turn;
                       }),
        ctx.pending_war_declarations.end());
}

void process_wars(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    // 战争系统主循环。流程固定为：
    // 1) 收集本回合所有交战对，避免在遍历中修改战争矩阵；
    // 2) 每对用一次 RNG 随机交换攻守（50%），消除固定先手优势；
    // 3) 只从防守方边境地块中选目标，最多 5 次，目标顺序用 RNG 打乱；
    // 4) 每次攻击读取地形/海岸/道路/兵种/指挥官，计算攻击力并结算战损；
    // 5) 目标有定居点时处理支援、驻军、城防、陷落、掠夺、难民与改宗；
    // 6) 每对战斗结束后检查投降；投降会立即结束战争并割地赔款；
    // 7) 最后清理已灭亡或无效的战争状态。
    size_t n = kingdoms.size();
    if (n < 2) return;

    WorldQueryAdapter world_q(ctx);
    WarQueryAdapter war(ctx);

    std::vector<std::pair<int,int>> war_pairs;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            if (war.is_at_war(static_cast<int>(i), static_cast<int>(j))) {
                war_pairs.push_back({static_cast<int>(i), static_cast<int>(j)});
            }
        }
    }
	
	
    for (Kingdom& kingdom : kingdoms) {
        if (kingdom.alive) update_army_morale(ctx, kingdom, turn);
    }

    for (auto& wp : war_pairs) {
        Kingdom* attacker_ptr = &kingdoms[wp.first];
        Kingdom* defender_ptr = &kingdoms[wp.second];
        std::uniform_real_distribution<double> swap_prob(0.0, 1.0);
        if (swap_prob(ctx.global_rng) < 0.5) {
            std::swap(attacker_ptr, defender_ptr);
        }
        Kingdom& attacker = *attacker_ptr;
        Kingdom& defender = *defender_ptr;
        if (!attacker.alive || !defender.alive) continue;
        bool reported_capture = false;

        // 开战时已经选定人物统帅；旧存档/外部命令缺失时在这里补齐。
        WarState& atk_ws = ctx.warStateMatrix[attacker.id][defender.id];
        WarState& def_ws = ctx.warStateMatrix[defender.id][attacker.id];
        const double progress_step = war_progress_step(ctx.current_season, 100.0);
        atk_ws.campaign_progress =
            std::min(100.0, atk_ws.campaign_progress + progress_step);
        def_ws.campaign_progress =
            std::min(100.0, def_ws.campaign_progress + progress_step);
        if (atk_ws.campaign_progress < 100.0) continue;
        atk_ws.campaign_progress = 0.0;
        def_ws.campaign_progress = 0.0;
        const Person* atk_leader = ctx.find_person(atk_ws.commander_person_id);
        const Person* def_leader = ctx.find_person(def_ws.commander_person_id);
        if (atk_ws.commander_person_id < 0 || def_ws.commander_person_id < 0 ||
            atk_leader == nullptr || !atk_leader->is_alive ||
            def_leader == nullptr || !def_leader->is_alive) {
            PersonSystem::prepare_war(ctx, attacker, defender, turn);
        }
        
        Person* atk_leader_person = ctx.find_person(atk_ws.commander_person_id);
        double field_army = 0.0;
        if (atk_leader_person != nullptr) {
            field_army = mobilize_army(attacker, *atk_leader_person, nullptr);
        }
        if (field_army <= 1e-9 &&
            (atk_leader_person == nullptr || !kingdom_has_city_garrisons(attacker))) {
            field_army = attacker.military.army();
        }
        if (field_army <= 1e-9) continue;
        double initial_atk_army = field_army;
        double initial_def_army = defender.military.army();

        Position atk_cap = attacker.get_capital_position();
        Position def_cap = defender.get_capital_position();
        if (atk_cap.x == -1 || def_cap.x == -1) continue;

        // Get the defender border tiles.
        // Only the defender's border tiles are needed (attack target selection).
        // Whether the kingdoms share a border is decided by
        // SystemCalc::kingdoms_share_border, equivalent to the old
        // attacker_border.empty() check without building the unused vector.
        std::vector<int> defender_border = get_enemy_border_tiles(ctx, attacker, defender);
        // Per the #4 equivalence argument defender_border is non-empty whenever
        // the kingdoms share a border; kept as a defensive precondition.
        if (!SystemCalc::kingdoms_share_border(ctx, attacker, defender) || defender_border.empty()) continue;

        int max_attacks = std::min(5, static_cast<int>(defender_border.size()));
        std::shuffle(defender_border.begin(), defender_border.end(), ctx.global_rng);

        for (int k = 0; k < max_attacks; ++k) {
            int target_idx = defender_border[k];
            int tx = target_idx % WORLD_WIDTH;
            int ty = target_idx / WORLD_WIDTH;

            war::CombatInputs in;
            in.tile_x = tx;
            in.tile_y = ty;
            in.terrain = static_cast<int>(world.get(LAYER_TERRAIN, tx, ty));
            in.coast = static_cast<int>(world.get(LAYER_COASTTYPE, tx, ty));
            in.moisture = world.get(LAYER_MOISTURE, tx, ty);
            in.road = (world_q.road_at(tx, ty) != 0);
            const double atk_scale = field_army /
                std::max(1.0, attacker.military.army());
            in.attacker_army = field_army;
            in.attacker_infantry = attacker.military.infantry * atk_scale;
            in.attacker_cavalry = attacker.military.cavalry * atk_scale;
            in.attacker_archers = attacker.military.archers * atk_scale;
            if (in.attacker_infantry + in.attacker_cavalry + in.attacker_archers <= 1e-9) {
                in.attacker_infantry = field_army;
            }
            in.attacker_morale = attacker.military.morale;
            in.attacker_aggression = 0.5;
            const Person* atk_person = ctx.find_person(atk_ws.commander_person_id);
            if (atk_person != nullptr) {
                in.attacker_aggression = PersonSystem::derive_aggression(*atk_person);
            } else if (!attacker.military.commanders.empty() && attacker.active_cmd_index >= 0 &&
                       attacker.active_cmd_index < static_cast<int>(attacker.military.commanders.size())) {
                in.attacker_aggression = attacker.military.commanders[attacker.active_cmd_index].aggression;
            }
            if (k == 0 && in.attacker_cavalry > 1e-9 &&
                (in.terrain == static_cast<int>(TerrainClass::MOUNTAIN) ||
                 in.terrain == static_cast<int>(TerrainClass::HIGH_MOUNTAIN) ||
                 in.terrain == static_cast<int>(TerrainClass::HILL))) {
                const std::string commander_name =
                    atk_person != nullptr ? atk_person->name : "无名将领";
                EventRecord terrain_event(
                    turn, format_time(turn), EventType::WAR, attacker.id,
                    "【山地受阻】" + commander_name +
                        " 的骑兵在山区受阻，无法冲锋（" +
                        battlefield_name(attacker, defender, tx, ty) + "）。",
                    true, tx, ty);
                terrain_event.involved_kingdom_ids = {attacker.id, defender.id};
                ctx.push_global_event(terrain_event);
                std::cout << "[" << turn << "] " << terrain_event.description
                          << std::endl;
            }
            if (k == 0 && in.moisture >= 0.70) {
                EventRecord wet_event(
                    turn, format_time(turn), EventType::WAR, attacker.id,
                    "【强渡湿地】" + attacker.name + " 的军队在 " +
                        battlefield_name(attacker, defender, tx, ty) +
                        " 强渡河流/湿地，阵型散乱，攻击骤降。",
                    true, tx, ty);
                wet_event.involved_kingdom_ids = {attacker.id, defender.id};
                ctx.push_global_event(wet_event);
                std::cout << "[" << turn << "] " << wet_event.description
                          << std::endl;
            }
            in.attacker_military_mod = attacker.mods.military_mod *
                std::max(0.0, 1.0 - attacker.military.corruption_penalty);
            // 统帅对敌国的私人仇恨 < -30：攻击力 +20%。
            in.attacker_attack_bonus = attacker.mods.attack_bonus +
                                       (atk_ws.private_grudge ? 0.2 : 0.0);
            int atk_artifact_owner = atk_ws.commander_person_id;
            if (atk_artifact_owner < 0 && !attacker.military.commanders.empty() &&
                attacker.active_cmd_index >= 0 &&
                attacker.active_cmd_index < static_cast<int>(attacker.military.commanders.size())) {
                atk_artifact_owner = attacker.military.commanders[attacker.active_cmd_index].person_id;
            }
            in.attacker_capital_x = atk_cap.x;
            in.attacker_capital_y = atk_cap.y;
            double atk_power = war::compute_attack_power(in);

            int settlement_idx = -1;
            int target_settlement_id = -1;
            bool target_captured = false;
            double garrison_at_target = 0.0;
            for (size_t si = 0; si < defender.territory.settlements.size(); ++si) {
                const auto& s = defender.territory.settlements[si];
                if (s.pos.x == tx && s.pos.y == ty) {
                    settlement_idx = static_cast<int>(si);
                    target_settlement_id = s.id;
                    garrison_at_target = s.garrison;
                    break;
                }
            }
			
			if (settlement_idx != -1) {
			    Settlement& target_sett = defender.territory.settlements[settlement_idx];
    			if (target_sett.support_arrival_turn == -1) {
        			if (target_sett.garrison < kBalanceDefinitions.at(BalanceKey::GARRISON_SUPPORT_THRESHOLD)) {
        			    int best_src_idx = -1;
        			    double best_dist = 1e9;
            			for (size_t si = 0; si < defender.territory.settlements.size(); ++si) {
                			if (si == static_cast<size_t>(settlement_idx)) continue;
                			const Settlement& src = defender.territory.settlements[si];
                			if (src.garrison < kBalanceDefinitions.at(BalanceKey::GARRISON_SOURCE_MIN) + 10.0) continue;
                			double dist = std::abs(src.pos.x - target_sett.pos.x) 
                			            + std::abs(src.pos.y - target_sett.pos.y);
                			if (dist < best_dist && dist < kBalanceCounts.at(BalanceCountKey::SUPPORT_MAX_SEARCH_RADIUS)) {
                			    best_dist = dist;
                			    best_src_idx = static_cast<int>(si);
                			}
        			    }
        			    if (best_src_idx != -1) {
        			        int travel_turns = std::max(1, static_cast<int>(std::ceil(best_dist / kBalanceDefinitions.at(BalanceKey::SUPPORT_TRAVEL_SPEED))));
        			        target_sett.support_arrival_turn = turn + travel_turns;
        			        target_sett.support_source_settlement_id = defender.territory.settlements[best_src_idx].id;
            			}
		        }
		    }
		}
			
            double defender_force = garrison_at_target;
            if (defender_force <= 1e-9 && !kingdom_has_city_garrisons(defender)) {
                defender_force = defender.military.army();
            }
            const double def_scale = defender_force /
                std::max(1.0, defender.military.army());
            in.defender_army = defender_force;
            in.defender_infantry = defender.military.infantry * def_scale;
            in.defender_cavalry = defender.military.cavalry * def_scale;
            in.defender_archers = defender.military.archers * def_scale;
            if (in.defender_infantry + in.defender_cavalry + in.defender_archers <= 1e-9) {
                in.defender_infantry = defender_force;
            }
            in.defender_morale = defender.military.morale;
            in.on_settlement = (settlement_idx != -1);
            in.defender_garrison = defender_force;
            in.defender_caution = 0.5;
            const Person* def_person = ctx.find_person(def_ws.commander_person_id);
            if (def_person != nullptr) {
                in.defender_caution = PersonSystem::derive_caution(*def_person);
            } else if (!defender.military.commanders.empty() && defender.active_cmd_index >= 0 &&
                       defender.active_cmd_index < static_cast<int>(defender.military.commanders.size())) {
                in.defender_caution = defender.military.commanders[defender.active_cmd_index].caution;
            }
            in.defender_military_mod = defender.mods.military_mod *
                std::max(0.0, 1.0 - defender.military.corruption_penalty);
            in.defender_defense_bonus = defender.mods.defense_bonus;
            if (settlement_idx != -1) {
                in.defender_defense_bonus += city_wall_bonus(
                    defender.territory.settlements[settlement_idx]);
                if (ctx.current_season == Season::WINTER) {
                    in.defender_defense_bonus +=
                        Balance::WINTER_SIEGE_DEFENSE_BONUS;
                }
            }
            in.defender_capital_x = def_cap.x;
            in.defender_capital_y = def_cap.y;
            double def_power = war::compute_defense_power(in);
            if (defender.personality.caution > 0.7) {
                def_power *= 1.2;
            }

            war::CombatResult combat = war::resolve_combat(atk_power, def_power, in.road, ctx.global_rng);
            double effective_atk = combat.effective_attack;
            double effective_def = combat.effective_defense;
            war::CasualtyResult battle_cas;
            bool casualties_computed = false;
            bool attacker_routed = false;
            bool defender_routed = false;
            bool attacker_commander_captured = false;
            bool defender_commander_captured = false;

            if (combat.attacker_wins) {
                attacker.won_battle_this_turn = true;
                defender.lost_battle_this_turn = true;
                attacker.last_battle_commander_person_id = atk_ws.commander_person_id;
                defender.last_battle_commander_person_id = def_ws.commander_person_id;
                war::CasualtyResult& cas = battle_cas;
                double control_change = combat.control_change;
                double new_control = world_q.control_at(tx, ty) - control_change;

                if (new_control <= 0.0) {
                    const bool last_stand = settlement_idx != -1 &&
                        should_last_stand(defender.military.morale, field_army,
                                          defender_force);
                    new_control = 0.0;
                    defender.territory.tiles.erase(target_idx);
                    ctx.ownerMap[ty][tx] = attacker.id;
                    ctx.controlMap[ty][tx] = 0.5;
                    ctx.cultureMap[ty][tx] = attacker.culture.values;
                    attacker.territory.tiles.insert(target_idx);

                    destroy_supply_station_if_occupied(ctx, defender, world, tx, ty, turn);

                    std::string captured_settlement;
                    bool captured_capital = false;
                    int captured_pop = 0;
                    if (settlement_idx != -1) {
                        captured_capital = defender.territory.settlements[settlement_idx].is_capital;
                        captured_pop = defender.territory.settlements[settlement_idx].population;
                        captured_settlement = generate_npc_settlement_name(
                            ctx, attacker, world, tx, ty, false);
                        defender.territory.settlements[settlement_idx].name = captured_settlement;
                        if (captured_capital) {
                            ArtifactSystem::on_capital_captured(ctx, attacker, defender, turn);
                        }
                        ArtifactSystem::on_city_sacked(
                            ctx, defender, defender.territory.settlements[settlement_idx], turn);

                        std::vector<BuildingType> captured_wonders;
                        for (BuildingType bt : defender.territory.settlements[settlement_idx].buildings) {
                            for (const auto& bd : globalBuildingData) {
                                if (bd.type == bt && bd.is_wonder) { captured_wonders.push_back(bt); break; }
                            }
                        }
                        for (BuildingType bt : defender.territory.settlements[settlement_idx].construction_queue) {
                            for (const auto& bd : globalBuildingData) {
                                if (bd.type == bt && bd.is_wonder) { captured_wonders.push_back(bt); break; }
                            }
                        }
                        for (BuildingType wt : captured_wonders) {
                            auto& def_w = defender.territory.wonders_built;
                            def_w.erase(std::remove(def_w.begin(), def_w.end(), wt), def_w.end());
                            attacker.territory.wonders_built.push_back(wt);
                            const std::string wonder_text =
                                NarrativeTranslator::get_narrative_random(
                                    "war.wonder_capture",
                                    narrative_seed(turn, attacker.id,
                                                   static_cast<int>(EventType::WAR), 14),
                                    {{"attacker", attacker.name},
                                     {"settlement", captured_settlement},
                                     {"wonder", building_name(wt)},
                                     {"turn", std::to_string(turn)}});
                            EventRecord wev(turn, format_time(turn), EventType::WAR,
                                            attacker.id, wonder_text, true);
                            wev.involved_kingdom_ids = {attacker.id, defender.id};
                            wev.x = tx;
                            wev.y = ty;
                            ctx.globalEventLog.push_back(wev);
                        }
                        int fallen_pop = defender.territory.settlements[settlement_idx].population;
                        const bool last_stand_brutal = last_stand &&
                            (in.attacker_aggression > 0.65 ||
                             attacker.personality.aggression > 0.65);
                        if (last_stand) {
                            EventRecord stand_event(
                                turn, format_time(turn), EventType::WAR,
                                attacker.id,
                                "【死战不退】" + captured_settlement +
                                    " 的守军士气高昂，拒绝投降，双方在街巷中血战。",
                                true, tx, ty);
                            stand_event.involved_kingdom_ids = {attacker.id, defender.id};
                            ctx.push_global_event(stand_event);
                            std::cout << "[" << turn << "] "
                                      << stand_event.description << std::endl;
                        }
                        // U2: if the attacker's king harbors deep hatred, order a massacre of the city
                        if (last_stand_brutal ||
                            AIDecision::king_memory_hatred(attacker, defender.id) < Balance::MEMORY_REVENGE_HATRED_THRESHOLD) {
                            int killed = fallen_pop * 30 / 100;
                            if (killed > 0) {
                                defender.territory.settlements[settlement_idx].population = std::max(1, fallen_pop - killed);
                                fallen_pop -= killed;
                                const std::string massacre_text =
                                    NarrativeTranslator::get_narrative_random(
                                        "war.massacre",
                                        narrative_seed(turn, attacker.id,
                                                       static_cast<int>(EventType::WAR), 8),
                                        {{"ruler", attacker.ruler.name},
                                         {"settlement", captured_settlement}});
                                EventRecord mev(turn, format_time(turn), EventType::WAR,
                                                attacker.id, massacre_text, true);
                                mev.involved_kingdom_ids = {attacker.id, defender.id};
                                mev.x = tx;
                                mev.y = ty;
                                ctx.globalEventLog.push_back(mev);
                                std::cout << "[" << turn << "] " << massacre_text << std::endl;
                            }
                        }
                        int refugee_loss = fallen_pop * 30 / 100;
                        if (refugee_loss > 0) {
                            int refugees = refugee_loss / 2;
                            Kingdom* refuge_target = nullptr;
                            bool cultural_asylum = false;
                            for (auto& nk : kingdoms) {
                                if (!nk.alive) continue;
                                if (nk.id == defender.id || nk.id == attacker.id) continue;
                                if (ReligionSystem::war_enabled() &&
                                    defender.official_religion_id >= 0 &&
                                    nk.official_religion_id >= 0) {
                                    if (!ReligionSystem::same_faith(
                                            ctx, nk.official_religion_id,
                                            defender.official_religion_id)) {
                                        continue;
                                    }
                                } else if (nk.politics.religion_type !=
                                           defender.politics.religion_type) {
                                    continue;
                                }
                                if (SystemCalc::at_war(ctx, defender, nk)) continue;
                                if (!SystemCalc::kingdoms_share_border(ctx, defender, nk)) continue;
                                refuge_target = &nk;
                                break;
                            }
                            if (refuge_target == nullptr) {
                                for (auto& nk : kingdoms) {
                                    if (!nk.alive) continue;
                                    if (nk.id == defender.id || nk.id == attacker.id) continue;
                                    if (!SystemCalc::kingdoms_share_border(ctx, defender, nk)) continue;
                                    if (cosine_similarity(defender.culture.values, nk.culture.values) <= 0.5) continue;
                                    refuge_target = &nk;
                                    cultural_asylum = true;
                                    break;
                                }
                            }
                            if (refuge_target != nullptr && refugees > 0 &&
                                    !refuge_target->territory.settlements.empty()) {
                                std::uniform_int_distribution<size_t> city_dist(0, refuge_target->territory.settlements.size() - 1);
                                Settlement& dest = refuge_target->territory.settlements[city_dist(ctx.global_rng)];
                                if (dest.age_groups.empty()) {
                                    dest.population = std::max(Balance::MIN_SETTLEMENT_POP, dest.population + refugees);
                                } else {
                                    dest.age_groups[0] += refugees;
                                    dest.population = dest.get_total_pop();
                                }
                                double stability_loss = cultural_asylum ? -3.0 : -2.0;
                                refuge_target->politics.stability = std::max(MIN_STABILITY, refuge_target->politics.stability + stability_loss);
                                const std::string refugee_detail = cultural_asylum
                                    ? "难民不顾战火涌入 " + refuge_target->name + "。"
                                    : "大量难民涌入 " + refuge_target->name + "。";
                                const std::string refugee_text =
                                    NarrativeTranslator::get_narrative_random(
                                        "war.refugee",
                                        narrative_seed(turn, refuge_target->id,
                                                       static_cast<int>(EventType::POLITICAL), 9),
                                        {{"defender", defender.name},
                                         {"detail", refugee_detail}});
                                EventRecord rev(turn, format_time(turn), EventType::POLITICAL,
                                                refuge_target->id, refugee_text, true);
                                rev.involved_kingdom_ids = {defender.id, refuge_target->id};
                                rev.x = tx;
                                rev.y = ty;
                                ctx.globalEventLog.push_back(rev);
                            } else if (refuge_target == nullptr) {
                                std::vector<Settlement*> domestic;
                                for (size_t si = 0; si < defender.territory.settlements.size(); ++si) {
                                    if (si == static_cast<size_t>(settlement_idx)) continue;
                                    domestic.push_back(&defender.territory.settlements[si]);
                                }
                                if (!domestic.empty()) {
                                    int domestic_refugees = refugee_loss;
                                    int per_city = domestic_refugees / static_cast<int>(domestic.size());
                                    int remainder = domestic_refugees % static_cast<int>(domestic.size());
                                    for (size_t di = 0; di < domestic.size(); ++di) {
                                        Settlement& dst = *domestic[di];
                                        int add = per_city + (di < static_cast<size_t>(remainder) ? 1 : 0);
                                        if (dst.age_groups.empty()) {
                                            dst.population = std::max(Balance::MIN_SETTLEMENT_POP, dst.population + add);
                                        } else {
                                            dst.age_groups[0] += add;
                                            dst.population = dst.get_total_pop();
                                        }
                                    }
                                    const std::string domestic_refugee_text =
                                        NarrativeTranslator::get_narrative_random(
                                            "war.refugee",
                                            narrative_seed(turn, defender.id,
                                                           static_cast<int>(EventType::POLITICAL), 10),
                                            {{"defender", defender.name},
                                             {"detail", "难民滞留国内其他城市。"}});
                                    EventRecord dev(turn, format_time(turn), EventType::POLITICAL,
                                                    defender.id, domestic_refugee_text, true);
                                    dev.involved_kingdom_ids = {defender.id};
                                    dev.x = tx;
                                    dev.y = ty;
                                    ctx.globalEventLog.push_back(dev);
                                }
                            }
                        }

                        bool different_faith = false;
                        if (ReligionSystem::war_enabled() &&
                            attacker.official_religion_id >= 0 &&
                            defender.official_religion_id >= 0) {
                            different_faith = !ReligionSystem::same_faith(
                                ctx, attacker.official_religion_id,
                                defender.official_religion_id);
                        } else {
                            different_faith = attacker.politics.religion_type !=
                                              defender.politics.religion_type;
                        }
                        if (different_faith) {
                            attacker.politics.stability = std::max(MIN_STABILITY, attacker.politics.stability - 5.0);
                            const std::string religion_text =
                                NarrativeTranslator::get_narrative_random(
                                    "war.religion",
                                    narrative_seed(turn, attacker.id,
                                                   static_cast<int>(EventType::POLITICAL), 11),
                                    {{"attacker", attacker.name},
                                     {"settlement", captured_settlement},
                                     {"religion", ReligionSystem::war_enabled()
                                          ? ReligionSystem::display_name(
                                                ctx, attacker.official_religion_id,
                                                attacker.politics.religion_type)
                                          : religion_display_name(attacker.politics.religion_type)}});
                            EventRecord pev(turn, format_time(turn), EventType::POLITICAL,
                                            attacker.id, religion_text, true);
                            pev.involved_kingdom_ids = {attacker.id, defender.id};
                            pev.x = tx;
                            pev.y = ty;
                            ctx.globalEventLog.push_back(pev);
                        }
                        Settlement transferred_city =
                            defender.territory.settlements[settlement_idx];
                        transferred_city.is_capital = false;
                        transferred_city.garrison = std::max(0.0, transferred_city.garrison * 0.25);
                        lift_siege(transferred_city);
                        attacker.territory.settlements.push_back(transferred_city);
                        defender.territory.settlements.erase(defender.territory.settlements.begin() + settlement_idx);
                        ensure_capital_after_loss(ctx, defender, &kingdoms, turn);
                        target_captured = true;
                        CultureWeightSystem::recompute_official(attacker);
                        CultureWeightSystem::recompute_official(defender);
                        defender.update_cached_effects(ctx);
                        attacker.update_cached_effects(ctx);

                        // U1/U2: defender king & commanders remember hatred toward the attacker.
                        // Capital fall or a huge city loss is an undying grudge (-50); a normal city is -20.
                        double conquest_hatred = (captured_capital || captured_pop >= Balance::MEMORY_HATRED_LARGE_CITY_POP)
                            ? Balance::MEMORY_HATRED_CAPITAL : Balance::MEMORY_HATRED_CONQUEST;
                        MemoryEvent hatred_mem(turn, attacker.id,
                            attacker.name + " 掠夺了我们的 " + captured_settlement, conquest_hatred);
                        hatred_mem.target_name = attacker.name;
                        defender.ruler.memories.push_back(hatred_mem);
                        trim_ruler_memories(defender);
                        for (auto& dc : defender.military.commanders) {
                            if (dc.active) {
                                dc.memories.push_back(hatred_mem);
                                trim_commander_memories(dc);
                            }
                        }
                        PersonSystem::add_trauma_to_city(
                            ctx, transferred_city.id, "家园沦陷", 25, turn,
                            captured_settlement + " 被 " + attacker.name + " 攻陷");
                        // U2: a massacre deepens the blood feud into a generational vendetta
                        if (AIDecision::king_memory_hatred(attacker, defender.id) < Balance::MEMORY_REVENGE_HATRED_THRESHOLD) {
                            MemoryEvent feud_mem(turn, attacker.id,
                                attacker.name + " 血洗了 " + captured_settlement + "，血海深仇", -40.0);
                            feud_mem.target_name = attacker.name;
                            defender.ruler.memories.push_back(feud_mem);
                            trim_ruler_memories(defender);
                            for (auto& dc : defender.military.commanders) {
                                if (dc.active) {
                                    dc.memories.push_back(feud_mem);
                                    trim_commander_memories(dc);
                                }
                            }
                        }
                        
                        if (!attacker.military.commanders.empty() && 
                            attacker.active_cmd_index >= 0 && 
                            attacker.active_cmd_index < static_cast<int>(attacker.military.commanders.size())) {
                            Commander& cmd = attacker.military.commanders[attacker.active_cmd_index];
                            cmd.battles_won++;
                            
                            // 名字段: 记录指挥官参战
                            if (cmd.birth_turn == 0) {
                                cmd.birth_turn = turn;
                            }
                            
                            // 常胜称号: 3 次战功自动授予
                            if (cmd.battles_won >= 3 && cmd.epithet.empty()) {
                                cmd.epithet = "常胜";
                                EventRecord event(turn, format_time(turn), EventType::WAR, attacker.id,
                                                cmd.name + "因战功卓著，被尊称为常胜将军！", false);
                                ctx.globalEventLog.push_back(event);
                                std::cout << "[" << turn << "] " << cmd.name + "因战功卓著，被尊称为常胜将军！" << std::endl;
                            }
                        }

                        Person* victor = ctx.find_person(atk_ws.commander_person_id);
                        if (victor != nullptr && victor->is_alive) {
                            victor->satisfaction[NeedType::POWER] =
                                std::min(100.0, victor->satisfaction[NeedType::POWER] + 15.0);
                            victor->satisfaction[NeedType::WEALTH] =
                                std::min(100.0, victor->satisfaction[NeedType::WEALTH] + 10.0);
                            victor->martial = std::min(100.0, victor->martial + 2.0);
                            PersonSystem::append_life_event(
                                ctx, victor->id,
                                NarrativeTranslator::get_narrative_random(
                                    "war.victory_life",
                                    narrative_seed(turn, victor->id,
                                                   static_cast<int>(EventType::WAR), 12),
                                    {{"settlement", captured_settlement}}));
                        }
                    }

                    // U2: 边境地块被攻占（非城池）产生 -2 持续摩擦仇恨
                    if (settlement_idx == -1) {
                        MemoryEvent friction_mem(turn, attacker.id,
                            attacker.name + " 蚕食了我们的边境", Balance::MEMORY_HATRED_BORDER_TILE);
                        friction_mem.target_name = attacker.name;
                        defender.ruler.memories.push_back(friction_mem);
                        trim_ruler_memories(defender);
                        for (auto& dc : defender.military.commanders) {
                            if (dc.active) {
                                dc.memories.push_back(friction_mem);
                                trim_commander_memories(dc);
                            }
                        }
                    }

                    if (!reported_capture) {
                        std::string commander_prefix = "";

                        // T2: 如果进攻方有指挥官，在战报中加入指挥官信息
                        if (atk_person != nullptr) {
                            commander_prefix = "[" + atk_person->name + "] ";
                        } else if (!attacker.military.commanders.empty() &&
                                   attacker.active_cmd_index >= 0 &&
                                   attacker.active_cmd_index < static_cast<int>(attacker.military.commanders.size())) {
                            const Commander& cmd = attacker.military.commanders[attacker.active_cmd_index];
                            commander_prefix = "[" + cmd.name + "] ";
                        }

                        const std::uint64_t capture_seed = narrative_seed(
                            turn, attacker.id, static_cast<int>(EventType::WAR), 7);
                        std::string settlement_clause;
                        if (!captured_settlement.empty()) {
                            settlement_clause = NarrativeTranslator::get_narrative_random(
                                "war.capture_sack", capture_seed + 1,
                                {{"settlement", captured_settlement}});
                        }
                        const std::string capture_text = NarrativeTranslator::get_narrative_random(
                            "war.capture", capture_seed,
                            {{"prefix", commander_prefix},
                             {"attacker", attacker.name},
                             {"defender", defender.name},
                             {"attacker_troop", dominant_troop_name(
                                  attacker.military.infantry, attacker.military.cavalry,
                                  attacker.military.archers)},
                             {"defender_troop", dominant_troop_name(
                                  defender.military.infantry, defender.military.cavalry,
                                  defender.military.archers)},
                             {"x", std::to_string(tx)},
                             {"y", std::to_string(ty)},
                             {"turn", std::to_string(turn)},
                             {"settlement_clause", settlement_clause}});
                        EventRecord event(turn, format_time(turn), EventType::WAR,
                                          attacker.id, capture_text, true);
                        event.involved_kingdom_ids = {attacker.id, defender.id};
                        event.x = tx;
                        event.y = ty;
                        ctx.globalEventLog.push_back(event);
                        reported_capture = true;
                    }

                    war::CasualtyInputs cin;
                    cin.attacker_wins = true;
                    cin.attack_power = effective_atk;
                    cin.defense_power = effective_def;
                    cin.attacker_army = field_army;
                    cin.defender_army = defender_force;
                    cin.attacker_morale = in.attacker_morale;
                    cin.defender_morale = in.defender_morale;
                    if (last_stand) {
                        cin.attacker_loss_multiplier =
                            Balance::LAST_STAND_CASUALTY_MULT;
                        cin.defender_loss_multiplier =
                            Balance::LAST_STAND_CASUALTY_MULT;
                    }
                    if (in.moisture >= 0.70) {
                        cin.attacker_loss_multiplier *=
                            Balance::WETLAND_CASUALTY_MULT;
                    }
                    cas = war::compute_casualties(cin, ctx.global_rng);
                    casualties_computed = true;
                    ArtifactSystem::on_battle_blood(
                        ctx, atk_artifact_owner,
                        cas.defender_loss + cas.defender_percent_loss, turn);

                    const double atk_loss = cas.attacker_loss + cas.attacker_percent_loss;
                    const double def_loss = cas.defender_loss + cas.defender_percent_loss;
                    if (atk_leader_person != nullptr && atk_leader_person->led_troops > 1e-9) {
                        atk_leader_person->led_troops =
                            std::max(0.0, atk_leader_person->led_troops - atk_loss);
                    } else {
                        attacker.military.infantry =
                            std::max(0.0, attacker.military.infantry - atk_loss);
                    }
                    if (garrison_at_target > 1e-9 || kingdom_has_city_garrisons(defender)) {
                        apply_city_garrison_loss(target_captured ? attacker : defender,
                                                 target_settlement_id, def_loss);
                    } else {
                        defender.military.infantry =
                            std::max(0.0, defender.military.infantry - def_loss);
                    }
                    if (target_settlement_id >= 0) {
                        apply_city_pop_loss(target_captured ? attacker : defender,
                                            target_settlement_id, cas.defender_pop_loss);
                    } else if (!defender.territory.settlements.empty()) {
                        apply_city_pop_loss(defender, -1, cas.defender_pop_loss);
                    }
                    const int atk_source_id = atk_leader_person != nullptr
                        ? atk_leader_person->army_source_settlement_id : -1;
                    if (atk_source_id >= 0) {
                        apply_city_pop_loss(attacker, atk_source_id, cas.attacker_pop_loss);
                    } else if (!attacker.territory.settlements.empty()) {
                        apply_city_pop_loss(attacker, -1, cas.attacker_pop_loss);
                    }
                    sync_military_from_garrisons(ctx, defender);
                    sync_military_from_garrisons(ctx, attacker);

                    defender.economy.treasury = std::max(0.0, defender.economy.treasury + cas.defender_gold_delta);
                    attacker.economy.treasury = std::max(0.0, attacker.economy.treasury + cas.attacker_gold_delta);

                } else {
                    ctx.controlMap[ty][tx] = new_control;
                    defender.economy.treasury = std::max(0.0, defender.economy.treasury - 10.0);
                    attacker.economy.treasury = std::max(0.0, attacker.economy.treasury - 10.0);
                }
                const double atk_loss =
                    cas.attacker_loss + cas.attacker_percent_loss;
                const double def_loss =
                    cas.defender_loss + cas.defender_percent_loss;
                const double atk_ratio = atk_loss / std::max(1.0, field_army);
                const double def_ratio = def_loss / std::max(1.0, defender_force);
                attacker.military.morale = std::max(0.0, std::min(
                    100.0, attacker.military.morale +
                        Balance::MORALE_VICTORY_GAIN - atk_ratio * 10.0));
                defender.military.morale = std::max(0.0,
                    defender.military.morale -
                        (Balance::MORALE_DEFEAT_BASE_LOSS +
                         def_ratio * Balance::MORALE_DEFEAT_LOSS_SCALE));
                attacker_routed = should_rout(field_army, atk_loss,
                                              attacker.military.morale);
                defender_routed = should_rout(defender_force, def_loss,
                                              defender.military.morale);
                const bool enemy_commander_killed =
                    maybe_kill_enemy_commander(ctx, attacker, defender,
                                               atk_ws.commander_person_id,
                                               def_ws.commander_person_id, turn);
                if (defender_routed && !enemy_commander_killed) {
                    defender_commander_captured = capture_commander_by_rout(
                        ctx, defender, attacker,
                        def_ws.commander_person_id, turn);
                }
                if (casualties_computed) {
                    report_battle_deaths(ctx, attacker, defender, cas, true,
                                         enemy_commander_killed,
                                         def_ws.commander_person_id, turn, tx, ty);
                }
            } else {
                defender.won_battle_this_turn = true;
                attacker.lost_battle_this_turn = true;
                defender.last_battle_commander_person_id = def_ws.commander_person_id;
                attacker.last_battle_commander_person_id = atk_ws.commander_person_id;
                war::CasualtyInputs cin;
                cin.attacker_wins = false;
                cin.attacker_army = field_army;
                cin.defender_army = defender_force;
                cin.attacker_morale = in.attacker_morale;
                cin.defender_morale = in.defender_morale;
                if (in.moisture >= 0.70) {
                    cin.attacker_loss_multiplier =
                        Balance::WETLAND_CASUALTY_MULT;
                }
                war::CasualtyResult& cas = battle_cas;
                cas = war::compute_casualties(cin, ctx.global_rng);
                casualties_computed = true;

                const double atk_loss = cas.attacker_loss + cas.attacker_percent_loss;
                const double def_loss = cas.defender_loss + cas.defender_percent_loss;
                if (atk_leader_person != nullptr && atk_leader_person->led_troops > 1e-9) {
                    atk_leader_person->led_troops =
                        std::max(0.0, atk_leader_person->led_troops - atk_loss);
                } else {
                    attacker.military.infantry =
                        std::max(0.0, attacker.military.infantry - atk_loss);
                }
                if (garrison_at_target > 1e-9 || kingdom_has_city_garrisons(defender)) {
                    apply_city_garrison_loss(defender, target_settlement_id, def_loss);
                } else {
                    defender.military.infantry =
                        std::max(0.0, defender.military.infantry - def_loss);
                }
                sync_military_from_garrisons(ctx, defender);
                sync_military_from_garrisons(ctx, attacker);

                attacker.economy.treasury = std::max(0.0, attacker.economy.treasury + cas.attacker_gold_delta);
                defender.economy.treasury = std::max(0.0, defender.economy.treasury + cas.defender_gold_delta);
                const double atk_ratio = atk_loss / std::max(1.0, field_army);
                const double def_ratio = def_loss / std::max(1.0, defender_force);
                defender.military.morale = std::max(0.0, std::min(
                    100.0, defender.military.morale +
                        Balance::MORALE_VICTORY_GAIN - def_ratio * 10.0));
                attacker.military.morale = std::max(0.0,
                    attacker.military.morale -
                        (Balance::MORALE_DEFEAT_BASE_LOSS +
                         atk_ratio * Balance::MORALE_DEFEAT_LOSS_SCALE));
                attacker_routed = should_rout(field_army, atk_loss,
                                              attacker.military.morale);
                defender_routed = should_rout(defender_force, def_loss,
                                              defender.military.morale);
                const bool attacker_commander_killed =
                    maybe_kill_enemy_commander(ctx, defender, attacker,
                                               def_ws.commander_person_id,
                                               atk_ws.commander_person_id, turn);
                if (attacker_routed && !attacker_commander_killed) {
                    attacker_commander_captured = capture_commander_by_rout(
                        ctx, attacker, defender,
                        atk_ws.commander_person_id, turn);
                }
                report_battle_deaths(ctx, attacker, defender, cas, false,
                                     attacker_commander_killed,
                                     atk_ws.commander_person_id, turn, tx, ty);
            }

            const int atk_source_id = atk_leader_person != nullptr
                ? atk_leader_person->army_source_settlement_id : -1;
            if (defender_routed) {
                const int routed_source_id = target_captured
                    ? -1 : target_settlement_id;
                report_rout(ctx, defender, attacker, def_ws.commander_person_id,
                            routed_source_id, defender_force, turn, tx, ty,
                            defender_commander_captured);
                if (combat.attacker_wins && !target_captured &&
                    target_settlement_id >= 0) {
                    Settlement* routed_city =
                        find_city(defender, target_settlement_id);
                    if (routed_city != nullptr) {
                        capture_city_by_rout(ctx, defender, attacker,
                                             *routed_city, turn, &kingdoms);
                        target_captured = true;
                    }
                }
            }
            if (attacker_routed) {
                report_rout(ctx, attacker, defender, atk_ws.commander_person_id,
                            atk_source_id, field_army, turn, tx, ty,
                            attacker_commander_captured);
            }
            if (casualties_computed) {
                const int total_deaths = static_cast<int>(std::llround(
                    battle_cas.attacker_loss + battle_cas.attacker_percent_loss +
                    battle_cas.defender_loss + battle_cas.defender_percent_loss));
                apply_bloody_battle_feedback(
                    ctx, attacker, defender, atk_ws.commander_person_id,
                    def_ws.commander_person_id, total_deaths, turn, tx, ty);
            }

            if (settlement_idx != -1 && !target_captured) {
                Settlement* besieged = find_city(defender, target_settlement_id);
                if (besieged != nullptr) begin_siege(attacker, *besieged, turn);
            }

            Person* battle_hook_person = ctx.find_person(atk_ws.commander_person_id);
            if (battle_hook_person == nullptr) {
                battle_hook_person = ctx.find_person(attacker.ruler.person_id);
            }
            ScriptHooks::trigger_hook("hook_battle_end", ctx, battle_hook_person, &attacker);

            attacker.military.infantry = std::max(0.0, attacker.military.infantry);
            defender.military.infantry = std::max(0.0, defender.military.infantry);
        }
		

		war::ExhaustionInputs ein;
		ein.turn = turn;
		ein.war_start_turn = war.war_state(attacker.id, defender.id).start_turn;
		ein.attacker_army_before = initial_atk_army;
		ein.attacker_army_after = attacker.military.army();
		ein.defender_army_before = initial_def_army;
		ein.defender_army_after = defender.military.army();
		ein.attacker_stability = attacker.politics.stability;
		ein.defender_stability = defender.politics.stability;
		ein.attacker_aggression = attacker.personality.aggression;
		ein.defender_aggression = defender.personality.aggression;
		double delta_exhaustion = war::compute_exhaustion_delta(ein, ctx.global_rng);

		ctx.warStateMatrix[attacker.id][defender.id].exhaustion += delta_exhaustion;
		ctx.warStateMatrix[defender.id][attacker.id].exhaustion += delta_exhaustion;

		ctx.warStateMatrix[attacker.id][defender.id].exhaustion = std::min(100.0, ctx.warStateMatrix[attacker.id][defender.id].exhaustion);
		ctx.warStateMatrix[defender.id][attacker.id].exhaustion = std::min(100.0, ctx.warStateMatrix[defender.id][attacker.id].exhaustion);

		
        attacker.war.timer++;
        defender.war.timer++;
    }

    if (turn % 5 == 0) {
        const bool dedup = optional_feature_enabled("CIV_DEDUP_COURT_REPORTS");
        std::unordered_set<int> reported;
        for (const auto& wp : war_pairs) {
            if (!war.is_at_war(wp.first, wp.second)) continue;
            if (!dedup) {
                append_court_war_report(ctx, kingdoms[wp.first], turn);
                append_court_war_report(ctx, kingdoms[wp.second], turn);
                continue;
            }
            if (reported.insert(wp.first).second) {
                append_court_war_report(ctx, kingdoms[wp.first], turn);
            }
            if (reported.insert(wp.second).second) {
                append_court_war_report(ctx, kingdoms[wp.second], turn);
            }
        }
    }
}
static bool transfer_city_to_besieger(GameContext& ctx, Kingdom& owner,
                                       Kingdom& besieger, Settlement& city,
                                       int turn, std::vector<Kingdom>* kingdoms) {
    int city_id = city.id;
    Position city_pos = city.pos;
    auto it = std::find_if(owner.territory.settlements.begin(),
                           owner.territory.settlements.end(),
                           [city_id](const Settlement& s) { return s.id == city_id; });
    if (it == owner.territory.settlements.end()) return false;
    Settlement moved = *it;
    moved.is_besieged = false;
    moved.besieged_by_kingdom_id = -1;
    moved.siege_start_turn = -1;
    moved.siege_turns = 0;
    moved.siege_initial_population = 0;
    moved.siege_remaining_food = 0.0;
    moved.siege_last_tick_turn = -1;
    moved.is_capital = false;
    moved.garrison = std::max(0.0, moved.garrison * 0.5);
    owner.territory.settlements.erase(it);
    besieger.territory.settlements.push_back(moved);

    const int tile = linear_index(city_pos.x, city_pos.y, WORLD_WIDTH);
    if (owner.territory.tiles.erase(tile) > 0) {
        besieger.territory.tiles.insert(tile);
        ctx.ownerMap[city_pos.y][city_pos.x] = besieger.id;
        ctx.controlMap[city_pos.y][city_pos.x] = 0.5;
        ctx.cultureMap[city_pos.y][city_pos.x] = besieger.culture.values;
    }
    ensure_capital_after_loss(ctx, owner, kingdoms, turn);
    owner.update_cached_effects(ctx);
    besieger.update_cached_effects(ctx);
    CultureWeightSystem::recompute_official(owner);
    CultureWeightSystem::recompute_official(besieger);
    sync_military_from_garrisons(ctx, owner);
    sync_military_from_garrisons(ctx, besieger);

    std::ostringstream text;
    text << "【开城】" << moved.name << " 城内异端与饥民打开城门，"
         << besieger.name << " 接管了这座城市，守军被解除武装。";
    EventRecord event(turn, format_time(turn), EventType::WAR, besieger.id,
                      text.str(), true, city_pos.x, city_pos.y);
    event.involved_kingdom_ids = {owner.id, besieger.id};
    event.parent_event_id = city.siege_parent_event_id;
    ctx.push_global_event(event);
    std::cout << "[" << turn << "] " << text.str() << std::endl;
    return true;
}

static void trigger_siege_crisis(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                                 Kingdom& owner, Kingdom& besieger,
                                 Settlement& city, int turn) {
    const double heresy = CultureWeightSystem::heresy_rate(
        city, owner.politics.religion_type);
    const bool starving = city.siege_remaining_food <= 0.0 ||
        (city.siege_initial_population > 0 &&
         city.population * 2 <= city.siege_initial_population);
    // 长期围城必须有终点，避免无休止的围城循环。
    const int siege_duration = city.siege_start_turn >= 0
        ? turn - city.siege_start_turn : 0;
    const bool collapsed = siege_duration >= 18 ||
        (city.siege_initial_population > 0 &&
         city.population * 3 <= city.siege_initial_population);
    if (collapsed) {
        transfer_city_to_besieger(ctx, owner, besieger, city, turn, &kingdoms);
        return;
    }
    if (heresy > 0.5 && starving) {
        std::uniform_real_distribution<double> roll(0.0, 1.0);
        if (roll(ctx.global_rng) < 0.55) {
            transfer_city_to_besieger(ctx, owner, besieger, city, turn, &kingdoms);
            return;
        }

        Person* sacrifice = nullptr;
        for (Person& person : ctx.persons) {
            if (!person.is_alive || person.kingdom_id != owner.id ||
                person.settlement_id != city.id) continue;
            if (sacrifice == nullptr || (!person.is_commoner && sacrifice->is_commoner) ||
                (person.is_commoner == sacrifice->is_commoner &&
                 person.martial > sacrifice->martial)) {
                sacrifice = &person;
            }
        }
        if (sacrifice != nullptr) {
            const std::string victim = sacrifice->name;
            PersonSystem::mark_person_dead(ctx, sacrifice->id, turn,
                                           "被围城中的市民献祭，以换取开城条件。");
            std::ostringstream text;
            text << "【献祭】" << city.name << " 的饥民将城主 " << victim
                 << " 献给了围城军，只求换取一线生机。";
            EventRecord event(turn, format_time(turn), EventType::POLITICAL, owner.id,
                              text.str(), true, city.pos.x, city.pos.y);
            event.involved_kingdom_ids = {owner.id, besieger.id};
            event.parent_event_id = city.siege_parent_event_id;
            ctx.push_global_event(event);
            std::cout << "[" << turn << "] " << text.str() << std::endl;
            city.siege_remaining_food += 15.0;
            city.siege_turns = 0;
            add_city_issue(city, "献祭城主：" + victim);
            owner.politics.stability = std::max(MIN_STABILITY, owner.politics.stability - 5.0);
            return;
        }
    }

    std::ostringstream text;
    text << "【城内暴动】" << city.name << " 在围城中粮尽，居民冲击粮仓与官署，"
         << "守军士气崩溃。";
    EventRecord event(turn, format_time(turn), EventType::POLITICAL, owner.id,
                      text.str(), true, city.pos.x, city.pos.y);
    event.involved_kingdom_ids = {owner.id, besieger.id};
    event.parent_event_id = city.siege_parent_event_id;
    ctx.push_global_event(event);
    std::cout << "[" << turn << "] " << text.str() << std::endl;
    add_city_issue(city, "城内暴动：围城饥荒引发抢粮");
    city.garrison = std::max(0.0, city.garrison * 0.75);
    city.local_treasury = 0.0;
    city.siege_turns = 0;
    for (Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != owner.id ||
            person.settlement_id != city.id) continue;
        person.pressure = std::min(100.0, person.pressure + 15.0);
    }
    (void)kingdoms;
}

void process_sieges(GameContext& ctx, std::vector<Kingdom>& kingdoms,
                    const WorldData& world, int turn) {
    (void)world;
    for (size_t ki = 0; ki < kingdoms.size(); ++ki) {
        Kingdom& owner = kingdoms[ki];
        if (!owner.alive) continue;
        for (size_t si = 0; si < owner.territory.settlements.size();) {
            Settlement& city = owner.territory.settlements[si];
            if (!city.is_besieged) {
                ++si;
                continue;
            }
            const int besieger_id = city.besieged_by_kingdom_id;
            if (besieger_id < 0 || besieger_id >= static_cast<int>(kingdoms.size()) ||
                besieger_id == owner.id || !kingdoms[besieger_id].alive ||
                owner.id < 0 || owner.id >= static_cast<int>(ctx.warMatrix.size()) ||
                ctx.warMatrix[owner.id][besieger_id] == 0 ||
                !city_touches_kingdom(ctx, city, besieger_id)) {
                lift_siege(city);
                ++si;
                continue;
            }
            if (city.siege_last_tick_turn == turn) {
                ++si;
                continue;
            }
            Kingdom& besieger = kingdoms[besieger_id];
            city.siege_last_tick_turn = turn;
            city.siege_turns++;
            if (city.siege_turns == 1) {
                std::ostringstream text;
                text << "【围城】" << besieger.name << " 包围了 " << owner.name
                     << " 的 " << city.name << "，商路与粮道被切断。";
                EventRecord event(turn, format_time(turn), EventType::WAR, besieger.id,
                                  text.str(), true, city.pos.x, city.pos.y);
                event.involved_kingdom_ids = {owner.id, besieger.id};
                event.parent_event_id =
                    ctx.warStateMatrix[owner.id][besieger.id].parent_event_id;
                const int siege_event_id = ctx.push_global_event(event);
                city.siege_parent_event_id = siege_event_id;
                std::cout << "[" << turn << "] " << text.str() << std::endl;
            }

            const double food_cost = std::max(
                1.0, static_cast<double>(city.population) * 0.12 + city.garrison * 0.05);
            city.siege_remaining_food = std::max(0.0, city.siege_remaining_food - food_cost);
            city.local_treasury = std::max(
                0.0, city.local_treasury - std::max(1.0, city.population * 0.01));
            city.happiness = std::max(0.0, city.happiness - 3.0);
            for (Person& person : ctx.persons) {
                if (!person.is_alive || person.kingdom_id != owner.id ||
                    person.settlement_id != city.id) continue;
                person.pressure = std::min(100.0, person.pressure + 4.0 + city.siege_turns);
            }

            if (city.siege_remaining_food <= 0.0) {
                const int starvation = std::max(
                    1, static_cast<int>(city.population * 0.06));
                city.population = std::max(
                    kBalanceCounts.at(BalanceCountKey::MIN_SETTLEMENT_POP),
                    city.population - starvation);
                add_city_issue(city, "围城饥荒：粮食耗尽，居民开始饿死");
                PersonSystem::add_trauma_to_city(
                    ctx, city.id, "围城饥荒", 18, turn,
                    city.name + " 在围城中粮食耗尽");
                if (city.siege_turns % 3 == 0) {
                    const int before = static_cast<int>(owner.territory.settlements.size());
                    trigger_siege_crisis(ctx, kingdoms, owner, besieger, city, turn);
                    if (static_cast<int>(owner.territory.settlements.size()) < before) {
                        continue;
                    }
                }
            }

            Person* representative = city_representative(ctx, owner, city);
            ScriptHooks::trigger_hook("hook_city_siege", ctx, representative, &owner);
            ++si;
        }
    }
}

static bool join_war_with_person(GameContext& ctx, Kingdom& ally, Kingdom& target,
                                 int turn, int related_kingdom_id) {
    PersonSystem::WarLeader instigator =
        PersonSystem::find_war_instigator(ctx, ally, target, turn);
    if (instigator.person_id < 0) return false;

    ctx.warMatrix[ally.id][target.id] = 1;
    ctx.warMatrix[target.id][ally.id] = 1;
    ctx.warStateMatrix[ally.id][target.id].start_turn = turn;
    ctx.warStateMatrix[target.id][ally.id].start_turn = turn;
    ctx.warStateMatrix[ally.id][target.id].exhaustion = 0.0;
    ctx.warStateMatrix[target.id][ally.id].exhaustion = 0.0;
    ctx.warStateMatrix[ally.id][target.id].offered_peace = false;
    ctx.warStateMatrix[target.id][ally.id].offered_peace = false;
    ctx.warStateMatrix[ally.id][target.id].campaign_progress = 0.0;
    ctx.warStateMatrix[target.id][ally.id].campaign_progress = 0.0;
    ally.war.timer = 0;
    target.war.timer = 0;

    PersonSystem::WarLeader leader = PersonSystem::prepare_war(
        ctx, ally, target, turn, instigator.person_id);
    std::string text = PersonSystem::war_declaration_text(ally, target, leader);
    EventRecord event(turn, format_time(turn), EventType::WAR, ally.id, text, true);
    event.involved_kingdom_ids = {ally.id, target.id};
    if (related_kingdom_id >= 0) event.involved_kingdom_ids.push_back(related_kingdom_id);
    ctx.globalEventLog.push_back(event);
    record_war_declaration(ctx, ally.id, ally.name, target.name, text, turn);
    return true;
}


void ally_join_wars(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (!FeatureToggle::ALLIANCES) return;
    size_t n = kingdoms.size();
    if (n < 2) return;

    WarQueryAdapter war(ctx);

    std::vector<std::pair<int,int>> war_pairs;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            if (war.is_at_war(static_cast<int>(i), static_cast<int>(j))) {
                war_pairs.push_back({static_cast<int>(i), static_cast<int>(j)});
            }
        }
    }

    for (auto& wp : war_pairs) {
        int attacker_id = wp.first;
        int defender_id = wp.second;

        for (int ally_id : kingdoms[defender_id].diplomacy.allies) {
            if (ally_id == attacker_id || ally_id == defender_id) continue;
            if (!kingdoms[ally_id].alive) continue;
            if (war.is_at_war(ally_id, attacker_id)) continue;

            std::uniform_real_distribution<double> prob(0.0, 1.0);
            bool attacker_diff_ideology = false;
            bool ally_same_ideology = false;
            if (ReligionSystem::war_enabled() &&
                kingdoms[attacker_id].official_religion_id >= 0 &&
                kingdoms[defender_id].official_religion_id >= 0 &&
                kingdoms[ally_id].official_religion_id >= 0) {
                attacker_diff_ideology = !ReligionSystem::same_faith(
                    ctx, kingdoms[attacker_id].official_religion_id,
                    kingdoms[defender_id].official_religion_id);
                ally_same_ideology = ReligionSystem::same_faith(
                    ctx, kingdoms[ally_id].official_religion_id,
                    kingdoms[defender_id].official_religion_id);
            } else {
                attacker_diff_ideology = (kingdoms[attacker_id].politics.religion_type !=
                                          kingdoms[defender_id].politics.religion_type);
                ally_same_ideology = (kingdoms[ally_id].politics.religion_type ==
                                      kingdoms[defender_id].politics.religion_type) &&
                                     (kingdoms[ally_id].politics.religion_type == ReligionType::MONOTHEIST ||
                                      kingdoms[ally_id].politics.religion_type == ReligionType::HUMANIST);
            }
            if (attacker_diff_ideology && ally_same_ideology) {
                double bonus_prob = kingdom_has_wonder(kingdoms[defender_id])
                    ? 1.0 : Balance::IDEOLOGY_ALLY_WAR_BONUS_PROB;
                if (prob(ctx.global_rng) < bonus_prob) {
                    join_war_with_person(ctx, kingdoms[ally_id], kingdoms[attacker_id],
                                         turn, defender_id);
                }
            } else {
                if (prob(ctx.global_rng) < kBalanceDefinitions.at(BalanceKey::ALLY_JOIN_WAR_PROB)) {
                    join_war_with_person(ctx, kingdoms[ally_id], kingdoms[attacker_id],
                                         turn, defender_id);
                }
            }
        }

        for (int ally_id : kingdoms[attacker_id].diplomacy.allies) {
            if (ally_id == attacker_id || ally_id == defender_id) continue;
            if (!kingdoms[ally_id].alive) continue;
            if (war.is_at_war(ally_id, defender_id)) continue;

            std::uniform_real_distribution<double> prob(0.0, 1.0);
            if (prob(ctx.global_rng) < kBalanceDefinitions.at(BalanceKey::ALLY_JOIN_WAR_PROB)) {
                join_war_with_person(ctx, kingdoms[ally_id], kingdoms[defender_id],
                                     turn, attacker_id);
            }
        }
    }
}

void check_world_war(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    size_t n = kingdoms.size();
    if (n < WORLD_WAR_MIN_PARTICIPANTS) return;
    WarQueryAdapter war(ctx);
    std::vector<int> participants;
    for (size_t i = 0; i < n; ++i) {
        if (!kingdoms[i].alive) continue;
        for (size_t j = 0; j < n; ++j) {
            if (i != j && war.is_at_war(static_cast<int>(i), static_cast<int>(j))) {
                participants.push_back((int)i);
                break;
            }
        }
    }
    if ((int)participants.size() < WORLD_WAR_MIN_PARTICIPANTS) return;
    constexpr int MIN_WAR_TURNS_FOR_WORLD_WAR = 3;
    for (int pid : participants) {
        for (int other : participants) {
            if (pid == other) continue;
            if (war.is_at_war(pid, other)) {
                int start = war.war_state(pid, other).start_turn;
                if (start == -1 || (turn - start) < MIN_WAR_TURNS_FOR_WORLD_WAR) {
                    return;
                }
            }
        }
    }

    if (!optional_feature_enabled("CIV_EPIC_WAR_RECORDS")) return;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.name == "世界大战") return;
    }

    std::ostringstream names;
    for (size_t i = 0; i < participants.size(); ++i) {
        if (i > 0) names << "、";
        names << kingdoms[participants[i]].name;
    }
    const std::uint64_t seed = narrative_seed(
        turn, participants.front(), static_cast<int>(EventType::WAR), 9);
    std::string text = NarrativeTranslator::get_narrative_random(
        "epic.world_war", seed,
        {{"count", std::to_string(participants.size())},
         {"kingdoms", names.str()},
         {"turn", std::to_string(turn)}});
    if (text == "An event happened.") {
        text = "【世界大战】" + std::to_string(participants.size()) +
               " 个政权被卷入，战火从一条边境烧到整片大陆；史官称之为“世界大战”。";
    }
    EventRecord event(turn, format_time(turn), EventType::WAR,
                      participants.front(), text, true);
    event.name = "世界大战";
    event.involved_kingdom_ids = participants;
    ctx.register_global_event(event);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << event.description << std::endl;
}
std::string apply_surrender_diplomatic_penalty(GameContext& ctx, Kingdom& loser, Kingdom& winner, int turn) {
    (void)turn;
    auto& diplomacy = ctx.diplomacyMatrix;
    DiplomacyQueryAdapter diplo(ctx);
    int loser_id = loser.id, winner_id = winner.id;
    if (loser_id < 0 || loser_id >= (int)diplomacy.size() || winner_id < 0 || winner_id >= (int)diplomacy.size()) return "";
    double penalty = -30.0;
    double new_val = diplo.relation(loser_id, winner_id) + penalty;
    new_val = std::max(kBalanceDefinitions.at(BalanceKey::DIPLOMACY_MIN), std::min(kBalanceDefinitions.at(BalanceKey::DIPLOMACY_MAX), new_val));
    diplomacy[loser_id][winner_id] = new_val;
    diplomacy[winner_id][loser_id] = new_val;
    return NarrativeTranslator::get_narrative_random(
        "war.penalty",
        narrative_seed(turn, loser.id, static_cast<int>(EventType::WAR), 13),
        {{"loser", loser.name}, {"winner", winner.name}});
}
