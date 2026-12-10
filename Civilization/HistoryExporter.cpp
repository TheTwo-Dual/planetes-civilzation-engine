// ============================================================
// HistoryExporter.cpp - 从只读快照与事件日志导出客观历史
// ============================================================
#include "HistoryExporter.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <set>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "GameContext.h"
#include "Kingdom.h"
#include "NetworkSystem.h"
#include "PersonDecisionSystem.h"
#include "Types.h"

namespace {

std::vector<HistoryExporter::TurnHistorySnapshot> g_snapshots;

std::string fixed1(double value) {
    if (!std::isfinite(value)) return "n/a";
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << value;
    return out.str();
}

std::string fixed2(double value) {
    if (!std::isfinite(value)) return "n/a";
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << value;
    return out.str();
}

std::string distance_text(double value) {
    return value < 0.0 ? std::string("n/a") : fixed2(value);
}

std::string ratio_text(double pressure, double inertia) {
    if (inertia <= 1e-9) return pressure > 0.0 ? std::string("inf") : std::string("0.00");
    return fixed2(pressure / inertia);
}

std::string percent_change(double before, double after) {
    if (std::abs(before) < 1e-9) return "n/a";
    return fixed1((after - before) / before * 100.0) + "%";
}

const HistoryExporter::TurnHistorySnapshot* snapshot_at(int turn) {
    if (g_snapshots.empty()) return nullptr;
    auto it = std::upper_bound(
        g_snapshots.begin(), g_snapshots.end(), turn,
        [](int value, const HistoryExporter::TurnHistorySnapshot& snap) {
            return value < snap.turn;
        });
    if (it == g_snapshots.begin()) return nullptr;
    --it;
    return &(*it);
}

const HistoryExporter::KingdomHistoryState* kingdom_state_at(int turn, int kingdom_id) {
    const HistoryExporter::TurnHistorySnapshot* snap = snapshot_at(turn);
    if (snap == nullptr) return nullptr;
    for (const auto& state : snap->kingdoms) {
        if (state.kingdom_id == kingdom_id) return &state;
    }
    return nullptr;
}

const HistoryExporter::PersonHistoryState* person_state_at(int turn, int person_id) {
    const HistoryExporter::TurnHistorySnapshot* snap = snapshot_at(turn);
    if (snap == nullptr) return nullptr;
    for (const auto& state : snap->persons) {
        if (state.person_id == person_id) return &state;
    }
    return nullptr;
}

const Kingdom* find_kingdom(const std::vector<Kingdom>& kingdoms, int kingdom_id) {
    for (const Kingdom& k : kingdoms) {
        if (k.id == kingdom_id) return &k;
    }
    return nullptr;
}

std::string kingdom_label(const std::vector<Kingdom>& kingdoms, int kingdom_id, int turn) {
    const HistoryExporter::KingdomHistoryState* state = kingdom_state_at(turn, kingdom_id);
    if (state != nullptr && !state->name.empty()) return state->name;
    const Kingdom* k = find_kingdom(kingdoms, kingdom_id);
    if (k != nullptr && !k->name.empty()) return k->name;
    return "未知政权";
}

std::string person_label(const GameContext& ctx, int person_id) {
    const Person* person = ctx.find_person(person_id);
    if (person != nullptr && !person->name.empty()) return person->name;
    return "未知人物";
}

std::string classify_event(const EventRecord& ev) {
    const std::string& desc = ev.description;
    if (ev.type == EventType::FOUNDATION) return "foundation";
    if (ev.type == EventType::EXTINCTION) return "extinction";
    if (desc.find("灭亡！") != std::string::npos) return "extinction";
    if (desc.find("黄金时代") != std::string::npos) return "golden_age";
    if (ev.type == EventType::DISASTER && ev.primary_kingdom_id >= 0 &&
        desc.find("瘟疫") != std::string::npos) {
        if (desc.find("席卷") != std::string::npos ||
            desc.find("黑死病") != std::string::npos) {
            return "black_death";
        }
    }
    if (ev.type == EventType::POLITICAL) {
        if (desc.find("驾崩") != std::string::npos ||
            desc.find(" 崩。") != std::string::npos ||
            desc.find("崩，") != std::string::npos) {
            return "king_death";
        }
        if (desc.find("爆发革命") != std::string::npos ||
            desc.find("被推翻") != std::string::npos) {
            return "revolution";
        }
        if (desc.find("起事") != std::string::npos ||
            desc.find("起兵") != std::string::npos ||
            desc.find("发动叛变") != std::string::npos ||
            desc.find("宣布独立") != std::string::npos ||
            desc.find("建立新国") != std::string::npos ||
            desc.find("独立") != std::string::npos) {
            return "rebellion";
        }
    }
    return "";
}

bool contains_any(const std::string& text, const std::vector<std::string>& needles) {
    for (const std::string& needle : needles) {
        if (text.find(needle) != std::string::npos) return true;
    }
    return false;
}

std::string last_life_event(const Person& person);

bool is_abnormal_king_death(const GameContext& ctx, const EventRecord& ev) {
    for (const Person& person : ctx.persons) {
        if (person.kingdom_id != ev.primary_kingdom_id || person.death_turn != ev.turn) {
            continue;
        }
        if (person.name.empty() || ev.description.find(person.name) == std::string::npos) {
            continue;
        }
        const std::string death_record = last_life_event(person);
        if (contains_any(death_record, {"被推翻", "战死", "被处决", "处死", "暗杀",
                                        "遇刺", "瘟疫", "事故", "谋杀", "毒杀", "自杀"})) {
            return true;
        }
    }
    return false;
}

std::vector<int> key_person_ids(const GameContext& ctx, const EventRecord& ev,
                                const std::string& kind) {
    std::vector<int> ids;
    for (const Person& person : ctx.persons) {
        if (kind == "rebellion") {
            bool matched = false;
            for (const std::string& life : person.life_events) {
                if (!ev.description.empty() &&
                    life.find(ev.description) != std::string::npos) {
                    matched = true;
                    break;
                }
            }
            if (!matched && !ev.description.empty() &&
                ev.description.find(person.name) != std::string::npos) {
                matched = true;
            }
            if (matched) ids.push_back(person.id);
        } else if (kind == "king_death" || kind == "revolution") {
            if (person.kingdom_id != ev.primary_kingdom_id ||
                person.death_turn != ev.turn) {
                continue;
            }
            if (kind == "king_death" &&
                (person.name.empty() || ev.description.find(person.name) == std::string::npos)) {
                continue;
            }
            if (contains_any(person.life_events.empty() ? std::string() : person.life_events.back(),
                             {"驾崩", "崩", "被推翻"})) {
                ids.push_back(person.id);
            }
        } else if (kind == "extinction") {
            if (person.kingdom_id != ev.primary_kingdom_id ||
                person.death_turn != ev.turn) {
                continue;
            }
            if (contains_any(person.life_events.empty() ? std::string() : person.life_events.back(),
                             {"灭亡", "驾崩", "被推翻"})) {
                ids.push_back(person.id);
            }
        }
    }
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    return ids;
}

int person_event_turn(const GameContext& ctx, const Person& person) {
    int best = -1;
    for (const EventRecord& ev : ctx.globalEventLog) {
        if (ev.description.empty()) continue;
        for (const std::string& life : person.life_events) {
            if (life.find(ev.description) != std::string::npos) {
                best = std::max(best, ev.turn);
                break;
            }
        }
    }
    if (best < 0 && person.death_turn >= 0) best = person.death_turn;
    return best;
}

std::string last_life_event(const Person& person) {
    for (auto it = person.life_events.rbegin(); it != person.life_events.rend(); ++it) {
        if (!it->empty()) return *it;
    }
    return "";
}

void write_anchor(std::ostream& out, const GameContext& ctx,
                  const std::vector<Kingdom>& kingdoms,
                  const EventRecord& ev, const std::string& kind) {
    const int before_turn = ev.turn > 0 ? ev.turn - 1 : ev.turn;
    const auto* before = kingdom_state_at(before_turn, ev.primary_kingdom_id);
    const auto* after = kingdom_state_at(ev.turn, ev.primary_kingdom_id);
    const std::string name = kingdom_label(kingdoms, ev.primary_kingdom_id, before_turn);

    std::string title;
    if (kind == "foundation") title = "新政权建立：" + name;
    else if (kind == "extinction") title = name + "的覆灭";
    else if (kind == "king_death") title = name + "的统治者死亡与继位";
    else if (kind == "revolution") title = name + "的政权被推翻";
    else if (kind == "rebellion") title = name + "的分离与叛乱";
    else if (kind == "black_death") title = name + "的黑死病爆发";
    else if (kind == "plague") title = name + "的瘟疫爆发";
    else if (kind == "golden_age") title = name + "的黄金时代";
    else title = name + "的结构性事件";

    out << "\n【重大转折点：" << title << "】\n";
    out << "触发时间：第 " << ev.turn << " 回合。\n";
    out << "导火索：" << ev.description << "\n";

    if (kind != "foundation" && before != nullptr) {
        out << "事件前系统状态：人口 " << before->population
            << "；卫生度 " << fixed1(before->sanitation)
            << "；稳定度 " << fixed1(before->stability)
            << "；国库 " << fixed1(before->gold)
            << "；平均生存满足度 " << fixed2(before->average_survival_satisfaction / 100.0)
            << "；平均 P " << fixed1(before->average_pressure) << "。\n";
    }
    if (kind == "foundation" && after != nullptr) {
        out << "建国时系统状态：人口 " << after->population
            << "；卫生度 " << fixed1(after->sanitation)
            << "；稳定度 " << fixed1(after->stability)
            << "；平均 P " << fixed1(after->average_pressure) << "。\n";
    }

    const std::vector<int> ids = key_person_ids(ctx, ev, kind);
    if (kind == "rebellion") {
        bool wrote_person = false;
        for (size_t i = 0; i < ids.size() && i < 2; ++i) {
            const auto* p = person_state_at(before_turn, ids[i]);
            if (p == nullptr) p = person_state_at(ev.turn, ids[i]);
            if (p == nullptr) continue;
            wrote_person = true;
            out << "底层相变：" << p->name << "（ID " << p->person_id << "）"
                << "财富偏好 " << fixed2(p->wealth_preference)
                << "，财富满足度 " << fixed1(p->wealth_satisfaction)
                << "；P=" << fixed1(p->pressure)
                << "，I=" << fixed1(p->inertia)
                << "，P/I=" << ratio_text(p->pressure, p->inertia)
                << "；与统治者网络距离 " << distance_text(p->distance_to_ruler)
                << "，同国最大网络距离 " << distance_text(p->max_same_kingdom_distance)
                << "。";
            if (p->pressure > p->inertia) {
                out << " P 已越过 I，个人叛乱判据成立。\n";
            } else {
                out << " P 未越过 I；事件由网络连通与群体压力传导触发。\n";
            }
        }
        if (!wrote_person) {
            if (before != nullptr) {
                out << "底层相变：事件前该国平均 P=" << fixed1(before->average_pressure)
                    << "，平均生存满足度 "
                    << fixed2(before->average_survival_satisfaction / 100.0)
                    << "；事件记录显示需求缺口与网络结构同时越过阈值。\n";
            } else {
                out << "底层相变：事件记录显示需求缺口与网络结构同时越过阈值；无可用个人快照。\n";
            }
        }
        const Kingdom* new_kingdom = nullptr;
        for (const Kingdom& k : kingdoms) {
            if (k.establish_turn != ev.turn || k.id == ev.primary_kingdom_id) continue;
            if (std::find(ids.begin(), ids.end(), k.ruler.person_id) != ids.end()) {
                new_kingdom = &k;
                break;
            }
        }
        if (new_kingdom == nullptr) {
            for (const EventRecord& foundation : ctx.globalEventLog) {
                if (foundation.turn != ev.turn ||
                    foundation.type != EventType::FOUNDATION ||
                    foundation.primary_kingdom_id == ev.primary_kingdom_id) {
                    continue;
                }
                const Kingdom* k = find_kingdom(kingdoms, foundation.primary_kingdom_id);
                if (k == nullptr) continue;
                for (int id : ids) {
                    if (k->ruler.name == person_label(ctx, id)) {
                        new_kingdom = k;
                        break;
                    }
                }
                if (new_kingdom != nullptr) break;
            }
        }
        if (new_kingdom != nullptr) {
            out << "新政权：" << new_kingdom->name << "（ID " << new_kingdom->id << "）。\n";
        } else {
            std::vector<std::string> names;
            for (const EventRecord& foundation : ctx.globalEventLog) {
                if (foundation.turn != ev.turn ||
                    foundation.type != EventType::FOUNDATION ||
                    foundation.primary_kingdom_id == ev.primary_kingdom_id) {
                    continue;
                }
                const Kingdom* k = find_kingdom(kingdoms, foundation.primary_kingdom_id);
                if (k != nullptr) {
                    names.push_back(k->name + "（ID " + std::to_string(k->id) + "）");
                }
            }
            if (!names.empty()) {
                out << "同回合新生政权：";
                for (size_t i = 0; i < names.size(); ++i) {
                    if (i > 0) out << "；";
                    out << names[i];
                }
                out << "。\n";
            }
        }
    } else if (kind == "king_death" || kind == "revolution") {
        bool wrote_person = false;
        for (size_t i = 0; i < ids.size() && i < 2; ++i) {
            const auto* p = person_state_at(before_turn, ids[i]);
            if (p == nullptr) continue;
            wrote_person = true;
            out << "底层状态：" << p->name << "（ID " << p->person_id << "）"
                << "在死亡前快照中 P=" << fixed1(p->pressure)
                << "，I=" << fixed1(p->inertia)
                << "，P/I=" << ratio_text(p->pressure, p->inertia)
                << "，财富偏好 " << fixed2(p->wealth_preference)
                << "，财富满足度 " << fixed1(p->wealth_satisfaction)
                << "，与统治者网络距离 " << distance_text(p->distance_to_ruler)
                << "。\n";
            const Person* person = ctx.find_person(p->person_id);
            if (person != nullptr) {
                const std::string reason = last_life_event(*person);
                if (!reason.empty()) out << "死亡记录：" << reason << "\n";
            }
        }
        if (!wrote_person) {
            out << "底层状态：旧统治者的个人快照不可用；以王国级状态记录为准。\n";
        }
    } else if (kind == "extinction") {
        const Kingdom* k = find_kingdom(kingdoms, ev.primary_kingdom_id);
        if (k != nullptr) {
            out << "灭亡原因：" << (k->death_reason.empty() ? "未记录" : k->death_reason) << "。\n";
        }
        if (before != nullptr && after != nullptr) {
            out << "底层相变：人口 " << before->population << " -> " << after->population
                << "（" << percent_change(before->population, after->population) << "）"
                << "；卫生度 " << fixed1(before->sanitation) << " -> "
                << fixed1(after->sanitation)
                << "；稳定度 " << fixed1(before->stability) << " -> "
                << fixed1(after->stability) << "。\n";
        }
    } else if (kind == "black_death" || kind == "plague") {
        if (before != nullptr && after != nullptr) {
            out << "底层相变：人口 " << before->population << " -> " << after->population
                << "（" << percent_change(before->population, after->population) << "）"
                << "；卫生度 " << fixed1(before->sanitation) << " -> "
                << fixed1(after->sanitation)
                << "；平均生存满足度 "
                << fixed2(before->average_survival_satisfaction / 100.0) << " -> "
                << fixed2(after->average_survival_satisfaction / 100.0)
                << "；平均 P " << fixed1(before->average_pressure) << " -> "
                << fixed1(after->average_pressure) << "。\n";
        } else {
            out << "底层相变：事件已写入日志，但缺少相邻回合的完整人口/卫生快照。\n";
        }
    } else if (kind == "golden_age") {
        if (before != nullptr && after != nullptr) {
            out << "底层相变：国库 " << fixed1(before->gold) << " -> " << fixed1(after->gold)
                << "；稳定度 " << fixed1(before->stability) << " -> "
                << fixed1(after->stability)
                << "；平均财富满足度 "
                << fixed1(before->average_wealth_satisfaction) << " -> "
                << fixed1(after->average_wealth_satisfaction) << "。\n";
        } else {
            out << "底层相变：事件已写入日志，但缺少相邻回合的财富/稳定度快照。\n";
        }
    } else if (kind == "foundation" && after != nullptr) {
        out << "底层状态：新政权人口 " << after->population
            << "，卫生度 " << fixed1(after->sanitation)
            << "，稳定度 " << fixed1(after->stability)
            << "，平均 P " << fixed1(after->average_pressure) << "。\n";
    }
}

void write_key_person_summary(std::ostream& out, const GameContext& ctx,
                              const std::vector<Kingdom>& kingdoms) {
    std::vector<int> ids;
    for (const Person& person : ctx.persons) {
        bool key = false;
        for (const std::string& life : person.life_events) {
            if (contains_any(life, {"发动叛变", "起兵", "起事", "建立新国",
                                    "宣布独立", "关系网", "被国王处决", "处决",
                                    "被推翻"})) {
                key = true;
                break;
            }
        }
        if (key) ids.push_back(person.id);
    }
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());

    out << "\n========================================\n";
    out << "【关键人物底层物理总结】\n";
    out << "========================================\n";
    if (ids.empty()) {
        out << "（本局没有符合条件的关键人物）\n";
        return;
    }

    struct Summary {
        int id = -1;
        int snapshot_turn = -1;
        double pressure = -1.0;
        std::string name;
        std::string kingdom;
        std::string ending;
        const HistoryExporter::PersonHistoryState* state = nullptr;
    };
    std::vector<Summary> summaries;
    for (int id : ids) {
        const Person* person = ctx.find_person(id);
        if (person == nullptr) continue;
        int event_turn = person_event_turn(ctx, *person);
        if (event_turn < 0) event_turn = person->death_turn;
        if (event_turn < 0 && !g_snapshots.empty()) event_turn = g_snapshots.back().turn;
        int snapshot_turn = event_turn > 0 ? event_turn - 1 : event_turn;
        const auto* state = person_state_at(snapshot_turn, id);
        if (state == nullptr) state = person_state_at(event_turn, id);
        if (state == nullptr) continue;
        Summary summary;
        summary.id = id;
        summary.snapshot_turn = state->turn;
        summary.pressure = state->pressure;
        summary.name = state->name;
        summary.kingdom = kingdom_label(kingdoms, state->kingdom_id, state->turn);
        summary.ending = last_life_event(*person);
        if (summary.ending.empty()) {
            summary.ending = person->is_alive ? "存活至模拟结束" : "死亡记录缺失";
        }
        summary.state = state;
        summaries.push_back(summary);
    }
    std::sort(summaries.begin(), summaries.end(),
              [](const Summary& a, const Summary& b) {
                  if (std::abs(a.pressure - b.pressure) > 1e-9) return a.pressure > b.pressure;
                  return a.id < b.id;
              });
    const size_t limit = std::min<size_t>(summaries.size(), 10);
    for (size_t i = 0; i < limit; ++i) {
        const Summary& s = summaries[i];
        const auto* p = s.state;
        out << "\n人物：" << s.name << "（ID " << s.id << "；" << s.kingdom << "）\n";
        out << "结局：" << s.ending << "\n";
        out << "底层快照：第 " << s.snapshot_turn << " 回合"
            << "；财富偏好 " << fixed2(p->wealth_preference)
            << "，财富满足度 " << fixed1(p->wealth_satisfaction)
            << "；P=" << fixed1(p->pressure)
            << "，I=" << fixed1(p->inertia)
            << "，P/I=" << ratio_text(p->pressure, p->inertia)
            << "；与统治者网络距离 " << distance_text(p->distance_to_ruler)
            << "，同国最大网络距离 " << distance_text(p->max_same_kingdom_distance) << "。\n";
        out << "判据：P > I " << (p->pressure > p->inertia ? "成立" : "不成立")
            << "；distance < 2.0 "
            << (p->distance_to_ruler >= 0.0 && p->distance_to_ruler < 2.0 ? "成立" : "不成立")
            << "；dangerous_rebel=" << (p->dangerous_rebel ? "true" : "false") << "。\n";
    }
}

}  // namespace

namespace HistoryExporter {

void reset() {
    g_snapshots.clear();
}

void capture_turn(const GameContext& ctx, const std::vector<Kingdom>& kingdoms, int turn) {
    TurnHistorySnapshot snapshot;
    snapshot.turn = turn;

    for (const Kingdom& k : kingdoms) {
        KingdomHistoryState state;
        state.turn = turn;
        state.kingdom_id = k.id;
        state.name = k.name;
        state.alive = k.alive;
        state.population = k.total_population();
        state.settlements = static_cast<int>(k.territory.settlements.size());
        state.sanitation = k.population.sanitation;
        state.stability = k.politics.stability;
        state.gold = k.economy.gold;
        state.ruler_person_id = k.ruler.person_id;

        double pressure_sum = 0.0;
        double survival_sum = 0.0;
        double wealth_sum = 0.0;
        int count = 0;
        for (const Person& person : ctx.persons) {
            if (!person.is_alive || person.kingdom_id != k.id) continue;
            pressure_sum += person.pressure;
            survival_sum += PersonDecision::need_value(
                person.satisfaction, NeedType::SECURITY, 50.0);
            wealth_sum += PersonDecision::need_value(
                person.satisfaction, NeedType::WEALTH, 50.0);
            ++count;
        }
        if (count > 0) {
            state.average_pressure = pressure_sum / count;
            state.average_survival_satisfaction = survival_sum / count;
            state.average_wealth_satisfaction = wealth_sum / count;
        }
        snapshot.kingdoms.push_back(state);
    }

    for (const Person& person : ctx.persons) {
        if (!person.is_alive) continue;
        const Kingdom* kingdom = find_kingdom(kingdoms, person.kingdom_id);
        if (kingdom == nullptr) continue;

        PersonHistoryState state;
        state.turn = turn;
        state.person_id = person.id;
        state.kingdom_id = person.kingdom_id;
        state.name = person.name;
        state.pressure = person.pressure;
        state.inertia = person.inertia;
        state.wealth_satisfaction = PersonDecision::need_value(
            person.satisfaction, NeedType::WEALTH, 50.0);
        state.power_satisfaction = PersonDecision::need_value(
            person.satisfaction, NeedType::POWER, 50.0);
        state.security_satisfaction = PersonDecision::need_value(
            person.satisfaction, NeedType::SECURITY, 50.0);
        state.wealth_preference = PersonDecision::preference_value(
            person, NeedType::WEALTH);
        state.power_preference = PersonDecision::preference_value(
            person, NeedType::POWER);
        state.security_preference = PersonDecision::preference_value(
            person, NeedType::SECURITY);
        state.dangerous_rebel = person.dangerous_rebel;

        if (kingdom->ruler.person_id >= 0) {
            const double distance = NetworkSystem::total_distance(
                ctx, person.id, kingdom->ruler.person_id);
            if (std::isfinite(distance)) state.distance_to_ruler = distance;
        }

        double max_distance = -1.0;
        for (const Person& other : ctx.persons) {
            if (!other.is_alive || other.id == person.id ||
                other.kingdom_id != person.kingdom_id) {
                continue;
            }
            const double distance = NetworkSystem::total_distance(ctx, person.id, other.id);
            if (std::isfinite(distance)) max_distance = std::max(max_distance, distance);
        }
        state.max_same_kingdom_distance = max_distance;
        snapshot.persons.push_back(state);
    }

    g_snapshots.push_back(std::move(snapshot));
}

void write_world_history_file(const GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                              const std::string& dir) {
    std::ofstream out(dir + "/world_history.txt");
    if (!out) {
        std::cerr << "cannot create world_history.txt" << std::endl;
        return;
    }

    out << "========================================\n";
    out << "[World History Snapshot]\n";
    out << "只读后处理：所有数值来自每回合 Person/Kingdom 状态快照；\n";
    out << "不改变运行时物理规则，也不使用主观道德判断。\n";
    out << "========================================\n";

    if (g_snapshots.empty()) {
        out << "\n（没有可用的历史快照）\n";
        return;
    }

    struct Anchor {
        const EventRecord* event = nullptr;
        std::string kind;
    };
    std::vector<Anchor> anchors;
    std::set<std::string> seen;
    for (const EventRecord& ev : ctx.globalEventLog) {
        const std::string kind = classify_event(ev);
        if (kind.empty()) continue;
        if (kind == "king_death" && !is_abnormal_king_death(ctx, ev)) continue;
        const std::string key = kind + "|" + std::to_string(ev.turn) + "|" +
                                std::to_string(ev.primary_kingdom_id);
        if (!seen.insert(key).second) continue;
        Anchor anchor;
        anchor.event = &ev;
        anchor.kind = kind;
        anchors.push_back(anchor);
    }
    std::sort(anchors.begin(), anchors.end(),
              [](const Anchor& a, const Anchor& b) {
                  if (a.event->turn != b.event->turn) return a.event->turn < b.event->turn;
                  return a.event->description < b.event->description;
              });

    const int last_turn = g_snapshots.back().turn;
    const int era_turns = 20;
    for (int start = 0; start <= last_turn; start += era_turns) {
        const int end = std::min(last_turn, start + era_turns - 1);
        int person_samples = 0;
        int kingdom_samples = 0;
        double survival_sum = 0.0;
        double pressure_sum = 0.0;
        double wealth_sum = 0.0;
        double sanitation_sum = 0.0;
        int end_population = 0;
        int end_alive_kingdoms = 0;

        for (const TurnHistorySnapshot& snapshot : g_snapshots) {
            if (snapshot.turn < start || snapshot.turn > end) continue;
            for (const PersonHistoryState& person : snapshot.persons) {
                survival_sum += person.security_satisfaction;
                pressure_sum += person.pressure;
                wealth_sum += person.wealth_satisfaction;
                ++person_samples;
            }
            for (const KingdomHistoryState& kingdom : snapshot.kingdoms) {
                if (!kingdom.alive) continue;
                sanitation_sum += kingdom.sanitation;
                ++kingdom_samples;
            }
        }

        const TurnHistorySnapshot* last = snapshot_at(end);
        if (last != nullptr) {
            for (const KingdomHistoryState& kingdom : last->kingdoms) {
                if (!kingdom.alive) continue;
                ++end_alive_kingdoms;
                end_population += kingdom.population;
            }
        }

        out << "\n=== 纪元：第 " << start << " - " << end << " 回合 ===\n";
        out << "【系统状态分析】\n";
        if (person_samples > 0) {
            out << "人物样本 " << person_samples
                << "；平均生存满足度 " << fixed2(survival_sum / person_samples / 100.0)
                << "；社会平均压力 P " << fixed1(pressure_sum / person_samples)
                << "；平均财富满足度 " << fixed1(wealth_sum / person_samples) << "。\n";
        } else {
            out << "人物样本 0；本纪元没有存活人物快照。\n";
        }
        if (kingdom_samples > 0) {
            out << "政权样本 " << kingdom_samples
                << "；平均卫生度 " << fixed1(sanitation_sum / kingdom_samples)
                << "；期末存活政权 " << end_alive_kingdoms
                << "；期末总人口 " << end_population << "。\n";
        } else {
            out << "政权样本 0；本纪元没有存活政权快照。\n";
        }
        if (last != nullptr) {
            std::vector<const KingdomHistoryState*> major;
            for (const KingdomHistoryState& kingdom : last->kingdoms) {
                if (kingdom.alive) major.push_back(&kingdom);
            }
            std::sort(major.begin(), major.end(),
                      [](const KingdomHistoryState* a, const KingdomHistoryState* b) {
                          if (a->population != b->population) {
                              return a->population > b->population;
                          }
                          return a->kingdom_id < b->kingdom_id;
                      });
            if (!major.empty()) {
                out << "期末主要政权：";
                const size_t limit = std::min<size_t>(major.size(), 3);
                for (size_t i = 0; i < limit; ++i) {
                    if (i > 0) out << "；";
                    const KingdomHistoryState* k = major[i];
                    out << k->name << "（人口 " << k->population
                        << "，卫生 " << fixed1(k->sanitation)
                        << "，稳定 " << fixed1(k->stability)
                        << "，平均生存 "
                        << fixed2(k->average_survival_satisfaction / 100.0)
                        << "，平均 P " << fixed1(k->average_pressure) << "）";
                }
                out << "。\n";
            }
        }

        bool wrote_anchor = false;
        for (const Anchor& anchor : anchors) {
            if (anchor.event->turn < start || anchor.event->turn > end) continue;
            write_anchor(out, ctx, kingdoms, *anchor.event, anchor.kind);
            wrote_anchor = true;
        }
        if (!wrote_anchor) {
            out << "本纪元未记录到结构性转折点。\n";
        }
    }

    write_key_person_summary(out, ctx, kingdoms);
    out << "\n========================================\n";
    out << "快照结束。\n";
    out << "========================================\n";
    out.close();
}

}  // namespace HistoryExporter
