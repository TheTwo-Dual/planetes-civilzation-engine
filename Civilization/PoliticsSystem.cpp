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
#include "contracts/BalanceTable.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "PoliticsSystem.h"
#include "PersonSystem.h"
#include "PersonDecisionSystem.h"
#include "NetworkSystem.h"
#include "NarrativeSystem.h"
#include "ArtifactSystem.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "RoadSystem.h"
#include "EventSystem.h"
#include "Common.h"
#include "KingdomFactory.h"
#include "DataRegistry.h"
#include "SystemCalc.h"
#include "contracts/ContractAdapters.h"

static std::uint64_t narrative_seed(int turn, int person_id, int event_type, int salt = 0) {
    return static_cast<std::uint64_t>(turn) * 31u +
           static_cast<std::uint64_t>(person_id + 1) * 17u +
           static_cast<std::uint64_t>(event_type) * 7u +
           static_cast<std::uint64_t>(salt);
}

void update_government(GameContext& ctx, Kingdom& k, int turn) {
    bool has_feudal = false;
    bool has_absolutism = false;
    bool has_republican = false;
    bool has_democracy = false;
    for (TechID tid : k.tech.owned) {
        if (tid == TechID::FEUDALISM) has_feudal = true;
        else if (tid == TechID::ABSOLUTISM) has_absolutism = true;
        else if (tid == TechID::REPUBLICANISM) has_republican = true;
        else if (tid == TechID::DEMOCRACY) has_democracy = true;
    }
    GovernmentType next = GovernmentType::TRIBAL;
    if (has_feudal) next = GovernmentType::FEUDAL;
    if (has_absolutism) next = GovernmentType::ABSOLUTISM;
    if (has_republican) next = GovernmentType::REPUBLICAN;
    if (has_democracy) next = GovernmentType::DEMOCRACY;
    if (next == k.politics.gov_type) return;
    if (k.economy.gold < 500.0) return;
    if (k.politics.stability >= 60.0) {
        k.economy.gold -= 500.0;
        k.politics.gov_type = next;
        return;
    }
    std::uniform_real_distribution<double> prob(0.0, 1.0);
    if (prob(ctx.global_rng) >= 0.30) return;
    k.economy.gold -= 500.0;
    k.politics.gov_type = next;
    k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 20.0);
    GameContext::InternalEvent ev;
    ev.type = InternalEventType::REVOLUTION;
    ev.kingdom_id = k.id;
    ev.target_id = -1;
    ev.value = 0.0;
    ev.turn = turn;
    ev.sub_type = 1;
    ctx.eventQueue.push(ev);
}

void update_religion(GameContext& ctx, Kingdom& k, int turn) {
    bool has_poly = false;
    bool has_mono = false;
    bool has_humanist = false;
    for (TechID tid : k.tech.owned) {
        if (tid == TechID::POLYTHEISM) has_poly = true;
        else if (tid == TechID::MONOTHEISM) has_mono = true;
        else if (tid == TechID::RENAISSANCE_HUMANISM) has_humanist = true;
    }
    ReligionType next = ReligionType::PAGAN;
    if (has_poly) next = ReligionType::POLYTHEIST;
    if (has_mono) next = ReligionType::MONOTHEIST;
    if (has_humanist) {
        if (k.politics.gov_type == GovernmentType::DEMOCRACY ||
            k.politics.gov_type == GovernmentType::REPUBLICAN) {
            next = ReligionType::HUMANIST;
        } else if (k.politics.gov_type == GovernmentType::ABSOLUTISM ||
                   k.politics.gov_type == GovernmentType::FEUDAL) {
            next = ReligionType::MONOTHEIST;
        }
    }
    k.politics.religion_type = next;
    if (next == ReligionType::HUMANIST) {
        k.politics.has_heresy = false;
        return;
    }
    if (k.politics.religion_type == ReligionType::MONOTHEIST && !k.politics.has_heresy) {
        std::uniform_real_distribution<double> prob(0.0, 1.0);
        if (prob(ctx.global_rng) < 0.05) {
            k.politics.has_heresy = true;
            k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 10.0);
            std::ostringstream oss;
            oss << k.name << " 内部爆发宗教异端运动，社会陷入动荡！";
            EventRecord event(turn, format_time(turn), EventType::RELIGIOUS, k.id, oss.str(), false);
            ctx.globalEventLog.push_back(event);
        }
    }
}

void update_classes(GameContext& ctx, Kingdom& k, int turn) {
    auto drift = [](double& p) {
        p += (33.3 - p) * 0.01;
    };
    drift(k.politics.noble_power);
    drift(k.politics.merchant_power);
    drift(k.politics.clergy_power);

    // 政策：启蒙法令：贵族权力每回合 -2
    auto it = ctx.kingdom_policies.find(k.id);
    if (it != ctx.kingdom_policies.end() && it->second == Policy::ENLIGHTENED) {
        k.politics.noble_power -= 2.0;
    }

    switch (k.politics.gov_type) {
    case GovernmentType::FEUDAL:
    case GovernmentType::ABSOLUTISM:
        k.politics.noble_power += 0.5;
        break;
    case GovernmentType::REPUBLICAN:
        k.politics.merchant_power += 0.5;
        break;
    case GovernmentType::DEMOCRACY:
        k.politics.merchant_power += 0.3;
        k.politics.noble_power -= 0.3;
        break;
    default:
        break;
    }

    switch (k.politics.religion_type) {
    case ReligionType::MONOTHEIST:
        k.politics.clergy_power += 0.5;
        break;
    case ReligionType::HUMANIST:
        k.politics.clergy_power -= 0.5;
        break;
    default:
        break;
    }

    auto clamp_power = [](double& p) {
        if (p < 0.0) p = 0.0;
        if (p > 100.0) p = 100.0;
    };
    clamp_power(k.politics.noble_power);
    clamp_power(k.politics.merchant_power);
    clamp_power(k.politics.clergy_power);

    auto preferred = [](SocialClass c, GovernmentType g) -> bool {
        switch (c) {
        case SocialClass::NOBLES:
            return g == GovernmentType::FEUDAL || g == GovernmentType::ABSOLUTISM;
        case SocialClass::MERCHANTS:
            return g == GovernmentType::REPUBLICAN || g == GovernmentType::DEMOCRACY;
        default:
            return false;
        }
    };

    struct Cand { SocialClass cls; double* power; const char* name; };
    Cand cands[3] = {
        {SocialClass::NOBLES, &k.politics.noble_power, "贵族"},
        {SocialClass::MERCHANTS, &k.politics.merchant_power, "商人"},
        {SocialClass::CLERGY, &k.politics.clergy_power, "教士"},
    };
    for (int i = 0; i < 3; ++i) {
        if (*cands[i].power <= 80.0) continue;
        if (preferred(cands[i].cls, k.politics.gov_type)) continue;

        std::uniform_real_distribution<double> pen(5.0, 10.0);
        double penalty = pen(ctx.global_rng);
        k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - penalty);

        GameContext::InternalEvent ev;
        ev.type = InternalEventType::REBELLION;
        ev.kingdom_id = k.id;
        ev.target_id = -1;
        ev.value = penalty;
        ev.turn = turn;
        ev.sub_type = static_cast<int>(cands[i].cls);
        ctx.eventQueue.push(ev);

        const std::string conflict_text = NarrativeTranslator::get_narrative_random(
            "politics.class_conflict",
            narrative_seed(turn, k.id, static_cast<int>(EventType::POLITICAL), 1),
            {{"kingdom", k.name}, {"person", cands[i].name}});
        EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                          k.id, conflict_text, false);
        ctx.globalEventLog.push_back(event);

        *cands[i].power = 50.0;
        break;
    }
}

void update_stability(GameContext& ctx, Kingdom& k, const WorldData& world, int turn) {
    // 稳定度是政治系统的核心状态量，本函数按“先算净调整、再统一应用”的顺序处理：
    // 1) 粮食：人均粮食高于 GOOD 阈值 +10，低于 BAD 阈值 -20，中间线性插值；
    // 2) 战争：每场战争扣 STABILITY_WAR_PENALTY，民主制翻倍；war.timer 越高厌战扣分越多；
    // 3) 税率：超过 STABILITY_TAX_THRESHOLD 后按超出部分扣分；
    // 4) 人口规模、文明等级、道路连通、建筑/科技效果、叛乱风险修正；
    // 5) 再按平均战争疲惫扣分，并用凝聚力修正正向/负向恢复速度；
    // 最后 clamp 到 [MIN_STABILITY, MAX_STABILITY]，异端会额外 -2。
    double adjustment = 0.0;
    WarQueryAdapter war(ctx);
    if (k.personality.greed > 0.7 && k.personality.diplomacy < 0.3) {
        k.politics.tax_rate += 0.05;
    }

    int total_pop = k.total_population();
    if (total_pop > 0) {
        double food_per_pop = k.population.food / total_pop;
        if (food_per_pop > kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_GOOD)) {
            adjustment += 10.0;
        } else if (food_per_pop < kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_BAD)) {
            adjustment -= 20.0;
        } else {
            adjustment += (food_per_pop - kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_BAD)) /
                          (kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_GOOD) - kBalanceDefinitions.at(BalanceKey::STABILITY_FOOD_BAD)) * 30.0 - 20.0;
        }
    }

    int active_wars = 0;
    for (size_t i = 0; i < static_cast<size_t>(war.kingdom_count()); ++i) {
        if (i == static_cast<size_t>(k.id)) continue;
        if (war.is_at_war(k.id, static_cast<int>(i))) {
            active_wars++;
        }
    }
    double war_pen_scale = (k.politics.gov_type == GovernmentType::DEMOCRACY) ? 2.0 : 1.0;
    adjustment -= active_wars * kBalanceDefinitions.at(BalanceKey::STABILITY_WAR_PENALTY) * war_pen_scale;

    if (k.war.timer > 0) {
        double war_exhaustion = std::min(20.0, k.war.timer * kBalanceDefinitions.at(BalanceKey::WAR_STABILITY_DECAY));
        adjustment -= war_exhaustion * war_pen_scale;
    }

    if (k.politics.tax_rate > kBalanceDefinitions.at(BalanceKey::STABILITY_TAX_THRESHOLD)) {
        double excess = k.politics.tax_rate - kBalanceDefinitions.at(BalanceKey::STABILITY_TAX_THRESHOLD);
        adjustment -= excess * kBalanceDefinitions.at(BalanceKey::STABILITY_TAX_PENALTY);
    }

    if (total_pop > 500) {
        adjustment -= 5.0;
    }

    adjustment += k.civilization.level * 2.0;

    if (FeatureToggle::ROADS) {
        int connected = 0;
        for (const auto& s : k.territory.settlements) {
            if (s.is_capital) continue;
            if (is_settlement_connected_to_capital(ctx, k, s)) {
                connected++;
            }
        }
        adjustment += std::min(5.0, static_cast<double>(connected));
    }

    for (const auto& s : k.territory.settlements) {
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt) {
                    for (const Effect& eff : bd.effects) {
                        if (eff.stat == EffectStat::STABILITY) {
                            adjustment += eff.value;
                        }
                    }
                    break;
                }
            }
        }
    }
    for (TechID tech_id : k.tech.owned) {
        for (const auto& tech : globalTechPool) {
            if (tech.id == tech_id) {
                for (const Effect& eff : tech.effects) {
                    if (eff.stat == EffectStat::STABILITY) {
                        adjustment += eff.value;
                    }
                }
                break;
            }
        }
    }

    adjustment += (1.0 - k.mods.rebellion_risk_mod) * 10.0;

    double total_exhaustion = 0.0;
    int war_count = 0;
    for (size_t j = 0; j < static_cast<size_t>(war.kingdom_count()); ++j) {
        if (j == static_cast<size_t>(k.id)) continue;
        if (war.is_at_war(k.id, static_cast<int>(j))) {
            total_exhaustion += war.war_state(k.id, static_cast<int>(j)).exhaustion;
            war_count++;
        }
    }
    if (war_count > 0) {
        double avg_exhaustion = total_exhaustion / war_count;
        double stab_penalty = std::min(2.0, avg_exhaustion * 0.01);
        adjustment -= stab_penalty;
    }

    if (adjustment > 0) adjustment *= kBalanceDefinitions.at(BalanceKey::STABILITY_RECOVERY_HALF);
    if (adjustment > 0) adjustment *= (1.0 + (k.politics.cohesion - 50.0) * kBalanceDefinitions.at(BalanceKey::COHESION_STABILITY_RECOVERY_MOD));
    if (adjustment < 0) adjustment *= (1.0 + (50.0 - k.politics.cohesion) * kBalanceDefinitions.at(BalanceKey::COHESION_STABILITY_RECOVERY_MOD));

    k.politics.stability = std::max(MIN_STABILITY, std::min(MAX_STABILITY, k.politics.stability + adjustment));
    if (k.politics.has_heresy) {
        k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 2.0);
    }
    

}
void update_personality_dynamics(GameContext& ctx, Kingdom& k) {
    if (!k.alive) return;
    PersonSystem::refresh_notable_people(ctx, k);
    ArtifactSystem::apply_kingdom_crown_effects(ctx, k, ctx.current_turn);

    const int turn = ctx.current_turn;
    const bool at_war = k.war.in_world_war || k.war.timer > 0;
    const bool disadvantage = k.lost_battle_this_turn ||
                              static_cast<int>(k.territory.settlements.size()) <
                                  k.turn_start_settlements;

    std::vector<int> ids;
    for (const Person& p : k.notable_people) {
        if (p.is_alive) ids.push_back(p.id);
    }

    for (int id : ids) {
        Person* p = ctx.find_person(id);
        if (p == nullptr || !p->is_alive) continue;

        const bool is_ruler = p->id == k.ruler.person_id;
        const double wealth_pref = PersonDecision::preference_value(*p, NeedType::WEALTH);
        const bool wartime_merchant = at_war && wealth_pref > 1.5;
        bool is_commander = false;
        for (const Commander& c : k.military.commanders) {
            if (c.active && c.person_id == p->id) {
                is_commander = true;
                break;
            }
        }

        double& wealth = p->satisfaction[NeedType::WEALTH];
        if (k.economy.gold < 0.0 || k.politics.tax_rate > 0.3) {
            wealth -= 2.0;
        } else if (k.economy.gold > 0.0 && k.won_battle_this_turn) {
            wealth += 1.0;
        }
        if (wartime_merchant) wealth -= 2.0;
        wealth = std::max(0.0, std::min(100.0, wealth));

        double& power = p->satisfaction[NeedType::POWER];
        if (is_ruler || is_commander) {
            power += 0.5;
        } else {
            power -= 1.0;
        }
        power = std::max(0.0, std::min(100.0, power));

        double& security = p->satisfaction[NeedType::SECURITY];
        if ((at_war && disadvantage) || k.population.plague_timer > 0) {
            security -= 3.0;
        } else if (!at_war) {
            security += 0.5;
        }
        if (wartime_merchant) security -= 1.5;
        security = std::max(0.0, std::min(100.0, security));

        double pressure = 0.0;
        double inertia = 0.0;
        PersonSystem::compute_pressure_inertia(*p, k, pressure, inertia);
        auto policy_it = ctx.kingdom_policies.find(k.id);
        if (policy_it != ctx.kingdom_policies.end()) {
            pressure += PersonSystem::policy_pressure_bonus(*p, policy_it->second);
        }
        ArtifactSystem::apply_person_effects(ctx, *p, k, turn, pressure, inertia);
        p->pressure = pressure;
        p->inertia = inertia;
        p->dangerous_rebel = pressure >= PersonDecision::kThetaMeta * inertia;

        if (!at_war) {
            p->merchant_supply_cut = false;
        } else if (wartime_merchant && pressure > inertia) {
            if (!p->merchant_supply_cut) {
                p->merchant_supply_cut = true;
                std::string text = NarrativeTranslator::get_narrative_random(
                    "war.merchant_cut",
                    narrative_seed(ctx.current_turn, p->id,
                                   static_cast<int>(EventType::POLITICAL), 9),
                    {{"name", p->name}});
                PersonSystem::append_life_event(ctx, p->id, text);
                EventRecord event(ctx.current_turn, format_time(ctx.current_turn),
                                  EventType::POLITICAL, k.id, text, false);
                ctx.globalEventLog.push_back(event);
                std::cout << "[" << ctx.current_turn << "] " << text << std::endl;
            }
            k.economy.gold = std::max(0.0, k.economy.gold - 4.0);
            k.politics.stability = std::max(MIN_STABILITY, k.politics.stability - 1.0);
        }
        if (p->defeat_pressure > 0.0) {
            p->defeat_pressure = std::max(0.0, p->defeat_pressure - 1.0);
        }
    }

    (void)turn;
    PersonSystem::refresh_notable_people(ctx, k);
}

void update_person_satisfaction(GameContext& ctx, Kingdom& k) {
    update_personality_dynamics(ctx, k);
}

void log_failed_coup(GameContext& ctx, Kingdom& k, int person_id, int turn,
                     const std::string& reason) {
    if (turn - k.last_failed_coup_turn < 50) return;
    k.last_failed_coup_turn = turn;
    const Person* person = ctx.find_person(person_id);
    const std::string name = person != nullptr ? person->name : "无名者";
    const std::string suppressed_text = NarrativeTranslator::get_narrative_random(
        "politics.coup_suppressed",
        narrative_seed(turn, person_id, static_cast<int>(EventType::POLITICAL), 2),
        {{"kingdom", k.name}, {"person", name}, {"reason", reason},
         {"turn", std::to_string(turn)}});
    if (person != nullptr) {
        PersonSystem::append_life_event(ctx, person_id, suppressed_text);
    }
    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                      k.id, suppressed_text, false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << suppressed_text << std::endl;
}

void handle_rebellion(GameContext& ctx, Kingdom& k, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    if (k.territory.settlements.empty()) return;

    // 没有 P >= theta_meta * I 的个人，就不发生叛乱；稳定度本身不再是触发器。
    int rebel_person_id = PersonSystem::find_rebel_candidate(ctx, k, kingdoms);
    if (rebel_person_id < 0) return;

    // 网络层已经形成共振群体时，由 NetworkSystem 统一发动集体叛乱。
    std::vector<int> resonance_members;
    if (NetworkSystem::find_resonance_group(ctx, k, resonance_members) &&
        std::find(resonance_members.begin(), resonance_members.end(), rebel_person_id) !=
            resonance_members.end()) {
        return;
    }

    std::vector<int> non_capital_indices;
    for (size_t i = 0; i < k.territory.settlements.size(); ++i) {
        if (!k.territory.settlements[i].is_capital) {
            non_capital_indices.push_back(static_cast<int>(i));
        }
    }
    if (non_capital_indices.empty()) {
        log_failed_coup(ctx, k, rebel_person_id, turn, "没有可割据的非首都聚落");
        return;
    }

    std::uniform_int_distribution<size_t> dist(0, non_capital_indices.size() - 1);
    int idx = non_capital_indices[dist(ctx.global_rng)];
    Settlement& rebel_sett = k.territory.settlements[idx];
    Position rebel_pos = rebel_sett.pos;
    int rebel_pop = rebel_sett.population;
    int old_kingdom_id = k.id;

    if (static_cast<int>(kingdoms.size()) >= MAX_KINGDOM_COUNT) {
        log_failed_coup(ctx, k, rebel_person_id, turn, "王国数量已达上限");
        return;
    }
    int new_id = create_kingdom(ctx, kingdoms, world, rebel_pos.x, rebel_pos.y, turn);
    ctx.resize_matrices(kingdoms.size());

    Kingdom& mother = kingdoms[old_kingdom_id];
    Kingdom& rebel_kingdom = kingdoms[new_id];
    if (!PersonSystem::promote_rebel(ctx, mother, rebel_kingdom, rebel_person_id, turn)) {
        log_failed_coup(ctx, k, rebel_person_id, turn, "核心党羽临阵倒戈");
        return;
    }
    PersonSystem::purge_rebel_family(ctx, mother, rebel_person_id, turn);
    const Person* rebel_person = ctx.find_person(rebel_person_id);
    std::string narrative;
    if (rebel_person != nullptr) {
        narrative = PersonDecision::rebellion_narrative(*rebel_person);
        PersonSystem::append_life_event(ctx, rebel_person_id, narrative);
    }

    int transferred_pop = std::max(Balance::MIN_SETTLEMENT_POP, rebel_pop * 80 / 100);
    rebel_kingdom.territory.settlements[0].population = transferred_pop;
    rebel_kingdom.territory.settlements[0].init_age_groups(transferred_pop, ctx);
    rebel_kingdom.politics.stability = 50.0;

    int center_idx = linear_index(rebel_pos.x, rebel_pos.y, WORLD_WIDTH);
    mother.territory.tiles.erase(center_idx);
    mother.territory.settlements.erase(mother.territory.settlements.begin() + idx);

    mother.military.infantry = std::max(0.0, mother.military.infantry - 10.0);
    mother.politics.stability = std::min(MAX_STABILITY, mother.politics.stability + 15.0);
    mother.politics.cohesion = std::max(kBalanceDefinitions.at(BalanceKey::COHESION_MIN),
                                        mother.politics.cohesion - kBalanceDefinitions.at(BalanceKey::COHESION_REBELLION_PENALTY));

    if (narrative.empty()) {
        narrative = NarrativeTranslator::get_narrative_random(
            "rebellion.unnamed",
            narrative_seed(turn, rebel_person_id,
                           static_cast<int>(EventType::POLITICAL), 10),
            {{"mother", mother.name}, {"rebel", rebel_kingdom.name}});
    }
    EventRecord event(turn, format_time(turn),
                      EventType::POLITICAL, mother.id, narrative, false,
                      rebel_pos.x, rebel_pos.y);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << narrative << std::endl;
}
void check_revolution(GameContext& ctx, Kingdom& k, int turn, bool forced) {
    if (!forced) {
        if (k.politics.stability >= kBalanceDefinitions.at(BalanceKey::REVOLUTION_STABILITY_THRESHOLD)) return;

        std::uniform_real_distribution<double> prob(0.0, 1.0);
        if (prob(ctx.global_rng) >= kBalanceDefinitions.at(BalanceKey::REVOLUTION_PROB)) return;
    }

    k.name = generate_settlement_name(ctx, true) + "共和国";

    if (!k.ruler.history.empty()) {
        k.ruler.history.back().reign_end_turn = turn;
    }

    const int old_king_id = k.ruler.person_id;
    const std::string old_king_name = k.ruler.name;
    PersonSystem::retire_ruler_person(ctx, k, turn, k.ruler.name + " 被推翻。");

    std::array<double,5> old_personality = {{
            k.personality.aggression, k.personality.greed, k.personality.caution,
            k.personality.industriousness, k.personality.diplomacy
        }
    };
    generate_new_king(ctx, k, old_personality, false);
    // U2: inherit 40% of deep hatred (national trauma)
    {
        std::vector<MemoryEvent> inherited;
        for (const auto& mem : k.ruler.memories) {
            if (mem.emotion < -5.0) {
                MemoryEvent inv(turn, mem.target_kingdom_id, "[传承]" + mem.description, mem.emotion * 0.4);
                inherited.push_back(inv);
            }
        }
        for (const auto& im : inherited) k.ruler.memories.push_back(im);
    }
    KingRecord new_record(k.ruler.name, turn);
    k.ruler.history.push_back(new_record);
    PersonSystem::sync_kingdom_persons(ctx, k, turn);
    ArtifactSystem::on_usurpation(ctx, old_king_id, k.ruler.person_id,
                                  old_king_name, k.ruler.name, turn);

    k.politics.stability = 60.0;
    k.military.infantry *= 0.8;

    const std::string revolution_text = NarrativeTranslator::get_narrative_random(
        "politics.revolution",
        narrative_seed(turn, k.id, static_cast<int>(EventType::POLITICAL), 3),
        {{"kingdom", k.name}, {"ruler", k.ruler.name},
         {"turn", std::to_string(turn)}});
    EventRecord event(turn, format_time(turn),
                      EventType::POLITICAL, k.id, revolution_text, false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << revolution_text << std::endl;
}
void check_king_death(GameContext& ctx, Kingdom& k, int turn) {
    // 国王死亡概率 = 基础衰老 + 高龄惩罚 + 战争压力 + 低稳定度压力。
    // 50 岁后每多 1 岁增加 KING_DEATH_AGE_PER_YEAR；80 岁后再叠加高龄项；
    // 战争期间和稳定度低于 30 都会额外提高死亡概率。
    double death_prob = 0.0;
    if (k.ruler.age > kBalanceDefinitions.at(BalanceKey::KING_DEATH_AGE_BASE)) {
        int age_over = k.ruler.age - kBalanceDefinitions.at(BalanceKey::KING_DEATH_AGE_BASE);
        death_prob += age_over * kBalanceDefinitions.at(BalanceKey::KING_DEATH_AGE_PER_YEAR);
    }
    if (k.ruler.age > 80) {
        death_prob += (k.ruler.age - 80) * 0.01;
    }
    if (k.war.timer > 0) {
        death_prob += kBalanceDefinitions.at(BalanceKey::KING_DEATH_WAR_BONUS);
    }
    if (k.politics.stability < 30.0) {
        death_prob += (30.0 - k.politics.stability) / 100.0 * 0.1;
    }
    death_prob = std::min(0.95, death_prob);

    std::uniform_real_distribution<double> prob(0.0, 1.0);
    if (prob(ctx.global_rng) >= death_prob) return;

    // 判定死亡后立刻切换状态：本回合后续的战争、外交、经济读取的必须是新王。
    // 讣告和继位文案只入队，由回合末 drain_internal_event_queue 统一打印。
    apply_king_death(ctx, k, turn);
}

void apply_king_death(GameContext& ctx, Kingdom& k, int turn) {
    int old_age = k.ruler.age;
    std::string old_name = k.ruler.name;
    const int old_king_id = k.ruler.person_id;

    std::vector<std::string> log_lines;

    // 讣告要在新王覆盖 ruler 之前生成，用的是老王在位期间的统计。
    if (!k.ruler.history.empty()) {
        int reign_start = k.ruler.history.back().reign_start_turn;
        int reign_length = turn - reign_start;
        int wars_during = k.war.total_wars;
        int max_territory = k.territory.max_territory_size;
        double gold_reserve = k.economy.gold;

        std::ostringstream gold_ss;
        gold_ss << std::fixed << gold_reserve;
        log_lines.push_back(NarrativeTranslator::get_narrative_random(
            "politics.obit",
            narrative_seed(turn, old_king_id, static_cast<int>(EventType::POLITICAL), 4),
            {{"turn", std::to_string(turn)},
             {"old", old_name},
             {"reign", std::to_string(reign_length)},
             {"wars", std::to_string(wars_during)},
             {"max_territory", std::to_string(max_territory)},
             {"gold", gold_ss.str()}}));
    }

    if (!k.ruler.history.empty()) {
        k.ruler.history.back().reign_end_turn = turn;
    }

    // 新王继承老王的性格基线，再由 generate_new_king 做随机扰动；
    // 这里的 RNG 消耗必须发生在死亡判定当场，不能拖到回合末。
    PersonSystem::retire_ruler_person(ctx, k, turn, old_name + " 驾崩。");

    std::array<double,5> old_personality = {{
        k.personality.aggression, k.personality.greed, k.personality.caution,
        k.personality.industriousness, k.personality.diplomacy
    }};
    generate_new_king(ctx, k, old_personality, false);

    std::uniform_int_distribution<int> age_dist(18, 40);
    k.ruler.age = age_dist(ctx.global_rng);

    KingRecord new_record(k.ruler.name, turn);
    k.ruler.history.push_back(new_record);

    // 新王登基有 30% 概率带来一名新指挥官，和旧版行为保持一致。
    std::uniform_real_distribution<double> cmd_prob(0.0, 1.0);
    if (cmd_prob(ctx.global_rng) < 0.3) {
        Commander new_cmd(generate_commander_name(ctx), 0.5, 0.5);
        k.military.commanders.push_back(new_cmd);
    }
    PersonSystem::sync_kingdom_persons(ctx, k, turn);
    ArtifactSystem::on_king_succession(ctx, old_king_id, k.ruler.person_id,
                                      old_name, k.ruler.name, turn);

    log_lines.push_back(NarrativeTranslator::get_narrative_random(
        "politics.king_death",
        narrative_seed(turn, old_king_id, static_cast<int>(EventType::POLITICAL), 5),
        {{"kingdom", k.name},
         {"old", old_name},
         {"age", std::to_string(old_age)},
         {"ruler", k.ruler.name},
         {"turn", std::to_string(turn)}}));

    // 日志延迟到回合末输出，保证本回合所有即时状态已经生效。
    GameContext::InternalEvent ev;
    ev.type = InternalEventType::KING_DEATH;
    ev.kingdom_id = k.id;
    ev.target_id = -1;
    ev.value = old_age;
    ev.turn = turn;
    ev.sub_type = 1;  // 1 = 状态已执行，仅打印日志
    for (size_t i = 0; i < log_lines.size(); ++i) {
        if (i) ev.extra_data += '\x1f';
        ev.extra_data += log_lines[i];
    }
    ctx.eventQueue.push(ev);
}
void update_civilization_level(GameContext& ctx, Kingdom& k, int turn) {
    // 文明等级由“文化健康度 + 科技 + 稳定度 + 人口 + 领土”综合评分驱动：
    // - 文化健康度目标值由文化建筑、稳定度、科技共同决定，并按 5% 平滑逼近；
    // - 评分超过升级阈值且不在降级冷却时升级，进入稳定期；
    // - 评分低于降级阈值并持续若干回合后降级；
    // - 具体阈值和冷却回合来自 BalanceTable，便于调参。
    int cultural_buildings = 0;
    for (const auto& s : k.territory.settlements) {
        for (BuildingType bt : s.buildings) {
            for (const auto& bd : globalBuildingData) {
                if (bd.type == bt && bd.category == "culture") {
                    cultural_buildings++;
                    break;
                }
            }
        }
    }
    double building_factor = std::min(1.0, cultural_buildings / (k.territory.settlements.size() * 2.0 + 1.0));
    double stability_factor = k.politics.stability / 100.0;  // 0~1
    double tech_factor = k.tech.level / MAX_TECH_LEVEL; // 0~1
    double target_culture_health = 0.2 + 0.6 * building_factor + 0.4 * stability_factor + 0.3 * tech_factor;
    target_culture_health = std::max(0.2, std::min(1.8, target_culture_health));
    
    k.civilization.health += (target_culture_health - k.civilization.health) * 0.05;
    k.civilization.health = std::max(0.1, std::min(2.0, k.civilization.health));

    double base_score = 0.0;
    base_score += k.civilization.health * 2.0;
    base_score += k.tech.level * 0.3;
    base_score += (k.politics.stability / 100.0) * 1.5;
    int pop = k.total_population();
    base_score += std::min(1.0, pop / 200.0) * 0.8;
    base_score += std::min(1.0, k.territory.tiles.size() / 100.0) * 0.3;

    double upgrade_threshold = kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_BASE_UPGRADE_COST) + 
                                k.civilization.level * kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_PER_LEVEL_INCREMENT);
    double downgrade_threshold = upgrade_threshold;

    if (k.civilization.level < MAX_CIVILIZATION_LEVEL) {
        if (k.civilization.downgrade_timer == 0 && base_score > upgrade_threshold + kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_UPGRADE_THRESHOLD_OFFSET)) {
            k.civilization.level++;
            k.civilization.decline_timer = 0;
            k.civilization.upgrade_timer = kBalanceCounts.at(BalanceCountKey::CIV_LEVEL_STABILIZE_TURNS);
            k.civilization.downgrade_timer = 0;
            GameContext::InternalEvent ev;
            ev.type = InternalEventType::CIVILIZATION_UPGRADE;
            ev.kingdom_id = k.id;
            ev.target_id = -1;
            ev.value = k.civilization.level;
            ev.turn = turn;
            ev.sub_type = 0;
            ev.extra_data = std::to_string(k.civilization.level);
            ctx.eventQueue.push(ev);
        }
    }

    if (k.civilization.level > 0) {
        if (k.civilization.upgrade_timer == 0 && base_score < downgrade_threshold - kBalanceDefinitions.at(BalanceKey::CIV_LEVEL_DOWNGRADE_THRESHOLD_OFFSET)) {
            k.civilization.decline_timer++;
            if (k.civilization.decline_timer > 5) {
                k.civilization.level--;
                k.civilization.decline_timer = 0;
                k.civilization.downgrade_timer = kBalanceCounts.at(BalanceCountKey::CIV_LEVEL_STABILIZE_TURNS);
                k.civilization.upgrade_timer = 0;
                GameContext::InternalEvent ev2;
                ev2.type = InternalEventType::CIVILIZATION_DOWNGRADE;
                ev2.kingdom_id = k.id;
                ev2.target_id = -1;
                ev2.value = k.civilization.level;
                ev2.turn = turn;
                ev2.sub_type = 0;
                ev2.extra_data = std::to_string(k.civilization.level);
                ctx.eventQueue.push(ev2);
            }
        } else {
            k.civilization.decline_timer = std::max(0, k.civilization.decline_timer - 1);
        }
    } else {
        k.civilization.decline_timer = 0;
    }

    if (k.civilization.upgrade_timer > 0) k.civilization.upgrade_timer--;
    if (k.civilization.downgrade_timer > 0) k.civilization.downgrade_timer--;

    double min_mod = 0.7;
    double max_mod = 1.5;
    double ratio = static_cast<double>(k.civilization.level) / MAX_CIVILIZATION_LEVEL;
    k.civilization.effect_mod = min_mod + (max_mod - min_mod) * ratio;
    k.civilization.effect_mod = std::max(0.3, std::min(2.0, k.civilization.effect_mod));
}
void check_extinction(GameContext& ctx, Kingdom& k, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    if (!k.alive) return;
    bool extinct = k.territory.tiles.empty() || k.total_population() <= 0 ||
                   (k.politics.stability <= 0.0 && k.military.army() <= 0.0);
    if (!extinct) return;

    // U2: 亡国前将深仇大恨的流亡将领托付给周边同文化/同宗教国家，仇恨得以延续
    {
        std::map<int, double> grudge;
        for (const auto& m : k.ruler.memories) grudge[m.target_kingdom_id] += m.emotion;
        for (const auto& c : k.military.commanders) {
            if (!c.active) continue;
            for (const auto& m : c.memories) grudge[m.target_kingdom_id] += m.emotion;
        }
        for (const auto& kv : grudge) {
            if (kv.second >= Balance::MEMORY_REVENGE_HATRED_THRESHOLD) continue;
            int hated_target = kv.first;
            Kingdom* host = nullptr;
            for (auto& nk : kingdoms) {
                if (!nk.alive || nk.id == k.id || nk.id == hated_target) continue;
                if (!SystemCalc::kingdoms_share_border(ctx, k, nk)) continue;
                bool same_religion = (nk.politics.religion_type == k.politics.religion_type);
                bool same_culture = cosine_similarity(nk.culture.values, k.culture.values) > 0.5;
                if (!same_religion && !same_culture) continue;
                host = &nk;
                break;
            }
            if (host == nullptr) continue;
            MemoryEvent exile_mem(turn, hated_target,
                k.name + " 的流亡将领带来的国仇家恨", Balance::EXILE_HATRED_TRANSFER);
            if (hated_target >= 0 && hated_target < static_cast<int>(kingdoms.size())) {
                exile_mem.target_name = kingdoms[hated_target].name;
            }
            host->ruler.memories.push_back(exile_mem);
            for (auto& hc : host->military.commanders) {
                if (hc.active) hc.memories.push_back(exile_mem);
            }
            std::ostringstream eoss;
            eoss << k.name << " 的余部流亡至 " << host->name << "，将不灭的国仇家恨一并带去；";
            EventRecord eev(turn, format_time(turn), EventType::POLITICAL, host->id, eoss.str(), true);
            eev.involved_kingdom_ids = { k.id, host->id };
            ctx.globalEventLog.push_back(eev);
        }
    }

    if (k.territory.tiles.empty()) {
        k.death_reason = "领土丧失殆尽";
    } else if (k.total_population() <= 0) {
        k.death_reason = "人口灭绝";
    } else if (k.politics.stability <= 0.0 && k.military.army() <= 0.0) {
        k.death_reason = "稳定度与军队归零";
    } else {
        k.death_reason = "未知原因";
    }
    k.alive = false;
    k.death_turn = turn;
    PersonSystem::retire_kingdom_persons(ctx, k, turn, k.name + " 灭亡。");
    ArtifactSystem::on_kingdom_destroyed(ctx, k, turn, &kingdoms);
    // U2: if kingdom had deep hatred, generate rebel resistance at capital
    if (!k.territory.tiles.empty() && !k.territory.settlements.empty()) {
        int cap_idx = -1;
        for (size_t si = 0; si < k.territory.settlements.size(); ++si) {
            if (k.territory.settlements[si].is_capital) { cap_idx = si; break; }
        }
        if (cap_idx >= 0) {
            const auto& cap = k.territory.settlements[cap_idx];
            std::map<int, double> grudge_sum;
            for (const auto& mem : k.ruler.memories) {
                if (mem.emotion < Balance::MEMORY_REVENGE_HATRED_THRESHOLD)
                    grudge_sum[mem.target_kingdom_id] += mem.emotion;
            }
            for (const auto& c : k.military.commanders) {
                for (const auto& mem : c.memories) {
                    if (mem.emotion < Balance::MEMORY_REVENGE_HATRED_THRESHOLD)
                        grudge_sum[mem.target_kingdom_id] += mem.emotion;
                }
            }
            if (!grudge_sum.empty()) {
                int worst_target = -1;
                double worst_val = 0.0;
                for (const auto& kv : grudge_sum) {
                    if (kv.second < worst_val) { worst_val = kv.second; worst_target = kv.first; }
                }
                if (worst_target >= 0 && worst_target < static_cast<int>(kingdoms.size())) {
                    std::string target_name = kingdoms[worst_target].name;
                    std::ostringstream rebell_oss;
                    rebell_oss << k.name << " 的余部誓死不降，在首都附近建立根据地，时刻威胁" << target_name << "的安全。";
                    EventRecord rebell_ev(turn, format_time(turn), EventType::POLITICAL, worst_target, rebell_oss.str(), true);
                    rebell_ev.involved_kingdom_ids = { k.id, worst_target };
                    ctx.globalEventLog.push_back(rebell_ev);
                    std::cout << "[" << turn << "] " << rebell_oss.str() << std::endl;
                }
            }
        }
    }
    const std::string extinction_text = NarrativeTranslator::get_narrative_random(
        "politics.extinction",
        narrative_seed(turn, k.id, static_cast<int>(EventType::EXTINCTION), 6),
        {{"kingdom", k.name}, {"reason", k.death_reason}});
    EventRecord event(turn, format_time(turn), EventType::EXTINCTION,
                      k.id, extinction_text, false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << extinction_text << std::endl;
    for (int idx : k.territory.tiles) {
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        ctx.ownerMap[y][x] = -1;
        ctx.controlMap[y][x] = 0.0;
    }
    k.territory.tiles.clear();
    k.territory.settlements.clear();
}
#include <cmath>

void update_cohesion(GameContext& ctx, Kingdom& k, const std::vector<Kingdom>& kingdoms) {
    WorldQueryAdapter world(ctx);
    double target = kBalanceDefinitions.at(BalanceKey::INITIAL_COHESION);
    target += (k.politics.stability - 50.0) * kBalanceDefinitions.at(BalanceKey::COHESION_STABILITY_FACTOR);
    double avg_happiness = 0.0;
    for (const auto& s : k.territory.settlements) avg_happiness += s.happiness;
    if (!k.territory.settlements.empty()) {
        avg_happiness /= k.territory.settlements.size();
        target += (avg_happiness - 50.0) * kBalanceDefinitions.at(BalanceKey::COHESION_HAPPINESS_FACTOR);
    }
    if (k.territory.settlements.size() > 1 && k.territory.tiles.size() > 10) {
        std::vector<std::array<double, CULTURE_DIM>> samples;
        int count = 0;
        for (int idx : k.territory.tiles) {
            if (++count % 10 != 0) continue;
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            samples.push_back(world.culture_at(x, y));
        }
        if (samples.size() > 1) {
            double total_var = 0.0;
            for (int d = 0; d < CULTURE_DIM; ++d) {
                double mean = 0.0;
                for (const auto& s : samples) mean += s[d];
                mean /= samples.size();
                double var = 0.0;
                for (const auto& s : samples) var += (s[d] - mean) * (s[d] - mean);
                var /= samples.size();
                total_var += var;
            }
            double avg_var = total_var / CULTURE_DIM;
            double penalty = kBalanceDefinitions.at(BalanceKey::COHESION_CULTURE_VARIANCE_PENALTY) * (1.0 - std::exp(-avg_var * 2.0));
            target -= penalty;
        }
    }
    target += k.civilization.level * kBalanceDefinitions.at(BalanceKey::COHESION_CIV_LEVEL_BONUS);
    target += (k.personality.diplomacy - 0.5) * kBalanceDefinitions.at(BalanceKey::COHESION_DIPLOMACY_BONUS);
    if (k.war.timer > 0) {
        target -= kBalanceDefinitions.at(BalanceKey::COHESION_WAR_PENALTY_PER_TURN) * (k.war.timer / 10.0 + 1.0);
    }
    target = std::max(kBalanceDefinitions.at(BalanceKey::COHESION_MIN), std::min(kBalanceDefinitions.at(BalanceKey::COHESION_MAX), target));
    double diff = target - k.politics.cohesion;
    if (diff > kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN)) diff = kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN);
    if (diff < -kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN)) diff = -kBalanceDefinitions.at(BalanceKey::COHESION_CHANGE_MAX_PER_TURN);
    k.politics.cohesion += diff;
    k.politics.cohesion = std::max(kBalanceDefinitions.at(BalanceKey::COHESION_MIN), std::min(kBalanceDefinitions.at(BalanceKey::COHESION_MAX), k.politics.cohesion));
}
void apply_civilization_upgrade(GameContext& ctx, Kingdom& k, int turn) {
    std::ostringstream health_ss;
    health_ss << std::fixed << std::setprecision(2) << k.civilization.health;
    const std::string text = NarrativeTranslator::get_narrative_random(
        "politics.civ_up",
        narrative_seed(turn, k.id, static_cast<int>(EventType::CULTURAL), 7),
        {{"kingdom", k.name}, {"level", std::to_string(k.civilization.level)},
         {"health", health_ss.str()}});
    EventRecord event(turn, format_time(turn), EventType::CULTURAL,
                      k.id, text, false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << text << std::endl;
}
void apply_civilization_downgrade(GameContext& ctx, Kingdom& k, int turn) {
    std::ostringstream health_ss;
    health_ss << std::fixed << std::setprecision(2) << k.civilization.health;
    const std::string text = NarrativeTranslator::get_narrative_random(
        "politics.civ_down",
        narrative_seed(turn, k.id, static_cast<int>(EventType::POLITICAL), 8),
        {{"kingdom", k.name}, {"level", std::to_string(k.civilization.level)},
         {"health", health_ss.str()}});
    EventRecord event(turn, format_time(turn), EventType::POLITICAL,
                      k.id, text, false);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << text << std::endl;
}
