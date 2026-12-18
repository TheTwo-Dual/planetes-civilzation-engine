#include "test_framework.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

#include "Enums.h"
#include "Kingdom.h"
#include "ReligionTrace.h"

namespace {

std::string make_temp_dir() {
    char tmpl[] = "/tmp/civ_religion_trace_XXXXXX";
    char* path = mkdtemp(tmpl);
    return path != nullptr ? std::string(path) : std::string();
}

void cleanup_dir(const std::string& dir) {
    if (dir.empty()) return;
    std::remove((dir + "/religion_trace.csv").c_str());
    rmdir(dir.c_str());
}

Kingdom make_trace_kingdom(int id, ReligionType official, int population,
                           double pagan_share) {
    Kingdom kingdom;
    kingdom.id = id;
    kingdom.alive = true;
    kingdom.politics.religion_type = official;

    Settlement settlement;
    settlement.id = id;
    settlement.population = population;
    settlement.name = "TraceTest";
    if (pagan_share >= 0.0) {
        settlement.local_religions[ReligionType::PAGAN] = pagan_share;
        settlement.local_religions[ReligionType::MONOTHEIST] = 1.0 - pagan_share;
    }
    kingdom.territory.settlements.push_back(settlement);
    return kingdom;
}

std::string read_file(const std::string& path) {
    std::ifstream in(path);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty()) lines.push_back(line);
    }
    return lines;
}

int first_csv_int(const std::string& line) {
    const std::size_t comma = line.find(',');
    return std::stoi(line.substr(0, comma));
}

std::vector<std::string> csv_fields(const std::string& line) {
    std::vector<std::string> fields;
    std::istringstream in(line);
    std::string field;
    while (std::getline(in, field, ',')) fields.push_back(field);
    return fields;
}

}  // namespace

TEST_CASE(test_religion_trace_smoke) {
    const std::string dir = make_temp_dir();
    CHECK(!dir.empty());
    if (dir.empty()) return;

    setenv("CIV_RELIGION_TRACE", "1", 1);
    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(make_trace_kingdom(0, ReligionType::PAGAN, 100, 0.75));
    kingdoms.push_back(make_trace_kingdom(1, ReligionType::MONOTHEIST, 200, 0.20));

    CHECK(ReligionTrace::write_sample(kingdoms, dir, 0));
    CHECK(ReligionTrace::write_sample(kingdoms, dir, 10));
    CHECK(ReligionTrace::write_sample(kingdoms, dir, 20));

    const std::vector<std::string> lines = split_lines(read_file(dir + "/religion_trace.csv"));
    CHECK_EQ(lines.size(), static_cast<std::size_t>(13));
    if (!lines.empty()) {
        CHECK_EQ(lines[0],
                 std::string("turn,religion_id,name,archetype_id,family,parent_id,"
                             "born_turn,founder_id,origin_city_id,followers,cities,"
                             "kingdoms,transcendence,exclusivity,hierarchy,militancy,"
                             "asceticism,proselytism"));
    }

    int rows_by_turn[21] = {};
    for (std::size_t i = 1; i < lines.size(); ++i) {
        const int turn = first_csv_int(lines[i]);
        if (turn >= 0 && turn <= 20) ++rows_by_turn[turn];
    }
    CHECK_EQ(rows_by_turn[0], 4);
    CHECK_EQ(rows_by_turn[10], 4);
    CHECK_EQ(rows_by_turn[20], 4);

    for (std::size_t i = 1; i < lines.size(); ++i) {
        const std::vector<std::string> fields = csv_fields(lines[i]);
        CHECK_EQ(fields.size(), static_cast<std::size_t>(18));
        if (fields.size() != 18 || fields[0] != "0") continue;
        if (fields[1] == "0") {
            CHECK_EQ(fields[9], std::string("115"));
            CHECK_EQ(fields[10], std::string("1"));
            CHECK_EQ(fields[11], std::string("1"));
        } else if (fields[1] == "2") {
            CHECK_EQ(fields[9], std::string("185"));
            CHECK_EQ(fields[10], std::string("1"));
            CHECK_EQ(fields[11], std::string("1"));
        }
    }

    unsetenv("CIV_RELIGION_TRACE");
    cleanup_dir(dir);
}

TEST_CASE(test_religion_trace_off_no_output) {
    const std::string dir = make_temp_dir();
    CHECK(!dir.empty());
    if (dir.empty()) return;

    unsetenv("CIV_RELIGION_TRACE");
    std::vector<Kingdom> kingdoms;
    kingdoms.push_back(make_trace_kingdom(0, ReligionType::PAGAN, 100, 0.75));

    CHECK(!ReligionTrace::enabled());
    CHECK(!ReligionTrace::write_sample(kingdoms, dir, 0));
    CHECK(!ReligionTrace::write_sample(kingdoms, dir, 10));
    CHECK(!ReligionTrace::write_sample(kingdoms, dir, 20));

    std::ifstream trace(dir + "/religion_trace.csv");
    CHECK(!trace.good());

    cleanup_dir(dir);
}
