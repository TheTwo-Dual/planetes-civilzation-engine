#include "FactionSystem.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "Common.h"
#include "Faction.h"
#include "FactionNameGenerator.h"
#include "FactionRng.h"
#include "ReligionData.h"
#include "ReligionSystem.h"
#include "TradeState.h"

namespace FactionSystem {

namespace {

constexpr int kEvalInterval = 10;
constexpr int kMinFormationTurn = 10;
constexpr int kMaxFactions = 5;
constexpr int kMinCoreMembers = 3;
constexpr int kMaxCoreMembers = 10;
constexpr int kMaxClients = 2;
constexpr double kEdgeMin = 0.55;
constexpr double kJoinMin = 0.60;
constexpr double kExitMax = 0.45;
constexpr int kHysteresisEvals = 2;
constexpr double kWarPenalty = 0.80;
constexpr double kBetrayalPenalty = 0.30;
constexpr double kMassacrePenalty = 0.20;
constexpr int kBetrayalWindow = 40;
constexpr double kCohesionMin = 0.50;
constexpr double kDissolveCohesion = 0.35;
constexpr int kDissolveEvals = 2;
constexpr double kLeaderChallengeRatio = 1.25;
constexpr double kLeaderPowerFloor = 0.20;
constexpr int kReformCooldown = 20;
constexpr int kExitCooldown = 20;
constexpr int kMaxEventsPerTurn = 2;
constexpr double kAnchorMergeAffinity = 0.70;
// The five formation signals are sparse in the early world. Keep the
// documented 0.60/0.55 thresholds and calibrate the raw affinity scale here.
constexpr double kAffinityScale = 1.85;

struct Metrics {
    int kingdom_id = -1;
    double economy_norm = 0.0;
    double military_norm = 0.0;
    double tech_norm = 0.0;
    double prestige_norm = 0.0;
    double centrality_norm = 0.0;
    double power = 0.0;
    double power_share = 0.0;
    bool edge = false;
};

struct WorldView {
    const std::vector<Kingdom>* kingdoms = nullptr;
    std::map<int, Metrics> metrics;
    std::map<int, std::set<int>> allies;
    std::map<int, std::set<int>> trade_partners;
    std::map<int, Goods> goods;
    double total_power = 0.0;
    double max_power = 0.0;
};

struct EventBudget {
    int count = 0;
    std::map<int, std::string> last_by_faction;
};

double clamp01(double value) {
    return std::max(0.0, std::min(1.0, value));
}

const Kingdom* find_kingdom(const std::vector<Kingdom>& kingdoms, int id) {
    for (const Kingdom& kingdom : kingdoms) {
        if (kingdom.id == id) return &kingdom;
    }
    return nullptr;
}

Kingdom* find_kingdom(std::vector<Kingdom>& kingdoms, int id) {
    for (Kingdom& kingdom : kingdoms) {
        if (kingdom.id == id) return &kingdom;
    }
    return nullptr;
}

const Metrics* find_metrics(const WorldView& world, int id) {
    auto it = world.metrics.find(id);
    return it == world.metrics.end() ? nullptr : &it->second;
}

bool matrix_value(const std::vector<std::vector<int>>& matrix, int a, int b) {
    if (a < 0 || b < 0) return false;
    if (a >= static_cast<int>(matrix.size())) return false;
    if (b >= static_cast<int>(matrix[a].size())) return false;
    return matrix[a][b] != 0;
}

bool alliance_value(const GameContext& ctx, int a, int b) {
    if (a < 0 || b < 0) return false;
    if (a >= static_cast<int>(ctx.allianceMatrix.size())) return false;
    if (b >= static_cast<int>(ctx.allianceMatrix[a].size())) return false;
    return ctx.allianceMatrix[a][b];
}

bool at_war(const GameContext& ctx, int a, int b) {
    return a != b && matrix_value(ctx.warMatrix, a, b);
}

int dominant_good(const Goods& goods) {
    if (goods.food <= 0.0 && goods.metal <= 0.0 && goods.wood <= 0.0) return -1;
    if (goods.food >= goods.metal && goods.food >= goods.wood) return 0;
    if (goods.metal >= goods.wood) return 1;
    return 2;
}

double trade_link(const GameContext& ctx, int a, int b) {
    int count = 0;
    for (const TradeLane& lane : ctx.trade.routes) {
        if (lane.status != RouteStatus::Active) continue;
        if ((lane.from_kingdom == a && lane.to_kingdom == b) ||
            (lane.from_kingdom == b && lane.to_kingdom == a)) {
            ++count;
        }
    }
    return std::min(1.0, static_cast<double>(count) / 2.0);
}

double jaccard(const std::set<int>& a, const std::set<int>& b) {
    if (a.empty() && b.empty()) return 0.0;
    int intersection = 0;
    for (int value : a) {
        if (b.count(value) != 0) ++intersection;
    }
    const int union_size = static_cast<int>(a.size() + b.size()) - intersection;
    return union_size <= 0 ? 0.0 : static_cast<double>(intersection) / union_size;
}

std::set<int> enemy_set(const GameContext& ctx, int id) {
    std::set<int> result;
    for (int other = 0; other < static_cast<int>(ctx.warMatrix.size()); ++other) {
        if (other != id && matrix_value(ctx.warMatrix, id, other)) {
            result.insert(other);
        }
    }
    return result;
}

double religion_affinity(const GameContext& ctx, const Kingdom& a,
                         const Kingdom& b) {
    const ReligionInstance* ia =
        ReligionSystem::find_instance(ctx, a.official_religion_id);
    const ReligionInstance* ib =
        ReligionSystem::find_instance(ctx, b.official_religion_id);
    if (ia != nullptr && ib != nullptr) {
        if (a.official_religion_id == b.official_religion_id) return 1.0;
        if (ia->family == ib->family) return 0.70;
        const double gap = clamp01(ReligionData::distance(ia->doctrine,
                                                          ib->doctrine));
        return clamp01(0.20 + 0.30 * (1.0 - gap));
    }
    if (ia == nullptr && ib == nullptr) {
        return a.politics.religion_type == b.politics.religion_type ? 0.70 : 0.20;
    }
    return 0.50;
}

double government_affinity(GovernmentType a, GovernmentType b) {
    const int gap = std::abs(static_cast<int>(a) - static_cast<int>(b));
    if (gap == 0) return 1.0;
    if (gap == 1) return 0.55;
    return 0.10;
}

double culture_similarity(const Kingdom& a, const Kingdom& b) {
    double distance = 0.0;
    for (int i = 0; i < CULTURE_DIM; ++i) {
        distance += std::abs(a.culture.values[i] - b.culture.values[i]);
    }
    return clamp01(1.0 - distance / static_cast<double>(CULTURE_DIM));
}

double hegemony_threat(const WorldView& world, int a, int b) {
    double external_max = 0.0;
    for (const auto& entry : world.metrics) {
        if (entry.first == a || entry.first == b) continue;
        external_max = std::max(external_max, entry.second.power);
    }
    const Metrics* ma = find_metrics(world, a);
    const Metrics* mb = find_metrics(world, b);
    const double local = std::max(ma == nullptr ? 0.0 : ma->power,
                                  mb == nullptr ? 0.0 : mb->power);
    if (local <= 1e-9) return 0.0;
    return clamp01((external_max / local - 1.0) / 2.0);
}

double betrayal_penalty(const GameContext& ctx, int a, int b, int turn) {
    for (const Treaty& treaty : ctx.active_treaties) {
        if (treaty.breaker_id < 0 || treaty.broken_turn < 0) continue;
        if (turn - treaty.broken_turn > kBetrayalWindow) continue;
        const bool pair = (treaty.party_a == a && treaty.party_b == b) ||
                          (treaty.party_a == b && treaty.party_b == a);
        if (pair && (treaty.breaker_id == a || treaty.breaker_id == b)) {
            return kBetrayalPenalty;
        }
    }
    return 0.0;
}

double religious_exclusivity_penalty(const GameContext& ctx, const Kingdom& a,
                                     const Kingdom& b) {
    const ReligionInstance* ia =
        ReligionSystem::find_instance(ctx, a.official_religion_id);
    const ReligionInstance* ib =
        ReligionSystem::find_instance(ctx, b.official_religion_id);
    if (ia == nullptr || ib == nullptr || ia->family == ib->family) return 0.0;
    const double exclusivity = (ia->doctrine[1] + ib->doctrine[1]) * 0.5;
    return 0.15 * clamp01(exclusivity);
}

double pair_affinity(const GameContext& ctx, const WorldView& world, int a,
                     int b, int turn) {
    if (a == b) return 1.0;
    if (world.kingdoms == nullptr) return 0.0;
    const Kingdom* ka = find_kingdom(*world.kingdoms, a);
    const Kingdom* kb = find_kingdom(*world.kingdoms, b);
    if (ka == nullptr || kb == nullptr || !ka->alive || !kb->alive) return 0.0;

    const double ideology = 0.45 * culture_similarity(*ka, *kb) +
                            0.35 * religion_affinity(ctx, *ka, *kb) +
                            0.20 * government_affinity(ka->politics.gov_type,
                                                        kb->politics.gov_type);

    const double trade = trade_link(ctx, a, b);
    const auto goods_a = world.goods.find(a);
    const auto goods_b = world.goods.find(b);
    double complementarity = 0.30;
    if (goods_a != world.goods.end() && goods_b != world.goods.end()) {
        const int da = dominant_good(goods_a->second);
        const int db = dominant_good(goods_b->second);
        if (da >= 0 && db >= 0 && da != db) complementarity = 1.0;
    }
    int shared_market = 0;
    const auto partners_a = world.trade_partners.find(a);
    const auto partners_b = world.trade_partners.find(b);
    if (partners_a != world.trade_partners.end() &&
        partners_b != world.trade_partners.end()) {
        for (int partner : partners_a->second) {
            if (partners_b->second.count(partner) != 0) ++shared_market;
        }
    }
    const double common_interest = 0.50 * trade + 0.30 * complementarity +
                                   0.20 * std::min(1.0, shared_market / 2.0);

    const double common_enemy = jaccard(enemy_set(ctx, a), enemy_set(ctx, b));
    const double threat = hegemony_threat(world, a, b);

    double alliance_seed = 0.0;
    if (alliance_value(ctx, a, b)) {
        alliance_seed = 1.0;
    } else {
        const auto allies_a = world.allies.find(a);
        const auto allies_b = world.allies.find(b);
        if (allies_a != world.allies.end() && allies_b != world.allies.end()) {
            for (int ally : allies_a->second) {
                if (allies_b->second.count(ally) != 0) {
                    alliance_seed = 0.50;
                    break;
                }
            }
        }
    }

    double value = 0.30 * ideology + 0.25 * common_interest +
                   0.20 * common_enemy + 0.15 * threat +
                   0.10 * alliance_seed;
    if (at_war(ctx, a, b)) value -= kWarPenalty;
    value -= betrayal_penalty(ctx, a, b, turn);
    if (ka->massacre_notoriety_until > turn ||
        kb->massacre_notoriety_until > turn) {
        value -= kMassacrePenalty;
    }
    value -= religious_exclusivity_penalty(ctx, *ka, *kb);
    return clamp01(value * kAffinityScale);
}

double average_affinity(const GameContext& ctx, const WorldView& world,
                        const Faction& faction, int kingdom_id, int turn,
                        bool voting_only) {
    double total = 0.0;
    int count = 0;
    for (const FactionMember& member : faction.members) {
        if (member.kingdom_id == kingdom_id) continue;
        if (voting_only && member.role == FactionRole::CLIENT) continue;
        total += pair_affinity(ctx, world, kingdom_id, member.kingdom_id, turn);
        ++count;
    }
    return count == 0 ? 0.0 : total / count;
}

double expected_benefit(const GameContext& ctx, const WorldView& world, int a,
                        int b, int turn) {
    (void)turn;
    const double trade = trade_link(ctx, a, b);
    const double common_enemy = jaccard(enemy_set(ctx, a), enemy_set(ctx, b));
    return clamp01(0.50 * trade + 0.30 * common_enemy +
                   0.20 * hegemony_threat(world, a, b));
}

double join_score(const GameContext& ctx, const WorldView& world,
                  const Faction& faction, int applicant, int turn) {
    const FactionMember* leader = FactionUtil::find_member(
        faction, faction.leader_kingdom_id);
    const double leader_affinity =
        leader == nullptr ? 0.0
                          : pair_affinity(ctx, world, applicant,
                                          leader->kingdom_id, turn);
    const double average =
        average_affinity(ctx, world, faction, applicant, turn, true);
    const double benefit = expected_benefit(
        ctx, world, applicant, faction.leader_kingdom_id, turn);
    return clamp01(0.50 * leader_affinity + 0.30 * average + 0.20 * benefit);
}

double exit_score(const GameContext& ctx, const WorldView& world,
                  const Faction& faction, const FactionMember& member, int turn) {
    const double average =
        average_affinity(ctx, world, faction, member.kingdom_id, turn, true);
    const double trade = trade_link(ctx, member.kingdom_id,
                                    faction.leader_kingdom_id);
    const double enemy = jaccard(enemy_set(ctx, member.kingdom_id),
                                 enemy_set(ctx, faction.leader_kingdom_id));
    const double net_benefit = clamp01(0.50 + 0.50 * trade - 0.50 * enemy);
    return clamp01(0.55 * average + 0.25 * member.loyalty +
                   0.20 * net_benefit);
}

int voting_member_count(const Faction& faction) {
    int count = 0;
    for (const FactionMember& member : faction.members) {
        if (member.role == FactionRole::LEADER ||
            member.role == FactionRole::CORE) {
            ++count;
        }
    }
    return count;
}

int client_count(const Faction& faction) {
    return FactionUtil::count_role(faction, FactionRole::CLIENT);
}

bool leader_usable(const Kingdom& kingdom) {
    return kingdom.alive && !kingdom.is_vassal &&
           kingdom.get_capital_position().x >= 0;
}

int eligible_voting_count(const Faction& faction,
                          const std::vector<Kingdom>& kingdoms) {
    int count = 0;
    for (const FactionMember& member : faction.members) {
        if (member.role != FactionRole::LEADER &&
            member.role != FactionRole::CORE) {
            continue;
        }
        const Kingdom* kingdom = find_kingdom(kingdoms, member.kingdom_id);
        if (kingdom != nullptr && leader_usable(*kingdom)) ++count;
    }
    return count;
}

std::map<int, int> build_faction_map(const GameContext& ctx) {
    std::map<int, int> result;
    for (const Faction& faction : ctx.factions) {
        if (faction.status != FactionStatus::ACTIVE) continue;
        for (const FactionMember& member : faction.members) {
            if (result.count(member.kingdom_id) == 0) {
                result[member.kingdom_id] = faction.id;
            }
        }
    }
    return result;
}

int active_faction_count(const GameContext& ctx) {
    int count = 0;
    for (const Faction& faction : ctx.factions) {
        if (faction.status == FactionStatus::ACTIVE) ++count;
    }
    return count;
}

double faction_power(const WorldView& world, const Faction& faction) {
    double total = 0.0;
    for (const FactionMember& member : faction.members) {
        const Metrics* metrics = find_metrics(world, member.kingdom_id);
        if (metrics != nullptr) total += metrics->power;
    }
    return total;
}

bool hard_blocked(const GameContext& ctx, const WorldView& world,
                  const Faction& faction, int applicant, int turn) {
    if (world.kingdoms == nullptr) return true;
    const Kingdom* kingdom = find_kingdom(*world.kingdoms, applicant);
    if (kingdom == nullptr || !kingdom->alive) return true;
    if (kingdom->is_vassal) {
        const bool overlord_inside =
            FactionUtil::has_member(faction, kingdom->overlord_kingdom_id);
        if (!overlord_inside) return true;
    }
    for (const FactionMember& member : faction.members) {
        if (member.kingdom_id == applicant) continue;
        if (at_war(ctx, applicant, member.kingdom_id)) return true;
    }
    if (faction.status != FactionStatus::ACTIVE) return true;
    if (faction.leader_kingdom_id < 0) return true;
    const Kingdom* leader = find_kingdom(*world.kingdoms,
                                         faction.leader_kingdom_id);
    if (leader == nullptr || !leader->alive) return true;

    const ReligionInstance* ia =
        ReligionSystem::find_instance(ctx, kingdom->official_religion_id);
    const ReligionInstance* ib =
        ReligionSystem::find_instance(ctx, leader->official_religion_id);
    if (ia != nullptr && ib != nullptr && ia->family != ib->family) {
        const double exclusivity = (ia->doctrine[1] + ib->doctrine[1]) * 0.5;
        if (exclusivity > 0.65 &&
            pair_affinity(ctx, world, applicant, leader->id, turn) < kJoinMin) {
            return true;
        }
    }
    return false;
}

void emit_event(GameContext& ctx, EventBudget& budget, int turn, int faction_id,
                const std::string& name, const std::string& text,
                const std::vector<int>& involved) {
    if (budget.count >= kMaxEventsPerTurn) return;
    EventRecord event(turn, format_time(turn), EventType::INTERNATIONAL,
                      involved.empty() ? -1 : involved.front(), text, true);
    event.name = name;
    event.involved_kingdom_ids = involved;
    ctx.push_global_event(event);
    budget.last_by_faction[faction_id] = name;
    ++budget.count;
    std::cout << "[" << turn << "] " << text << std::endl;
}

std::string kingdom_name(const std::vector<Kingdom>& kingdoms, int id) {
    const Kingdom* kingdom = find_kingdom(kingdoms, id);
    return kingdom == nullptr ? std::string("未知政权") : kingdom->name;
}

std::string member_names(const std::vector<Kingdom>& kingdoms,
                         const Faction& faction) {
    std::ostringstream out;
    bool first = true;
    for (const FactionMember& member : faction.members) {
        if (member.role == FactionRole::CLIENT) continue;
        if (!first) out << "、";
        out << kingdom_name(kingdoms, member.kingdom_id);
        first = false;
    }
    return out.str();
}

void remove_member(GameContext& ctx, const WorldView& world,
                   EventBudget& budget, int turn, Faction& faction,
                   int kingdom_id, const std::string& reason, bool emit) {
    for (auto it = faction.members.begin(); it != faction.members.end(); ++it) {
        if (it->kingdom_id != kingdom_id) continue;
        const bool was_core = it->role == FactionRole::LEADER ||
                              it->role == FactionRole::CORE;
        faction.members.erase(it);
        if (was_core) faction.recent_exit_turns.push_back(turn);
        ctx.faction_join_cooldown_until[kingdom_id] = turn + kExitCooldown;
        for (FactionMember& other : faction.members) {
            if (was_core) other.loyalty = std::max(0.0, other.loyalty - 0.05);
        }
        if (emit) {
            const std::string text =
                "【阵营退出】" + kingdom_name(*world.kingdoms, kingdom_id) +
                " 离开 " + faction.name + "；原因：" + reason + "。";
            emit_event(ctx, budget, turn, faction.id, "阵营退出", text,
                       {kingdom_id, faction.leader_kingdom_id});
        }
        return;
    }
}

void emit_exit_event(GameContext& ctx, const WorldView& world,
                     EventBudget& budget, int turn, const Faction& faction,
                     int kingdom_id, const std::string& reason) {
    const std::string text =
        "【阵营退出】" + kingdom_name(*world.kingdoms, kingdom_id) +
        " 离开 " + faction.name + "；原因：" + reason + "。";
    emit_event(ctx, budget, turn, faction.id, "阵营退出", text,
               {kingdom_id, faction.leader_kingdom_id});
}

void add_member(GameContext& ctx, const WorldView& world, EventBudget& budget,
                int turn, Faction& faction, int kingdom_id, FactionRole role,
                double loyalty, bool emit) {
    if (FactionUtil::has_member(faction, kingdom_id)) return;
    FactionMember member;
    member.kingdom_id = kingdom_id;
    member.role = role;
    member.joined_turn = turn;
    member.loyalty = std::max(0.2, std::min(0.9, loyalty));
    faction.members.push_back(member);
    if (emit) {
        const std::string text =
            "【阵营加入】" + kingdom_name(*world.kingdoms, kingdom_id) +
            " 加入 " + faction.name + "，身份：" +
            FactionUtil::role_name(role) + "。";
        emit_event(ctx, budget, turn, faction.id, "阵营加入", text,
                   {kingdom_id, faction.leader_kingdom_id});
    }
}

bool replace_leader(GameContext& ctx, const WorldView& world,
                    EventBudget& budget, int turn, Faction& faction,
                    const std::string& reason) {
    FactionMember* old_leader =
        FactionUtil::find_member(faction, faction.leader_kingdom_id);
    FactionMember* best = nullptr;
    double best_score = -1.0;
    for (FactionMember& member : faction.members) {
        if (member.role != FactionRole::LEADER &&
            member.role != FactionRole::CORE) {
            continue;
        }
        const Kingdom* kingdom = find_kingdom(*world.kingdoms,
                                              member.kingdom_id);
        if (kingdom == nullptr || !leader_usable(*kingdom)) continue;
        const Metrics* metrics = find_metrics(world, member.kingdom_id);
        const double score = metrics == nullptr ? 0.0 : metrics->power;
        if (score > best_score) {
            best_score = score;
            best = &member;
        }
    }
    if (best == nullptr) return false;
    if (old_leader != nullptr) old_leader->role = FactionRole::CORE;
    best->role = FactionRole::LEADER;
    best->challenge_eval_count = 0;
    faction.leader_kingdom_id = best->kingdom_id;
    faction.legitimacy = 0.5;
    for (FactionMember& member : faction.members) {
        member.challenge_eval_count = 0;
    }
    const std::string text =
        "【盟主更替】" + faction.name + " 的盟主变为 " +
        kingdom_name(*world.kingdoms, faction.leader_kingdom_id) + "；原因：" +
        reason + "。";
    emit_event(ctx, budget, turn, faction.id, "盟主更替", text,
               {faction.leader_kingdom_id});
    return true;
}

void dissolve_faction(GameContext& ctx, const WorldView& world,
                      EventBudget& budget, int turn, Faction& faction,
                      const std::string& reason) {
    if (faction.status == FactionStatus::DISSOLVED) return;
    for (const FactionMember& member : faction.members) {
        ctx.faction_join_cooldown_until[member.kingdom_id] =
            turn + kReformCooldown;
    }
    faction.status = FactionStatus::DISSOLVED;
    faction.dissolved_turn = turn;
    faction.dissolution_reason = reason;
    std::vector<int> involved;
    for (const FactionMember& member : faction.members) {
        involved.push_back(member.kingdom_id);
    }
    const std::string text =
        "【阵营解散】" + faction.name + " 在第 " + std::to_string(turn) +
        " 回合解散；原因：" + reason + "；残存成员：" +
        member_names(*world.kingdoms, faction) + "。";
    emit_event(ctx, budget, turn, faction.id, "阵营解散", text, involved);
}

double calculate_cohesion(const GameContext& ctx, const WorldView& world,
                          const Faction& faction, int turn) {
    double affinity_sum = 0.0;
    int affinity_count = 0;
    for (size_t i = 0; i < faction.members.size(); ++i) {
        if (faction.members[i].role == FactionRole::CLIENT) continue;
        for (size_t j = i + 1; j < faction.members.size(); ++j) {
            if (faction.members[j].role == FactionRole::CLIENT) continue;
            affinity_sum += pair_affinity(ctx, world,
                                          faction.members[i].kingdom_id,
                                          faction.members[j].kingdom_id, turn);
            ++affinity_count;
        }
    }
    const double average = affinity_count == 0
                               ? 0.0
                               : affinity_sum / affinity_count;
    double trade_sum = 0.0;
    int trade_count = 0;
    for (const FactionMember& member : faction.members) {
        trade_sum += trade_link(ctx, member.kingdom_id,
                                faction.leader_kingdom_id);
        ++trade_count;
    }
    const double economic_benefit =
        trade_count == 0 ? 0.0 : trade_sum / trade_count;
    const double success_rate = 0.5;
    return clamp01(0.55 * average + 0.20 * faction.legitimacy +
                   0.15 * success_rate + 0.10 * economic_benefit);
}

void sync_vassals(GameContext& ctx, const WorldView& world,
                  EventBudget& budget, int turn) {
    for (Faction& faction : ctx.factions) {
        if (faction.status == FactionStatus::DISSOLVED) continue;
        std::vector<int> to_remove;
        for (const FactionMember& member : faction.members) {
            const Kingdom* kingdom = find_kingdom(*world.kingdoms,
                                                  member.kingdom_id);
            if (kingdom != nullptr && kingdom->is_vassal &&
                !FactionUtil::has_member(faction,
                                         kingdom->overlord_kingdom_id)) {
                to_remove.push_back(member.kingdom_id);
            }
        }
        for (int kingdom_id : to_remove) {
            remove_member(ctx, world, budget, turn, faction, kingdom_id,
                          "宗主不在阵营内", false);
        }
    }

    std::map<int, int> faction_of = build_faction_map(ctx);
    for (Faction& faction : ctx.factions) {
        if (faction.status != FactionStatus::ACTIVE) continue;
        const std::vector<FactionMember> members = faction.members;
        for (const FactionMember& member : members) {
            if (member.role == FactionRole::CLIENT) continue;
            for (const Kingdom& vassal : *world.kingdoms) {
                if (!vassal.alive || !vassal.is_vassal ||
                    vassal.overlord_kingdom_id != member.kingdom_id) {
                    continue;
                }
                auto owner = faction_of.find(vassal.id);
                if (owner != faction_of.end() && owner->second == faction.id) {
                    continue;
                }
                if (owner != faction_of.end()) {
                    Faction* old = nullptr;
                    for (Faction& candidate : ctx.factions) {
                        if (candidate.id == owner->second) {
                            old = &candidate;
                            break;
                        }
                    }
                    if (old != nullptr) {
                        remove_member(ctx, world, budget, turn, *old, vassal.id,
                                      "跟随宗主", false);
                    }
                }
                if (!hard_blocked(ctx, world, faction, vassal.id, turn)) {
                    add_member(ctx, world, budget, turn, faction, vassal.id,
                               FactionRole::CLIENT, 0.55, true);
                    faction_of[vassal.id] = faction.id;
                }
            }
        }
    }
}

void enter_dissolving(Faction& faction, const std::string& reason) {
    if (faction.status == FactionStatus::DISSOLVED) return;
    faction.status = FactionStatus::DISSOLVING;
    faction.dissolution_reason = reason;
    faction.dissolve_eval_count = 0;
}

void update_faction(GameContext& ctx, const WorldView& world,
                    EventBudget& budget, int turn, Faction& faction) {
    if (faction.status == FactionStatus::DISSOLVED) return;
    if (faction.status == FactionStatus::DISSOLVING) {
        faction.dissolve_eval_count++;
        if (faction.dissolve_eval_count >= kDissolveEvals) {
            const std::string reason = faction.dissolution_reason.empty()
                                           ? "解散评估到期"
                                           : faction.dissolution_reason;
            dissolve_faction(ctx, world, budget, turn, faction, reason);
        }
        return;
    }

    std::vector<std::pair<int, std::string>> pending_exits;
    std::vector<int> dead;
    for (const FactionMember& member : faction.members) {
        const Kingdom* kingdom = find_kingdom(*world.kingdoms,
                                              member.kingdom_id);
        if (kingdom == nullptr || !kingdom->alive) dead.push_back(member.kingdom_id);
    }
    for (int kingdom_id : dead) {
        remove_member(ctx, world, budget, turn, faction, kingdom_id,
                      "政权灭亡", false);
        pending_exits.push_back({kingdom_id, "政权灭亡"});
    }

    FactionMember* leader =
        FactionUtil::find_member(faction, faction.leader_kingdom_id);
    if (leader == nullptr) {
        if (eligible_voting_count(faction, *world.kingdoms) < kMinCoreMembers) {
            enter_dissolving(faction, "盟主缺失且核心不足");
            return;
        }
        if (!replace_leader(ctx, world, budget, turn, faction, "盟主缺失")) {
            enter_dissolving(faction, "没有合格继承人");
            return;
        }
        leader = FactionUtil::find_member(faction, faction.leader_kingdom_id);
    }

    const Kingdom* leader_kingdom =
        leader == nullptr ? nullptr
                          : find_kingdom(*world.kingdoms, leader->kingdom_id);
    if (leader == nullptr || leader_kingdom == nullptr ||
        !leader_kingdom->alive || leader_kingdom->is_vassal ||
        leader_kingdom->get_capital_position().x < 0) {
        if (eligible_voting_count(faction, *world.kingdoms) < kMinCoreMembers) {
            enter_dissolving(faction, "盟主失去资格且核心不足");
            return;
        }
        if (!replace_leader(ctx, world, budget, turn, faction,
                            "盟主失去资格")) {
            enter_dissolving(faction, "没有合格继承人");
            return;
        }
        leader = FactionUtil::find_member(faction, faction.leader_kingdom_id);
        leader_kingdom = leader == nullptr
                             ? nullptr
                             : find_kingdom(*world.kingdoms,
                                            leader->kingdom_id);
    }

    const Metrics* leader_metrics =
        leader == nullptr ? nullptr : find_metrics(world, leader->kingdom_id);
    const double leader_score =
        leader_metrics == nullptr ? 0.0 : leader_metrics->power;
    double faction_power_value = 0.0;
    for (const FactionMember& member : faction.members) {
        const Metrics* metrics = find_metrics(world, member.kingdom_id);
        if (metrics != nullptr) faction_power_value += metrics->power;
    }

    FactionMember* challenger = nullptr;
    double challenger_score = -1.0;
    for (FactionMember& member : faction.members) {
        if (member.role != FactionRole::CORE) continue;
        const Kingdom* kingdom = find_kingdom(*world.kingdoms,
                                              member.kingdom_id);
        if (kingdom == nullptr || !leader_usable(*kingdom)) continue;
        const Metrics* metrics = find_metrics(world, member.kingdom_id);
        const double score = metrics == nullptr ? 0.0 : metrics->power;
        if (score > challenger_score) {
            challenger_score = score;
            challenger = &member;
        }
    }
    if (leader != nullptr && challenger != nullptr &&
        challenger_score > leader_score * kLeaderChallengeRatio) {
        challenger->challenge_eval_count++;
        for (FactionMember& member : faction.members) {
            if (&member != challenger) member.challenge_eval_count = 0;
        }
        if (challenger->challenge_eval_count >= kHysteresisEvals) {
            replace_leader(ctx, world, budget, turn, faction, "挑战票数过半");
            leader = FactionUtil::find_member(faction, faction.leader_kingdom_id);
        }
    } else {
        for (FactionMember& member : faction.members) {
            member.challenge_eval_count = 0;
        }
    }

    if (leader != nullptr && faction_power_value > 1e-9 &&
        leader_score / faction_power_value < kLeaderPowerFloor) {
        leader->challenge_eval_count++;
        if (leader->challenge_eval_count >= kHysteresisEvals) {
            replace_leader(ctx, world, budget, turn, faction, "盟主权力不足");
            leader = FactionUtil::find_member(faction, faction.leader_kingdom_id);
        }
    }

    std::vector<int> exiting;
    for (const FactionMember& member : faction.members) {
        if (member.role == FactionRole::LEADER) continue;
        const Kingdom* kingdom = find_kingdom(*world.kingdoms,
                                              member.kingdom_id);
        if (kingdom == nullptr || !kingdom->alive) continue;
        bool war_with_core = false;
        for (const FactionMember& other : faction.members) {
            if (other.kingdom_id == member.kingdom_id) continue;
            if (other.role != FactionRole::LEADER &&
                other.role != FactionRole::CORE) {
                continue;
            }
            if (at_war(ctx, member.kingdom_id, other.kingdom_id)) {
                war_with_core = true;
                break;
            }
        }
        if (war_with_core) {
            exiting.push_back(member.kingdom_id);
            continue;
        }
        if (exit_score(ctx, world, faction, member, turn) < kExitMax) {
            if (member.exit_eval_count + 1 >= kHysteresisEvals) {
                exiting.push_back(member.kingdom_id);
            } else {
                FactionMember* mutable_member =
                    FactionUtil::find_member(faction, member.kingdom_id);
                if (mutable_member != nullptr) mutable_member->exit_eval_count++;
            }
        } else {
            FactionMember* mutable_member =
                FactionUtil::find_member(faction, member.kingdom_id);
            if (mutable_member != nullptr) mutable_member->exit_eval_count = 0;
        }
    }
    for (int kingdom_id : exiting) {
        remove_member(ctx, world, budget, turn, faction, kingdom_id,
                      "亲和度或忠诚不足", false);
        pending_exits.push_back({kingdom_id, "亲和度或忠诚不足"});
    }

    if (voting_member_count(faction) < kMinCoreMembers) {
        enter_dissolving(faction, "核心成员少于 3");
        return;
    }

    int recent_exits = 0;
    for (int exit_turn : faction.recent_exit_turns) {
        if (turn - exit_turn <= 20) ++recent_exits;
    }
    if (recent_exits > voting_member_count(faction) / 3.0) {
        enter_dissolving(faction, "20 回合内成员流失超过 1/3");
        return;
    }

    faction.cohesion = calculate_cohesion(ctx, world, faction, turn);
    faction.last_eval_turn = turn;
    if (faction.cohesion < kDissolveCohesion) {
        faction.dissolve_eval_count++;
        if (faction.dissolve_eval_count >= kHysteresisEvals) {
            enter_dissolving(faction, "凝聚力低于阈值");
        }
    } else {
        faction.dissolve_eval_count = 0;
    }
    for (const auto& exit : pending_exits) {
        emit_exit_event(ctx, world, budget, turn, faction, exit.first,
                        exit.second);
    }
}

FactionCharter choose_charter(const GameContext& ctx, const WorldView& world,
                              const Faction& faction, int turn) {
    (void)world;
    (void)turn;
    double trade_total = 0.0;
    double enemy_total = 0.0;
    int count = 0;
    for (size_t i = 0; i < faction.members.size(); ++i) {
        if (faction.members[i].role == FactionRole::CLIENT) continue;
        for (size_t j = i + 1; j < faction.members.size(); ++j) {
            if (faction.members[j].role == FactionRole::CLIENT) continue;
            trade_total += trade_link(ctx, faction.members[i].kingdom_id,
                                      faction.members[j].kingdom_id);
            enemy_total += jaccard(
                enemy_set(ctx, faction.members[i].kingdom_id),
                enemy_set(ctx, faction.members[j].kingdom_id));
            ++count;
        }
    }
    if (count == 0) return FactionCharter::MIXED;
    const double trade = trade_total / count;
    const double enemy = enemy_total / count;
    if (enemy > 0.20) return FactionCharter::DEFENSE;
    if (trade > 0.25) return FactionCharter::TRADE;
    if (faction.legitimacy >= 0.5) return FactionCharter::CULTURE;
    return FactionCharter::MIXED;
}

void fill_identity(GameContext& ctx, const WorldView& world, Faction& faction) {
    (void)ctx;
    for (int i = 0; i < CULTURE_DIM; ++i) faction.culture_centroid[i] = 0.0;
    faction.religion_profile.clear();
    double total_weight = 0.0;
    for (const FactionMember& member : faction.members) {
        const Kingdom* kingdom = find_kingdom(*world.kingdoms,
                                              member.kingdom_id);
        if (kingdom == nullptr) continue;
        const Metrics* metrics = find_metrics(world, member.kingdom_id);
        const double weight = metrics == nullptr ? 1.0 : metrics->power;
        for (int i = 0; i < CULTURE_DIM; ++i) {
            faction.culture_centroid[i] += kingdom->culture.values[i] * weight;
        }
        if (kingdom->official_religion_id >= 0) {
            faction.religion_profile[kingdom->official_religion_id] += weight;
        }
        total_weight += weight;
    }
    if (total_weight > 1e-9) {
        for (int i = 0; i < CULTURE_DIM; ++i) {
            faction.culture_centroid[i] /= total_weight;
        }
        for (auto& entry : faction.religion_profile) {
            entry.second /= total_weight;
        }
    }
}

bool form_faction(GameContext& ctx, EventBudget& budget, int turn,
                  const WorldView& world, int anchor,
                  const std::map<int, int>& faction_of) {
    const Metrics* anchor_metrics = find_metrics(world, anchor);
    if (anchor_metrics == nullptr || anchor_metrics->edge) return false;
    const Kingdom* anchor_kingdom = find_kingdom(*world.kingdoms, anchor);
    if (anchor_kingdom == nullptr || anchor_kingdom->is_vassal) return false;
    auto cooldown = ctx.faction_join_cooldown_until.find(anchor);
    if (cooldown != ctx.faction_join_cooldown_until.end() &&
        cooldown->second > turn) {
        return false;
    }

    std::vector<std::pair<double, int>> candidates;
    for (const auto& entry : world.metrics) {
        const int id = entry.first;
        if (id == anchor) continue;
        if (faction_of.count(id) != 0) continue;
        const Kingdom* kingdom = find_kingdom(*world.kingdoms, id);
        if (kingdom == nullptr || !kingdom->alive || kingdom->is_vassal) continue;
        auto cd = ctx.faction_join_cooldown_until.find(id);
        if (cd != ctx.faction_join_cooldown_until.end() && cd->second > turn) {
            continue;
        }
        candidates.push_back(
            {pair_affinity(ctx, world, anchor, id, turn), id});
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const std::pair<double, int>& a,
                 const std::pair<double, int>& b) {
                  if (a.first != b.first) return a.first > b.first;
                  return a.second < b.second;
              });

    Faction faction;
    faction.founded_turn = turn;
    faction.status = FactionStatus::ACTIVE;
    faction.legitimacy = 0.5;
    faction.last_eval_turn = turn;
    faction.leader_kingdom_id = anchor;
    FactionMember leader;
    leader.kingdom_id = anchor;
    leader.role = FactionRole::LEADER;
    leader.joined_turn = turn;
    leader.loyalty = 0.70;
    faction.members.push_back(leader);

    std::vector<int> core_ids = {anchor};
    std::vector<int> client_ids;
    for (const auto& candidate : candidates) {
        if (core_ids.size() >= static_cast<size_t>(kMaxCoreMembers)) break;
        if (candidate.first < kJoinMin) continue;
        const Metrics* metrics = find_metrics(world, candidate.second);
        if (metrics == nullptr || metrics->edge) continue;
        bool blocked = false;
        for (int core_id : core_ids) {
            if (at_war(ctx, candidate.second, core_id)) {
                blocked = true;
                break;
            }
        }
        if (blocked) continue;
        const Kingdom* kingdom = find_kingdom(*world.kingdoms,
                                              candidate.second);
        if (kingdom == nullptr || kingdom->is_vassal) continue;
        FactionMember member;
        member.kingdom_id = candidate.second;
        member.role = FactionRole::CORE;
        member.joined_turn = turn;
        member.loyalty = 0.60;
        faction.members.push_back(member);
        core_ids.push_back(candidate.second);
    }

    if (core_ids.size() < static_cast<size_t>(kMinCoreMembers)) {
        return false;
    }
    faction.id = ctx.next_faction_id++;

    // Edge small states can follow as clients.
    for (const auto& entry : world.metrics) {
        if (client_ids.size() >= static_cast<size_t>(kMaxClients)) break;
        const int id = entry.first;
        if (id == anchor || faction_of.count(id) != 0) continue;
        if (!entry.second.edge) continue;
        if (FactionUtil::has_member(faction, id)) continue;
        const Kingdom* kingdom = find_kingdom(*world.kingdoms, id);
        if (kingdom == nullptr || !kingdom->alive || kingdom->is_vassal) continue;
        auto cd = ctx.faction_join_cooldown_until.find(id);
        if (cd != ctx.faction_join_cooldown_until.end() && cd->second > turn) {
            continue;
        }
        if (pair_affinity(ctx, world, anchor, id, turn) < kEdgeMin) continue;
        bool blocked = false;
        for (int core_id : core_ids) {
            if (at_war(ctx, id, core_id)) {
                blocked = true;
                break;
            }
        }
        if (blocked) continue;
        FactionMember member;
        member.kingdom_id = id;
        member.role = FactionRole::CLIENT;
        member.joined_turn = turn;
        member.loyalty = 0.50;
        faction.members.push_back(member);
        client_ids.push_back(id);
    }

    if (core_ids.size() < static_cast<size_t>(kMinCoreMembers)) return false;

    faction.charter = choose_charter(ctx, world, faction, turn);
    fill_identity(ctx, world, faction);
    faction.cohesion = calculate_cohesion(ctx, world, faction, turn);
    if (faction.cohesion < kCohesionMin) return false;
    faction.name = FactionNameGenerator::generate(ctx, faction, *world.kingdoms,
                                                   turn);

    std::vector<int> involved;
    for (const FactionMember& member : faction.members) {
        involved.push_back(member.kingdom_id);
    }
    const std::string text =
        "【阵营成立】" + faction.name + " 在第 " + std::to_string(turn) +
        " 回合成立；盟主 " +
        kingdom_name(*world.kingdoms, faction.leader_kingdom_id) +
        "；核心成员 " + member_names(*world.kingdoms, faction) +
        "；共同纲领：" + FactionUtil::charter_name(faction.charter) + "。";
    ctx.factions.push_back(faction);
    emit_event(ctx, budget, turn, faction.id, "阵营成立", text, involved);
    return true;
}

std::vector<int> anchor_candidates(const GameContext& ctx,
                                   const WorldView& world,
                                   const std::map<int, int>& faction_of,
                                   int turn) {
    std::vector<std::pair<double, int>> scored;
    for (const auto& entry : world.metrics) {
        const Metrics& metrics = entry.second;
        if (metrics.edge) continue;
        if (faction_of.count(metrics.kingdom_id) != 0) continue;
        const Kingdom* kingdom = find_kingdom(*world.kingdoms,
                                              metrics.kingdom_id);
        if (kingdom == nullptr || !kingdom->alive || kingdom->is_vassal) continue;
        auto cd = ctx.faction_join_cooldown_until.find(metrics.kingdom_id);
        if (cd != ctx.faction_join_cooldown_until.end() && cd->second > turn) {
            continue;
        }
        scored.push_back({metrics.power + 0.10 * metrics.centrality_norm,
                          metrics.kingdom_id});
    }
    std::sort(scored.begin(), scored.end(),
              [](const std::pair<double, int>& a,
                 const std::pair<double, int>& b) {
                  if (a.first != b.first) return a.first > b.first;
                  return a.second < b.second;
              });
    std::vector<int> result;
    for (size_t i = 0; i < scored.size() && i < 8; ++i) {
        result.push_back(scored[i].second);
    }
    const Faction* largest = nullptr;
    double largest_power = 0.0;
    for (const Faction& faction : ctx.factions) {
        if (faction.status == FactionStatus::DISSOLVED) continue;
        const double power = faction_power(world, faction);
        if (power > largest_power) {
            largest_power = power;
            largest = &faction;
        }
    }
    if (largest != nullptr && world.total_power > 1e-9 &&
        largest_power / world.total_power > 0.45) {
        int balance_anchor = -1;
        double best_score = -std::numeric_limits<double>::infinity();
        for (const auto& entry : world.metrics) {
            const Metrics& metrics = entry.second;
            if (metrics.edge || faction_of.count(metrics.kingdom_id) != 0) {
                continue;
            }
            const Kingdom* kingdom = find_kingdom(*world.kingdoms,
                                                  metrics.kingdom_id);
            if (kingdom == nullptr || !kingdom->alive || kingdom->is_vassal) {
                continue;
            }
            const double affinity = pair_affinity(
                ctx, world, metrics.kingdom_id, largest->leader_kingdom_id,
                turn);
            const double score = metrics.power - affinity;
            if (score > best_score) {
                best_score = score;
                balance_anchor = metrics.kingdom_id;
            }
        }
        if (balance_anchor >= 0 &&
            std::find(result.begin(), result.end(), balance_anchor) ==
                result.end()) {
            result.push_back(balance_anchor);
        }
    }
    return result;
}

void enforce_single_membership(GameContext& ctx) {
    std::set<int> seen;
    for (int pass = 0; pass < 2; ++pass) {
        for (Faction& faction : ctx.factions) {
            const bool wanted = pass == 0
                                    ? faction.status == FactionStatus::ACTIVE
                                    : faction.status == FactionStatus::DISSOLVING;
            if (!wanted) continue;
            std::vector<int> duplicates;
            for (const FactionMember& member : faction.members) {
                if (!seen.insert(member.kingdom_id).second) {
                    duplicates.push_back(member.kingdom_id);
                }
            }
            for (int kingdom_id : duplicates) {
                for (auto it = faction.members.begin();
                     it != faction.members.end(); ++it) {
                    if (it->kingdom_id == kingdom_id) {
                        faction.members.erase(it);
                        break;
                    }
                }
            }
        }
    }
}

void append_trace_rows(GameContext& ctx, const WorldView& world, int turn,
                       const EventBudget& budget) {
    if (!trace_enabled()) return;
    const std::string path = trace_path(ctx.faction_trace_dir);
    std::ofstream out(path, std::ios::out | std::ios::app);
    if (!out) return;
    for (const Faction& faction : ctx.factions) {
        if (faction.status != FactionStatus::ACTIVE) continue;
        const Kingdom* leader = find_kingdom(*world.kingdoms,
                                             faction.leader_kingdom_id);
        const int core = voting_member_count(faction);
        const int clients = client_count(faction);
        const double power = faction_power(world, faction);
        const double share = world.total_power <= 1e-9
                                 ? 0.0
                                 : power / world.total_power;
        auto event_it = budget.last_by_faction.find(faction.id);
        const std::string event =
            event_it == budget.last_by_faction.end() ? "" : event_it->second;
        out << turn << ',' << faction.id << ',' << faction.name << ','
            << FactionUtil::charter_name(faction.charter) << ','
            << faction.leader_kingdom_id << ','
            << (leader == nullptr ? "" : leader->name) << ','
            << faction.members.size() << ',' << core << ',' << clients << ','
            << std::fixed << std::setprecision(4) << faction.cohesion << ','
            << faction.legitimacy << ',' << share << ',' << ""
            << ',' << event << "\n";
    }
}

WorldView build_world_view(const GameContext& ctx,
                           const std::vector<Kingdom>& kingdoms) {
    WorldView world;
    world.kingdoms = &kingdoms;
    double max_pop = 1.0;
    for (const Kingdom& kingdom : kingdoms) {
        if (kingdom.alive) {
            max_pop = std::max(max_pop,
                               static_cast<double>(kingdom.total_population()));
        }
    }

    std::map<int, double> economy_raw;
    std::map<int, double> military_raw;
    std::map<int, double> tech_raw;
    std::map<int, double> prestige_raw;
    std::map<int, double> centrality_raw;
    std::map<int, double> trade_income;

    for (const TradeLane& lane : ctx.trade.routes) {
        if (lane.status != RouteStatus::Active) continue;
        const double flow = lane.last_flow.food + lane.last_flow.metal +
                            lane.last_flow.wood;
        if (lane.from_kingdom >= 0) {
            trade_income[lane.from_kingdom] += flow * lane.profit_multiplier;
            world.trade_partners[lane.from_kingdom].insert(lane.to_kingdom);
        }
        if (lane.to_kingdom >= 0) {
            trade_income[lane.to_kingdom] += flow * lane.profit_multiplier;
            world.trade_partners[lane.to_kingdom].insert(lane.from_kingdom);
        }
    }
    for (const auto& entry : ctx.trade.records) {
        const SettlementRecord& record = entry.second;
        if (record.kingdom_id < 0 || record.ruined) continue;
        world.goods[record.kingdom_id].food += record.production.food;
        world.goods[record.kingdom_id].metal += record.production.metal;
        world.goods[record.kingdom_id].wood += record.production.wood;
    }

    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        int neighbors = 0;
        const Position capital = kingdom.get_capital_position();
        for (const Kingdom& other : kingdoms) {
            if (!other.alive || other.id == kingdom.id) continue;
            const Position other_capital = other.get_capital_position();
            if (capital.x >= 0 && other_capital.x >= 0 &&
                std::abs(capital.x - other_capital.x) +
                        std::abs(capital.y - other_capital.y) <= 15) {
                ++neighbors;
            }
            if (alliance_value(ctx, kingdom.id, other.id)) {
                world.allies[kingdom.id].insert(other.id);
            }
        }
        int wonders = static_cast<int>(kingdom.territory.wonders_built.size());
        double works = 0.0;
        for (const CulturalWork& work : ctx.cultural_works) {
            if (work.owner_kingdom_id == kingdom.id && !work.is_destroyed) {
                works += work.cultural_weight;
            }
        }
        economy_raw[kingdom.id] =
            std::max(0.0, kingdom.economy.treasury) +
            trade_income[kingdom.id] * 5.0 + 1.0;
        military_raw[kingdom.id] =
            kingdom.military.army() *
                (0.5 + kingdom.military.morale / 200.0) +
            1.0;
        tech_raw[kingdom.id] = std::max(0.01, kingdom.effective_tech());
        prestige_raw[kingdom.id] =
            0.5 * kingdom.politics.legitimacy / 100.0 +
            0.3 * static_cast<double>(kingdom.total_population()) / max_pop +
            0.2 * std::min(1.0, wonders / 3.0 + works / 5.0);
        centrality_raw[kingdom.id] =
            neighbors + 0.5 * world.allies[kingdom.id].size() +
            0.5 * world.trade_partners[kingdom.id].size();
    }

    auto max_of = [](const std::map<int, double>& values) {
        double result = 0.0;
        for (const auto& entry : values) result = std::max(result, entry.second);
        return result <= 1e-9 ? 1.0 : result;
    };
    const double economy_max = max_of(economy_raw);
    const double military_max = max_of(military_raw);
    const double tech_max = max_of(tech_raw);
    const double prestige_max = max_of(prestige_raw);
    const double centrality_max = max_of(centrality_raw);

    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;
        Metrics metrics;
        metrics.kingdom_id = kingdom.id;
        metrics.economy_norm = economy_raw[kingdom.id] / economy_max;
        metrics.military_norm = military_raw[kingdom.id] / military_max;
        metrics.tech_norm = tech_raw[kingdom.id] / tech_max;
        metrics.prestige_norm = prestige_raw[kingdom.id] / prestige_max;
        metrics.centrality_norm = centrality_raw[kingdom.id] / centrality_max;
        metrics.power = 0.35 * metrics.economy_norm +
                        0.30 * metrics.military_norm +
                        0.15 * metrics.tech_norm +
                        0.10 * metrics.prestige_norm +
                        0.10 * metrics.centrality_norm;
        world.metrics[kingdom.id] = metrics;
        world.total_power += metrics.power;
        world.max_power = std::max(world.max_power, metrics.power);
    }
    if (world.total_power <= 1e-9) world.total_power = 1.0;
    for (auto& entry : world.metrics) {
        Metrics& metrics = entry.second;
        metrics.power_share = metrics.power / world.total_power;
        const Kingdom* kingdom = find_kingdom(kingdoms, metrics.kingdom_id);
        metrics.edge = metrics.power_share < 0.03 ||
                       (kingdom != nullptr &&
                        kingdom->total_population() < 500);
    }
    return world;
}

}  // namespace

bool enabled() {
    return optional_feature_enabled("CIV_FACTIONS");
}

bool trace_enabled() {
    return enabled() && optional_feature_enabled("CIV_FACTION_TRACE");
}

std::string trace_path(const std::string& output_dir) {
    if (output_dir.empty()) return kTraceFileName;
    return output_dir + "/" + kTraceFileName;
}

bool write_trace_header(const std::string& output_dir) {
    if (!trace_enabled()) return false;
    std::ofstream out(trace_path(output_dir), std::ios::out | std::ios::trunc);
    if (!out) return false;
    out << kTraceHeader << "\n";
    out.flush();
    return out.good();
}

void process_politics(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    if (!enabled()) return;
    if (turn % kEvalInterval != 0) return;
    if (turn < kMinFormationTurn) return;

    WorldView world = build_world_view(ctx, kingdoms);
    EventBudget budget;
    enforce_single_membership(ctx);
    for (Faction& faction : ctx.factions) {
        update_faction(ctx, world, budget, turn, faction);
    }
    sync_vassals(ctx, world, budget, turn);
    for (Faction& faction : ctx.factions) {
        if (faction.status == FactionStatus::ACTIVE &&
            voting_member_count(faction) < kMinCoreMembers) {
            enter_dissolving(faction, "核心成员少于 3");
        }
    }

    // Existing factions recruit first; formation only consumes what remains.
    std::vector<std::pair<double, std::pair<int, int>>> choices;
    std::map<int, int> faction_of = build_faction_map(ctx);
    for (const Faction& faction : ctx.factions) {
        if (faction.status != FactionStatus::ACTIVE) continue;
        for (const auto& entry : world.metrics) {
            const int id = entry.first;
            if (faction_of.count(id) != 0) continue;
            const Kingdom* kingdom = find_kingdom(kingdoms, id);
            if (kingdom == nullptr || !kingdom->alive || kingdom->is_vassal) continue;
            auto cd = ctx.faction_join_cooldown_until.find(id);
            if (cd != ctx.faction_join_cooldown_until.end() &&
                cd->second > turn) {
                continue;
            }
            if (hard_blocked(ctx, world, faction, id, turn)) continue;
            const double score = join_score(ctx, world, faction, id, turn);
            FactionRole role = FactionRole::CORE;
            if (entry.second.edge) {
                if (score < kEdgeMin) continue;
                role = (score >= kJoinMin &&
                        voting_member_count(faction) < kMinCoreMembers)
                           ? FactionRole::CORE
                           : FactionRole::CLIENT;
            } else if (score < kJoinMin) {
                continue;
            }
            if (role == FactionRole::CORE &&
                voting_member_count(faction) >= kMaxCoreMembers) {
                continue;
            }
            if (role == FactionRole::CLIENT &&
                client_count(faction) >= kMaxClients) {
                continue;
            }
            choices.push_back({score, {faction.id, id}});
        }
    }
    std::sort(choices.begin(), choices.end(),
              [](const std::pair<double, std::pair<int, int>>& a,
                 const std::pair<double, std::pair<int, int>>& b) {
                  if (a.first != b.first) return a.first > b.first;
                  if (a.second.first != b.second.first) {
                      return a.second.first < b.second.first;
                  }
                  return a.second.second < b.second.second;
              });
    for (const auto& choice : choices) {
        const int faction_id = choice.second.first;
        const int kingdom_id = choice.second.second;
        Faction* faction = nullptr;
        for (Faction& candidate : ctx.factions) {
            if (candidate.id == faction_id) {
                faction = &candidate;
                break;
            }
        }
        if (faction == nullptr || faction->status != FactionStatus::ACTIVE) continue;
        if (FactionUtil::has_member(*faction, kingdom_id)) continue;
        const std::map<int, int> current_faction_of = build_faction_map(ctx);
        if (current_faction_of.count(kingdom_id) != 0) continue;
        const Metrics* metrics = find_metrics(world, kingdom_id);
        if (metrics == nullptr) continue;
        FactionRole role = FactionRole::CORE;
        if (metrics->edge) {
            if (choice.first < kEdgeMin) continue;
            role = (choice.first >= kJoinMin &&
                    voting_member_count(*faction) < kMinCoreMembers)
                       ? FactionRole::CORE
                       : FactionRole::CLIENT;
        } else if (choice.first < kJoinMin) {
            continue;
        }
        if (role == FactionRole::CORE &&
            voting_member_count(*faction) >= kMaxCoreMembers) {
            continue;
        }
        if (role == FactionRole::CLIENT &&
            client_count(*faction) >= kMaxClients) {
            continue;
        }
        if (hard_blocked(ctx, world, *faction, kingdom_id, turn)) continue;
        add_member(ctx, world, budget, turn, *faction, kingdom_id, role,
                   role == FactionRole::CLIENT
                       ? 0.5 + 0.2 * (choice.first - kEdgeMin)
                       : 0.5 + 0.2 * (choice.first - kJoinMin),
                   true);
    }

    // Keep the target band by trying new anchors until five active factions exist.
    int attempts = 0;
    while (active_faction_count(ctx) < kMaxFactions && attempts < 16) {
        ++attempts;
        faction_of = build_faction_map(ctx);
        const std::vector<int> anchors =
            anchor_candidates(ctx, world, faction_of, turn);
        bool formed = false;
        for (int anchor : anchors) {
            if (faction_of.count(anchor) != 0) continue;
            bool merges_with_existing = false;
            for (const Faction& existing : ctx.factions) {
                if (existing.status == FactionStatus::DISSOLVED) continue;
                if (pair_affinity(ctx, world, anchor,
                                  existing.leader_kingdom_id, turn) >=
                    kAnchorMergeAffinity) {
                    merges_with_existing = true;
                    break;
                }
            }
            if (merges_with_existing) continue;
            if (form_faction(ctx, budget, turn, world, anchor, faction_of)) {
                formed = true;
                break;
            }
        }
        if (!formed) break;
    }

    enforce_single_membership(ctx);
    sync_vassals(ctx, world, budget, turn);
    for (Faction& faction : ctx.factions) {
        if (faction.status == FactionStatus::ACTIVE &&
            voting_member_count(faction) < kMinCoreMembers) {
            enter_dissolving(faction, "核心成员少于 3");
        }
    }

    // Quantity control: keep the strongest five only.
    std::vector<Faction*> active;
    for (Faction& faction : ctx.factions) {
        if (faction.status != FactionStatus::DISSOLVED) active.push_back(&faction);
    }
    if (static_cast<int>(active.size()) > kMaxFactions) {
        std::sort(active.begin(), active.end(),
                  [&](const Faction* a, const Faction* b) {
                      const double score_a = faction_power(world, *a) * a->cohesion;
                      const double score_b = faction_power(world, *b) * b->cohesion;
                      if (score_a != score_b) return score_a > score_b;
                      return a->id < b->id;
                  });
        for (size_t i = kMaxFactions; i < active.size(); ++i) {
            dissolve_faction(ctx, world, budget, turn, *active[i],
                             "阵营数量超过上限");
        }
    }

    append_trace_rows(ctx, world, turn, budget);
}

}  // namespace FactionSystem
