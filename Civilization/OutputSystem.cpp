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
#include <map>
#include <memory>
#include <functional>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <map>
#include <streambuf>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "Faction.h"
#include "WorldData.h"
#include "OutputSystem.h"
#include "CultureData.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "Common.h"
#include "DiplomacySystem.h"
#include "CulturalWorkSystem.h"
#include "contracts/ContractAdapters.h"

namespace {

const char* religion_short_name(ReligionType religion) {
    switch (religion) {
    case ReligionType::POLYTHEIST: return "多神教";
    case ReligionType::MONOTHEIST: return "一神教";
    case ReligionType::HUMANIST: return "人文主义";
    default: return "泛灵论";
    }
}

std::vector<std::string> output_paths(const std::string& dir, const std::string& base) {
    std::vector<std::string> paths;
    const int mode = FeatureToggle::DEBUG_MODE;
    if (mode == 0 || mode == 1) paths.push_back(dir + "/" + base + ".bin");
    if (mode == 1 || mode == 2) paths.push_back(dir + "/" + base + ".txt");
    return paths;
}

class MultiFileBuffer : public std::streambuf {
public:
    MultiFileBuffer(const std::string& dir, const std::string& base, bool append) {
        const std::vector<std::string> paths = output_paths(dir, base);
        files_.reserve(paths.size());
        for (size_t i = 0; i < paths.size(); ++i) {
            files_.emplace_back(paths[i], append ? std::ios::app : std::ios::out);
        }
    }
    bool ok() const {
        if (files_.empty()) return false;
        for (size_t i = 0; i < files_.size(); ++i) {
            if (!files_[i]) return false;
        }
        return true;
    }
protected:
    int overflow(int ch) override {
        if (ch == EOF) return traits_type::not_eof(ch);
        for (size_t i = 0; i < files_.size(); ++i) files_[i].put(static_cast<char>(ch));
        return ch;
    }
    std::streamsize xsputn(const char* s, std::streamsize count) override {
        for (size_t i = 0; i < files_.size(); ++i) files_[i].write(s, count);
        return count;
    }
    int sync() override {
        for (size_t i = 0; i < files_.size(); ++i) files_[i].flush();
        return 0;
    }
private:
    std::vector<std::ofstream> files_;
};

class MultiFileStream {
public:
    MultiFileStream(const std::string& dir, const std::string& base, bool append = false)
        : buf_(dir, base, append), out_(&buf_) {}
    bool ok() const { return buf_.ok(); }
    void close() {}
    template <typename T>
    MultiFileStream& operator<<(const T& value) {
        out_ << value;
        return *this;
    }
private:
    MultiFileBuffer buf_;
    std::ostream out_;
};

std::string mood_label(int mood) {
    if (mood < 10) return "疯狂";
    if (mood < 25) return "抑郁";
    if (mood < 40) return "低落";
    if (mood > 75) return "振奋";
    return "平静";
}

std::string trauma_list(const std::vector<std::string>& traumas) {
    if (traumas.empty()) return "无";
    std::string result;
    for (size_t i = 0; i < traumas.size(); ++i) {
        if (i > 0) result += "、";
        result += traumas[i];
    }
    return result;
}

double psychology_value(const Person& person, const std::string& key,
                        double fallback) {
    const auto found = person.values.find(key);
    return found == person.values.end() ? fallback : found->second;
}

}  // namespace

double economy_rating(const Kingdom& k) {
    int pop = k.total_population();
    if (pop <= 0) return 0.0;
    return std::min(1.0, (k.economy.treasury / pop) / 10.0);
}
double tech_rating(const Kingdom& k) {
    return std::min(1.0, k.effective_tech() / MAX_TECH_LEVEL);
}
double military_rating(const Kingdom& k) {
    int pop = k.total_population();
    if (pop <= 0) return 0.0;
    return std::min(1.0, (k.military.army() / pop) / 0.1);
}
double political_rating(const Kingdom& k) {
    return k.politics.stability / MAX_STABILITY;
}
// U1: strongest hatred / bond target from a character's memories
static std::string strongest_memory_target(const std::vector<MemoryEvent>& memories, bool want_bond) {
    std::map<int, double> sums;
    std::map<int, std::string> names;
    for (const auto& m : memories) {
        if (want_bond ? (m.emotion <= 0.0) : (m.emotion >= 0.0)) continue;
        sums[m.target_kingdom_id] += m.emotion;
        if (names.find(m.target_kingdom_id) == names.end() && !m.target_name.empty()) {
            names[m.target_kingdom_id] = m.target_name;
        }
    }
    int best_id = -1;
    double best = 0.0;
    bool first = true;
    for (const auto& kv : sums) {
        bool better = want_bond ? (first || kv.second > best) : (first || kv.second < best);
        if (better) { best = kv.second; best_id = kv.first; first = false; }
    }
    if (best_id < 0) return "无";
    const auto it = names.find(best_id);
    if (it != names.end() && !it->second.empty()) return it->second;
    return std::to_string(best_id);
}
void write_kingdom_file(GameContext& ctx, const Kingdom& k, const std::string& dir) {
    std::string filename = dir + "/kingdom_" + std::to_string(k.id) + ".txt";
    MultiFileStream out(dir, "kingdom_" + std::to_string(k.id));
    if (!out.ok()) {
        std::cerr << "无法创建文件: " << filename << std::endl;
        return;
    }
    WarQueryAdapter war(ctx);

    out << "========================================\n";
    out << "王国 ID: " << k.id << "\n";
    out << "王国名称: " << k.name << "\n";
    {
        const char* tendency = "步兵为主";
        if (k.military.cavalry > k.military.infantry && k.military.cavalry >= k.military.archers) {
            tendency = "骑兵大国";
        } else if (k.military.archers > k.military.infantry && k.military.archers > k.military.cavalry) {
            tendency = "弓兵见长";
        }
        out << "军事倾向: " << tendency << "\n";
    }
    {
        const char* gov_name = "部落";
        switch (k.politics.gov_type) {
        case GovernmentType::FEUDAL: gov_name = "封建制"; break;
        case GovernmentType::ABSOLUTISM: gov_name = "专制主义"; break;
        case GovernmentType::REPUBLICAN: gov_name = "共和制"; break;
        case GovernmentType::DEMOCRACY: gov_name = "民主制"; break;
        default: break;
        }
        out << "政体: " << gov_name << "\n";
    }
    {
        const char* rel_name = "泛灵论";
        switch (k.politics.religion_type) {
        case ReligionType::POLYTHEIST: rel_name = "多神教"; break;
        case ReligionType::MONOTHEIST: rel_name = "一神教"; break;
        case ReligionType::HUMANIST: rel_name = "人文主义"; break;
        default: break;
        }
        out << "国教: " << rel_name;
        if (k.politics.has_heresy) out << "（内部爆发异端）";
        out << "\n";
    }
    out << "阶级: 贵族 " << static_cast<int>(k.politics.noble_power + 0.5)
        << "% | 商人 " << static_cast<int>(k.politics.merchant_power + 0.5)
        << "% | 教士 " << static_cast<int>(k.politics.clergy_power + 0.5)
        << "\n";
    out << "情报网络: 点数 " << static_cast<int>(k.diplomacy.espionage_points + 0.5)
        << " | 反间谍能力 " << static_cast<int>(k.politics.counter_intel + 0.5)
        << "\n";
    out << "国王: " << k.ruler.name << " (年龄 " << k.ruler.age << ")\n";
    if (k.is_vassal) {
        out << "附庸状态: 附庸于王国 " << k.overlord_kingdom_id << "\n";
    }
    out << "建立回合: " << k.establish_turn << " (" << format_time(k.establish_turn) << ")\n";
    if (!k.alive) out << "灭亡回合: " << k.death_turn << " (" << format_time(k.death_turn) << ")\n";
    out << "----------------------------------------\n";
    out << "国王性格: 侵略性=" << k.personality.aggression << ", 贪婪=" << k.personality.greed
        << ", 谨慎=" << k.personality.caution << ", 勤劳=" << k.personality.industriousness
        << ", 外交=" << k.personality.diplomacy << "\n";
    double best_tendency = k.personality.aggression;
    const char* tendency_label = "极度好战";
    if (k.personality.greed > best_tendency) { best_tendency = k.personality.greed; tendency_label = "贪婪无度"; }
    if (k.personality.caution > best_tendency) { best_tendency = k.personality.caution; tendency_label = "谨慎多疑"; }
    if (k.personality.industriousness > best_tendency) { best_tendency = k.personality.industriousness; tendency_label = "励精图治"; }
    if (k.personality.diplomacy > best_tendency) { best_tendency = k.personality.diplomacy; tendency_label = "外交大师"; }
    out << "君主倾向: " << tendency_label << "\n";
    out << "文化向量: [";
    for (int c = 0; c < CULTURE_DIM; ++c) {
        if (c) out << ", ";
        out << k.culture.values[c];
    }
    out << "]\n";
    if (!k.culture.key.empty()) {
        out << "文化传统: " << CultureData::display_name(k.culture.key);
        const std::string traits = CultureData::trait_line(k.culture.key);
        if (!traits.empty()) out << "（" << traits << "）";
        out << "\n";
    }
    out << "科技评定: " << std::fixed << std::setprecision(2) << tech_rating(k) << "\n";
    out << "经济评定: " << economy_rating(k) << "\n";
    out << "政治评定: " << political_rating(k) << "\n";
    out << "军事评定: " << military_rating(k) << "\n";
    out << "文明等级: " << k.civilization.level << "\n";
    out << "当前季节: " << season_name(ctx.current_season) << "\n";
    out << "资源: 国库=" << k.economy.treasury << ", 食物=" << k.population.food << ", 军队=" << k.military.army() << " (步:" << (int)k.military.infantry << ", 骑:" << (int)k.military.cavalry << ", 弓:" << (int)k.military.archers << ")"
        << ", 稳定度=" << k.politics.stability << ", 税率=" << k.politics.tax_rate
        << ", 士气=" << k.military.morale
        << ", 科技等级=" << k.tech.level << "\n";
    if (k.economy.treasury < 0) {
        out << "财政状况: 国库赤字 " << static_cast<int>(-k.economy.treasury + 0.5) << "（财政赤字！）\n";
    }
    out << "卫生状况: 卫生度 " << static_cast<int>(k.population.sanitation + 0.5)
        << " (״̬: "
        << (k.population.plague_timer > 0 ? "瘟疫肆虐" : "健康")
        << ")\n";
    out << "社会凝聚力: " << k.politics.cohesion << "\n";
    out << "----------------------------------------\n";
    out << "领土面积: " << k.territory.tiles.size() << " 格 ("
        << k.territory.tiles.size() * AREA_PER_TILE_KM2 << " km2)\n";
    out << "人口总数: " << k.total_population() << "\n";
    auto it = ctx.kingdom_policies.find(k.id);
    if (it != ctx.kingdom_policies.end()) {
        const char* policy_str = "无";
        switch (it->second) {
            case Policy::MERCHANT: policy_str = "重商主义"; break;
            case Policy::WAR_LORD: policy_str = "耕战体制"; break;
            case Policy::ENLIGHTENED: policy_str = "启蒙法令"; break;
        }
        out << "法令政策: " << policy_str << "\n";
    }
    if (k.politics.pending_tax_required > 0) {
        out << "税制改革: 剩余 " << k.politics.pending_tax_turns
            << " 回合，税率 " << std::fixed << std::setprecision(2)
            << k.politics.pending_tax_old_rate << " -> "
            << k.politics.pending_tax_rate << "\n";
    }
    if (k.politics.pending_policy >= 0) {
        out << "政令推行: 剩余 " << k.politics.pending_policy_turns << " 回合\n";
    }
    // S2: 道路基础设施
    {
        int road_miles = k.road_tiles.size();
        double road_maint = road_miles * ROAD_MAINTENANCE_PER_TILE;
        out << "道路里程: " << road_miles << "\n";
        out << "道路维护费: " << std::fixed << std::setprecision(2) << road_maint << "\n";
    }
    // S1: 社会形态 - 识字率与城市等级
    int tier2 = 0, tier3 = 0;
    for (const auto& s : k.territory.settlements) {
        if (s.tier >= 2) tier2++;
        if (s.tier >= 3) tier3++;
    }
    out << "社会形态: 识字率 " << std::fixed << std::setprecision(1) << (k.population.literacy * 100) << "% | 城镇数量 " << tier2 << " 个 | 都市数量 " << tier3 << " 个\n";
    out << "当前战事: ";
    bool first = true;
    for (size_t i = 0; i < static_cast<size_t>(war.kingdom_count()); ++i) {
        if (i == static_cast<size_t>(k.id)) continue;
        if (war.is_at_war(k.id, static_cast<int>(i))) {
            if (!first) out << ", ";
            out << i;
            first = false;
        }
    }
    if (first) out << "无";
    out << "\n盟友: ";
    first = true;
    for (int ally : k.diplomacy.allies) {
        if (!first) out << ", ";
        out << ally;
        first = false;
    }
    if (first) out << "无";
    out << "\n外交条约: ";
    bool first_treaty = true;
    for (const Treaty& treaty : ctx.active_treaties) {
        if (treaty.breaker_id >= 0) continue;
        if (treaty.expire_turn >= 0 && ctx.current_turn >= treaty.expire_turn) continue;
        if (treaty.party_a != k.id && treaty.party_b != k.id) continue;
        const int other = treaty.party_a == k.id ? treaty.party_b : treaty.party_a;
        if (!first_treaty) out << " | ";
        out << treaty.name << "（" << treaty_type_name(treaty.type)
            << "，对方王国 " << other << "，信任 " << static_cast<int>(treaty.trust + 0.5)
            << "，签订回合 " << treaty.sign_turn;
        if (treaty.expire_turn >= 0) out << "，到期回合 " << treaty.expire_turn;
        else out << "，永久";
        out << "）";
        first_treaty = false;
    }
    if (first_treaty) out << "无";
    out << "\n已撕毁条约: ";
    bool first_broken = true;
    int broken_shown = 0;
    for (const Treaty& treaty : ctx.betrayal_history) {
        if (treaty.breaker_id < 0) continue;
        if (treaty.party_a != k.id && treaty.party_b != k.id) continue;
        if (broken_shown >= 12) {
            out << " | ...";
            break;
        }
        const int other = treaty.party_a == k.id ? treaty.party_b : treaty.party_a;
        if (!first_broken) out << " | ";
        out << treaty.name << "（" << treaty_type_name(treaty.type)
            << "，撕毁国 " << treaty.breaker_id << "，对方王国 " << other
            << "，撕毁回合 " << treaty.broken_turn << "）";
        first_broken = false;
        ++broken_shown;
    }
    if (first_broken) out << "无";
    out << "\n历史战争总数: " << k.war.total_wars << "\n";
    out << "----------------------------------------\n";
    out << "居住区数量: " << k.territory.settlements.size() << "\n";
    for (const auto& s : k.territory.settlements) {
        out << "  " << s.name << " (" << s.pos.x << ", " << s.pos.y << ")";
        if (s.is_capital) out << " [首都]";
        out << "\n    人口: " << s.population << ", 等级: " << s.tier
            << ", 幸福度: " << s.happiness << ", 政治权重: " << s.political_weight
            << ", 军事权重: " << s.military_weight
            << ", 驻军: " << s.garrison
            << ", 地形: " << s.terrain_type << "\n";
        if (s.is_besieged) {
            out << "    围城状态: 被王国 " << s.besieged_by_kingdom_id
                << " 包围，剩余粮储 " << s.siege_remaining_food
                << "，围城回合 " << s.siege_turns << "\n";
        }
        if (s.warlord_controlled) {
            out << "    军政府: 军阀 " << s.warlord_person_id
                << " 控制本城，地方税款被截留\n";
        }
        out << "    地方文化: [";
        for (int c = 0; c < CULTURE_DIM; ++c) {
            if (c) out << ", ";
            out << s.local_culture[c];
        }
        out << "], 地方宗教: ";
        if (s.local_religions.empty()) {
            out << "未记录";
        } else {
            std::vector<std::pair<int, double>> religions;
            for (const auto& entry : s.local_religions) {
                religions.push_back(std::make_pair(static_cast<int>(entry.first), entry.second));
            }
            std::sort(religions.begin(), religions.end());
            bool first_religion = true;
            for (const auto& entry : religions) {
                if (!first_religion) out << " / ";
                out << religion_short_name(static_cast<ReligionType>(entry.first))
                    << " " << static_cast<int>(entry.second * 100.0 + 0.5) << "%";
                first_religion = false;
            }
        }
        out << "\n";
        if (!s.local_issues.empty()) {
            out << "    隐性事件(" << s.local_issues.size() << "): ";
            const size_t begin = s.local_issues.size() > 3
                ? s.local_issues.size() - 3 : 0;
            for (size_t i = begin; i < s.local_issues.size(); ++i) {
                if (i > begin) out << " | ";
                out << s.local_issues[i];
            }
            out << "\n";
        }
        out << "\n";
        std::map<BuildingType, int> bcount;
        for (BuildingType bt : s.buildings) bcount[bt]++;
        if (!bcount.empty()) {
            out << "    建筑: ";
            first = true;
            for (const auto& e : bcount) {
                if (!first) out << ", ";
                out << building_name(e.first) << "×" << e.second;
                first = false;
            }
            out << "\n";
        } else out << "    建筑: 无\n";
    }
    out << "----------------------------------------\n";
    out << "名家兵种:\n";
    for (const auto& c : k.military.commanders) {
        if (c.active && c.battles_won > 0) {
            out << "  [" << c.name << "]";
            if (!c.epithet.empty()) {
                out << " (" << c.epithet << ")";
            }
            out << ": 在位 " << c.birth_turn << " 回合，胜场 " << c.battles_won << " 次。";
            if (!c.epithet.empty() && c.death_turn >= 0) {
                out << " 退役/阵亡于 " << c.death_turn << " 回合。";
            }
            if (!c.memories.empty()) {
                out << " 最大仇恨对象: " << strongest_memory_target(c.memories, false)
                    << "; 最大羁绊对象: " << strongest_memory_target(c.memories, true) << "。";
            }
            out << "\n";
        }
    }
    out << "----------------------------------------\n";
    out << "国王历史:\n";
    for (const auto& r : k.ruler.history) {
        out << "  " << r.name << " (在位: " << r.reign_start_turn;
        if (r.reign_end_turn != -1) out << ", 终止: " << r.reign_end_turn;
        else out << ", 在位中";
        out << ")\n";
    }
    if (!k.ruler.memories.empty()) {
        out << "国王 " << k.ruler.name << " 最大仇恨对象: "
            << strongest_memory_target(k.ruler.memories, false)
            << "; 最大羁绊对象: " << strongest_memory_target(k.ruler.memories, true) << "。\n";
    }
    if (!k.territory.wonders_built.empty()) {
        out << "宏伟建筑: ";
        bool first_w = true;
        for (BuildingType wt : k.territory.wonders_built) {
            if (!first_w) out << ", ";
            out << building_name(wt);
            first_w = false;
        }
        out << "\n";
    }
    out << "========================================\n";
    out.close();
}
void write_fallen_kingdoms_file(const std::vector<Kingdom>& all_kingdoms, const std::string& dir) {
    std::string filename = dir + "/fallen_kingdoms.txt";
    MultiFileStream out(dir, "fallen_kingdoms");
    if (!out.ok()) {
        std::cerr << "无法创建文件: " << filename << std::endl;
        return;
    }

    out << "========================================\n[灭亡国家汇总]\n========================================\n";
    int count = 0;
    for (const auto& k : all_kingdoms) {
        if (k.alive) continue;
        count++;
        out << count << ". 王国名称: " << k.name << "\n";
        out << "   建立回合: " << k.establish_turn << " (" << format_time(k.establish_turn) << ")\n";
        out << "   灭亡回合: " << k.death_turn << " (" << format_time(k.death_turn) << ")\n";
        out << "   灭亡原因: " << k.death_reason << "\n";
        out << "   领土峰值: " << k.territory.max_territory_size << " 格 ("
            << k.territory.max_territory_size * AREA_PER_TILE_KM2 << " km2)\n";
        out << "   人口峰值: " << k.population.max_population << "\n";
        out << "   国王序列:\n";
        for (const auto& r : k.ruler.history) {
            out << "       " << r.name << " (" << r.reign_start_turn;
            if (r.reign_end_turn != -1) out << "-" << r.reign_end_turn;
            else out << "-灭亡";
            out << ")\n";
        }
        out << "   备注: ";
        if (!k.diplomacy.allies.empty()) {
            out << "曾与王国 ";
            for (int a : k.diplomacy.allies) out << a << " ";
            out << "结盟。";
        } else out << "无联盟记录。";
        out << "\n----------------------------------------\n";
    }
    if (count == 0) out << "暂无灭亡王国。\n";
    out << "========================================\n";
    out.close();
}
void write_international_events_file(GameContext& ctx, const std::vector<EventRecord>& events, const std::string& dir) {
    std::string filename = dir + "/international.txt";
    MultiFileStream out(dir, "international");
    if (!out.ok()) {
        std::cerr << "无法输出文件: " << filename << std::endl;
        return;
    }
    out << "========================================\n[国际事件日志]\n========================================\n";
    // 输出市场周期
    out << "  => 市场周期: ";
    if (ctx.market_cycle == MarketCycle::SELLERS) out << "卖方市场（物资紧缺）";
    else if (ctx.market_cycle == MarketCycle::BUYERS) out << "买方市场（产能过剩）";
    else out << "平衡";
    out << "\n当前有效条约:\n";
    int active_count = 0;
    for (const Treaty& treaty : ctx.active_treaties) {
        if (treaty.breaker_id >= 0) continue;
        if (treaty.expire_turn >= 0 && ctx.current_turn >= treaty.expire_turn) continue;
        out << "  " << treaty.name << "（" << treaty_type_name(treaty.type)
            << "，王国 " << treaty.party_a << " 与 " << treaty.party_b
            << "，信任 " << static_cast<int>(treaty.trust + 0.5) << "）\n";
        ++active_count;
    }
    if (active_count == 0) out << "  无\n";
    for (const auto& ev : events) {
        if (!ev.is_international) continue;
        out << "[" << ev.turn << "] " << ev.timestamp << " 类型: ";
        switch (ev.type) {
        case EventType::WAR:
            out << "战争";
            break;
        case EventType::INTERNATIONAL:
            out << "外交";
            break;
        default:
            out << "其他";
        }
        out << "\n  参与王国: ";
        for (size_t i = 0; i < ev.involved_kingdom_ids.size(); ++i) {
            if (i) out << ", ";
            out << ev.involved_kingdom_ids[i];
        }
        out << "\n  描述: " << ev.description << "\n----------------------------------------\n";
    }
    out << "\n[世界稳定度评估]\n";
    out << "（详见文件末尾）\n";
    out << "========================================\n";
    out.close();
}
void write_roads_file(GameContext& ctx, const std::vector<Kingdom>& kingdoms, const std::string& dir) {
    std::string filename = dir + "/roads.txt";
    MultiFileStream out(dir, "roads");
    if (!out.ok()) {
        std::cerr << "无法创建文件: " << filename << std::endl;
        return;
    }
    out << "========================================\n[道路系统]\n========================================\n";
    WorldQueryAdapter world(ctx);
    int total = 0;
    std::vector<int> cnt(kingdoms.size(), 0);
    for (int y = 0; y < WORLD_HEIGHT; ++y) {
        for (int x = 0; x < WORLD_WIDTH; ++x) {
            if (world.road_at(x, y) != 0) {
                total++;
                out << "道路格: (" << x << ", " << y << ") 归属: ";
                if (world.road_at(x, y) == -1) out << "跨国共有\n";
                else {
                    out << "王国 " << world.road_at(x, y);
                    if (world.road_at(x, y) >= 0 && world.road_at(x, y) < static_cast<int>(kingdoms.size()))
                        cnt[world.road_at(x, y)]++;
                    out << "\n";
                }
            }
        }
    }
    out << "总道路里程: " << total << " 格\n";
    for (size_t i = 0; i < kingdoms.size(); ++i) {
        if (kingdoms[i].alive)
            out << "  王国 " << i << " (" << kingdoms[i].name << "): "
                << cnt[i] << " 格，维护费 " << cnt[i] * ROAD_MAINTENANCE_PER_TILE << " 金币/回合\n";
    }
    out << "========================================\n";
    out.close();
}
void write_territory_file(const std::vector<Kingdom>& kingdoms, const std::string& dir) {
    std::string filename = dir + "/territory.txt";
    MultiFileStream out(dir, "territory");
    if (!out.ok()) {
        std::cerr << "无法创建文件: " << filename << std::endl;
        return;
    }
    out << "========================================\n[领土分布]\n========================================\n";
    for (const auto& k : kingdoms) {
        if (!k.alive) continue;
        out << "王国 " << k.id << " (" << k.name << "):\n";
        out << "  领土格数: " << k.territory.tiles.size() << "\n  领土坐标: ";
        bool first = true;
        for (int idx : k.territory.tiles) {
            int x = idx % WORLD_WIDTH, y = idx / WORLD_WIDTH;
            if (!first) out << ", ";
            out << "(" << x << "," << y << ")";
            first = false;
        }
        out << "\n  居住区:\n";
        for (const auto& s : k.territory.settlements) {
            out << "    " << s.name << " (" << s.pos.x << ", " << s.pos.y << ")";
            if (s.is_capital) out << " [首都]";
            out << "\n";
        }
        out << "----------------------------------------\n";
    }
    out << "\n[命名地理区域]\n（需额外算法识别，此版本省略）\n";
    out << "========================================\n";
    out.close();
}
void write_history_file(const std::vector<EventRecord>& events, const std::string& dir) {
    std::string filename = dir + "/history.txt";
    MultiFileStream out(dir, "history");
    if (!out.ok()) {
        std::cerr << "无法创建文件: " << filename << std::endl;
        return;
    }
    out << "========================================\n[完整历史事件日志]\n========================================\n";
    for (const auto& ev : events) {
        out << "[" << ev.turn << "] " << ev.timestamp << " 类型: ";
        switch (ev.type) {
        case EventType::POLITICAL:
            out << "政治";
            break;
        case EventType::ECONOMIC:
            out << "经济";
            break;
        case EventType::SOCIAL:
            out << "社会";
            break;
        case EventType::DISASTER:
            out << "灾害";
            break;
        case EventType::INTERNATIONAL:
            out << "国际";
            break;
        case EventType::WAR:
            out << "战争";
            break;
        case EventType::FOUNDATION:
            out << "建国";
            break;
        case EventType::EXTINCTION:
            out << "灭亡";
            break;
        case EventType::ROAD:
            out << "道路";
            break;
        case EventType::CULTURAL:
            out << "文化";
            break;
        case EventType::TECHNOLOGICAL:
            out << "科技";
            break;
        case EventType::RELIGIOUS:
            out << "宗教";
            break;
        case EventType::MIGRATION:
            out << "迁徙";
            break;
        default:
            out << "其他";
        }
        out << "\n  事件ID: " << (ev.event_id >= 0 ? ev.event_id : ev.id)
            << " | 父事件ID: " << ev.parent_event_id << "\n";
        out << "  主要王国: " << ev.primary_kingdom_id << "\n";
        if (!ev.involved_kingdom_ids.empty()) {
            out << "  涉及王国: ";
            for (size_t i = 0; i < ev.involved_kingdom_ids.size(); ++i) {
                if (i) out << ", ";
                out << ev.involved_kingdom_ids[i];
            }
            out << "\n";
        }
        out << "  描述: " << ev.description << "\n----------------------------------------\n";
    }
    out << "========================================\n";
    out.close();
}
void append_world_stability_assessment(GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                                       const std::string& dir) {
    std::string filename = dir + "/international.txt";
    MultiFileStream out(dir, "international", true);
    if (!out.ok()) {
        std::cerr << "无法打开文件: " << filename << std::endl;
        return;
    }

    double avg_stab = 0.0;
    int alive = 0, war_count = 0;
    WarQueryAdapter war(ctx);
    for (const auto& k : kingdoms) {
        if (!k.alive) continue;
        alive++;
        avg_stab += k.politics.stability;
        for (size_t j = 0; j < static_cast<size_t>(war.kingdom_count()); ++j) {
            if (j == static_cast<size_t>(k.id)) continue;
            if (war.is_at_war(k.id, static_cast<int>(j))) war_count++;
        }
    }
    if (alive > 0) avg_stab /= alive;
    double war_density = alive > 0 ? static_cast<double>(war_count) / alive : 0.0;
    double var = 0.0;
    if (alive > 1) {
        double mean_civ = 0.0;
        for (const auto& k : kingdoms) if (k.alive) mean_civ += k.civilization.level;
        mean_civ /= alive;
        for (const auto& k : kingdoms) {
            if (k.alive) {
                double d = k.civilization.level - mean_civ;
                var += d * d;
            }
        }
        var /= alive;
    }
    out << "\n[世界稳定度评估]\n";
    out << "存活王国数: " << alive << "\n";
    out << "平均稳定度: " << std::fixed << std::setprecision(2) << avg_stab << "\n";
    out << "战争密度: " << war_density << "\n";
    out << "文明等级方差: " << var << "\n";
    if (avg_stab >= 70.0 && war_density < 0.2) out << "整体评价: 和平繁荣\n";
    else if (avg_stab < 40.0 || war_density > 0.8) out << "整体评价: 动荡不安\n";
    else out << "整体评价: 相对平衡\n";
    int high_intel = 0;
    for (const auto& k : kingdoms) {
        if (k.alive && k.diplomacy.espionage_points >= 30.0) high_intel++;
    }
    if (high_intel >= 2) out << "暗流涌动\n";
    if (ctx.trade.price_food > TradeBalance::kFoodPriceWarn) out << "国际粮价高企，民生艰难\n";
    {
        const char* climate_name = "正常";
        if (ctx.climate_epoch == ClimateEpoch::LITTLE_ICE_AGE) climate_name = "小冰期 (粮食产出锐减)";
        else if (ctx.climate_epoch == ClimateEpoch::GLOBAL_WARMING) climate_name = "全球变暖 (极端天气频发)";
        out << "当前气候: " << climate_name << "\n";
    }
    if (ctx.trade.price_wood > TradeBalance::kWoodPriceWarn) out << "木材短缺，造船业受阻\n";
    // S2: 道路基础设施称赞
    int total_road_miles = 0;
    for (const auto& k : kingdoms) {
        if (k.alive) total_road_miles += k.road_tiles.size();
    }
    if (total_road_miles > 500) {
        out << "道路基础设施发达，贸易物流效率显著提升\n";
    }


    // 检测跨地域的意识形态阵营冲突
    bool ideological_war = false;
    std::string warning_msg;
    // 使用函数中已有的WarQueryAdapter war
    for (size_t i = 0; i < kingdoms.size(); ++i) {
        if (!kingdoms[i].alive) continue;
        ReligionType defender_rel = kingdoms[i].politics.religion_type;
        std::map<ReligionType, int> attacker_counts;
        for (size_t j = 0; j < kingdoms.size(); ++j) {
            if (i == j || !kingdoms[j].alive) continue;
            if (!war.is_at_war(static_cast<int>(i), static_cast<int>(j))) continue;
            attacker_counts[kingdoms[j].politics.religion_type]++;
        }
        for (const auto& p : attacker_counts) {
            if (p.first != defender_rel && p.second >= 2) {
                ideological_war = true;
                const char* rel_name;
                switch (p.first) {
                    case ReligionType::MONOTHEIST: rel_name = "一神教"; break;
                    case ReligionType::HUMANIST: rel_name = "人文主义"; break;
                    case ReligionType::POLYTHEIST: rel_name = "多神教"; break;
                    default: rel_name = "其他";
                }
                std::ostringstream oss;
                oss << "世界警报：地缘阵营冲突爆发，" << kingdoms[i].name << " 正面临整个 " << rel_name << " 阵营的联合打击！";
                warning_msg = oss.str();
                break;
            }
        }
        if (ideological_war) break;
    }
    if (ideological_war) {
        out << warning_msg << "\n";
    }

    out << "========================================\n";
    out.close();
}

void write_legends_file(GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                        const std::string& dir) {
    std::ofstream out(dir + "/legends.txt");
    if (!out) {
        std::cerr << "cannot create legends.txt" << std::endl;
        return;
    }

    auto trim_period = [](std::string text) {
        const std::string marks[] = {"。", "；"};
        bool changed = true;
        while (changed) {
            changed = false;
            for (const std::string& mark : marks) {
                if (text.size() >= mark.size() &&
                    text.compare(text.size() - mark.size(), mark.size(), mark) == 0) {
                    text.resize(text.size() - mark.size());
                    changed = true;
                }
            }
        }
        return text;
    };

    std::map<int, const Person*> people;
    std::map<int, std::string> kingdom_names;
    for (const Kingdom& k : kingdoms) {
        kingdom_names[k.id] = k.name;
        for (const Person& p : k.notable_people) people[p.id] = &p;
    }

    auto person_name = [&](int id) -> std::string {
        auto it = people.find(id);
        return it == people.end() ? std::string("未知") : it->second->name;
    };
    auto person_dead = [&](int id) -> bool {
        auto it = people.find(id);
        return it != people.end() && !it->second->is_alive;
    };
    auto kingdom_name = [&](int id) -> std::string {
        auto it = kingdom_names.find(id);
        return it == kingdom_names.end() ? ("敌国" + std::to_string(id)) : it->second;
    };

    auto faction_charter = [](FactionCharter charter) -> std::string {
        switch (charter) {
            case FactionCharter::TRADE: return "商盟";
            case FactionCharter::DEFENSE: return "防御盟约";
            case FactionCharter::BALANCE: return "制衡";
            case FactionCharter::CULTURE: return "文教";
            case FactionCharter::MIXED: return "混合";
        }
        return "混合";
    };
    auto faction_role = [](FactionRole role) -> std::string {
        switch (role) {
            case FactionRole::LEADER: return "盟主";
            case FactionRole::CORE: return "核心";
            case FactionRole::CLIENT: return "附庸";
            case FactionRole::OBSERVER: return "观察";
        }
        return "核心";
    };
    auto action_label = [](FactionActionType type) -> std::string {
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
    };
    auto action_status = [](FactionActionStatus status) -> std::string {
        switch (status) {
            case FactionActionStatus::PROPOSED: return "提议中";
            case FactionActionStatus::ACTIVE: return "进行中";
            case FactionActionStatus::SUCCEEDED: return "成功";
            case FactionActionStatus::DECLINED: return "被拒绝";
            case FactionActionStatus::FAILED: return "失败";
            case FactionActionStatus::EXPIRED: return "已到期";
        }
        return "未知";
    };
    auto text_between = [](const std::string& text, const std::string& begin,
                           const std::string& end) -> std::string {
        const size_t start = text.find(begin);
        if (start == std::string::npos) return "";
        const size_t value_start = start + begin.size();
        const size_t value_end = text.find(end, value_start);
        if (value_end == std::string::npos) return text.substr(value_start);
        return text.substr(value_start, value_end - value_start);
    };

    int faction_last_turn = ctx.current_turn;
    for (const EventRecord& event : ctx.globalEventLog) {
        faction_last_turn = std::max(faction_last_turn, event.turn);
    }
    for (const Faction& faction : ctx.factions) {
        faction_last_turn = std::max(faction_last_turn, faction.founded_turn);
        faction_last_turn = std::max(faction_last_turn, faction.dissolved_turn);
    }

    struct FactionTag {
        const Faction* faction = nullptr;
        FactionRole role = FactionRole::CORE;
    };
    std::map<int, FactionTag> person_faction;
    for (const Faction& faction : ctx.factions) {
        if (faction.status != FactionStatus::ACTIVE) continue;
        for (const FactionMember& member : faction.members) {
            if (person_faction.count(member.kingdom_id) == 0) {
                person_faction[member.kingdom_id] = {&faction, member.role};
            }
        }
    }
    for (const Faction& faction : ctx.factions) {
        for (const FactionMember& member : faction.members) {
            if (person_faction.count(member.kingdom_id) == 0) {
                person_faction[member.kingdom_id] = {&faction, member.role};
            }
        }
    }

    if (!ctx.factions.empty()) {
        std::vector<const Faction*> factions;
        for (const Faction& faction : ctx.factions) {
            if (faction.founded_turn >= 0) factions.push_back(&faction);
        }
        std::sort(factions.begin(), factions.end(),
                  [](const Faction* a, const Faction* b) {
                      if (a->founded_turn != b->founded_turn) {
                          return a->founded_turn < b->founded_turn;
                      }
                      return a->id < b->id;
                  });
        out << "========================================\n";
        out << "【阵营纪事】\n";
        out << "========================================\n";
        for (const Faction* faction : factions) {
            const int end = faction->dissolved_turn >= 0
                                ? faction->dissolved_turn : faction_last_turn;
            out << "\n=== 阵营: " << faction->name << " ===\n";
            out << "存续: 第 " << faction->founded_turn << " 回合 - 第 "
                << end << " 回合\n";

            std::string initial_leader = kingdom_name(faction->leader_kingdom_id);
            for (const EventRecord& event : ctx.globalEventLog) {
                if (event.name != "阵营成立") continue;
                if (event.description.find("【阵营成立】" + faction->name) !=
                    std::string::npos) {
                    const std::string parsed =
                        text_between(event.description, "盟主 ", "；");
                    if (!parsed.empty()) initial_leader = parsed;
                    break;
                }
            }
            struct Tenure {
                std::string name;
                int start = -1;
                int stop = -1;
            };
            std::vector<Tenure> tenures;
            int tenure_start = faction->founded_turn;
            for (const EventRecord& event : ctx.globalEventLog) {
                if (event.name != "盟主更替") continue;
                if (event.description.find("【盟主更替】" + faction->name) ==
                    std::string::npos) {
                    continue;
                }
                std::string next = text_between(event.description, "变为 ", "；");
                if (next.empty()) next = kingdom_name(event.primary_kingdom_id);
                tenures.push_back({initial_leader, tenure_start, event.turn});
                initial_leader = next;
                tenure_start = event.turn;
            }
            tenures.push_back({initial_leader, tenure_start, end});
            out << "盟主: ";
            for (size_t i = 0; i < tenures.size(); ++i) {
                if (i > 0) out << "、";
                out << tenures[i].name << "（第 " << tenures[i].start
                    << " - " << tenures[i].stop << " 回合）";
            }
            out << "\n";
            out << "纲领: " << faction_charter(faction->charter) << "\n";
            out << "成员: ";
            for (size_t i = 0; i < faction->members.size(); ++i) {
                if (i > 0) out << "、";
                out << kingdom_name(faction->members[i].kingdom_id);
            }
            if (faction->members.empty()) out << "无";
            out << "\n";

            std::vector<std::string> deeds;
            deeds.push_back("成立");
            for (const EventRecord& event : ctx.globalEventLog) {
                if (event.description.find(faction->name) == std::string::npos) {
                    continue;
                }
                if (event.name == "阵营加入") {
                    const std::string member =
                        text_between(event.description, "】", " 加入");
                    if (!member.empty()) deeds.push_back("成员 " + member + " 加入");
                } else if (event.name == "阵营退出") {
                    const std::string member =
                        text_between(event.description, "】", " 离开");
                    if (!member.empty()) deeds.push_back("成员 " + member + " 退出");
                } else if (event.name == "阵营叛逃") {
                    const std::string member =
                        text_between(event.description, "】", " 叛逃");
                    if (!member.empty()) deeds.push_back("成员 " + member + " 叛逃");
                } else if (event.name == "盟主更替") {
                    const std::string next =
                        text_between(event.description, "变为 ", "；");
                    if (!next.empty()) deeds.push_back("盟主更替 " + next);
                }
            }
            std::vector<const FactionCommonAction*> actions;
            for (const FactionCommonAction& action : ctx.faction_actions) {
                if (action.faction_id == faction->id) actions.push_back(&action);
            }
            std::sort(actions.begin(), actions.end(),
                      [](const FactionCommonAction* a,
                         const FactionCommonAction* b) {
                          if (a->start_turn != b->start_turn) {
                              return a->start_turn < b->start_turn;
                          }
                          return a->id < b->id;
                      });
            for (const FactionCommonAction* action : actions) {
                std::string text = action_label(action->type);
                if (action->target_kingdom_id >= 0) {
                    text += " " + kingdom_name(action->target_kingdom_id);
                } else {
                    text += action_status(action->status);
                }
                deeds.push_back(text);
            }
            if (faction->dissolved_turn >= 0) deeds.push_back("解散");
            if (deeds.size() > 12) {
                deeds.resize(11);
                deeds.push_back("等");
                if (faction->dissolved_turn >= 0) deeds.push_back("解散");
            }
            out << "大事: ";
            for (size_t i = 0; i < deeds.size(); ++i) {
                if (i > 0) out << "；";
                out << deeds[i];
            }
            out << "。\n";
        }
    }

    for (const Kingdom& k : kingdoms) {
        for (const Person& p : k.notable_people) {
            out << "=== 人物: " << p.name << " (王国 " << k.id << ") ===\n";
            auto faction_it = person_faction.find(k.id);
            if (faction_it != person_faction.end()) {
                out << "阵营: " << faction_it->second.faction->name << "（"
                    << faction_role(faction_it->second.role) << "）\n";
            }
            if (p.is_commoner_representative) {
                out << "身份: 平民代表 | 职业: " << p.occupation
                    << " | 代表人口: " << p.family_size
                    << " | 压力: " << static_cast<int>(p.pressure + 0.5) << "\n";
            }
            out << "生卒: 第 " << p.birth_turn << " 回合 - ";
            if (p.is_alive) out << "至今";
            else out << "第 " << p.death_turn << " 回合";
            out << "\n";
            out << "心理状态: " << mood_label(p.mood) << " (Mood: " << p.mood
                << ") | 创伤: " << trauma_list(p.traumas) << "\n";
            out << "价值观: 荣誉 " << std::fixed << std::setprecision(2)
                << psychology_value(p, "honor", 0.5)
                << " | 复仇 " << psychology_value(p, "vengeance", 0.0)
                << " | 生存 " << psychology_value(p, "survival", 0.5) << "\n";
            out.unsetf(std::ios::floatfield);
            auto need_sat = [&](NeedType type) -> double {
                auto it = p.satisfaction.find(type);
                return it == p.satisfaction.end() ? 50.0 : it->second;
            };
            auto need_pref = [&](NeedType type) -> double {
                auto it = p.preference.find(type);
                return it == p.preference.end() ? 1.0 : it->second;
            };
            out << "需求: 财富" << static_cast<int>(std::lround(need_sat(NeedType::WEALTH)))
                << " | 权力" << static_cast<int>(std::lround(need_sat(NeedType::POWER)))
                << " | 安全" << static_cast<int>(std::lround(need_sat(NeedType::SECURITY)))
                << " | 武勇" << static_cast<int>(std::lround(p.martial)) << "\n";
            out << "学术: " << (p.is_scholar ? "学者" : "非学者")
                << " | 科研能力 " << static_cast<int>(std::lround(p.research_skill)) << "\n";
            {
                std::ostringstream money;
                money << std::fixed << std::setprecision(2) << p.private_wealth;
                out << "私产: " << money.str() << "\n";
                if (!p.hidden_secrets.empty()) {
                    out << "隐性账本(" << p.hidden_secrets.size() << "): ";
                    const size_t begin = p.hidden_secrets.size() > 3
                        ? p.hidden_secrets.size() - 3 : 0;
                    for (size_t i = begin; i < p.hidden_secrets.size(); ++i) {
                        if (i > begin) out << " | ";
                        out << p.hidden_secrets[i];
                    }
                    out << "\n";
                }
            }
            auto format_pref = [](double value) -> std::string {
                std::ostringstream ss;
                ss << std::fixed << std::setprecision(2) << value;
                return ss.str();
            };
            out << "偏好: 财富" << format_pref(need_pref(NeedType::WEALTH))
                << " | 权力" << format_pref(need_pref(NeedType::POWER))
                << " | 安全" << format_pref(need_pref(NeedType::SECURITY)) << "\n";

            std::vector<std::string> family;
            if (p.father_id >= 0) {
                family.push_back("父亲 " + person_name(p.father_id) +
                                 (person_dead(p.father_id) ? "(已故)" : ""));
            }
            if (p.mother_id >= 0) {
                family.push_back("母亲 " + person_name(p.mother_id) +
                                 (person_dead(p.mother_id) ? "(已故)" : ""));
            }
            if (!p.children_ids.empty()) {
                std::string children;
                for (size_t i = 0; i < p.children_ids.size(); ++i) {
                    if (i) children += ", ";
                    children += person_name(p.children_ids[i]);
                }
                family.push_back("子嗣 " + children);
            }
            out << "家族: ";
            if (family.empty()) {
                out << "无记载";
            } else {
                for (size_t i = 0; i < family.size(); ++i) {
                    if (i) out << " | ";
                    out << family[i];
                }
            }
            out << "\n";

            std::vector<std::pair<int, double>> enemies;
            for (const auto& kv : p.kingdom_relations) {
                if (kv.second < -30.0) enemies.push_back(kv);
            }
            std::sort(enemies.begin(), enemies.end(),
                      [](const std::pair<int, double>& a, const std::pair<int, double>& b) {
                          if (a.second != b.second) return a.second < b.second;
                          return a.first < b.first;
                      });
            out << "恩怨: ";
            if (enemies.empty()) {
                out << "无";
            } else {
                for (size_t i = 0; i < enemies.size(); ++i) {
                    if (i) out << " | ";
                    out << "宿敌 " << kingdom_name(enemies[i].first)
                        << "(" << static_cast<int>(std::lround(enemies[i].second)) << ")";
                }
            }
            out << "\n";

            out << "生平:\n";
            if (p.life_events.empty()) {
                out << "  - （无记载）\n";
            } else {
                for (const std::string& event : p.life_events) {
                    std::string line = trim_period(event);
                    out << "  - " << line;
                    const bool terminal_exclaim =
                        (line.size() >= 3 &&
                         (line.compare(line.size() - 3, 3, "！") == 0 ||
                          line.compare(line.size() - 3, 3, "？") == 0)) ||
                        (!line.empty() && (line.back() == '!' || line.back() == '?'));
                    if (!terminal_exclaim) out << "。";
                    out << "\n";
                }
            }
            out << "\n";
        }
    }

    std::vector<const Artifact*> artifacts;
    artifacts.reserve(ctx.artifacts.size());
    for (const Artifact& artifact : ctx.artifacts) artifacts.push_back(&artifact);
    std::sort(artifacts.begin(), artifacts.end(),
              [](const Artifact* a, const Artifact* b) { return a->id < b->id; });

    auto artifact_owner_name = [&](int person_id) -> std::string {
        if (person_id < 0) return "无主";
        const Person* owner = ctx.find_person(person_id);
        return owner == nullptr || !owner->is_alive ? std::string("无主") : owner->name;
    };
    auto artifact_person_name = [&](int person_id) -> std::string {
        const Person* person = ctx.find_person(person_id);
        return person == nullptr ? std::string("未知") : person->name;
    };
    auto artifact_type_name = [](const std::string& type) -> std::string {
        if (type == "Weapon") return "武器";
        if (type == "Crown") return "王冠";
        if (type == "Armor") return "护甲";
        return type;
    };

    out << "\n========================================\n";
    out << "【文物列传】\n";
    out << "========================================\n";
    for (const Artifact* artifact : artifacts) {
        out << "=== 文物: " << artifact->name << " (" << artifact_type_name(artifact->type)
            << ") ===\n";
        out << "初代主人: " << artifact_person_name(artifact->creator_id) << "\n";
        out << "当前持有者: " << artifact_owner_name(artifact->current_owner_id) << "\n";
        if (artifact->type == "Crown") {
            out << "合法性象征: +" << artifact->legitimacy_bonus << "\n";
            out << "这顶王冠是王权的象征；一旦失落，贵族会重新评估对国王的效忠。\n";
        } else if (artifact->type == "Weapon") {
            out << "战场记录: 曾斩杀 " << artifact->blood_soaked
                << " 名敌军，仅为传记记录，不提供战斗加成。\n";
        }
        if (artifact->is_destroyed) {
            out << "状态: 已在战火中被彻底焚毁。\n";
        }
        out << "生平:\n";
        if (artifact->lore_events.empty()) {
            out << "  - （无记载）\n";
        } else {
            for (const std::string& event : artifact->lore_events) {
                std::string line = trim_period(event);
                out << "  - " << line;
                const bool terminal_exclaim =
                    (line.size() >= 3 &&
                     (line.compare(line.size() - 3, 3, "！") == 0 ||
                      line.compare(line.size() - 3, 3, "？") == 0)) ||
                    (!line.empty() && (line.back() == '!' || line.back() == '?'));
                if (!terminal_exclaim) out << "。";
                out << "\n";
            }
        }
        out << "\n";
    }

    std::map<int, std::string> city_names;
    for (const Kingdom& kingdom : kingdoms) {
        for (const Settlement& city : kingdom.territory.settlements) {
            city_names[city.id] = city.name;
        }
    }
    auto work_person_name = [&](int person_id) -> std::string {
        const Person* person = ctx.find_person(person_id);
        return person == nullptr ? std::string("未知") : person->name;
    };
    auto work_city_name = [&](const CulturalWork& work) -> std::string {
        if (!work.city_name.empty()) return work.city_name;
        const auto it = city_names.find(work.city_id);
        return it == city_names.end() ? ("城市" + std::to_string(work.city_id)) : it->second;
    };

    std::vector<const CulturalWork*> works;
    works.reserve(ctx.cultural_works.size());
    for (const CulturalWork& work : ctx.cultural_works) works.push_back(&work);
    std::sort(works.begin(), works.end(),
              [](const CulturalWork* a, const CulturalWork* b) { return a->id < b->id; });

    out << "\n========================================\n";
    out << "【文化产物列传】\n";
    out << "========================================\n";
    for (const CulturalWork* work : works) {
        out << "=== 作品: 《" << work->title << "》 ("
            << CulturalWorkSystem::work_type_display_name(work->type) << ") ===\n";
        out << "创作者: " << work_person_name(work->creator_id)
            << " | 原属: " << kingdom_name(work->origin_kingdom_id)
            << " | 当前持有: " << kingdom_name(work->owner_kingdom_id) << "\n";
        if (!work->origin_culture_key.empty()) {
            out << "文化传统: " << CultureData::display_name(work->origin_culture_key) << "\n";
        }
        out << "创作地/收藏地: " << work_city_name(*work)
            << " | 创作回合: " << work->turn_created << "\n";
        out << "文化影响力: " << static_cast<int>(work->cultural_weight + 0.5) << "\n";
        out << "状态: ";
        if (work->is_destroyed) {
            out << "已失传";
            if (!work->destruction_reason.empty()) {
                out << "（" << work->destruction_reason << "）";
            }
            out << "\n";
        } else {
            out << "存世\n";
        }
        out << "流传于: ";
        if (work->known_kingdom_ids.empty()) {
            out << "无记载";
        } else {
            for (size_t i = 0; i < work->known_kingdom_ids.size(); ++i) {
                if (i) out << " | ";
                out << kingdom_name(work->known_kingdom_ids[i]);
            }
        }
        out << "\n\n";
    }
    out.close();
}

void write_chronicle_file(const std::vector<EventRecord>& events, const std::string& dir) {
    std::ofstream out(dir + "/chronicle.txt");
    if (!out) {
        std::cerr << "cannot create chronicle.txt" << std::endl;
        return;
    }
    const int epoch_turns = 40;
    out << "========================================\n";
    out << "[World Chronicle]\n";
    out << "========================================\n";
    int current_epoch = -1;
    for (const auto& ev : events) {
        bool major = (ev.type == EventType::WAR || ev.type == EventType::EXTINCTION ||
                      ev.type == EventType::DISASTER || ev.type == EventType::CULTURAL);
        if (!major && ev.type == EventType::POLITICAL) {
            const char* political_keys[] = {"宣布独立", "政体", "革命", "异端", "清洗", "阶级", "建国", "衰退"};
            for (const char* kw : political_keys) {
                if (ev.description.find(kw) != std::string::npos) { major = true; break; }
            }
        }
        if (!major && ev.type == EventType::TECHNOLOGICAL &&
            ev.description.find("发现") != std::string::npos) {
            major = true;
        }
        if (!major && ev.type == EventType::RELIGIOUS &&
            ev.description.find("异端") != std::string::npos) {
            major = true;
        }
        if (!major) {
            static const char* world_tags[] = {
                "【信仰大一统】", "【大迁徙】", "【技术革命】", "【长和平】",
                "【商业繁荣】", "【大萧条】", "【文化复兴】", "【宗教分裂】",
                "【帝国统一】", "【军阀时代】", "【人口爆炸】", "【人口崩溃】",
                "【城市革命】", "【技术停滞】", "【佣兵时代】", "【气候灾变】",
                "【饥荒余波】", "【瘟疫余波】", "【黄金时代终结】", "【信仰裂痕】",
                "【战后重建】", "【技术扩散】", "【移民定居】", "【黑暗时代】",
                "【宗教战争时代】", "【继承战争时代】", "【商业战争时代】",
                "【独立战争时代】", "【灭绝战争时代】", "【统一战争时代】"
            };
            for (const char* tag : world_tags) {
                if (ev.description.find(tag) != std::string::npos) {
                    major = true;
                    break;
                }
            }
        }
        if (!major && ev.description.find("【商路被劫】") != std::string::npos) {
            major = true;
        }
        if (!major) continue;
        int epoch = ev.turn / epoch_turns;
        if (epoch != current_epoch) {
            current_epoch = epoch;
            int year_start = epoch * 10 + 1;
            int year_end = year_start + 9;
            out << "\n=== Years " << year_start << " to " << year_end << " ===\n";
        }
        out << "[" << ev.turn << "] " << ev.description << "\n";
    }
    out << "\n========================================\n";
    out.close();
}
