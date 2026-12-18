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
#include <set>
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
#include "MemoryUtils.h"
#include "DiplomacySystem.h"
#include "CultureWeight.h"
#include "ReligionSystem.h"
#include "PersonSystem.h"
#include "PersonDecisionSystem.h"
#include "NameGenerator.h"
#include "SystemCalc.h"
#include "GlobalState.h"
#include "WarSystem.h"
#include "TechSystem.h"
#include "EventSystem.h"
#include "Common.h"
#include "AIDecision.h"
#include "CultureSystem.h"
#include "contracts/ContractAdapters.h"
#include "EspionageSystem.h"

static int global_international_event_counter = 0;
constexpr int MAX_INTERNATIONAL_EVENTS_PER_TURN = 2;

namespace {

constexpr int kTreatyReviewInterval = 4;   // 每年一次（模拟每回合 3 个月）
constexpr int kTreatyMinAgeForBetrayal = 16;

std::string treaty_place_name(const Kingdom& k) {
    for (const Settlement& s : k.territory.settlements) {
        if (s.is_capital && !s.name.empty()) return s.name;
    }
    if (!k.territory.settlements.empty() && !k.territory.settlements.front().name.empty()) {
        return k.territory.settlements.front().name;
    }
    return k.name.empty() ? std::string("无名之地") : k.name;
}

std::string make_treaty_name(const Kingdom& a, TreatyType type) {
    const std::string place = treaty_place_name(a);
    switch (type) {
        case TreatyType::PEACE: return "《" + place + "停战协定》";
        case TreatyType::ALLIANCE: return "《" + place + "同盟盟约》";
        case TreatyType::TRADE: return "《" + place + "通商条约》";
        case TreatyType::NON_AGGRESSION: return "《" + place + "互不侵犯条约》";
    }
    return "《" + place + "条约》";
}

bool is_high_intensity_memory(const EventRecord& event) {
    if (event.name.empty()) return false;
    if (event.type == EventType::WAR) return true;
    if (event.name.find("大背叛") != std::string::npos) return true;
    return event.description.find("大屠杀") != std::string::npos ||
           event.description.find("尸山") != std::string::npos ||
           event.description.find("血河") != std::string::npos;
}

int select_hawk(GameContext& ctx, const Kingdom& k) {
    int best_id = -1;
    double best = -1e9;
    for (const Person& p : ctx.persons) {
        if (!p.is_alive || p.kingdom_id != k.id || p.id == k.ruler.person_id) continue;
        double score = p.pressure + PersonDecision::preference_value(p, NeedType::POWER) * 2.0;
        if (score > best || (std::abs(score - best) < 1e-9 && (best_id < 0 || p.id < best_id))) {
            best = score;
            best_id = p.id;
        }
    }
    return best_id;
}

double kingdom_power(const Kingdom& k) {
    return k.military.army() + k.total_population() * 0.05 + std::max(0.0, k.economy.treasury) * 0.2;
}

double treaty_betrayal_utility(const GameContext& ctx, const Kingdom& breaker,
                               const Kingdom& victim, const Treaty& treaty, int turn) {
    const double own = kingdom_power(breaker);
    const double other = std::max(1.0, kingdom_power(victim));
    const double ratio = own / other;
    double utility = 0.0;
    if (ratio > 1.50) utility += std::min(0.50, (ratio - 1.50) * 0.35);

    const Person* ruler = ctx.find_person(breaker.ruler.person_id);
    if (ruler != nullptr) {
        utility += std::min(0.30, std::max(0.0, ruler->pressure - 1.5) * 0.05);
        utility += std::max(0.0, PersonDecision::preference_value(*ruler, NeedType::POWER) - 1.0) * 0.08;
        utility += std::max(0.0, 50.0 - ruler->loyalty) * 0.002;
    }
    const double hatred = AIDecision::king_memory_hatred(breaker, victim.id);
    if (hatred < -8.0) utility += std::min(0.55, (-hatred - 8.0) * 0.012);
    if (treaty.trust < 0.0) utility += std::min(0.30, -treaty.trust / 100.0 * 0.30);
    if (treaty.type == TreatyType::ALLIANCE) utility += 0.08;
    // 确定性微扰，避免所有满足条件的国家在同一回合同时背刺。
    utility += static_cast<double>((turn * 17 + breaker.id * 31 + victim.id * 13) % 100) / 1000.0;
    return utility;
}

void apply_forced_treaty_backlash(GameContext& ctx, Kingdom& a, Kingdom& b,
                                  const Treaty& treaty, int turn) {
    const int hawks[2] = {select_hawk(ctx, a), select_hawk(ctx, b)};
    for (int hawk_id : hawks) {
        Person* hawk = ctx.find_person(hawk_id);
        if (hawk == nullptr) continue;
        Kingdom& home = hawk->kingdom_id == a.id ? a : b;
        Kingdom& other = hawk->kingdom_id == a.id ? b : a;
        hawk->pressure += 4.0;
        hawk->loyalty = std::max(0.0, hawk->loyalty - 8.0);
        hawk->kingdom_relations[other.id] -= 18.0;
        hawk->satisfaction[NeedType::SECURITY] =
            std::max(0.0, hawk->satisfaction[NeedType::SECURITY] - 5.0);
        PersonSystem::push_life_event(*hawk,
            std::string("他拒绝承认") + treaty.name + "，认为这是对死者的背叛。");
        EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                          home.id,
                          "【主战派抗命】" + hawk->name + " 拒绝承认" + treaty.name +
                              "，军中暗流涌动。",
                          false);
        event.involved_kingdom_ids = {home.id, other.id};
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << event.description << std::endl;
    }
}

void break_treaties_for_war_internal(GameContext& ctx, Kingdom& aggressor, Kingdom& victim, int turn) {
    for (Treaty& treaty : ctx.active_treaties) {
        if (treaty.breaker_id >= 0) continue;
        const bool pair = (treaty.party_a == aggressor.id && treaty.party_b == victim.id) ||
                          (treaty.party_a == victim.id && treaty.party_b == aggressor.id);
        if (pair) break_treaty(ctx, treaty, aggressor, victim, turn, false);
    }
}

bool has_recent_betrayal(const GameContext& ctx, int a, int b, int turn, int window = 36) {
    for (const Treaty& treaty : ctx.betrayal_history) {
        if (treaty.breaker_id < 0) continue;
        if (treaty.broken_turn < 0 || turn - treaty.broken_turn >= window) continue;
        const bool pair = (treaty.party_a == a && treaty.party_b == b) ||
                          (treaty.party_a == b && treaty.party_b == a);
        if (pair) return true;
    }
    return false;
}

void mark_other_treaties_broken(GameContext& ctx, int breaker_id, int victim_id,
                                int turn, int keep_id) {
    for (Treaty& other : ctx.active_treaties) {
        if (other.id == keep_id || other.breaker_id >= 0) continue;
        const bool pair = (other.party_a == breaker_id && other.party_b == victim_id) ||
                          (other.party_a == victim_id && other.party_b == breaker_id);
        if (!pair) continue;
        other.breaker_id = breaker_id;
        other.broken_turn = turn;
        ctx.betrayal_history.push_back(other);
    }
}

void remove_active_treaty(GameContext& ctx, int a, int b, TreatyType type) {
    ctx.active_treaties.erase(
        std::remove_if(ctx.active_treaties.begin(), ctx.active_treaties.end(),
                       [&](const Treaty& treaty) {
                           if (treaty.breaker_id >= 0 || treaty.type != type) return false;
                           return (treaty.party_a == a && treaty.party_b == b) ||
                                  (treaty.party_a == b && treaty.party_b == a);
                       }),
        ctx.active_treaties.end());
}

}  // namespace

void break_treaties_for_war(GameContext& ctx, Kingdom& aggressor, Kingdom& victim, int turn) {
    break_treaties_for_war_internal(ctx, aggressor, victim, turn);
}

const char* treaty_type_name(TreatyType type) {
    switch (type) {
        case TreatyType::PEACE: return "停战";
        case TreatyType::ALLIANCE: return "同盟";
        case TreatyType::TRADE: return "通商";
        case TreatyType::NON_AGGRESSION: return "互不侵犯";
    }
    return "条约";
}

double compute_treaty_trust(const GameContext& ctx, const Kingdom& a, const Kingdom& b) {
    double trust = 10.0;
    if (a.id >= 0 && b.id >= 0 &&
        a.id < static_cast<int>(ctx.diplomacyMatrix.size()) &&
        b.id < static_cast<int>(ctx.diplomacyMatrix.size())) {
        trust += (ctx.diplomacyMatrix[a.id][b.id] - Balance::DIPLOMACY_NEUTRAL_BASE) * 0.12;
    }

    // 双方国王/将领的旧仇恨会压低条约信任。
    trust += AIDecision::king_memory_hatred(a, b.id) * 0.15;
    trust += AIDecision::king_memory_hatred(b, a.id) * 0.15;

    if (ReligionSystem::enabled() &&
        a.official_religion_id >= 0 && b.official_religion_id >= 0) {
        trust += ReligionSystem::opinion_penalty(
            ctx, a.official_religion_id, b.official_religion_id);
    }

    // Z22 记忆联动：找出双方 NPC 共同记住的高烈度战役。
    std::set<int> a_memories;
    for (const Person& p : ctx.persons) {
        if (!p.is_alive || p.kingdom_id != a.id) continue;
        for (int id : p.memory_event_ids) a_memories.insert(id);
    }
    std::set<int> shared;
    for (const Person& p : ctx.persons) {
        if (!p.is_alive || p.kingdom_id != b.id) continue;
        for (int id : p.memory_event_ids) {
            if (a_memories.find(id) != a_memories.end()) shared.insert(id);
        }
    }
    for (int id : shared) {
        const EventRecord* event = ctx.find_event(id);
        if (event == nullptr || !is_high_intensity_memory(*event)) continue;
        if (event->name.find("大背叛") != std::string::npos) {
            trust -= 50.0;
        } else if (event->primary_kingdom_id == a.id ||
                   event->primary_kingdom_id == b.id) {
            trust -= 24.0;
        } else {
            trust -= 10.0;
        }
    }
    return std::max(-100.0, std::min(100.0, trust));
}

int sign_treaty(GameContext& ctx, Kingdom& a, Kingdom& b, TreatyType type, int turn,
                int duration_turns) {
    if (a.id < 0 || b.id < 0 || a.id == b.id) return -1;
    if (has_recent_betrayal(ctx, a.id, b.id, turn)) return -1;
    const Treaty* existing = ctx.find_active_treaty(a.id, b.id, type);
    if (existing != nullptr && existing->type == type) return existing->id;

    Treaty treaty;
    treaty.type = type;
    treaty.party_a = a.id;
    treaty.party_b = b.id;
    treaty.sign_turn = turn;
    if (duration_turns >= 0) {
        treaty.expire_turn = duration_turns == 0 ? -1 : turn + duration_turns;
    } else {
        switch (type) {
            case TreatyType::PEACE: treaty.expire_turn = turn + 36; break;
            case TreatyType::ALLIANCE: treaty.expire_turn = -1; break;
            case TreatyType::TRADE: treaty.expire_turn = turn + 48; break;
            case TreatyType::NON_AGGRESSION: treaty.expire_turn = turn + 36; break;
        }
    }
    treaty.trust = compute_treaty_trust(ctx, a, b);
    treaty.name = make_treaty_name(a, type);
    const int id = ctx.add_treaty(treaty);
    Treaty* stored = ctx.find_treaty(id);
    if (stored == nullptr) return -1;

    if (type == TreatyType::ALLIANCE &&
        a.id < static_cast<int>(ctx.allianceMatrix.size()) &&
        b.id < static_cast<int>(ctx.allianceMatrix.size())) {
        ctx.allianceMatrix[a.id][b.id] = true;
        ctx.allianceMatrix[b.id][a.id] = true;
    }
    if (type == TreatyType::PEACE &&
        a.id < static_cast<int>(ctx.warMatrix.size()) &&
        b.id < static_cast<int>(ctx.warMatrix.size())) {
        ctx.warMatrix[a.id][b.id] = 0;
        ctx.warMatrix[b.id][a.id] = 0;
    }

    const std::string trust_text = std::to_string(static_cast<int>(stored->trust));
    EventRecord event(turn, format_time(turn), EventType::INTERNATIONAL, a.id,
                      "【缔约】" + a.name + " 与 " + b.name + " 签订了" + stored->name +
                          "（信任 " + trust_text + "）。",
                      true);
    event.name = stored->name;
    event.involved_kingdom_ids = {a.id, b.id};
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << event.description << std::endl;

    if (stored->trust < -10.0) {
        apply_forced_treaty_backlash(ctx, a, b, *stored, turn);
    }
    return id;
}

bool break_treaty(GameContext& ctx, Treaty& treaty, Kingdom& breaker, Kingdom& victim,
                  int turn, bool start_war) {
    if (treaty.breaker_id >= 0 || breaker.id == victim.id) return false;
    if (treaty.party_a != breaker.id && treaty.party_b != breaker.id) return false;

    treaty.breaker_id = breaker.id;
    treaty.broken_turn = turn;
    ctx.betrayal_history.push_back(treaty);

    if (treaty.type == TreatyType::ALLIANCE &&
        breaker.id < static_cast<int>(ctx.allianceMatrix.size()) &&
        victim.id < static_cast<int>(ctx.allianceMatrix.size())) {
        ctx.allianceMatrix[breaker.id][victim.id] = false;
        ctx.allianceMatrix[victim.id][breaker.id] = false;
        breaker.diplomacy.allies.erase(
            std::remove(breaker.diplomacy.allies.begin(), breaker.diplomacy.allies.end(), victim.id),
            breaker.diplomacy.allies.end());
        victim.diplomacy.allies.erase(
            std::remove(victim.diplomacy.allies.begin(), victim.diplomacy.allies.end(), breaker.id),
            victim.diplomacy.allies.end());
    }

    const std::string breaker_person =
        breaker.ruler.name.empty() ? breaker.name : breaker.ruler.name;
    const std::string victim_person =
        victim.ruler.name.empty() ? victim.name : victim.ruler.name;
    const std::string treaty_name =
        treaty.name.empty() ? std::string("《无名条约》") : treaty.name;
    std::string text = "[撕毁条约] " + breaker.name + " 背信弃义，撕毁了与 " +
                       victim.name + " 签订的【" + treaty_name + "】。" +
                       victim_person + " 发誓要让背叛者付出血的代价。";

    EventRecord event(turn, format_time(turn), EventType::INTERNATIONAL, breaker.id,
                      text, true);
    event.name = breaker_person + "_" + victim.name + "_大背叛";
    event.involved_kingdom_ids = {breaker.id, victim.id};
    ctx.register_global_event(event);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << text << std::endl;

    for (Person& person : ctx.persons) {
        if (!person.is_alive || person.kingdom_id != victim.id) continue;
        PersonSystem::remember_event(ctx, person.id, event.id);
        person.kingdom_relations[breaker.id] -= 60.0;
        person.loyalty = std::max(0.0, person.loyalty - 25.0);
        person.satisfaction[NeedType::SECURITY] =
            std::max(0.0, person.satisfaction[NeedType::SECURITY] - 10.0);
        person.pressure += 2.0;
        PersonSystem::add_trauma(ctx, person.id, "被国王背叛", 25, turn,
                                 breaker.name + " 撕毁了与 " + victim.name + " 的盟约");
    }
    const Person* victim_ruler = ctx.find_person(victim.ruler.person_id);
    if (!ctx.globalEventLog.empty()) {
        std::string memory_clause;
        if (victim_ruler != nullptr) {
            memory_clause = PersonSystem::memory_narrative(ctx, *victim_ruler, "betrayal");
        }
        if (memory_clause.empty()) {
            memory_clause = "他永远无法忘记【" + event.name + "】。";
        }
        ctx.globalEventLog.back().description += " " + memory_clause;
    }
    MemoryEvent betrayal_memory(turn, breaker.id, text, -60.0);
    betrayal_memory.target_name = breaker.name;
    victim.ruler.memories.push_back(betrayal_memory);
    trim_ruler_memories(victim);
    for (Commander& commander : victim.military.commanders) {
        if (commander.active) {
            commander.memories.push_back(betrayal_memory);
            trim_commander_memories(commander);
        }
    }
    PersonSystem::append_life_event(ctx, victim.ruler.person_id, text);
    PersonSystem::append_life_event(ctx, breaker.ruler.person_id, text);

    if (start_war) {
        if (breaker.id < static_cast<int>(ctx.warMatrix.size()) &&
            victim.id < static_cast<int>(ctx.warMatrix.size())) {
            ctx.warMatrix[breaker.id][victim.id] = 1;
            ctx.warMatrix[victim.id][breaker.id] = 1;
            ctx.warStateMatrix[breaker.id][victim.id].start_turn = turn;
            ctx.warStateMatrix[victim.id][breaker.id].start_turn = turn;
            ctx.warStateMatrix[breaker.id][victim.id].exhaustion = 0.0;
            ctx.warStateMatrix[victim.id][breaker.id].exhaustion = 0.0;
            ctx.warStateMatrix[breaker.id][victim.id].offered_peace = false;
            ctx.warStateMatrix[victim.id][breaker.id].offered_peace = false;
        }
        breaker.war.timer = 0;
        victim.war.timer = 0;
        breaker.war.peace_timer = 0;
        victim.war.peace_timer = 0;
        breaker.war.total_wars++;
        victim.war.total_wars++;
        EventRecord war_event(turn, format_time(turn), EventType::WAR, breaker.id,
                              "【背刺】" + breaker.name + " 撕毁条约后向 " +
                                  victim.name + " 宣战。",
                              true);
        war_event.involved_kingdom_ids = {breaker.id, victim.id};
        ctx.globalEventLog.push_back(war_event);
        std::cout << "[" << turn << "] " << war_event.description << std::endl;
    }
    mark_other_treaties_broken(ctx, breaker.id, victim.id, turn, treaty.id);
    return true;
}

void review_treaties(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (turn % kTreatyReviewInterval != 0) return;
    for (Treaty& treaty : ctx.active_treaties) {
        if (treaty.breaker_id >= 0) continue;
        if (treaty.expire_turn >= 0 && turn >= treaty.expire_turn) continue;
        Kingdom* a = nullptr;
        Kingdom* b = nullptr;
        for (Kingdom& k : kingdoms) {
            if (k.id == treaty.party_a) a = &k;
            if (k.id == treaty.party_b) b = &k;
        }
        if (a == nullptr || b == nullptr || !a->alive || !b->alive) continue;
        if (turn - treaty.sign_turn < kTreatyMinAgeForBetrayal) continue;
        if (SystemCalc::at_war(ctx, *a, *b)) {
            break_treaty(ctx, treaty, *a, *b, turn, false);
            continue;
        }
        const double utility_a = treaty_betrayal_utility(ctx, *a, *b, treaty, turn);
        const double utility_b = treaty_betrayal_utility(ctx, *b, *a, treaty, turn);
        constexpr double threshold = 0.85;
        if (std::max(utility_a, utility_b) < threshold) continue;
        if (utility_a >= utility_b) {
            break_treaty(ctx, treaty, *a, *b, turn, true);
        } else {
            break_treaty(ctx, treaty, *b, *a, turn, true);
        }
    }
    ctx.active_treaties.erase(
        std::remove_if(ctx.active_treaties.begin(), ctx.active_treaties.end(),
                       [&](const Treaty& treaty) {
                           if (treaty.breaker_id >= 0) return true;
                           if (treaty.expire_turn >= 0 && turn >= treaty.expire_turn) return true;
                           for (const Kingdom& k : kingdoms) {
                               if (!k.alive && (k.id == treaty.party_a || k.id == treaty.party_b)) {
                                   return true;
                               }
                           }
                           return false;
                       }),
        ctx.active_treaties.end());
}

// 从双方各找一个愿意开战、且有影响力的主战者；取 Utility_War 更高的一方。
static bool pick_person_war(GameContext& ctx, Kingdom& a, Kingdom& b, int turn,
                            Kingdom*& aggressor, Kingdom*& victim,
                            PersonSystem::WarLeader& leader) {
    PersonSystem::WarLeader a_leader =
        PersonSystem::find_war_instigator(ctx, a, b, turn);
    PersonSystem::WarLeader b_leader =
        PersonSystem::find_war_instigator(ctx, b, a, turn);
    const bool a_can = a_leader.person_id >= 0;
    const bool b_can = b_leader.person_id >= 0;
    if (!a_can && !b_can) return false;

    if (a_can && (!b_can || a_leader.utility >= b_leader.utility)) {
        aggressor = &a;
        victim = &b;
        leader = a_leader;
    } else {
        aggressor = &b;
        victim = &a;
        leader = b_leader;
    }
    return true;
}

static PersonSystem::WarLeader start_war_with_instigator(
        GameContext& ctx, Kingdom& aggressor, Kingdom& victim, int turn,
        const PersonSystem::WarLeader& instigator) {
    break_treaties_for_war_internal(ctx, aggressor, victim, turn);
    ctx.warMatrix[aggressor.id][victim.id] = 1;
    ctx.warMatrix[victim.id][aggressor.id] = 1;
    ctx.warStateMatrix[aggressor.id][victim.id].start_turn = turn;
    ctx.warStateMatrix[victim.id][aggressor.id].start_turn = turn;
    ctx.warStateMatrix[aggressor.id][victim.id].exhaustion = 0.0;
    ctx.warStateMatrix[victim.id][aggressor.id].exhaustion = 0.0;
    ctx.warStateMatrix[aggressor.id][victim.id].offered_peace = false;
    ctx.warStateMatrix[victim.id][aggressor.id].offered_peace = false;
    aggressor.war.timer = 0;
    victim.war.timer = 0;
    aggressor.war.peace_timer = 0;
    victim.war.peace_timer = 0;
    aggressor.war.total_wars++;
    victim.war.total_wars++;

    PersonSystem::WarLeader leader = PersonSystem::prepare_war(
        ctx, aggressor, victim, turn, instigator.person_id);
    std::string text = PersonSystem::war_declaration_text(aggressor, victim, leader);
    EventRecord event(turn, format_time(turn), EventType::WAR,
                      aggressor.id, text, true);
    event.involved_kingdom_ids = {aggressor.id, victim.id};
    ctx.globalEventLog.push_back(event);
    record_war_declaration(ctx, aggressor.id, aggressor.name, victim.name, text, turn);
    return leader;
}

void update_diplomacy(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    size_t n = kingdoms.size();
    if (n < 2) return;

    review_treaties(ctx, kingdoms, turn);
    WarQueryAdapter war(ctx);

    std::uniform_real_distribution<double> prob(0.0, 1.0);

	// 预先评估各国处境，供宣战/和平决策复用（纯函数，确定性）
	std::vector<AIDecision::Assessment> ai(n);
	for (size_t i = 0; i < n; ++i) if (kingdoms[i].alive) ai[i] = AIDecision::assess(ctx, kingdoms[i]);

    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            Kingdom& a = kingdoms[i];
            Kingdom& b = kingdoms[j];
            if (!a.alive || !b.alive) continue;
            if (!SystemCalc::kingdoms_share_border(ctx, a, b)) continue;

            bool in_war = SystemCalc::at_war(ctx, a, b);

            if (!in_war) {
                if (a.war.peace_timer > 0 || b.war.peace_timer > 0) continue;
                if (FeatureToggle::ALLIANCES && ctx.allianceMatrix[i][j]) continue;

				// 只有国内出现具备影响力的主战者时，才会宣战。
                Kingdom* aggressor_ptr = nullptr;
                Kingdom* victim_ptr = nullptr;
                PersonSystem::WarLeader instigator;
                if (!pick_person_war(ctx, a, b, turn, aggressor_ptr, victim_ptr, instigator)) {
                    continue;
                }
                Kingdom& aggressor = *aggressor_ptr;
                Kingdom& victim = *victim_ptr;
                start_war_with_instigator(ctx, aggressor, victim, turn, instigator);

                // ===== 新增：宣战初期资源损耗 =====
                    a.economy.treasury = std::max(0.0, a.economy.treasury - 50.0);
                    b.economy.treasury = std::max(0.0, b.economy.treasury - 50.0);
                    a.population.food = std::max(0.0, a.population.food - 30.0);
                    b.population.food = std::max(0.0, b.population.food - 30.0);

                    // U2: 被宣战方对侵略方产生 -10 的仇恨（无缘无故被侵犯）
                    {
                        MemoryEvent decl_mem(turn, aggressor.id, aggressor.name + " 无缘无故侵犯了我们", Balance::MEMORY_HATRED_DECLARED);
                        decl_mem.target_name = aggressor.name;
                        victim.ruler.memories.push_back(decl_mem);
                        trim_ruler_memories(victim);
                        for (auto& vc : victim.military.commanders) {
                            if (vc.active) {
                                vc.memories.push_back(decl_mem);
                                trim_commander_memories(vc);
                            }
                        }
                    }

                    // U1: revenge-driven war declaration causal narrative
                    {
                        double hatred_ab = AIDecision::king_memory_hatred(a, b.id);
                        double hatred_ba = AIDecision::king_memory_hatred(b, a.id);
                        const Kingdom* rev_atk = nullptr;
                        const Kingdom* rev_def = nullptr;
                        if (hatred_ab < Balance::MEMORY_REVENGE_HATRED_THRESHOLD) {
                            rev_atk = &a;
                            rev_def = &b;
                        } else if (hatred_ba < Balance::MEMORY_REVENGE_HATRED_THRESHOLD) {
                            rev_atk = &b;
                            rev_def = &a;
                        }
                        if (rev_atk != nullptr) {
                            std::string narr = AIDecision::revenge_war_narrative(*rev_atk, *rev_def);
                            EventRecord rev_event(turn, format_time(turn), EventType::WAR,
                                                  rev_atk->id, narr, true);
                            rev_event.involved_kingdom_ids = { static_cast<int>(i), static_cast<int>(j) };
                            ctx.globalEventLog.push_back(rev_event);
                            std::cout << "[" << turn << "] " << narr << std::endl;
                        }
                    }
            } else {
                // 和平判定
                /*double p_peace = Balance::PEACE_BASE_PROB;
                p_peace += (a.personality.diplomacy + b.personality.diplomacy) * 0.2;
                int max_war_timer = std::max(a.war.timer, b.war.timer);
                p_peace += std::min(0.5, max_war_timer * Balance::WAR_EXHAUSTION_FACTOR);
                p_peace = std::max(0.0, std::min(0.9, p_peace));*/

                // ===== 只有战争持续至少 5 回合才能考虑和平 =====
				if (turn - war.war_state(i, j).start_turn >= 5) {
    				// 计算双方厌战值、军力比、稳定度等
			    	double exhaustion_avg = (war.war_state(i, j).exhaustion + war.war_state(j, i).exhaustion) / 2.0;
			    	// 由效用模型确定性计算和平意愿（军力劣势/稳定度/厌战/性格）
			    	double peace_willingness = AIDecision::peace_willingness(a, b, exhaustion_avg);
	    			// ===== 检查并重置过期的和谈标记（超过5回合自动失效） =====
	    			if (war.war_state(i, j).offered_peace && (turn - war.war_state(i, j).peace_offer_turn > 5)) {
	    			    ctx.warStateMatrix[i][j].offered_peace = false;
	    			    ctx.warStateMatrix[i][j].peace_offer_turn = -1;
	    			}
	    			if (war.war_state(j, i).offered_peace && (turn - war.war_state(j, i).peace_offer_turn > 5)) {
	    			    ctx.warStateMatrix[j][i].offered_peace = false;
	    			    ctx.warStateMatrix[j][i].peace_offer_turn = -1;
	    			}

			    	// 若一方已提出和谈，增加另一方接受概率
			    	if (war.war_state(i, j).offered_peace) peace_willingness += 0.2;
			    	if (war.war_state(j, i).offered_peace) peace_willingness += 0.2;

				    // 和平意愿完全由效用模型决定，无随机抖动
	
	    			if (prob(ctx.global_rng) < peace_willingness) {
	    			    // 达成和平
	   				    ctx.warMatrix[i][j] = 0;
	    			    ctx.warMatrix[j][i] = 0;
	    			    a.war.timer = 0;
	    			    b.war.timer = 0;
	    			    a.war.peace_timer = 40;
	    			    b.war.peace_timer = 40;
	    			    // 清除战争状态
	    			    ctx.warStateMatrix[i][j] = WarState();
	    			    ctx.warStateMatrix[j][i] = WarState();
	    			    sign_treaty(ctx, a, b, TreatyType::PEACE, turn);
	    			    // 原稳定度惩罚等保留
	    			    // ...
	    			} else {
	    			    // 未达成和平，处理“提出和谈”逻辑：若意愿较高但未达成，标记提出和谈（下次对方更容易接受）
	    			    if (peace_willingness > 0.6 && !war.war_state(i, j).offered_peace) {
    			        	ctx.warStateMatrix[i][j].offered_peace = true;
    			        	ctx.warStateMatrix[i][j].peace_offer_turn = turn;
    			    	}
    			    	if (peace_willingness > 0.6 && !war.war_state(j, i).offered_peace) {
    			    	    ctx.warStateMatrix[j][i].offered_peace = true;
    			    	    ctx.warStateMatrix[j][i].peace_offer_turn = turn;
    			    	}
    				}
				}
            }
        }
    }
    // ===== [新增] 检查投降条件 =====
	for (size_t i = 0; i < n; ++i) {
	    for (size_t j = i + 1; j < n; ++j) {
	        if (war.is_at_war(static_cast<int>(i), static_cast<int>(j))) {
	            check_surrender(ctx, kingdoms[i], kingdoms[j], turn, &kingdoms);
	        }
	    }
	}
}
bool has_common_enemy(GameContext& ctx, const Kingdom& a, const Kingdom& b) {
    WarQueryAdapter war(ctx);
    size_t n = static_cast<size_t>(war.kingdom_count());
    for (size_t i = 0; i < n; ++i) {
        if (i == static_cast<size_t>(a.id) || i == static_cast<size_t>(b.id)) continue;
        if (war.is_at_war(a.id, static_cast<int>(i)) && war.is_at_war(b.id, static_cast<int>(i))) {
            return true;
        }
    }
    return false;
}
void update_alliances(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    if (!FeatureToggle::ALLIANCES) return;
    size_t n = kingdoms.size();
    if (n < 2) return;

    WarQueryAdapter war(ctx);

    std::uniform_real_distribution<double> prob(0.0, 1.0);

    // 条约是同盟的唯一事实来源；矩阵只是本回合投影，不能反过来复活旧同盟。
    for (auto& k : kingdoms) {
        k.diplomacy.allies.clear();
        for (size_t j = 0; j < n; ++j) {
            if (j == static_cast<size_t>(k.id)) continue;
            const Treaty* alliance = ctx.find_active_treaty(
                k.id, static_cast<int>(j), TreatyType::ALLIANCE);
            const bool allied = alliance != nullptr;
            ctx.allianceMatrix[k.id][j] = allied;
            ctx.allianceMatrix[j][k.id] = allied;
            if (allied) k.diplomacy.allies.push_back(static_cast<int>(j));
        }
    }

    // 遍历所有王国对
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            Kingdom& a = kingdoms[i];
            Kingdom& b = kingdoms[j];
            if (!a.alive || !b.alive) continue;

            const Treaty* alliance = ctx.find_active_treaty(
                static_cast<int>(i), static_cast<int>(j), TreatyType::ALLIANCE);
            bool currently_allied = alliance != nullptr;
            ctx.allianceMatrix[i][j] = currently_allied;
            ctx.allianceMatrix[j][i] = currently_allied;

            // 若处于战争状态，强制解除联盟
            if (war.is_at_war(static_cast<int>(i), static_cast<int>(j))) {
                if (currently_allied) {
                    ctx.allianceMatrix[i][j] = false;
                    ctx.allianceMatrix[j][i] = false;
                    remove_active_treaty(ctx, a.id, b.id, TreatyType::ALLIANCE);
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 因战争联盟破裂。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = {a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                continue;
            }

            if (currently_allied) {
                // 联盟破裂判定
                double break_prob = Balance::ALLIANCE_BREAK_PROB;
                if (!has_common_enemy(ctx, a, b)) {
                    break_prob += 0.01;
                }
                double sim = cosine_similarity(a.culture.values, b.culture.values);
                if (sim < 0.5) break_prob += 0.01;

                if (prob(ctx.global_rng) < break_prob) {
                    ctx.allianceMatrix[i][j] = false;
                    ctx.allianceMatrix[j][i] = false;
                    remove_active_treaty(ctx, a.id, b.id, TreatyType::ALLIANCE);
                    a.diplomacy.allies.erase(std::remove(a.diplomacy.allies.begin(), a.diplomacy.allies.end(), static_cast<int>(j)), a.diplomacy.allies.end());
                    b.diplomacy.allies.erase(std::remove(b.diplomacy.allies.begin(), b.diplomacy.allies.end(), static_cast<int>(i)), b.diplomacy.allies.end());
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 的联盟破裂。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = {a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
            } else {
                    // 检查意识形态和地缘关系
                    bool same_ideology = (a.politics.religion_type == b.politics.religion_type &&
                                          (a.politics.religion_type == ReligionType::MONOTHEIST ||
                                           a.politics.religion_type == ReligionType::HUMANIST));
                    // 不接壤且不同意识形态，跳过
                    if (!SystemCalc::kingdoms_share_border(ctx, a, b) && !same_ideology) {
                        continue;
                    }
                    // 意识形态一致且外交值达标，直接结盟
                    if (same_ideology && ctx.diplomacyMatrix[i][j] > Balance::IDEOLOGICAL_ALLIANCE_DIPLO_THRESHOLD) {
                        ctx.allianceMatrix[i][j] = true;
                        ctx.allianceMatrix[j][i] = true;
                        a.diplomacy.allies.push_back(static_cast<int>(j));
                        b.diplomacy.allies.push_back(static_cast<int>(i));
                        sign_treaty(ctx, a, b, TreatyType::ALLIANCE, turn);
                        std::ostringstream oss;
                        oss << a.name << " 与 " << b.name << " 缔结意识形态同盟。";
                        EventRecord event(turn, format_time(turn),
                                          EventType::INTERNATIONAL, a.id, oss.str(), true);
                        event.involved_kingdom_ids = {a.id, b.id};
                        ctx.globalEventLog.push_back(event);
                        std::cout << "[" << turn << "] " << oss.str() << std::endl;
                        continue;
                    }
                    // 普通结盟逻辑（接壤或意识形态但外交值不足）
                    double sim = cosine_similarity(a.culture.values, b.culture.values);
                    double culture_score = sim * 0.6;
                    double enemy_score = has_common_enemy(ctx, a, b) ? 0.3 : 0.0;
                    double total_score = culture_score + enemy_score;

                    if (a.politics.has_heresy || b.politics.has_heresy) {
                        total_score *= 0.5;
                    }
                    if (total_score > Balance::ALLIANCE_SCORE_THRESH) {
                        double alliance_prob = std::min(1.0, total_score);
                        if (prob(ctx.global_rng) < alliance_prob) {
                            ctx.allianceMatrix[i][j] = true;
                            ctx.allianceMatrix[j][i] = true;
                            a.diplomacy.allies.push_back(static_cast<int>(j));
                            b.diplomacy.allies.push_back(static_cast<int>(i));
                            sign_treaty(ctx, a, b, TreatyType::ALLIANCE, turn);
                            std::ostringstream oss;
                            oss << a.name << " 与 " << b.name << " 缔结同盟。";
                            EventRecord event(turn, format_time(turn),
                                              EventType::INTERNATIONAL, a.id, oss.str(), true);
                            event.involved_kingdom_ids = {a.id, b.id};
                            ctx.globalEventLog.push_back(event);
                            std::cout << "[" << turn << "] " << oss.str() << std::endl;
                        }
                    }
                }

        }
    }
}
static bool either_has_flag(const Kingdom& a, const Kingdom& b,
                            const std::string& f1, const std::string& f2) {
    return a.has_flag(f1) || a.has_flag(f2) || b.has_flag(f1) || b.has_flag(f2);
}

static bool both_have_flag(const Kingdom& a, const Kingdom& b,
                           const std::string& f1, const std::string& f2) {
    auto one = [&](const Kingdom& k) { return k.has_flag(f1) || k.has_flag(f2); };
    return one(a) && one(b);
}

std::vector<EventWeight> build_event_pool(const Kingdom& a, const Kingdom& b, bool at_war) {
    std::vector<EventWeight> pool;
    if (!at_war) {
        pool = {
            {"heqin", 0.15},
            {"huimeng", 0.10},
            {"trade_agreement", 0.30},
            {"cultural_exchange", 0.25},
            {"spy", 0.10},
            {"border_friction", 0.10},
            {"religious_revival", 0.06},
            {"great_plague", 0.05},
            {"golden_age", 0.05},
            {"migration_wave", 0.04},
            {"alliance_formation", 0.04},
            {"diplomatic_marriage", 0.02}
        };
    } else {
        pool = {
            {"spy", 0.30},
            {"border_friction", 0.70},
            {"religious_revival", 0.10},
            {"great_plague", 0.15},
            {"migration_wave", 0.10},
            {"alliance_formation", 0.15}
        };
    }
    std::vector<EventWeight> filtered;
    filtered.reserve(pool.size());
    for (const auto& ew : pool) {
        bool keep = true;
        if (ew.type == "cultural_exchange") {
            keep = either_has_flag(a, b, "printing", "literate");
        } else if (ew.type == "trade_agreement") {
            keep = either_has_flag(a, b, "banking", "coinage");
        } else if (ew.type == "alliance_formation") {
            keep = either_has_flag(a, b, "organized_religion", "humanism");
        } else if (ew.type == "diplomatic_marriage") {
            keep = both_have_flag(a, b, "scripture", "nationalism");
        }
        if (keep) filtered.push_back(ew);
    }
    return filtered;
}

void process_international_events(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    size_t n = kingdoms.size();
    if (n < 2) return;

    std::uniform_real_distribution<double> prob(0.0, 1.0);
    global_international_event_counter = 0; // 每回合重置

    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            if (global_international_event_counter >= MAX_INTERNATIONAL_EVENTS_PER_TURN * static_cast<int>(n)) {
                return;
            }
            Kingdom& a = kingdoms[i];
            Kingdom& b = kingdoms[j];
            if (!a.alive || !b.alive) continue;

            bool at_war_pair = SystemCalc::at_war(ctx, a, b);

            double base_prob = Balance::INTERNATIONAL_EVENT_BASE;
            if (ctx.allianceMatrix[i][j]) base_prob *= 1.5;
            if (at_war_pair) base_prob *= 0.5;

            if (prob(ctx.global_rng) < base_prob) {
                std::vector<EventWeight> pool = build_event_pool(a, b, at_war_pair);

                double total_weight = 0.0;
                for (const auto& ew : pool) total_weight += ew.weight;
                std::uniform_real_distribution<double> weight_dist(0.0, total_weight);
                double r = weight_dist(ctx.global_rng);
                double cumulative = 0.0;
                std::string chosen;
                for (const auto& ew : pool) {
                    cumulative += ew.weight;
                    if (r <= cumulative) {
                        chosen = ew.type;
                        break;
                    }
                }

                // ---------- 执行事件 ----------
                if (chosen == "heqin") {
                    a.politics.stability = std::min(MAX_STABILITY, a.politics.stability + 10.0);
                    b.politics.stability = std::min(MAX_STABILITY, b.politics.stability + 10.0);
                    if (at_war_pair) {
                        ctx.warMatrix[i][j] = 0;
                        ctx.warMatrix[j][i] = 0;
                    }
                    a.war.peace_timer = 20;
                    b.war.peace_timer = 20;
                    sign_treaty(ctx, a, b, TreatyType::PEACE, turn, 24);
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 通过和亲达成和平。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "huimeng") {
                    if (at_war_pair) {
                        ctx.warMatrix[i][j] = 0;
                        ctx.warMatrix[j][i] = 0;
                    }
                    a.war.peace_timer = 20;
                    b.war.peace_timer = 20;
                    a.politics.stability += 5.0;
                    b.politics.stability += 5.0;
                    sign_treaty(ctx, a, b, TreatyType::NON_AGGRESSION, turn, 24);
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 会盟，互不侵犯。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "trade_agreement") {
                    a.economy.treasury += 20.0;
                    b.economy.treasury += 20.0;
                    sign_treaty(ctx, a, b, TreatyType::TRADE, turn, 48);
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 签订贸易协定。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "cultural_exchange") {
                    a.tech.level = std::min(MAX_TECH_LEVEL, a.tech.level + 0.05);
                    b.tech.level = std::min(MAX_TECH_LEVEL, b.tech.level + 0.05);
                    std::array<double, CULTURE_DIM> exchange_culture{};
                    for (int c = 0; c < CULTURE_DIM; ++c) {
                        exchange_culture[c] =
                            (a.culture.values[c] + b.culture.values[c]) / 2.0;
                    }
                    CultureWeightSystem::blend_local_culture(a, exchange_culture, 0.05);
                    CultureWeightSystem::blend_local_culture(b, exchange_culture, 0.05);
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 进行文化交流。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::INTERNATIONAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "spy") {
                    bool target_a = (prob(ctx.global_rng) < 0.5);
                    Kingdom& target = target_a ? a : b;
                    Kingdom& source = target_a ? b : a;
                    attempt_espionage_mission(ctx, source, target, turn, -1, false);
                }
                else if (chosen == "border_friction") {
                    std::uniform_real_distribution<double> loss(2.0, 8.0);
                    a.military.infantry = std::max(0.0, a.military.infantry - loss(ctx.global_rng));
                    b.military.infantry = std::max(0.0, b.military.infantry - loss(ctx.global_rng));
                    Kingdom* aggressor = nullptr;
                    Kingdom* victim = nullptr;
                    PersonSystem::WarLeader instigator;
                    const bool person_war = !at_war_pair &&
                        pick_person_war(ctx, a, b, turn, aggressor, victim, instigator);
                    if (person_war) {
                        start_war_with_instigator(ctx, *aggressor, *victim, turn, instigator);
                    } else {
                        std::ostringstream oss;
                        oss << a.name << " 与 " << b.name << " 发生边境摩擦。";
                        EventRecord event(turn, format_time(turn),
                                          EventType::INTERNATIONAL, a.id, oss.str(), true);
                        event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                        ctx.globalEventLog.push_back(event);
                        std::cout << "[" << turn << "] " << oss.str() << std::endl;
                    }
                }
                // ===== 新增事件 =====
                else if (chosen == "religious_revival") {
                    a.politics.stability = std::min(MAX_STABILITY, a.politics.stability + 15.0);
                    b.politics.stability = std::min(MAX_STABILITY, b.politics.stability + 15.0);
                    std::array<double, CULTURE_DIM> revival_culture{};
                    for (int c = 0; c < CULTURE_DIM; ++c) {
                        revival_culture[c] =
                            (a.culture.values[c] + b.culture.values[c]) / 2.0;
                    }
                    CultureWeightSystem::blend_local_culture(a, revival_culture, 0.2);
                    CultureWeightSystem::blend_local_culture(b, revival_culture, 0.2);
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 地区宗教复兴，民心凝聚。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::RELIGIOUS, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "great_plague") {
                    // Z21: 国际大瘟疫也必须有冷却，并且只落在双方卫生度最差的
                    // 少数聚落上；否则每场外交事件都会变成两国同时“全国瘟疫”。
                    constexpr int GREAT_PLAGUE_EVENT_ID = 9001;
                    if (event_on_cooldown(GREAT_PLAGUE_EVENT_ID, -1, turn, 200) ||
                        event_on_cooldown(GREAT_PLAGUE_EVENT_ID, a.id, turn, 120) ||
                        event_on_cooldown(GREAT_PLAGUE_EVENT_ID, b.id, turn, 120)) {
                        continue;
                    }
                    mark_event_triggered(GREAT_PLAGUE_EVENT_ID, -1, turn);
                    mark_event_triggered(GREAT_PLAGUE_EVENT_ID, a.id, turn);
                    mark_event_triggered(GREAT_PLAGUE_EVENT_ID, b.id, turn);

                    auto pick_worst_city = [&](Kingdom& k) -> Settlement* {
                        Settlement* worst = nullptr;
                        double worst_sanitation = 1e9;
                        for (Settlement& s : k.territory.settlements) {
                            if (s.plague_timer > 0 || s.plague_cooldown_until > turn) continue;
                            if (s.sanitation < worst_sanitation) {
                                worst_sanitation = s.sanitation;
                                worst = &s;
                            }
                        }
                        return worst;
                    };
                    Settlement* city_a = pick_worst_city(a);
                    Settlement* city_b = pick_worst_city(b);
                    if (city_a != nullptr) {
                        trigger_settlement_plague(ctx, a, *city_a, turn, false);
                    }
                    if (city_b != nullptr) {
                        trigger_settlement_plague(ctx, b, *city_b, turn, false);
                    }

                    a.politics.stability = std::max(MIN_STABILITY, a.politics.stability - 10.0);
                    b.politics.stability = std::max(MIN_STABILITY, b.politics.stability - 10.0);
                    a.economy.treasury = std::max(0.0, a.economy.treasury - 50.0);
                    b.economy.treasury = std::max(0.0, b.economy.treasury - 50.0);
                    const std::string plague_city = city_a != nullptr
                        ? city_a->name
                        : (city_b != nullptr ? city_b->name : a.name);
                    const std::string plague_name =
                        NameGenerator::generate_epic_event_name("", plague_city, "plague");
                    std::ostringstream oss;
                    oss << "【" << plague_name << "】大瘟疫席卷 "
                        << a.name << " 与 " << b.name << "，人口锐减。";
                    if (city_a != nullptr) oss << "（" << a.name << " 的 " << city_a->name;
                    if (city_b != nullptr) {
                        oss << (city_a != nullptr ? "、" : "（") << b.name << " 的 " << city_b->name;
                    }
                    if (city_a != nullptr || city_b != nullptr) oss << " 沦为疫城）";
                    EventRecord event(turn, format_time(turn),
                                      EventType::DISASTER, -1, oss.str(), true);
                    event.name = plague_name;
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.register_global_event(event);
                    if (city_a != nullptr) {
                        PersonSystem::remember_event_for_settlement(ctx, city_a->id, event.id);
                    }
                    if (city_b != nullptr) {
                        PersonSystem::remember_event_for_settlement(ctx, city_b->id, event.id);
                    }
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "golden_age") {
                    a.tech.level = std::min(MAX_TECH_LEVEL, a.tech.level + 0.2);
                    b.tech.level = std::min(MAX_TECH_LEVEL, b.tech.level + 0.2);
                    a.economy.treasury += 100.0;
                    b.economy.treasury += 100.0;
                    a.politics.stability = std::min(MAX_STABILITY, a.politics.stability + 10.0);
                    b.politics.stability = std::min(MAX_STABILITY, b.politics.stability + 10.0);
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 迎来黄金时代，繁荣昌盛。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::ECONOMIC, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "migration_wave") {
                    int migrants_a = 20 + std::uniform_int_distribution<int>(0, 30)(ctx.global_rng);
                    int migrants_b = 20 + std::uniform_int_distribution<int>(0, 30)(ctx.global_rng);
                    if (!a.territory.settlements.empty()) {
                        int per = migrants_a / a.territory.settlements.size();
                        for (auto& s : a.territory.settlements) s.population += per;
                    }
                    if (!b.territory.settlements.empty()) {
                        int per = migrants_b / b.territory.settlements.size();
                        for (auto& s : b.territory.settlements) s.population += per;
                    }
                    a.politics.stability = std::max(MIN_STABILITY, a.politics.stability - 5.0);
                    b.politics.stability = std::max(MIN_STABILITY, b.politics.stability - 5.0);
                    std::ostringstream oss;
                    oss << "移民潮涌入 " << a.name << " 与 " << b.name << "，人口增加但社会动荡。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::MIGRATION, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }
                else if (chosen == "alliance_formation") {
                    if (!ctx.allianceMatrix[a.id][b.id]) {
                        ctx.allianceMatrix[a.id][b.id] = true;
                        ctx.allianceMatrix[b.id][a.id] = true;
                        a.diplomacy.allies.push_back(b.id);
                        b.diplomacy.allies.push_back(a.id);
                        sign_treaty(ctx, a, b, TreatyType::ALLIANCE, turn);
                        std::ostringstream oss;
                        oss << a.name << " 与 " << b.name << " 响应国际倡议，缔结同盟。";
                        EventRecord event(turn, format_time(turn),
                                          EventType::INTERNATIONAL, a.id, oss.str(), true);
                        event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                        ctx.globalEventLog.push_back(event);
                        std::cout << "[" << turn << "] " << oss.str() << std::endl;
                    }
                }
                else if (chosen == "diplomatic_marriage") {
                    a.politics.stability = std::min(MAX_STABILITY, a.politics.stability + 15.0);
                    b.politics.stability = std::min(MAX_STABILITY, b.politics.stability + 15.0);
                    if (at_war_pair) {
                        ctx.warMatrix[i][j] = 0;
                        ctx.warMatrix[j][i] = 0;
                        a.war.peace_timer = 30;
                        b.war.peace_timer = 30;
                    }
                    sign_treaty(ctx, a, b, TreatyType::NON_AGGRESSION, turn, 36);
                    std::ostringstream oss;
                    oss << a.name << " 与 " << b.name << " 通过政治联姻巩固关系。";
                    EventRecord event(turn, format_time(turn),
                                      EventType::POLITICAL, a.id, oss.str(), true);
                    event.involved_kingdom_ids = std::vector<int>{a.id, b.id};
                    ctx.globalEventLog.push_back(event);
                    std::cout << "[" << turn << "] " << oss.str() << std::endl;
                }

                global_international_event_counter++;
            }
        }
    }
}
void process_strong_aid(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    const size_t n = kingdoms.size();
    if (n < 2) return;

    // 每王国每回合最多援助一次
    std::unordered_set<int> aided_this_turn;

    // 随机打乱顺序，让不同的王国有机会先行动
    std::vector<int> indices;
    for (size_t i = 0; i < n; ++i) {
        if (kingdoms[i].alive) indices.push_back(static_cast<int>(i));
    }
    std::shuffle(indices.begin(), indices.end(), ctx.global_rng);

    for (int aid_id : indices) {
        Kingdom& donor = kingdoms[aid_id];
        if (!donor.alive) continue;
        // 条件：有效外交属性 > 0.7，且资源充足
        if (donor.effective_diplomacy() <= 0.7) continue;
        if (donor.economy.treasury < 2000.0 || donor.population.food < 2000.0) continue;
        // 本回合已援助过？跳过
        if (aided_this_turn.count(donor.id)) continue;

        // 寻找合适的受援国：稳定度 < 40 或处于战争状态，且与捐助国接壤或文化相似
        std::vector<int> candidates;
        for (size_t j = 0; j < n; ++j) {
            if (j == static_cast<size_t>(donor.id)) continue;
            Kingdom& recipient = kingdoms[j];
            if (!recipient.alive) continue;
            // 受援国必须满足条件：稳定度低或正在战争
            if (recipient.politics.stability >= 40.0 &&
                !SystemCalc::kingdom_at_war(ctx, recipient)) continue;
            // 检查是否接壤（简单边界检查）
            if (!SystemCalc::kingdoms_share_border(ctx, donor, recipient)) continue;
            // 文化相似度（可放宽）
            double sim = cosine_similarity(donor.culture.values, recipient.culture.values);
            if (sim < 0.3) continue; // 文化差异太大，不援助
            candidates.push_back(static_cast<int>(j));
        }

        if (candidates.empty()) continue;

        // 随机选择一个受援国
        std::uniform_int_distribution<size_t> dist(0, candidates.size() - 1);
        int rec_id = candidates[dist(ctx.global_rng)];
        Kingdom& recipient = kingdoms[rec_id];

        // 执行援助：捐助方支付，受援方获得
        double gold_give = 200.0;
        double food_give = 100.0;
        // 检查捐助方是否能支付（可能有其他消耗，再检查一次）
        if (donor.economy.treasury < gold_give || donor.population.food < food_give) continue;

        donor.economy.treasury -= gold_give;
        donor.population.food -= food_give;
        recipient.economy.treasury += 100.0;
        recipient.population.food += 50.0;
        recipient.politics.stability = std::min(MAX_STABILITY, recipient.politics.stability + 10.0);
        // U1: aid recipient remembers gratitude toward the donor
        {
            MemoryEvent aid_mem(turn, donor.id, "", 10.0);
            aid_mem.target_name = donor.name;
            recipient.ruler.memories.push_back(aid_mem);
            trim_ruler_memories(recipient);
        }

        // 记录事件
        std::ostringstream oss;
        oss << donor.name << " 向 " << recipient.name << " 提供援助（金币" << gold_give
            << "，食物" << food_give << "），" << recipient.name << " 稳定度提升。";
        EventRecord event(turn, format_time(turn), EventType::INTERNATIONAL,
                          donor.id, oss.str(), true);
        event.involved_kingdom_ids = {donor.id, rec_id};
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;

        // 标记本回合已援助
        aided_this_turn.insert(donor.id);
    }
}

void update_diplomacy_values(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    size_t n = kingdoms.size();
    // CR-4: 屠城者的“文明之敌”状态对所有存活国家生效，不限邻国。
    for (size_t i = 0; i < n; ++i) {
        if (!kingdoms[i].alive) continue;
        for (size_t j = i + 1; j < n; ++j) {
            if (!kingdoms[j].alive) continue;
            if (kingdoms[i].massacre_notoriety_until <= turn &&
                kingdoms[j].massacre_notoriety_until <= turn) {
                continue;
            }
            double& forward = ctx.diplomacyMatrix[i][j];
            double& reverse = ctx.diplomacyMatrix[j][i];
            const double value = std::max(
                Balance::DIPLOMACY_MIN,
                forward - Balance::MASSACRE_NOTORIETY_DECAY);
            forward = value;
            reverse = value;
        }
    }
    for (size_t i = 0; i < n; ++i) {
        if (!kingdoms[i].alive) continue;
        for (size_t j = i + 1; j < n; ++j) {
            if (!kingdoms[j].alive) continue;
            if (!SystemCalc::kingdoms_share_border(ctx, kingdoms[i], kingdoms[j])) continue;
            double delta = 0.0;
            if (SystemCalc::at_war(ctx, kingdoms[i], kingdoms[j]))
                delta = Balance::DIPLOMACY_WAR_PENALTY;
            else if (ctx.allianceMatrix[i][j])
                delta = Balance::DIPLOMACY_ALLIANCE_BONUS;
            else
                delta = Balance::DIPLOMACY_NEUTRAL_CHANGE;
            ReligionType ra = kingdoms[i].politics.religion_type;
            ReligionType rb = kingdoms[j].politics.religion_type;
            if (ra == rb) delta += 0.5;
            bool a_mono = (ra == ReligionType::MONOTHEIST);
            bool b_mono = (rb == ReligionType::MONOTHEIST);
            bool a_human = (ra == ReligionType::HUMANIST);
            bool b_human = (rb == ReligionType::HUMANIST);
            if ((a_mono && b_human) || (b_mono && a_human)) delta -= 1.0;

            bool a_pagan_poly = (ra == ReligionType::PAGAN || ra == ReligionType::POLYTHEIST);
            bool b_pagan_poly = (rb == ReligionType::PAGAN || rb == ReligionType::POLYTHEIST);
            if ((a_mono && b_pagan_poly) || (b_mono && a_pagan_poly)) delta -= 0.5;
            if (ra == ReligionType::HUMANIST && rb == ReligionType::HUMANIST) delta += 0.5;
            bool a_orthodox = (ra == ReligionType::MONOTHEIST && !kingdoms[i].politics.has_heresy);
            bool b_orthodox = (rb == ReligionType::MONOTHEIST && !kingdoms[j].politics.has_heresy);
            bool a_heretic = (ra == ReligionType::MONOTHEIST && kingdoms[i].politics.has_heresy);
            bool b_heretic = (rb == ReligionType::MONOTHEIST && kingdoms[j].politics.has_heresy);
            if ((a_orthodox && b_heretic) || (b_orthodox && a_heretic)) delta -= 2.0;
            double new_val = ctx.diplomacyMatrix[i][j] + delta;
            new_val = std::max(Balance::DIPLOMACY_MIN, std::min(Balance::DIPLOMACY_MAX, new_val));
            ctx.diplomacyMatrix[i][j] = new_val;
            ctx.diplomacyMatrix[j][i] = new_val;  // 外交矩阵保持对称

            bool mono_humanist = (ra == ReligionType::MONOTHEIST && rb == ReligionType::HUMANIST) ||
                                 (ra == ReligionType::HUMANIST && rb == ReligionType::MONOTHEIST);
            if (mono_humanist && new_val < Balance::IDEOLOGY_WAR_DECL_THRESHOLD && !ctx.warMatrix[i][j]) {
                Kingdom* aggressor = nullptr;
                Kingdom* victim = nullptr;
                PersonSystem::WarLeader instigator;
                if (pick_person_war(ctx, kingdoms[i], kingdoms[j], turn,
                                    aggressor, victim, instigator)) {
                    start_war_with_instigator(ctx, *aggressor, *victim, turn, instigator);
                }
            }

        }
    }
}
void adjust_tax_rate(GameContext& ctx, Kingdom& k) {
    PoliticsState& p = k.politics;
    if (p.pending_tax_required > 0) return;
    if (p.stability < 30.0 || p.cohesion < 30.0) return;

    double desired = p.tax_rate;
    if (k.economy.treasury < Balance::TAX_LOW_GOLD_THRESHOLD &&
        p.tax_rate < Balance::TAX_MAX_RATE) {
        desired = std::min(Balance::TAX_MAX_RATE,
                           p.tax_rate + Balance::TAX_INCREASE_STEP);
    } else if (k.economy.treasury > Balance::TAX_HIGH_GOLD_THRESHOLD &&
               p.tax_rate > Balance::TAX_MIN_RATE) {
        desired = std::max(Balance::TAX_MIN_RATE,
                           p.tax_rate - Balance::TAX_DECREASE_STEP);
    }
    if (std::abs(desired - p.tax_rate) < 1e-9) return;

    // 税收立即按新税率征收；进度条记录新税制在地方落实的过程。
    p.pending_tax_old_rate = p.tax_rate;
    p.tax_rate = desired;
    p.pending_tax_rate = desired;
    p.pending_tax_required =
        Balance::DECREE_MIN_TURNS +
        ((ctx.current_turn + k.id) % (Balance::DECREE_MAX_TURNS - Balance::DECREE_MIN_TURNS + 1));
    p.pending_tax_turns = p.pending_tax_required;

    // 只在税率触及上下限时记录事件，避免每两回合刷屏。
    const bool major_reform =
        desired >= Balance::TAX_MAX_RATE - 1e-9 ||
        desired <= Balance::TAX_MIN_RATE + 1e-9;
    if (!major_reform || ctx.current_turn % 20 != 0) return;

    std::ostringstream oss;
    oss << "【税制改革】" << k.name << " 开始调整税率至 "
        << std::fixed << std::setprecision(2) << desired << "，预计 "
        << p.pending_tax_required << " 回合完成落实。";
    EventRecord event(ctx.current_turn, format_time(ctx.current_turn),
                      EventType::POLITICAL, k.id, oss.str(), false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << ctx.current_turn << "] " << oss.str() << std::endl;
}
