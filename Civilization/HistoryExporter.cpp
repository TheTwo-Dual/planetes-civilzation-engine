// ============================================================
// HistoryExporter.cpp - 从只读快照与事件日志导出客观历史
// ============================================================
#include "HistoryExporter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "GameContext.h"
#include "Kingdom.h"
#include "NarrativeSystem.h"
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

std::uint64_t narrative_seed(int turn, int person_id, int event_type, int salt = 0) {
    return static_cast<std::uint64_t>(turn) * 31u +
           static_cast<std::uint64_t>(person_id + 1) * 17u +
           static_cast<std::uint64_t>(event_type) * 7u +
           static_cast<std::uint64_t>(salt);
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

std::string faction_charter_label(FactionCharter charter) {
    switch (charter) {
        case FactionCharter::TRADE: return "商盟";
        case FactionCharter::DEFENSE: return "防御盟约";
        case FactionCharter::BALANCE: return "制衡";
        case FactionCharter::CULTURE: return "文教";
        case FactionCharter::MIXED: return "混合";
    }
    return "混合";
}

std::string faction_action_label(FactionActionType type) {
    switch (type) {
        case FactionActionType::TRADE_PACT: return "贸易协定";
        case FactionActionType::CONVOY: return "护航";
        case FactionActionType::COMMON_DEFENSE: return "共同防御";
        case FactionActionType::SANCTION: return "制裁";
        case FactionActionType::MEDIATION: return "调停";
        case FactionActionType::RELIEF: return "救济";
        case FactionActionType::RECOGNITION: return "承认";
    }
    return "共同行动";
}

std::string faction_action_status_label(FactionActionStatus status) {
    switch (status) {
        case FactionActionStatus::PROPOSED: return "提议中";
        case FactionActionStatus::ACTIVE: return "进行中";
        case FactionActionStatus::SUCCEEDED: return "成功";
        case FactionActionStatus::DECLINED: return "被拒绝";
        case FactionActionStatus::FAILED: return "失败";
        case FactionActionStatus::EXPIRED: return "已到期";
    }
    return "未知";
}

bool is_faction_action_event_name(const std::string& name) {
    return name == "阵营贸易协定" || name == "阵营护航" ||
           name == "阵营救济" || name == "阵营制裁" ||
           name == "阵营调停" || name == "阵营共同防御" ||
           name == "阵营参战" || name == "拒绝共同防御" ||
           name == "拒绝共同行动" || name == "阵营行动失败";
}

bool is_faction_anchor_kind(const std::string& kind) {
    return kind == "faction_founded" || kind == "faction_join" ||
           kind == "faction_exit" || kind == "faction_leader" ||
           kind == "faction_action" || kind == "faction_dissolve" ||
           kind == "faction_defect";
}

std::string text_between(const std::string& text, const std::string& begin,
                         const std::string& end) {
    const size_t start = text.find(begin);
    if (start == std::string::npos) return "";
    const size_t value_start = start + begin.size();
    const size_t value_end = text.find(end, value_start);
    if (value_end == std::string::npos) return text.substr(value_start);
    return text.substr(value_start, value_end - value_start);
}

std::string faction_name_from_event(const EventRecord& ev,
                                    const std::string& kind) {
    const std::string& desc = ev.description;
    if (kind == "faction_founded" || kind == "faction_dissolve") {
        return text_between(desc, "】", " 在");
    }
    if (kind == "faction_join") return text_between(desc, "】", " 加入");
    if (kind == "faction_exit") return text_between(desc, "】", " 离开");
    if (kind == "faction_leader") return text_between(desc, "】", " 的盟主");
    if (kind == "faction_action") return text_between(desc, "】", " ");
    return "";
}

std::string faction_action_summary(const std::vector<Kingdom>& kingdoms,
                                   const FactionCommonAction& action,
                                   int turn) {
    const std::string label = faction_action_label(action.type);
    const std::string status = faction_action_status_label(action.status);
    std::string target;
    if (action.target_kingdom_id >= 0) {
        target = kingdom_label(kingdoms, action.target_kingdom_id, turn);
    }
    if (!target.empty()) return label + " " + target + "（" + status + "）";
    return label + "（" + status + "）";
}

std::vector<std::string> faction_actions_for_epoch(
    const GameContext& ctx, const std::vector<Kingdom>& kingdoms,
    int faction_id, int start, int end) {
    std::vector<const FactionCommonAction*> actions;
    for (const FactionCommonAction& action : ctx.faction_actions) {
        if (action.faction_id != faction_id) continue;
        const bool started_here = action.start_turn >= start &&
                                  action.start_turn <= end;
        const bool active_at_end = action.status == FactionActionStatus::ACTIVE &&
                                   action.start_turn <= end &&
                                   action.expire_turn > end;
        if (!started_here && !active_at_end) continue;
        actions.push_back(&action);
    }
    std::sort(actions.begin(), actions.end(),
              [](const FactionCommonAction* a, const FactionCommonAction* b) {
                  if (a->start_turn != b->start_turn) {
                      return a->start_turn < b->start_turn;
                  }
                  return a->id < b->id;
              });
    std::vector<std::string> result;
    for (const FactionCommonAction* action : actions) {
        result.push_back(faction_action_summary(kingdoms, *action, end));
        if (result.size() >= 4) break;
    }
    return result;
}

std::string classify_event(const EventRecord& ev) {
    const std::string& desc = ev.description;
    if (ev.name == "阵营成立") return "faction_founded";
    if (ev.name == "阵营加入") return "faction_join";
    if (ev.name == "阵营退出") return "faction_exit";
    if (ev.name == "盟主更替") return "faction_leader";
    if (ev.name == "阵营解散") return "faction_dissolve";
    if (ev.name == "阵营叛逃") return "faction_defect";
    if (is_faction_action_event_name(ev.name)) return "faction_action";
    if (ev.name.rfind("combo_", 0) == 0) return "action_combo";
    if (desc.find("[撕毁条约]") != std::string::npos) return "betrayal";
    if (desc.find("【背刺】") != std::string::npos) return "betrayal";
    if (desc.find("【缔约】") != std::string::npos) return "treaty";
    if (desc.find("【文化巨作】") != std::string::npos) return "cultural_work";
    if (desc.find("【焚书】") != std::string::npos ||
        desc.find("从此失传") != std::string::npos) return "knowledge_destruction";
    if (desc.find("【战利品】") != std::string::npos) return "cultural_loot";
    if (desc.find("【异端经卷】") != std::string::npos) return "cultural_heresy";
    if (desc.find("【流传】") != std::string::npos) return "cultural_spread";
    if (desc.find("【宗教战争】") != std::string::npos) return "religious_war";
    if (desc.find("【商路被劫】") != std::string::npos) return "caravan_raid";
    if (desc.find("【暴风雪失联】") != std::string::npos) return "caravan_blizzard";
    if (desc.find("【税制改革】") != std::string::npos) return "tax_reform";
    if (desc.find("【政令起草】") != std::string::npos ||
        desc.find("【政令生效】") != std::string::npos) return "decree";
    if (desc.find("【政令作废】") != std::string::npos) return "decree_revoked";
    if (desc.find("【抗税暴动】") != std::string::npos) return "rebellion";
    if (desc.find("【城市独立】") != std::string::npos) return "secession";
    if (desc.find("【暴动】") != std::string::npos) return "riot";
    if (desc.find("【篡位】") != std::string::npos) return "usurp";
    if (desc.find("【叛逃】") != std::string::npos) return "flee";
    if (desc.find("【赈灾】") != std::string::npos) return "aid";
    if (desc.find("【异端起义】") != std::string::npos) return "heresy_rebellion";
    if (desc.find("【文化冲突】") != std::string::npos) return "culture_clash";
    if (desc.find("【围城】") != std::string::npos) return "siege";
    if (desc.find("【溃逃】") != std::string::npos) return "rout";
    if (desc.find("【溃逃失城】") != std::string::npos) return "rout";
    if (desc.find("【死战不退】") != std::string::npos) return "last_stand";
    if (desc.find("【山地受阻】") != std::string::npos) return "cavalry_blocked";
    if (desc.find("【强渡湿地】") != std::string::npos) return "wetland_crossing";
    if (desc.find("【百战余生】") != std::string::npos) return "bloody_battle";
    if (desc.find("【哗变】") != std::string::npos) return "mutiny";
    if (desc.find("【开城】") != std::string::npos) return "siege_surrender";
    if (desc.find("【献祭】") != std::string::npos) return "siege_sacrifice";
    if (desc.find("【城内暴动】") != std::string::npos) return "siege_riot";
    if (desc.find("【学者流亡】") != std::string::npos) return "scholar_exile";
    if (desc.find("【异端审判】") != std::string::npos ||
        desc.find("【学者遇害】") != std::string::npos) {
        return "scholar_execution";
    }
    if (desc.find("【知识断层】") != std::string::npos) return "knowledge_gap";
    if (desc.find("【屠城】") != std::string::npos) return "massacre";
    if (desc.find("【暴君之殇】") != std::string::npos) return "madness";
    if (desc.find("【痛史】") != std::string::npos) return "trauma";
    if (desc.find("【煽动异端】") != std::string::npos ||
        desc.find("【异端之火】") != std::string::npos) {
        return "incite_heresy";
    }
    if (desc.find("【附庸纳贡】") != std::string::npos) return "vassal_tribute";
    if (desc.find("【附庸独立】") != std::string::npos) return "vassal_independence";
    if (desc.find("【附庸】") != std::string::npos ||
        desc.find("【臣服】") != std::string::npos) return "vassalize";
    if (desc.find("【联姻】") != std::string::npos ||
        desc.find("【婚盟】") != std::string::npos) return "marriage";
    if (desc.find("【暗杀】") != std::string::npos ||
        desc.find("【毒酒】") != std::string::npos) return "assassination";
    if (desc.find("【继承危机】") != std::string::npos ||
        desc.find("[继承危机]") != std::string::npos) return "succession";
    if (ev.type == EventType::FOUNDATION) return "foundation";
    if (ev.type == EventType::EXTINCTION) return "extinction";
    if (desc.find("灭亡！") != std::string::npos) return "extinction";
    if (desc.find("【战报】") != std::string::npos) return "battle";
    if (desc.find("【饥荒】") != std::string::npos) return "famine";
    if (desc.find("【黑死病】") != std::string::npos) return "black_death";
    if (desc.find("黄金时代") != std::string::npos) return "golden_age";
    if (ev.type == EventType::DISASTER && ev.primary_kingdom_id >= 0 &&
        desc.find("瘟疫") != std::string::npos) {
        if (desc.find("席卷") != std::string::npos ||
            desc.find("黑死病") != std::string::npos) {
            return "black_death";
        }
    }
    if (ev.type == EventType::POLITICAL) {
        if (desc.find("发生阶级冲突") != std::string::npos ||
            desc.find("煽动叛乱") != std::string::npos) {
            return "rebellion";
        }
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

std::string trim_text(const std::string& text) {
    const size_t first = text.find_first_not_of(" \t\r\n\xA0");
    if (first == std::string::npos) return "";
    const size_t last = text.find_last_not_of(" \t\r\n\xA0");
    return text.substr(first, last - first + 1);
}

bool is_resonance_event(const EventRecord& ev) {
    return ev.description.find("串联起事") != std::string::npos ||
           ev.description.find("关系网") != std::string::npos;
}

std::string extract_resonance_cause(const EventRecord& ev) {
    const std::string& desc = ev.description;
    const size_t begin = desc.find("因 ");
    if (begin == std::string::npos) return "";
    const size_t end = desc.find(" 串联起事", begin);
    if (end == std::string::npos || end <= begin + 2) return "";
    return trim_text(desc.substr(begin + 2, end - begin - 2));
}

std::string cause_from_person(const HistoryExporter::PersonHistoryState* person) {
    if (person == nullptr) return "长期积压的怨愤";
    if (person->wealth_satisfaction <= person->power_satisfaction &&
        person->wealth_satisfaction <= person->security_satisfaction) {
        return "财富分配失衡";
    }
    if (person->power_satisfaction <= person->security_satisfaction) {
        return "权力被剥夺";
    }
    return "战乱与恐惧";
}

std::string cause_from_text(const std::string& text) {
    if (contains_any(text, {"财富", "苛捐", "欠饷", "贫困", "税"})) {
        return "财富分配失衡";
    }
    if (contains_any(text, {"权力", "猜忌", "仕途", "宫廷"})) {
        return "权力被剥夺";
    }
    if (contains_any(text, {"安全", "战乱", "恐惧", "瘟疫", "边境"})) {
        return "战乱与恐惧";
    }
    return "长期积压的怨愤";
}

std::string motive_key(const std::string& cause) {
    if (cause.find("财富") != std::string::npos) return "motive.wealth";
    if (cause.find("权力") != std::string::npos) return "motive.power";
    if (cause.find("战乱") != std::string::npos ||
        cause.find("安全") != std::string::npos) {
        return "motive.security";
    }
    return "motive.wealth";
}

std::string event_cause_text(const GameContext& ctx, const EventRecord& ev,
                             int before_turn, int leader_id) {
    const std::string extracted = extract_resonance_cause(ev);
    if (!extracted.empty()) return cause_from_text(extracted);
    const auto* person = person_state_at(before_turn, leader_id);
    if (person == nullptr) person = person_state_at(ev.turn, leader_id);
    (void)ctx;
    return cause_from_person(person);
}

std::vector<int> event_participant_ids(const GameContext& ctx, const EventRecord& ev) {
    std::vector<int> ids;
    if (ev.description.empty()) return ids;
    for (const Person& person : ctx.persons) {
        for (const std::string& life : person.life_events) {
            if (life.find(ev.description) != std::string::npos) {
                ids.push_back(person.id);
                break;
            }
        }
    }
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    return ids;
}

int event_allies_count(const GameContext& ctx, const EventRecord& ev, int leader_id) {
    std::vector<int> ids = event_participant_ids(ctx, ev);
    if (!ids.empty()) return static_cast<int>(ids.size());
    return leader_id >= 0 ? 1 : 1;
}

const Kingdom* find_new_kingdom_for_event(const GameContext& ctx,
                                          const std::vector<Kingdom>& kingdoms,
                                          const EventRecord& ev,
                                          const std::vector<int>& ids) {
    const Kingdom* matched = nullptr;
    for (const Kingdom& k : kingdoms) {
        if (k.establish_turn != ev.turn || k.id == ev.primary_kingdom_id) continue;
        if (std::find(ids.begin(), ids.end(), k.ruler.person_id) != ids.end()) {
            matched = &k;
            break;
        }
    }
    if (matched != nullptr) return matched;

    for (const EventRecord& foundation : ctx.globalEventLog) {
        if (foundation.turn != ev.turn ||
            foundation.type != EventType::FOUNDATION ||
            foundation.primary_kingdom_id == ev.primary_kingdom_id) {
            continue;
        }
        const Kingdom* k = find_kingdom(kingdoms, foundation.primary_kingdom_id);
        if (k == nullptr) continue;
        for (int id : ids) {
            if (k->ruler.name == person_label(ctx, id)) return k;
        }
    }

    for (const Kingdom& k : kingdoms) {
        if (k.establish_turn == ev.turn && k.id != ev.primary_kingdom_id) {
            return &k;
        }
    }
    return nullptr;
}

std::vector<std::string> new_kingdom_names_for_event(const GameContext& ctx,
                                                     const std::vector<Kingdom>& kingdoms,
                                                     const EventRecord& ev) {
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
    return names;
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
    else if (kind == "rebellion" &&
             ev.description.find("[继承危机]") != std::string::npos) {
        title = name + "的王位继承危机";
    }
    else if (kind == "rebellion") title = name + "的叛乱与政变";
    else if (kind == "battle") title = name + "的战役";
    else if (kind == "treaty") title = name + "的外交条约";
    else if (kind == "betrayal") title = name + "的背信弃义";
    else if (kind == "caravan_raid") title = name + "的商路劫案";
    else if (kind == "vassalize") title = name + "的附庸化";
    else if (kind == "vassal_independence") title = name + "的附庸独立";
    else if (kind == "marriage") title = name + "的政治联姻";
    else if (kind == "assassination") title = name + "的暗杀事件";
    else if (kind == "vassal_tribute") title = name + "的附庸纳贡";
    else if (kind == "secession") title = name + "的城市独立";
    else if (kind == "riot") title = name + "的城市暴动";
    else if (kind == "usurp") title = name + "的篡位政变";
    else if (kind == "flee") title = name + "的人物叛逃";
    else if (kind == "aid") title = name + "的赈灾";
    else if (kind == "massacre") title = name + "的屠城";
    else if (kind == "action_combo") title = name + "的组合行动";
    else if (kind == "madness") title = name + "统治者的疯狂";
    else if (kind == "trauma") title = name + "的集体创伤";
    else if (kind == "incite_heresy") title = name + "的异端煽动";
    else if (kind == "scholar_exile") title = name + "的学者流亡";
    else if (kind == "succession") title = name + "的王位继承危机";
    else if (kind == "black_death") title = name + "的黑死病爆发";
    else if (kind == "plague") title = name + "的瘟疫爆发";
    else if (kind == "famine") title = name + "的饥荒";
    else if (kind == "golden_age") title = name + "的黄金时代";
    else if (kind == "faction_founded") {
        title = "阵营成立：" + faction_name_from_event(ev, kind);
    } else if (kind == "faction_join") {
        title = "阵营加入：" + faction_name_from_event(ev, kind);
    } else if (kind == "faction_exit") {
        title = "阵营退出：" + faction_name_from_event(ev, kind);
    } else if (kind == "faction_leader") {
        title = "盟主更替：" + faction_name_from_event(ev, kind);
    } else if (kind == "faction_action") {
        title = "共同行动：" + ev.name;
    } else if (kind == "faction_dissolve") {
        title = "阵营解散：" + faction_name_from_event(ev, kind);
    } else if (kind == "faction_defect") {
        title = "阵营叛逃：" + faction_name_from_event(ev, kind);
    } else title = name + "的结构性事件";

    if (is_faction_anchor_kind(kind)) {
        out << "\n【重大转折点：" << title << "】\n";
        out << "触发时间：第 " << ev.turn << " 回合。\n";
        out << "事件ID：" << (ev.event_id >= 0 ? ev.event_id : ev.id)
            << "；父事件ID：" << ev.parent_event_id << "。\n";
        if (ev.parent_event_id >= 0) {
            const EventRecord* parent = ctx.find_event(ev.parent_event_id);
            if (parent != nullptr) {
                out << "因果父事件：" << parent->description << "\n";
            }
        }
        out << "阵营事件：" << ev.description << "\n";
        return;
    }

    out << "\n【重大转折点：" << title << "】\n";
    out << "触发时间：第 " << ev.turn << " 回合。\n";
    out << "事件ID：" << (ev.event_id >= 0 ? ev.event_id : ev.id)
        << "；父事件ID：" << ev.parent_event_id << "。\n";
    if (ev.parent_event_id >= 0) {
        const EventRecord* parent = ctx.find_event(ev.parent_event_id);
        if (parent != nullptr) {
            out << "因果父事件：" << parent->description << "\n";
        }
    }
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
        const int leader_id = ids.empty() ? -1 : ids.front();
        const auto* p = person_state_at(before_turn, leader_id);
        if (p == nullptr) p = person_state_at(ev.turn, leader_id);
        const bool is_actual_coup =
            ev.description.find("阶级冲突") == std::string::npos &&
            ev.description.find("煽动叛乱") == std::string::npos &&
            ev.description.find("镇压") == std::string::npos &&
            ev.description.find("被平息") == std::string::npos;
        const Kingdom* new_kingdom = is_actual_coup
            ? find_new_kingdom_for_event(ctx, kingdoms, ev, ids) : nullptr;
        const bool success = new_kingdom != nullptr;
        const int allies_count = event_allies_count(ctx, ev, leader_id);
        const std::string cause = event_cause_text(ctx, ev, before_turn, leader_id);
        const std::uint64_t seed = narrative_seed(
            ev.turn, leader_id, static_cast<int>(ev.type));

        std::string leader_name = p != nullptr ? p->name : "";
        if (leader_name.empty()) {
            if (ev.description.find("贵族") != std::string::npos) leader_name = "贵族集团";
            else if (ev.description.find("商人") != std::string::npos) leader_name = "商人集团";
            else if (ev.description.find("教士") != std::string::npos) leader_name = "教士集团";
            else if (ev.description.find("间谍") != std::string::npos) leader_name = "间谍网络";
            else leader_name = "匿名党羽";
        }
        const std::string new_name = success ? new_kingdom->name : "未建立";
        const std::string pressure_text = p != nullptr
            ? fixed1(p->pressure)
            : (before != nullptr ? fixed1(before->average_pressure) : "n/a");
        const std::string target_name =
            (before != nullptr && !before->ruler_name.empty())
                ? before->ruler_name : name;

        std::map<std::string, std::string> args = {
            {"person", leader_name},
            {"target", target_name},
            {"allies_count", std::to_string(allies_count)},
            {"ally_count", std::to_string(allies_count)},
            {"kingdom", name},
            {"cause", cause},
            {"new_kingdom", new_name},
            {"P", pressure_text},
            {"I", p != nullptr ? fixed1(p->inertia) : "n/a"},
            {"turn", std::to_string(ev.turn)}
        };
        out << NarrativeTranslator::get_narrative_random(
            success ? "event.coup_success" : "event.coup_fail", seed, args) << "\n";
        out << "动机判词："
            << NarrativeTranslator::get_narrative_random(
                   motive_key(cause), seed + 1, args)
            << "\n";

        if (p != nullptr) {
            std::map<std::string, std::string> metrics = {
                {"person", p->name},
                {"person_id", std::to_string(p->person_id)},
                {"wealth_pref", fixed2(p->wealth_preference)},
                {"wealth_sat", fixed1(p->wealth_satisfaction)},
                {"P", fixed1(p->pressure)},
                {"I", fixed1(p->inertia)},
                {"ratio", ratio_text(p->pressure, p->inertia)},
                {"distance", distance_text(p->distance_to_ruler)},
                {"max_distance", distance_text(p->max_same_kingdom_distance)}
            };
            out << NarrativeTranslator::get_narrative_random(
                "chronicle.rebellion_metrics", seed + 2, metrics) << "\n";
        } else if (before != nullptr) {
            out << "底层读数：事件前该国平均 P=" << fixed1(before->average_pressure)
                << "，平均生存满足度 "
                << fixed2(before->average_survival_satisfaction / 100.0) << "。\n";
        }

        std::map<std::string, std::string> verdict = {
            {"gt_i", (p != nullptr && p->pressure > p->inertia) ? "已越过" : "尚未越过"},
            {"allies_count", std::to_string(allies_count)},
            {"cause", cause},
            {"outcome", success ? "成功建立新政权" : "被王室镇压"}
        };
        out << NarrativeTranslator::get_narrative_random(
            "chronicle.rebellion_verdict", seed + 3, verdict) << "\n";

        const std::vector<std::string> new_names =
            success ? new_kingdom_names_for_event(ctx, kingdoms, ev)
                    : std::vector<std::string>();
        if (!new_names.empty()) {
            out << (new_names.size() == 1 ? "新政权：" : "同回合新生政权：");
            for (size_t i = 0; i < new_names.size(); ++i) {
                if (i > 0) out << "；";
                out << new_names[i];
            }
            out << "。\n";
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
    } else if (kind == "famine") {
        if (before != nullptr && after != nullptr) {
            out << "底层相变：人口 " << before->population << " -> " << after->population
                << "（" << percent_change(before->population, after->population) << "）"
                << "；稳定度 " << fixed1(before->stability) << " -> "
                << fixed1(after->stability) << "。\n";
        }
    } else if (kind == "black_death" || kind == "plague") {
        if (before != nullptr && after != nullptr) {
            const int loss = std::max(0, before->population - after->population);
            const double loss_ratio = before->population > 0
                ? static_cast<double>(loss) / before->population : 0.0;
            const bool resisted = loss_ratio <= 0.10;
            const double survived_ratio = before->population > 0
                ? static_cast<double>(after->population) / before->population : 0.0;
            std::map<std::string, std::string> args = {
                {"kingdom", name},
                {"sat_survival", fixed2(before->average_survival_satisfaction / 100.0)},
                {"population_loss", std::to_string(loss)},
                {"survived_ratio", fixed2(survived_ratio)},
                {"turn", std::to_string(ev.turn)}
            };
            const std::uint64_t seed = narrative_seed(
                ev.turn, ev.primary_kingdom_id, static_cast<int>(ev.type));
            out << NarrativeTranslator::get_narrative_random(
                resisted ? "world.plague_resisted" : "world.plague_chaos", seed, args) << "\n";
            std::map<std::string, std::string> metrics = {
                {"pop_before", std::to_string(before->population)},
                {"pop_after", std::to_string(after->population)},
                {"loss_pct", percent_change(before->population, after->population)},
                {"san_before", fixed1(before->sanitation)},
                {"san_after", fixed1(after->sanitation)},
                {"sat_before", fixed2(before->average_survival_satisfaction / 100.0)},
                {"sat_after", fixed2(after->average_survival_satisfaction / 100.0)},
                {"p_before", fixed1(before->average_pressure)},
                {"p_after", fixed1(after->average_pressure)}
            };
            out << NarrativeTranslator::get_narrative_random(
                "chronicle.plague_metrics", seed + 1, metrics) << "\n";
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

double snapshot_total_gold(const HistoryExporter::TurnHistorySnapshot& snapshot) {
    double total = 0.0;
    for (const auto& kingdom : snapshot.kingdoms) total += kingdom.gold;
    return total;
}

double snapshot_total_pressure(const HistoryExporter::TurnHistorySnapshot& snapshot) {
    double total = 0.0;
    for (const auto& person : snapshot.persons) total += person.pressure;
    return total;
}

int count_extinctions_in_window(const GameContext& ctx, int start, int end) {
    int count = 0;
    for (const EventRecord& ev : ctx.globalEventLog) {
        if (ev.turn < start || ev.turn > end) continue;
        if (classify_event(ev) == "extinction") ++count;
    }
    return count;
}

void write_final_summary(std::ostream& out, const GameContext& ctx,
                         const std::vector<Kingdom>& kingdoms) {
    if (g_snapshots.empty()) return;

    const auto& first = g_snapshots.front();
    const auto& last = g_snapshots.back();
    const double first_gold = snapshot_total_gold(first);
    const double last_gold = snapshot_total_gold(last);
    const double first_pressure = snapshot_total_pressure(first);
    const double last_pressure = snapshot_total_pressure(last);
    const std::string wealth_growth = std::abs(first_gold) < 1e-9
        ? "n/a" : fixed1((last_gold - first_gold) / first_gold * 100.0);
    const std::string p_growth = std::abs(first_pressure) < 1e-9
        ? "n/a" : fixed1((last_pressure - first_pressure) / first_pressure * 100.0);

    int resonance_count = 0;
    int success_count = 0;
    for (const EventRecord& ev : ctx.globalEventLog) {
        if (!is_resonance_event(ev)) continue;
        ++resonance_count;
        const std::string kind = classify_event(ev);
        if (kind != "rebellion") continue;
        const std::vector<int> ids = key_person_ids(ctx, ev, kind);
        if (find_new_kingdom_for_event(ctx, kingdoms, ev, ids) != nullptr) ++success_count;
    }

    int peak_start = 0;
    int peak_end = 0;
    double peak_pressure = -1.0;
    int peak_extinctions = 0;
    const int final_turn = last.turn;
    for (int window_start = 0; window_start <= final_turn; ++window_start) {
        const int window_end = std::min(final_turn, window_start + 9);
        int samples = 0;
        double pressure_sum = 0.0;
        for (const auto& snapshot : g_snapshots) {
            if (snapshot.turn < window_start || snapshot.turn > window_end) continue;
            pressure_sum += snapshot_total_pressure(snapshot);
            samples += static_cast<int>(snapshot.persons.size());
        }
        if (samples == 0) continue;
        const double average = pressure_sum / samples;
        if (average > peak_pressure) {
            peak_pressure = average;
            peak_start = window_start;
            peak_end = window_end;
            peak_extinctions = count_extinctions_in_window(ctx, window_start, window_end);
        }
    }

    std::map<std::string, std::string> args = {
        {"total_turns", std::to_string(final_turn + 1)},
        {"wealth_growth", wealth_growth},
        {"p_growth", p_growth},
        {"resonance_count", std::to_string(resonance_count)},
        {"success_count", std::to_string(success_count)},
        {"peak_start", std::to_string(peak_start)},
        {"peak_end", std::to_string(peak_end)},
        {"peak_P", fixed1(peak_pressure)},
        {"peak_extinctions", std::to_string(peak_extinctions)}
    };
    const std::uint64_t final_seed = narrative_seed(final_turn, 0, 2);
    out << "\n========================================\n";
    out << NarrativeTranslator::get_narrative_random(
        "chronicle.final_header", final_seed) << "\n";
    out << "========================================\n";
    out << NarrativeTranslator::get_narrative_random(
        "chronicle.final_summary", final_seed + 1, args) << "\n";
    out << NarrativeTranslator::get_narrative_random(
        "chronicle.final_peak_decade", final_seed + 2, args) << "\n";
}

std::string fate_template_key(const std::string& ending) {
    if (ending.find("战死") != std::string::npos ||
        ending.find("阵亡") != std::string::npos) {
        return "person.fate_battle";
    }
    if (ending.find("处决") != std::string::npos ||
        ending.find("处死") != std::string::npos) {
        return "person.fate_execution";
    }
    if (ending.find("驾崩") != std::string::npos ||
        ending.find(" 崩") != std::string::npos ||
        ending.find("病逝") != std::string::npos) {
        return "person.fate_natural";
    }
    return "";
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
        const std::string fate_key = fate_template_key(s.ending);
        if (!fate_key.empty()) {
            const Person* person = ctx.find_person(s.id);
            std::map<std::string, std::string> fate_args = {
                {"person", s.name},
                {"kingdom", s.kingdom},
                {"turn", std::to_string(s.snapshot_turn)},
                {"dead", (person != nullptr && person->is_alive) ? "尚存" : "已死"}
            };
            out << "史官判词："
                << NarrativeTranslator::get_narrative_random(
                       fate_key, narrative_seed(s.snapshot_turn, s.id, 5), fate_args)
                << "\n";
        }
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

bool has_faction_history(const GameContext& ctx) {
    if (!ctx.factions.empty()) return true;
    for (const HistoryExporter::TurnHistorySnapshot& snapshot : g_snapshots) {
        if (!snapshot.factions.empty()) return true;
    }
    return false;
}

bool faction_formed_by(const GameContext& ctx, int end) {
    for (const Faction& faction : ctx.factions) {
        if (faction.founded_turn >= 0 && faction.founded_turn <= end) return true;
    }
    for (const HistoryExporter::TurnHistorySnapshot& snapshot : g_snapshots) {
        for (const HistoryExporter::FactionHistoryState& faction :
             snapshot.factions) {
            if (faction.founded_turn >= 0 && faction.founded_turn <= end) {
                return true;
            }
        }
    }
    return false;
}

std::string faction_member_names(
    const HistoryExporter::FactionHistoryState& faction) {
    std::ostringstream out;
    bool first = true;
    for (const HistoryExporter::FactionMemberHistoryState& member :
         faction.members) {
        if (!first) out << "、";
        out << (member.name.empty() ? ("政权" + std::to_string(member.kingdom_id))
                                    : member.name);
        first = false;
    }
    return out.str();
}

void write_faction_epoch_section(
    std::ostream& out, const GameContext& ctx,
    const std::vector<Kingdom>& kingdoms, int start, int end) {
    out << "\n【阵营格局】\n";
    const HistoryExporter::TurnHistorySnapshot* snapshot = snapshot_at(end);
    std::vector<const HistoryExporter::FactionHistoryState*> active;
    if (snapshot != nullptr) {
        for (const HistoryExporter::FactionHistoryState& faction :
             snapshot->factions) {
            if (faction.status != FactionStatus::DISSOLVED) {
                active.push_back(&faction);
            }
        }
    }
    std::sort(active.begin(), active.end(),
              [](const HistoryExporter::FactionHistoryState* a,
                 const HistoryExporter::FactionHistoryState* b) {
                  return a->faction_id < b->faction_id;
              });

    if (active.empty()) {
        out << "（本纪元无活跃阵营）\n";
    } else {
        for (const HistoryExporter::FactionHistoryState* faction : active) {
            out << faction->name << "（盟主："
                << (faction->leader_name.empty() ? "未知"
                                                 : faction->leader_name)
                << "；成员：" << faction_member_names(*faction)
                << "；凝聚力 " << fixed2(faction->cohesion)
                << "；纲领：" << faction_charter_label(faction->charter)
                << "）\n";
            const std::vector<std::string> actions = faction_actions_for_epoch(
                ctx, kingdoms, faction->faction_id, start, end);
            if (!actions.empty()) {
                out << "  共同行动：";
                for (size_t i = 0; i < actions.size(); ++i) {
                    if (i > 0) out << "、";
                    out << actions[i];
                }
                out << "\n";
            }
        }
    }

    std::set<int> members;
    for (const HistoryExporter::FactionHistoryState* faction : active) {
        for (const HistoryExporter::FactionMemberHistoryState& member :
             faction->members) {
            members.insert(member.kingdom_id);
        }
    }
    struct EdgeState {
        int id = -1;
        std::string name;
        int population = 0;
    };
    std::vector<EdgeState> edges;
    if (snapshot != nullptr) {
        for (const HistoryExporter::KingdomHistoryState& kingdom :
             snapshot->kingdoms) {
            if (!kingdom.alive || members.count(kingdom.kingdom_id) != 0) {
                continue;
            }
            edges.push_back({kingdom.kingdom_id, kingdom.name,
                             kingdom.population});
        }
    }
    std::sort(edges.begin(), edges.end(),
              [](const EdgeState& a, const EdgeState& b) {
                  if (a.population != b.population) {
                      return a.population < b.population;
                  }
                  return a.id < b.id;
              });
    if (edges.empty()) {
        out << "边缘政权：无\n";
    } else {
        out << "边缘政权：";
        const size_t limit = std::min<size_t>(edges.size(), 8);
        for (size_t i = 0; i < limit; ++i) {
            if (i > 0) out << "、";
            out << edges[i].name;
        }
        if (edges.size() > limit) out << "等";
        out << "（未结盟）\n";
    }
}

void write_faction_final_summary(std::ostream& out, const GameContext& ctx,
                                 const std::vector<Kingdom>& kingdoms,
                                 int last_turn) {
    if (ctx.factions.empty()) return;

    const Faction* longest = nullptr;
    int longest_turns = -1;
    for (const Faction& faction : ctx.factions) {
        if (faction.founded_turn < 0) continue;
        const int end = faction.dissolved_turn >= 0 ? faction.dissolved_turn
                                                    : last_turn;
        const int turns = std::max(0, end - faction.founded_turn);
        if (turns > longest_turns) {
            longest_turns = turns;
            longest = &faction;
        }
    }
    int leader_changes = 0;
    for (const EventRecord& event : ctx.globalEventLog) {
        if (event.name == "盟主更替") ++leader_changes;
    }
    int dissolved = 0;
    std::set<int> active_members;
    std::vector<std::string> active_names;
    for (const Faction& faction : ctx.factions) {
        if (faction.dissolved_turn >= 0 ||
            faction.status == FactionStatus::DISSOLVED) {
            ++dissolved;
        }
        if (faction.status == FactionStatus::DISSOLVED ||
            faction.dissolved_turn >= 0) {
            continue;
        }
        active_names.push_back(faction.name);
        for (const FactionMember& member : faction.members) {
            active_members.insert(member.kingdom_id);
        }
    }
    std::sort(active_names.begin(), active_names.end());
    int edge_count = 0;
    for (const Kingdom& kingdom : kingdoms) {
        if (kingdom.alive && active_members.count(kingdom.id) == 0) {
            ++edge_count;
        }
    }

    out << "\n【阵营兴亡】\n";
    out << "本局共出现 " << ctx.factions.size() << " 个阵营；最长寿：";
    if (longest != nullptr) {
        out << longest->name << "（" << longest_turns << " 回合）";
    } else {
        out << "无（0 回合）";
    }
    out << "；\n";
    out << "盟主更替 " << leader_changes << " 次；共同行动 "
        << ctx.faction_actions.size() << " 次；解散 " << dissolved << " 个；\n";
    out << "期末阵营：";
    if (active_names.empty()) {
        out << "无";
    } else {
        for (size_t i = 0; i < active_names.size(); ++i) {
            if (i > 0) out << "、";
            out << active_names[i];
        }
    }
    out << "；边缘政权：" << edge_count << "。\n";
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
        state.gold = k.economy.treasury;
        state.ruler_person_id = k.ruler.person_id;
        state.ruler_name = k.ruler.name;
        state.is_vassal = k.is_vassal;
        state.overlord_kingdom_id = k.overlord_kingdom_id;
        if (k.overlord_kingdom_id >= 0) {
            for (const Kingdom& overlord : kingdoms) {
                if (overlord.id == k.overlord_kingdom_id) {
                    state.overlord_name = overlord.name;
                    break;
                }
            }
        }

        double pressure_sum = 0.0;
        double inertia_sum = 0.0;
        double survival_sum = 0.0;
        double wealth_sum = 0.0;
        int count = 0;
        for (const Person& person : ctx.persons) {
            if (!person.is_alive || person.kingdom_id != k.id) continue;
            pressure_sum += person.pressure;
            inertia_sum += person.inertia;
            survival_sum += PersonDecision::need_value(
                person.satisfaction, NeedType::SECURITY, 50.0);
            wealth_sum += PersonDecision::need_value(
                person.satisfaction, NeedType::WEALTH, 50.0);
            ++count;
        }
        if (count > 0) {
            state.average_pressure = pressure_sum / count;
            state.average_inertia = inertia_sum / count;
            state.average_survival_satisfaction = survival_sum / count;
            state.average_wealth_satisfaction = wealth_sum / count;
        }
        snapshot.kingdoms.push_back(state);
    }

    for (const Faction& faction : ctx.factions) {
        HistoryExporter::FactionHistoryState state;
        state.faction_id = faction.id;
        state.name = faction.name;
        state.charter = faction.charter;
        state.status = faction.status;
        state.founded_turn = faction.founded_turn;
        state.dissolved_turn = faction.dissolved_turn;
        state.leader_kingdom_id = faction.leader_kingdom_id;
        state.cohesion = faction.cohesion;
        state.legitimacy = faction.legitimacy;
        const Kingdom* leader =
            find_kingdom(kingdoms, faction.leader_kingdom_id);
        if (leader != nullptr) state.leader_name = leader->name;
        for (const FactionMember& member : faction.members) {
            HistoryExporter::FactionMemberHistoryState member_state;
            member_state.kingdom_id = member.kingdom_id;
            member_state.role = member.role;
            member_state.loyalty = member.loyalty;
            member_state.joined_turn = member.joined_turn;
            const Kingdom* kingdom = find_kingdom(kingdoms, member.kingdom_id);
            if (kingdom != nullptr) member_state.name = kingdom->name;
            state.members.push_back(member_state);
        }
        snapshot.factions.push_back(state);
    }

    std::map<int, double> max_same_kingdom_distance;
    for (size_t i = 0; i < ctx.persons.size(); ++i) {
        const Person& a = ctx.persons[i];
        if (!a.is_alive) continue;
        for (size_t j = i + 1; j < ctx.persons.size(); ++j) {
            const Person& b = ctx.persons[j];
            if (!b.is_alive || a.kingdom_id != b.kingdom_id) continue;
            const double distance = NetworkSystem::total_distance(ctx, a.id, b.id);
            if (!std::isfinite(distance)) continue;
            auto it = max_same_kingdom_distance.find(a.id);
            if (it == max_same_kingdom_distance.end()) max_same_kingdom_distance[a.id] = distance;
            else it->second = std::max(it->second, distance);
            it = max_same_kingdom_distance.find(b.id);
            if (it == max_same_kingdom_distance.end()) max_same_kingdom_distance[b.id] = distance;
            else it->second = std::max(it->second, distance);
        }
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
        state.private_wealth = person.private_wealth;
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

        auto max_it = max_same_kingdom_distance.find(person.id);
        state.max_same_kingdom_distance =
            max_it == max_same_kingdom_distance.end() ? -1.0 : max_it->second;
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
    int treaty_anchors = 0;
    int betrayal_anchors = 0;
    int caravan_raid_anchors = 0;
    for (const EventRecord& ev : ctx.globalEventLog) {
        const std::string kind = classify_event(ev);
        if (kind.empty()) continue;
        if (kind == "king_death" && !is_abnormal_king_death(ctx, ev)) continue;
        if (kind == "treaty") {
            if (treaty_anchors >= 30) continue;
            ++treaty_anchors;
        }
        if (kind == "betrayal") {
            if (betrayal_anchors >= 60) continue;
            ++betrayal_anchors;
        }
        if (kind == "caravan_raid") {
            if (caravan_raid_anchors >= 40) continue;
            ++caravan_raid_anchors;
        }
        std::string key = kind + "|" + std::to_string(ev.turn) + "|" +
                          std::to_string(ev.primary_kingdom_id);
        if (kind == "battle") {
            key += "|" + std::to_string(ev.x) + "," + std::to_string(ev.y);
        }
        if (is_faction_anchor_kind(kind)) {
            key += "|" + ev.name + "|" + ev.description;
        }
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
        double inertia_sum = 0.0;
        double wealth_sum = 0.0;
        double sanitation_sum = 0.0;
        int end_population = 0;
        int start_population = 0;
        int end_alive_kingdoms = 0;
        int era_extinctions = 0;
        int era_foundings = 0;
        int era_rebellions = 0;

        for (const TurnHistorySnapshot& snapshot : g_snapshots) {
            if (snapshot.turn < start || snapshot.turn > end) continue;
            for (const PersonHistoryState& person : snapshot.persons) {
                survival_sum += person.security_satisfaction;
                pressure_sum += person.pressure;
                inertia_sum += person.inertia;
                wealth_sum += person.wealth_satisfaction;
                ++person_samples;
            }
            for (const KingdomHistoryState& kingdom : snapshot.kingdoms) {
                if (!kingdom.alive) continue;
                sanitation_sum += kingdom.sanitation;
                ++kingdom_samples;
            }
        }

        const TurnHistorySnapshot* first = snapshot_at(start);
        if (first != nullptr) {
            for (const KingdomHistoryState& kingdom : first->kingdoms) {
                if (kingdom.alive) start_population += kingdom.population;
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
        for (const Anchor& anchor : anchors) {
            if (anchor.event->turn < start || anchor.event->turn > end) continue;
            if (anchor.kind == "extinction") ++era_extinctions;
            if (anchor.kind == "foundation") ++era_foundings;
            if (anchor.kind == "rebellion") ++era_rebellions;
        }

        const double avg_pressure = person_samples > 0 ? pressure_sum / person_samples : 0.0;
        const double avg_inertia = person_samples > 0 ? inertia_sum / person_samples : 0.0;
        const double avg_survival = person_samples > 0
            ? survival_sum / person_samples / 100.0 : 0.0;
        const bool era_decline = (start_population > 0 && end_population < start_population) ||
                                 era_extinctions > era_foundings ||
                                 era_rebellions > era_foundings + 2 ||
                                 avg_survival < 0.40 ||
                                 avg_pressure > 60.0;
        std::string leader = "无人";
        if (last != nullptr) {
            const KingdomHistoryState* top = nullptr;
            for (const KingdomHistoryState& kingdom : last->kingdoms) {
                if (!kingdom.alive) continue;
                if (top == nullptr || kingdom.population > top->population) top = &kingdom;
            }
            if (top != nullptr) {
                leader = top->ruler_name.empty() ? top->name : top->ruler_name;
            }
        }
        std::string extra_key = "chronicle.epoch_extra_quiet";
        if (era_extinctions > era_foundings ||
            (start_population > 0 && end_population < start_population)) {
            extra_key = "chronicle.epoch_extra_collapse";
        } else if (era_decline || avg_pressure > 50.0) {
            extra_key = "chronicle.epoch_extra_pressure";
        } else if (start_population > 0 && end_population > start_population * 1.15) {
            extra_key = "chronicle.epoch_extra_growth";
        }
        const std::uint64_t epoch_seed = narrative_seed(start, end, 1);
        const std::string extra_desc = NarrativeTranslator::get_narrative_random(
            extra_key, epoch_seed + 1);
        std::map<std::string, std::string> epoch_args = {
            {"start", std::to_string(start)},
            {"end", std::to_string(end)},
            {"leader", leader},
            {"avg_P", fixed1(avg_pressure)},
            {"avg_I", fixed1(avg_inertia)},
            {"extra_desc", extra_desc}
        };
        out << "\n" << NarrativeTranslator::get_narrative_random(
            era_decline ? "chronicle.epoch_fall" : "chronicle.epoch_rise",
            epoch_seed, epoch_args) << "\n";
        out << NarrativeTranslator::get_narrative_random(
            "chronicle.epoch_desc", epoch_seed + 2, epoch_args) << "\n";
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
                        << "，平均 P " << fixed1(k->average_pressure);
                    if (k->is_vassal) {
                        out << "，附庸于 "
                            << (k->overlord_name.empty() ? "未知宗主" : k->overlord_name);
                    }
                    out << "）";
                }
                out << "。\n";
            }
        }

        if (has_faction_history(ctx) && faction_formed_by(ctx, end)) {
            write_faction_epoch_section(out, ctx, kingdoms, start, end);
        }

        bool wrote_anchor = false;
        int faction_anchors = 0;
        for (const Anchor& anchor : anchors) {
            if (anchor.event->turn < start || anchor.event->turn > end) continue;
            if (is_faction_anchor_kind(anchor.kind)) {
                if (faction_anchors >= 12) continue;
                ++faction_anchors;
            }
            write_anchor(out, ctx, kingdoms, *anchor.event, anchor.kind);
            wrote_anchor = true;
        }
        if (!wrote_anchor) {
            out << NarrativeTranslator::get_narrative_random(
                "chronicle.no_anchors", epoch_seed + 3) << "\n";
        }
    }

    write_final_summary(out, ctx, kingdoms);
    write_faction_final_summary(out, ctx, kingdoms, last_turn);
    write_key_person_summary(out, ctx, kingdoms);
    out << "\n========================================\n";
    out << "快照结束。\n";
    out << "========================================\n";
    out.close();
}

}  // namespace HistoryExporter
