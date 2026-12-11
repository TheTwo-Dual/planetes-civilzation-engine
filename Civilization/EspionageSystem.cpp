#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>
#include <random>

#include "EspionageSystem.h"
#include "Common.h"
#include "Constants.h"
#include "DataRegistry.h"
#include "Enums.h"
#include "SystemCalc.h"
#include "NarrativeSystem.h"
#include "contracts/ContractAdapters.h"

namespace {

bool has_tech(const Kingdom& k, TechID id) {
    for (TechID t : k.tech.owned) {
        if (t == id) return true;
    }
    return false;
}

std::string tech_display_name(TechID id) {
    for (const TechNode& node : globalTechPool) {
        if (node.id == id) return node.name;
    }
    return "未知技术";
}

void clamp_diplomacy(GameContext& ctx, int a, int b, double delta) {
    if (a < 0 || b < 0) return;
    size_t n = ctx.diplomacyMatrix.size();
    if (static_cast<size_t>(a) >= n || static_cast<size_t>(b) >= n) return;
    if (ctx.diplomacyMatrix[a].size() <= static_cast<size_t>(b)) return;
    double v = ctx.diplomacyMatrix[a][b] + delta;
    v = std::max(Balance::DIPLOMACY_MIN, std::min(Balance::DIPLOMACY_MAX, v));
    ctx.diplomacyMatrix[a][b] = v;
    ctx.diplomacyMatrix[b][a] = v;
}

} // namespace

void refresh_counter_intel(Kingdom& k) {
    double v = 20.0;
    if (has_tech(k, TechID::BUREAUCRACY) || k.politics.gov_type == GovernmentType::ABSOLUTISM)
        v += 10.0;
    if (k.politics.gov_type == GovernmentType::DEMOCRACY ||
        k.politics.religion_type == ReligionType::HUMANIST)
        v -= 5.0;
    if (v < 0.0) v = 0.0;
    if (v > 100.0) v = 100.0;
    k.politics.counter_intel = v;
}

void gain_espionage_points(Kingdom& k) {
    double add = 2.0;
    if (has_tech(k, TechID::WRITING)) add += 1.0;
    k.diplomacy.espionage_points = std::min(50.0, k.diplomacy.espionage_points + add);
}

bool attempt_espionage_mission(GameContext& ctx, Kingdom& source, Kingdom& target,
                               int turn, int action_kind, bool consume_points) {
    if (consume_points) {
        if (source.diplomacy.espionage_points < 20.0) return false;
        source.diplomacy.espionage_points -= 20.0;
    }

    double rate = 0.8 - (target.politics.counter_intel / 100.0);
    if (rate < 0.1) rate = 0.1;
    std::uniform_real_distribution<double> prob(0.0, 1.0);
    if (prob(ctx.global_rng) >= rate) {
        clamp_diplomacy(ctx, source.id, target.id, -10.0);
        std::ostringstream oss;
        oss << source.name << "国间谍在" << target.name << "国落网，两国关系恶化！";
        EventRecord event(turn, format_time(turn), EventType::INTERNATIONAL, source.id, oss.str(), true);
        event.involved_kingdom_ids = std::vector<int>{source.id, target.id};
        ctx.globalEventLog.push_back(event);
        return false;
    }

    if (action_kind < 0 || action_kind > 2) {
        std::uniform_int_distribution<int> pick(0, 2);
        action_kind = pick(ctx.global_rng);
    }

    std::ostringstream oss;
    if (action_kind == 0) {
        std::vector<TechID> stealable;
        for (TechID tid : target.tech.owned) {
            if (!has_tech(source, tid)) stealable.push_back(tid);
        }
        if (!stealable.empty() && prob(ctx.global_rng) < 0.5) {
            std::uniform_int_distribution<size_t> dist(0, stealable.size() - 1);
            TechID stolen = stealable[dist(ctx.global_rng)];
            source.tech.owned.push_back(stolen);
            source.update_cached_effects(ctx);
            oss << source.name << "国间谍窃取了" << target.name << "国的" << tech_display_name(stolen) << "技术";
        } else {
            oss << "疑似" << source.name << "国间谍所为";
        }
    } else if (action_kind == 1) {
        target.politics.stability = std::max(MIN_STABILITY, target.politics.stability - 5.0);
        if (prob(ctx.global_rng) < 0.3) {
            GameContext::InternalEvent ev;
            ev.type = InternalEventType::REBELLION;
            ev.kingdom_id = target.id;
            ev.target_id = source.id;
            ev.value = 5.0;
            ev.turn = turn;
            ev.sub_type = 0;
            ctx.eventQueue.push(ev);
        }
        oss << NarrativeTranslator::get_narrative(
            "rebellion.espionage", {{"source", source.name}, {"target", target.name}});
    } else {
        target.population.food = std::max(0.0, target.population.food - 100.0);
        target.economy.treasury = std::max(0.0, target.economy.treasury - 50.0);
        oss << source.name << "国的间谍烧毁了" << target.name << "国的后勤粮草";
    }

    EventRecord event(turn, format_time(turn), EventType::INTERNATIONAL, source.id, oss.str(), true);
    event.involved_kingdom_ids = std::vector<int>{source.id, target.id};
    ctx.globalEventLog.push_back(event);
    return true;
}

void update_espionage(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    for (auto& k : kingdoms) {
        if (!k.alive) continue;
        refresh_counter_intel(k);
        gain_espionage_points(k);
    }

    WarQueryAdapter war(ctx);
    size_t n = kingdoms.size();
    for (size_t i = 0; i < n; ++i) {
        Kingdom& source = kingdoms[i];
        if (!source.alive) continue;
        if (source.diplomacy.espionage_points < 20.0) continue;
        for (size_t j = 0; j < n; ++j) {
            if (i == j) continue;
            Kingdom& target = kingdoms[j];
            if (!target.alive) continue;
            double rel = 50.0;
            if (source.id >= 0 && target.id >= 0 &&
                static_cast<size_t>(source.id) < ctx.diplomacyMatrix.size() &&
                static_cast<size_t>(target.id) < ctx.diplomacyMatrix[source.id].size()) {
                rel = ctx.diplomacyMatrix[source.id][target.id];
            }
            bool in_war = war.is_at_war(source.id, target.id);
            if (rel >= 30.0 && !in_war) continue;
            attempt_espionage_mission(ctx, source, target, turn, -1, true);
            break;
        }
    }
}
