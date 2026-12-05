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
#include <streambuf>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "OutputSystem.h"
#include "GlobalState.h"
#include "TechData.h"
#include "BuildingData.h"
#include "Common.h"
#include "contracts/ContractAdapters.h"

namespace {

// ���� FeatureToggle::DEBUG_MODE ��������ļ�����չ����ϣ�
//   0 = ����ģʽ   -> �� .bin
//   1 = ��������   -> .bin �� .txt
//   2 = ����ģʽ   -> �� .txt������̨��־����� Logger��
std::vector<std::string> output_paths(const std::string& dir, const std::string& base) {
    std::vector<std::string> paths;
    const int mode = FeatureToggle::DEBUG_MODE;
    if (mode == 0 || mode == 1) paths.push_back(dir + "/" + base + ".bin");
    if (mode == 1 || mode == 2) paths.push_back(dir + "/" + base + ".txt");
    return paths;
}

// ��ͬһ���ı�����ͬʱд�뵱ǰ����ģʽҪ��Ķ��Ŀ���ļ�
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

}  // namespace

double economy_rating(const Kingdom& k) {
    int pop = k.total_population();
    if (pop <= 0) return 0.0;
    return std::min(1.0, (k.economy.gold / pop) / 10.0);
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
        std::cerr << "�޷������ļ�: " << filename << std::endl;
        return;
    }
    WarQueryAdapter war(ctx);

    out << "========================================\n";
    out << "���� ID: " << k.id << "\n";
    out << "��������: " << k.name << "\n";
    {
        const char* tendency = "����Ϊ��";
        if (k.military.cavalry > k.military.infantry && k.military.cavalry >= k.military.archers) {
            tendency = "������";
        } else if (k.military.archers > k.military.infantry && k.military.archers > k.military.cavalry) {
            tendency = "��������";
        }
        out << "��������: " << tendency << "\n";
    }
    {
        const char* gov_name = "����";
        switch (k.politics.gov_type) {
        case GovernmentType::FEUDAL: gov_name = "�⽨��"; break;
        case GovernmentType::ABSOLUTISM: gov_name = "ר������"; break;
        case GovernmentType::REPUBLICAN: gov_name = "������"; break;
        case GovernmentType::DEMOCRACY: gov_name = "������"; break;
        default: break;
        }
        out << "����: " << gov_name << "\n";
    }
    {
        const char* rel_name = "������";
        switch (k.politics.religion_type) {
        case ReligionType::POLYTHEIST: rel_name = "�����"; break;
        case ReligionType::MONOTHEIST: rel_name = "һ���"; break;
        case ReligionType::HUMANIST: rel_name = "��������"; break;
        default: break;
        }
        out << "����: " << rel_name;
        if (k.politics.has_heresy) out << "���ڲ�������ˣ�";
        out << "\n";
    }
    out << "�׼�: ���� " << static_cast<int>(k.politics.noble_power + 0.5)
        << "% | ���� " << static_cast<int>(k.politics.merchant_power + 0.5)
        << "% | ��ʿ " << static_cast<int>(k.politics.clergy_power + 0.5)
        << "\n";
    out << "�鱨����: ���� " << static_cast<int>(k.diplomacy.espionage_points + 0.5)
        << " | ��������� " << static_cast<int>(k.politics.counter_intel + 0.5)
        << "\n";
    out << "����: " << k.ruler.name << " (���� " << k.ruler.age << ")\n";
    out << "�����غ�: " << k.establish_turn << " (" << format_time(k.establish_turn) << ")\n";
    if (!k.alive) out << "�����غ�: " << k.death_turn << " (" << format_time(k.death_turn) << ")\n";
    out << "----------------------------------------\n";
    out << "�����Ը�: ������=" << k.personality.aggression << ", ̰��=" << k.personality.greed
        << ", ����=" << k.personality.caution << ", ����=" << k.personality.industriousness
        << ", �⽻=" << k.personality.diplomacy << "\n";
    double best_tendency = k.personality.aggression;
    const char* tendency_label = "���Ⱥ�ս";
    if (k.personality.greed > best_tendency) { best_tendency = k.personality.greed; tendency_label = "̰���޶�"; }
    if (k.personality.caution > best_tendency) { best_tendency = k.personality.caution; tendency_label = "��������"; }
    if (k.personality.industriousness > best_tendency) { best_tendency = k.personality.industriousness; tendency_label = "����ͼ��"; }
    if (k.personality.diplomacy > best_tendency) { best_tendency = k.personality.diplomacy; tendency_label = "�⽻��ʦ"; }
    out << "��������: " << tendency_label << "\n";
    out << "�Ļ�����: [";
    for (int c = 0; c < CULTURE_DIM; ++c) {
        if (c) out << ", ";
        out << k.culture.values[c];
    }
    out << "]\n";
    out << "�Ƽ�����: " << std::fixed << std::setprecision(2) << tech_rating(k) << "\n";
    out << "��������: " << economy_rating(k) << "\n";
    out << "��������: " << political_rating(k) << "\n";
    out << "��������: " << military_rating(k) << "\n";
    out << "�����ȼ�: " << k.civilization.level << "\n";
    out << "��Դ: ���=" << k.economy.gold << ", ʳ��=" << k.population.food << ", ����=" << k.military.army() << " (��:" << (int)k.military.infantry << ", ��:" << (int)k.military.cavalry << ", ��:" << (int)k.military.archers << ")"
        << ", �ȶ���=" << k.politics.stability << ", ˰��=" << k.politics.tax_rate
        << ", �Ƽ��ȼ�=" << k.tech.level << "\n";
    if (k.economy.gold < 0) {
        out << "����״��: ��ծ " << static_cast<int>(-k.economy.gold + 0.5) << " ��ң��������֣���\n";
    }
    out << "����״��: ������ " << static_cast<int>(k.population.sanitation + 0.5)
        << " (״̬: "
        << (k.population.plague_timer > 0 ? "������Ű" : "����")
        << ")\n";
    out << "���������: " << k.politics.cohesion << "\n";
    out << "----------------------------------------\n";
    out << "�������: " << k.territory.tiles.size() << " �� ("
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
    // U2: 朝堂主导派系
    if (k.has_flag("faction_war_hawks")) {
        out << "当前朝堂: 主战派掌权 (将领们渴望复仇)\n";
    } else if (k.has_flag("faction_doves")) {
        out << "当前朝堂: 主和派掌权 (商人渴望和平)\n";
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
    if (first) out << "��";
    out << "\n����: ";
    first = true;
    for (int ally : k.diplomacy.allies) {
        if (!first) out << ", ";
        out << ally;
        first = false;
    }
    if (first) out << "��";
    out << "\n��ʷս������: " << k.war.total_wars << "\n";
    out << "----------------------------------------\n";
    out << "��ס������: " << k.territory.settlements.size() << "\n";
    for (const auto& s : k.territory.settlements) {
        out << "  " << s.name << " (" << s.pos.x << ", " << s.pos.y << ")";
        if (s.is_capital) out << " [�׶�]";
        out << "\n    �˿�: " << s.population << ", �Ҹ���: " << s.happiness << ", ����Ȩ��: " << s.political_weight << ", ����Ȩ��: " << s.military_weight << "\n";
        std::map<BuildingType, int> bcount;
        for (BuildingType bt : s.buildings) bcount[bt]++;
        if (!bcount.empty()) {
            out << "    ����: ";
            first = true;
            for (const auto& e : bcount) {
                if (!first) out << ", ";
                out << building_name(e.first) << "��" << e.second;
                first = false;
            }
            out << "\n";
        } else out << "    ����: ��\n";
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
        std::cerr << "�޷������ļ�: " << filename << std::endl;
        return;
    }

    out << "========================================\n[�������һ���]\n========================================\n";
    int count = 0;
    for (const auto& k : all_kingdoms) {
        if (k.alive) continue;
        count++;
        out << count << ". ��������: " << k.name << "\n";
        out << "   �����غ�: " << k.establish_turn << " (" << format_time(k.establish_turn) << ")\n";
        out << "   �����غ�: " << k.death_turn << " (" << format_time(k.death_turn) << ")\n";
        out << "   ����ԭ��: " << k.death_reason << "\n";
        out << "   ������ֵ: " << k.territory.max_territory_size << " �� ("
            << k.territory.max_territory_size * AREA_PER_TILE_KM2 << " km2)\n";
        out << "   �˿ڷ�ֵ: " << k.population.max_population << "\n";
        out << "   ��������:\n";
        for (const auto& r : k.ruler.history) {
            out << "       " << r.name << " (" << r.reign_start_turn;
            if (r.reign_end_turn != -1) out << "-" << r.reign_end_turn;
            else out << "-����";
            out << ")\n";
        }
        out << "   ��ע: ";
        if (!k.diplomacy.allies.empty()) {
            out << "�������� ";
            for (int a : k.diplomacy.allies) out << a << " ";
            out << "���ˡ�";
        } else out << "�����˼�¼��";
        out << "\n----------------------------------------\n";
    }
    if (count == 0) out << "��������������\n";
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
    out << "\n";
    for (const auto& ev : events) {
        if (!ev.is_international) continue;
        out << "[" << ev.turn << "] " << ev.timestamp << " ����: ";
        switch (ev.type) {
        case EventType::WAR:
            out << "ս��";
            break;
        case EventType::INTERNATIONAL:
            out << "�⽻";
            break;
        default:
            out << "����";
        }
        out << "\n  ��������: ";
        for (size_t i = 0; i < ev.involved_kingdom_ids.size(); ++i) {
            if (i) out << ", ";
            out << ev.involved_kingdom_ids[i];
        }
        out << "\n  ����: " << ev.description << "\n----------------------------------------\n";
    }
    out << "\n[�����ȶ�������]\n";
    out << "������ļ�ĩβ��\n";
    out << "========================================\n";
    out.close();
}
void write_roads_file(GameContext& ctx, const std::vector<Kingdom>& kingdoms, const std::string& dir) {
    std::string filename = dir + "/roads.txt";
    MultiFileStream out(dir, "roads");
    if (!out.ok()) {
        std::cerr << "�޷������ļ�: " << filename << std::endl;
        return;
    }
    out << "========================================\n[��·ϵͳ]\n========================================\n";
    WorldQueryAdapter world(ctx);
    int total = 0;
    std::vector<int> cnt(kingdoms.size(), 0);
    for (int y = 0; y < WORLD_HEIGHT; ++y) {
        for (int x = 0; x < WORLD_WIDTH; ++x) {
            if (world.road_at(x, y) != 0) {
                total++;
                out << "��·��: (" << x << ", " << y << ") ����: ";
                if (world.road_at(x, y) == -1) out << "�������\n";
                else {
                    out << "���� " << world.road_at(x, y);
                    if (world.road_at(x, y) >= 0 && world.road_at(x, y) < static_cast<int>(kingdoms.size()))
                        cnt[world.road_at(x, y)]++;
                    out << "\n";
                }
            }
        }
    }
    out << "�ܵ�·���: " << total << " ��\n";
    for (size_t i = 0; i < kingdoms.size(); ++i) {
        if (kingdoms[i].alive)
            out << "  ���� " << i << " (" << kingdoms[i].name << "): "
                << cnt[i] << " ��ά���� " << cnt[i] * ROAD_MAINTENANCE_PER_TILE << " ���/�غ�\n";
    }
    out << "========================================\n";
    out.close();
}
void write_territory_file(const std::vector<Kingdom>& kingdoms, const std::string& dir) {
    std::string filename = dir + "/territory.txt";
    MultiFileStream out(dir, "territory");
    if (!out.ok()) {
        std::cerr << "�޷������ļ�: " << filename << std::endl;
        return;
    }
    out << "========================================\n[�����ֲ�]\n========================================\n";
    for (const auto& k : kingdoms) {
        if (!k.alive) continue;
        out << "���� " << k.id << " (" << k.name << "):\n";
        out << "  ��������: " << k.territory.tiles.size() << "\n  ��������: ";
        bool first = true;
        for (int idx : k.territory.tiles) {
            int x = idx % WORLD_WIDTH, y = idx / WORLD_WIDTH;
            if (!first) out << ", ";
            out << "(" << x << "," << y << ")";
            first = false;
        }
        out << "\n  ��ס��:\n";
        for (const auto& s : k.territory.settlements) {
            out << "    " << s.name << " (" << s.pos.x << ", " << s.pos.y << ")";
            if (s.is_capital) out << " [�׶�]";
            out << "\n";
        }
        out << "----------------------------------------\n";
    }
    out << "\n[������������]\n��������㷨ʶ�𣬴˰汾ʡ�ԣ�\n";
    out << "========================================\n";
    out.close();
}
void write_history_file(const std::vector<EventRecord>& events, const std::string& dir) {
    std::string filename = dir + "/history.txt";
    MultiFileStream out(dir, "history");
    if (!out.ok()) {
        std::cerr << "�޷������ļ�: " << filename << std::endl;
        return;
    }
    out << "========================================\n[������ʷ�¼���־]\n========================================\n";
    for (const auto& ev : events) {
        out << "[" << ev.turn << "] " << ev.timestamp << " ����: ";
        switch (ev.type) {
        case EventType::POLITICAL:
            out << "����";
            break;
        case EventType::ECONOMIC:
            out << "����";
            break;
        case EventType::SOCIAL:
            out << "���";
            break;
        case EventType::DISASTER:
            out << "�ֺ�";
            break;
        case EventType::INTERNATIONAL:
            out << "����";
            break;
        case EventType::WAR:
            out << "ս��";
            break;
        case EventType::FOUNDATION:
            out << "����";
            break;
        case EventType::EXTINCTION:
            out << "����";
            break;
        case EventType::ROAD:
            out << "��·";
            break;
        case EventType::CULTURAL:
            out << "�Ļ�";
            break;
        case EventType::TECHNOLOGICAL:
            out << "�Ƽ�";
            break;
        case EventType::RELIGIOUS:
            out << "�ڽ�";
            break;
        case EventType::MIGRATION:
            out << "����";
            break;
        default:
            out << "����";
        }
        out << "\n  ��Ҫ����: " << ev.primary_kingdom_id << "\n";
        if (!ev.involved_kingdom_ids.empty()) {
            out << "  �漰����: ";
            for (size_t i = 0; i < ev.involved_kingdom_ids.size(); ++i) {
                if (i) out << ", ";
                out << ev.involved_kingdom_ids[i];
            }
            out << "\n";
        }
        out << "  ����: " << ev.description << "\n----------------------------------------\n";
    }
    out << "========================================\n";
    out.close();
}
void append_world_stability_assessment(GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                                       const std::string& dir) {
    std::string filename = dir + "/international.txt";
    MultiFileStream out(dir, "international", true);
    if (!out.ok()) {
        std::cerr << "�޷����ļ�: " << filename << std::endl;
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
    out << "\n[�����ȶ�������]\n";
    out << "���������: " << alive << "\n";
    out << "ƽ���ȶ���: " << std::fixed << std::setprecision(2) << avg_stab << "\n";
    out << "ս���ܶ�: " << war_density << "\n";
    out << "�����ȼ�����: " << var << "\n";
    if (avg_stab >= 70.0 && war_density < 0.2) out << "��������: ��ƽ����\n";
    else if (avg_stab < 40.0 || war_density > 0.8) out << "��������: ��������\n";
    else out << "��������: ���ƽ��\n";
    int high_intel = 0;
    for (const auto& k : kingdoms) {
        if (k.alive && k.diplomacy.espionage_points >= 30.0) high_intel++;
    }
    if (high_intel >= 2) out << "����ӿ��\n";
    if (ctx.trade.price_food > TradeBalance::kFoodPriceWarn) out << "�������۸�����������\n";
    {
        const char* climate_name = "����";
        if (ctx.climate_epoch == ClimateEpoch::LITTLE_ICE_AGE) climate_name = "С���� (��ʳ�������)";
        else if (ctx.climate_epoch == ClimateEpoch::GLOBAL_WARMING) climate_name = "ȫ���ů (��������Ƶ��)";
        out << "��ǰ����: " << climate_name << "\n";
    }
    if (ctx.trade.price_wood > TradeBalance::kWoodPriceWarn) out << "ľ�Ķ�ȱ���촬ҵ����\n";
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
        std::unordered_map<ReligionType, int> attacker_counts;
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
            const char* political_keys[] = {"��������", "����", "����", "���", "��ϴ", "�׼�", "����", "˥��"};
            for (const char* kw : political_keys) {
                if (ev.description.find(kw) != std::string::npos) { major = true; break; }
            }
        }
        if (!major && ev.type == EventType::TECHNOLOGICAL &&
            ev.description.find("����") != std::string::npos) {
            major = true;
        }
        if (!major && ev.type == EventType::RELIGIOUS &&
            ev.description.find("���") != std::string::npos) {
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
