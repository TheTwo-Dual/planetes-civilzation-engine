#include "test_framework.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

#include "Faction.h"
#include "FactionSystem.h"
#include "GameContext.h"
#include "HistoryExporter.h"
#include "Kingdom.h"
#include "OutputSystem.h"
#include "Types.h"

namespace {

std::string make_temp_dir() {
    char tmpl[] = "/tmp/civ_faction_a6_XXXXXX";
    char* path = mkdtemp(tmpl);
    return path != nullptr ? std::string(path) : std::string();
}

void cleanup_dir(const std::string& dir) {
    if (dir.empty()) return;
    std::remove((dir + "/world_history.txt").c_str());
    std::remove((dir + "/legends.txt").c_str());
    rmdir(dir.c_str());
}

std::string read_file(const std::string& path) {
    std::ifstream in(path);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

Kingdom make_kingdom(int id, const std::string& name) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.name = name;
    kingdom.alive = true;
    kingdom.population.food = 1000.0;
    Settlement settlement;
    settlement.id = 100 + id;
    settlement.name = name + "城";
    settlement.population = 1000;
    settlement.is_capital = true;
    kingdom.territory.settlements.push_back(settlement);
    return kingdom;
}

Faction make_faction(int id, const std::string& name,
                     const std::vector<int>& members) {
    Faction faction;
    faction.id = id;
    faction.name = name;
    faction.charter = FactionCharter::TRADE;
    faction.status = FactionStatus::ACTIVE;
    faction.founded_turn = 20;
    faction.leader_kingdom_id = members.empty() ? -1 : members.front();
    faction.cohesion = 0.62;
    for (size_t i = 0; i < members.size(); ++i) {
        FactionMember member;
        member.kingdom_id = members[i];
        member.role = i == 0 ? FactionRole::LEADER : FactionRole::CORE;
        member.joined_turn = 20;
        member.loyalty = 0.6;
        faction.members.push_back(member);
    }
    return faction;
}

void add_named_event(GameContext& ctx, int turn, const std::string& name,
                     const std::string& description, int primary = 1) {
    EventRecord event(turn, "第" + std::to_string(turn) + "年",
                      EventType::POLITICAL, primary, description, false);
    event.name = name;
    ctx.globalEventLog.push_back(event);
}

struct OutputFixture {
    GameContext ctx;
    std::vector<Kingdom> kingdoms;

    OutputFixture() {
        ctx.current_turn = 40;
        kingdoms.push_back(make_kingdom(1, "甲国"));
        kingdoms.push_back(make_kingdom(2, "乙国"));
        kingdoms.push_back(make_kingdom(3, "丙国"));
        Faction faction = make_faction(7, "北海商盟", {1, 2});
        ctx.factions.push_back(faction);

        Person person;
        person.id = 11;
        person.name = "甲王";
        person.kingdom_id = 1;
        person.birth_turn = 1;
        person.is_alive = true;
        kingdoms[0].notable_people.push_back(person);

        Person outsider;
        outsider.id = 12;
        outsider.name = "丙民";
        outsider.kingdom_id = 3;
        outsider.birth_turn = 1;
        outsider.is_alive = true;
        kingdoms[2].notable_people.push_back(outsider);

        add_named_event(ctx, 20, "阵营成立",
                        "【阵营成立】北海商盟 在第 20 回合成立；盟主 甲国；"
                        "核心成员 甲国、乙国；共同纲领：TRADE。");
        add_named_event(ctx, 21, "阵营加入",
                        "【阵营加入】乙国 加入 北海商盟，身份：CORE。", 2);
        add_named_event(ctx, 22, "盟主更替",
                        "【盟主更替】北海商盟 的盟主变为 乙国；原因：挑战票数过半。",
                        2);
        add_named_event(ctx, 23, "阵营护航",
                        "【阵营护航】北海商盟 为成员提供护航。");

        FactionCommonAction action;
        action.id = 1;
        action.faction_id = 7;
        action.type = FactionActionType::CONVOY;
        action.status = FactionActionStatus::SUCCEEDED;
        action.start_turn = 23;
        action.expire_turn = 40;
        ctx.faction_actions.push_back(action);
    }
};

}  // namespace

TEST_CASE(fr6a0_a6_world_history_has_faction_layout_and_summary) {
    const std::string dir = make_temp_dir();
    CHECK(!dir.empty());
    if (dir.empty()) return;
    HistoryExporter::reset();
    OutputFixture fixture;
    HistoryExporter::capture_turn(fixture.ctx, fixture.kingdoms, 0);
    HistoryExporter::capture_turn(fixture.ctx, fixture.kingdoms, 40);
    HistoryExporter::write_world_history_file(fixture.ctx, fixture.kingdoms, dir);
    const std::string text = read_file(dir + "/world_history.txt");

    CHECK(text.find("【阵营格局】") != std::string::npos);
    CHECK(text.find("北海商盟（盟主：甲国；成员：甲国、乙国；凝聚力 0.62；纲领：商盟）") !=
          std::string::npos);
    CHECK(text.find("共同行动：护航（成功）") != std::string::npos);
    CHECK(text.find("边缘政权：丙国（未结盟）") != std::string::npos);
    CHECK(text.find("【阵营兴亡】") != std::string::npos);
    CHECK(text.find("本局共出现 1 个阵营") != std::string::npos);
    CHECK(text.find("期末阵营：北海商盟") != std::string::npos);
    CHECK(text.find("【重大转折点：阵营成立：北海商盟】") != std::string::npos);
    CHECK(text.find("【重大转折点：盟主更替：北海商盟】") != std::string::npos);
    CHECK(text.find("【重大转折点：共同行动：阵营护航】") != std::string::npos);

    cleanup_dir(dir);
    HistoryExporter::reset();
}

TEST_CASE(fr6a0_a6_legends_has_faction_chronicle_and_member_line) {
    const std::string dir = make_temp_dir();
    CHECK(!dir.empty());
    if (dir.empty()) return;
    OutputFixture fixture;
    write_legends_file(fixture.ctx, fixture.kingdoms, dir);
    const std::string text = read_file(dir + "/legends.txt");

    CHECK(text.find("【阵营纪事】") != std::string::npos);
    CHECK(text.find("=== 阵营: 北海商盟 ===") != std::string::npos);
    CHECK(text.find("存续: 第 20 回合 - 第 40 回合") != std::string::npos);
    CHECK(text.find("盟主: 甲国（第 20 - 22 回合）、乙国（第 22 - 40 回合）") !=
          std::string::npos);
    CHECK(text.find("纲领: 商盟") != std::string::npos);
    CHECK(text.find("成员: 甲国、乙国") != std::string::npos);
    CHECK(text.find("大事: 成立；成员 乙国 加入；盟主更替 乙国；护航成功") !=
          std::string::npos);
    CHECK(text.find("=== 人物: 甲王 (王国 1) ===\n阵营: 北海商盟（盟主）") !=
          std::string::npos);

    const std::string outsider_header = "=== 人物: 丙民 (王国 3) ===";
    const size_t outsider = text.find(outsider_header);
    CHECK(outsider != std::string::npos);
    if (outsider != std::string::npos) {
        const size_t next = text.find("=== 人物:", outsider + outsider_header.size());
        const std::string block =
            text.substr(outsider, next == std::string::npos ? std::string::npos
                                                             : next - outsider);
        CHECK(block.find("阵营:") == std::string::npos);
    }

    cleanup_dir(dir);
}

TEST_CASE(fr6a0_a6_disabled_world_has_no_faction_sections) {
    const std::string dir = make_temp_dir();
    CHECK(!dir.empty());
    if (dir.empty()) return;
    HistoryExporter::reset();
    GameContext ctx;
    ctx.current_turn = 20;
    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(make_kingdom(1, "甲国"));
    HistoryExporter::capture_turn(ctx, kingdoms, 0);
    HistoryExporter::capture_turn(ctx, kingdoms, 20);
    HistoryExporter::write_world_history_file(ctx, kingdoms, dir);
    write_legends_file(ctx, kingdoms, dir);
    const std::string history = read_file(dir + "/world_history.txt");
    const std::string legends = read_file(dir + "/legends.txt");
    CHECK(history.find("【阵营格局】") == std::string::npos);
    CHECK(history.find("【阵营兴亡】") == std::string::npos);
    CHECK(legends.find("【阵营纪事】") == std::string::npos);
    CHECK(legends.find("阵营:") == std::string::npos);

    cleanup_dir(dir);
    HistoryExporter::reset();
}

TEST_CASE(fr6a0_a6_faction_anchor_cap_is_twelve_per_epoch) {
    const std::string dir = make_temp_dir();
    CHECK(!dir.empty());
    if (dir.empty()) return;
    HistoryExporter::reset();
    OutputFixture fixture;
    for (int i = 0; i < 20; ++i) {
        add_named_event(fixture.ctx, i, "阵营加入",
                        "【阵营加入】成员" + std::to_string(i) +
                            " 加入 北海商盟，身份：CORE。");
    }
    HistoryExporter::capture_turn(fixture.ctx, fixture.kingdoms, 0);
    HistoryExporter::capture_turn(fixture.ctx, fixture.kingdoms, 19);
    HistoryExporter::write_world_history_file(fixture.ctx, fixture.kingdoms, dir);
    const std::string text = read_file(dir + "/world_history.txt");
    size_t count = 0;
    size_t pos = 0;
    const std::string marker = "【重大转折点：阵营加入：";
    while ((pos = text.find(marker, pos)) != std::string::npos) {
        ++count;
        pos += marker.size();
    }
    CHECK(count <= 12);
    CHECK(count > 0);

    cleanup_dir(dir);
    HistoryExporter::reset();
}

TEST_CASE(fr6a0_a6_trace_header_matches_rpg_spec) {
    CHECK_EQ(std::string(FactionSystem::kTraceHeader),
             std::string("turn,faction_id,faction_name,charter,leader_id,"
                         "leader_name,member_count,core_count,client_count,"
                         "cohesion,legitimacy,power_share,active_action,event"));
}
