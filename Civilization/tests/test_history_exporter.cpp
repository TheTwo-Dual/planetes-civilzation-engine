#include "test_framework.h"

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "GameContext.h"
#include "HistoryExporter.h"
#include "Kingdom.h"
#include "Types.h"

namespace {

std::string read_text_file(const std::string& path) {
    std::ifstream in(path.c_str());
    std::string text;
    std::string line;
    while (std::getline(in, line)) {
        text += line;
        text += '\n';
    }
    return text;
}

}  // namespace

TEST_CASE(history_exporter_emits_causal_rebellion_and_plague_snapshots) {
    HistoryExporter::reset();
    GameContext ctx;
    Kingdom k;
    k.id = 7;
    k.name = "测试国";
    k.alive = true;
    k.establish_turn = 0;
    k.population.sanitation = 30.0;
    k.politics.stability = 50.0;
    k.economy.gold = 100.0;
    Settlement settlement(10, 10, 1000, true, "首都", 1.0, 1.0);
    settlement.population = 1000;
    k.territory.settlements.push_back(settlement);

    Person rebel;
    rebel.id = 1;
    rebel.name = "约翰";
    rebel.kingdom_id = 7;
    rebel.pressure = 9.0;
    rebel.inertia = 2.0;
    rebel.preference[NeedType::WEALTH] = 1.8;
    rebel.satisfaction[NeedType::WEALTH] = 10.0;
    rebel.satisfaction[NeedType::POWER] = 20.0;
    rebel.satisfaction[NeedType::SECURITY] = 30.0;
    ctx.add_person(rebel);
    k.ruler.person_id = 1;

    const std::string rebellion = "约翰 因财富匮乏起兵。";
    ctx.persons[0].life_events.push_back(rebellion);
    ctx.globalEventLog.push_back(EventRecord(
        0, "第0年", EventType::POLITICAL, 7, rebellion, false));

    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(k);
    HistoryExporter::capture_turn(ctx, kingdoms, 0);

    kingdoms[0].territory.settlements[0].population = 800;
    kingdoms[0].population.sanitation = 28.0;
    HistoryExporter::capture_turn(ctx, kingdoms, 1);
    ctx.globalEventLog.push_back(EventRecord(
        1, "第1年", EventType::DISASTER, 7,
        "可怕的瘟疫席卷了 测试国。", false));

    const std::string path = "./world_history.txt";
    HistoryExporter::write_world_history_file(ctx, kingdoms, ".");
    const std::string text = read_text_file(path);

    CHECK(text.find("【系统状态分析】") != std::string::npos);
    CHECK(text.find("【重大转折点：测试国的叛乱与政变】") != std::string::npos);
    CHECK(text.find("【犯上作乱】") != std::string::npos ||
          text.find("【败者无名】") != std::string::npos ||
          text.find("【逆流者】") != std::string::npos);
    CHECK(text.find("底层读数：约翰") != std::string::npos);
    CHECK(text.find("动机判词：") != std::string::npos);
    CHECK(text.find("P=9.0") != std::string::npos);
    CHECK(text.find("I=2.0") != std::string::npos);
    CHECK(text.find("【重大转折点：测试国的黑死病爆发】") != std::string::npos);
    CHECK(text.find("【天灾人祸】") != std::string::npos ||
          text.find("【瘟疫之年】") != std::string::npos ||
          text.find("【看不见的敌人】") != std::string::npos);
    CHECK(text.find("人口 1000 -> 800") != std::string::npos);
    CHECK(text.find("-20.0%") != std::string::npos);
    CHECK(text.find("【社会物理学总评】") != std::string::npos);
    CHECK(text.find("【关键人物底层物理总结】") != std::string::npos);

    std::remove(path.c_str());
    HistoryExporter::reset();
}

TEST_CASE(history_exporter_uses_coup_success_template) {
    HistoryExporter::reset();
    GameContext ctx;
    Kingdom mother;
    mother.id = 7;
    mother.name = "旧国";
    mother.alive = true;
    mother.establish_turn = 0;
    Settlement settlement(10, 10, 1000, true, "首都", 1.0, 1.0);
    mother.territory.settlements.push_back(settlement);

    Person leader;
    leader.id = 1;
    leader.name = "约翰";
    leader.kingdom_id = 7;
    leader.pressure = 9.0;
    leader.inertia = 2.0;
    ctx.add_person(leader);
    mother.ruler.person_id = 1;

    const std::string rebellion = "约翰 因财富匮乏起兵。";
    ctx.persons[0].life_events.push_back(rebellion);
    ctx.globalEventLog.push_back(EventRecord(
        0, "第0年", EventType::POLITICAL, 7, rebellion, false));

    Kingdom rebel;
    rebel.id = 8;
    rebel.name = "新国";
    rebel.alive = true;
    rebel.establish_turn = 0;
    rebel.ruler.person_id = 1;
    rebel.ruler.name = "约翰";
    Settlement rebel_city(11, 10, 500, true, "新都", 1.0, 1.0);
    rebel.territory.settlements.push_back(rebel_city);

    std::vector<Kingdom> kingdoms = {mother, rebel};
    HistoryExporter::capture_turn(ctx, kingdoms, 0);
    const std::string path = "./world_history.txt";
    HistoryExporter::write_world_history_file(ctx, kingdoms, ".");
    const std::string text = read_text_file(path);
    CHECK(text.find("【顺应天命】") != std::string::npos ||
          text.find("【胜者书写】") != std::string::npos ||
          text.find("【新的秩序】") != std::string::npos);
    CHECK(text.find("新国") != std::string::npos);
    CHECK(text.find("事件结果：成功建立新政权") != std::string::npos);
    std::remove(path.c_str());
    HistoryExporter::reset();
}

TEST_CASE(history_exporter_uses_plague_resisted_template_for_small_loss) {
    HistoryExporter::reset();
    GameContext ctx;
    Kingdom k;
    k.id = 7;
    k.name = "测试国";
    k.alive = true;
    k.establish_turn = 0;
    k.population.sanitation = 35.0;
    Settlement settlement(10, 10, 1000, true, "首都", 1.0, 1.0);
    k.territory.settlements.push_back(settlement);
    std::vector<Kingdom> kingdoms = {k};
    HistoryExporter::capture_turn(ctx, kingdoms, 0);
    kingdoms[0].territory.settlements[0].population = 970;
    HistoryExporter::capture_turn(ctx, kingdoms, 1);
    ctx.globalEventLog.push_back(EventRecord(
        1, "第1年", EventType::DISASTER, 7,
        "可怕的瘟疫席卷了 测试国。", false));
    const std::string path = "./world_history.txt";
    HistoryExporter::write_world_history_file(ctx, kingdoms, ".");
    const std::string text = read_text_file(path);
    CHECK(text.find("【众志成城】") != std::string::npos ||
          text.find("【守住底线】") != std::string::npos ||
          text.find("【与瘟疫赛跑】") != std::string::npos);
    CHECK(text.find("30 人") != std::string::npos);
    std::remove(path.c_str());
    HistoryExporter::reset();
}

TEST_CASE(history_exporter_empty_snapshots_is_safe) {
    HistoryExporter::reset();
    GameContext ctx;
    std::vector<Kingdom> kingdoms;
    const std::string path = "./world_history.txt";
    HistoryExporter::write_world_history_file(ctx, kingdoms, ".");
    const std::string text = read_text_file(path);
    CHECK(text.find("没有可用的历史快照") != std::string::npos);
    std::remove(path.c_str());
}
