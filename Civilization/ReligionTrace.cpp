#include "ReligionTrace.h"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <string>

#include "CultureWeight.h"
#include "Kingdom.h"

namespace ReligionTrace {
namespace {

const char* const kCsvHeader =
    "turn,religion_id,name,archetype_id,family,parent_id,born_turn,"
    "founder_id,origin_city_id,followers,cities,kingdoms,"
    "transcendence,exclusivity,hierarchy,militancy,asceticism,proselytism";

const char* const kNames[kReligionTypeCount] = {
    "PAGAN_placeholder",
    "POLYTHEIST_placeholder",
    "MONOTHEIST_placeholder",
    "HUMANIST_placeholder",
};

const char* const kFamilies[kReligionTypeCount] = {
    "PAGAN",
    "POLYTHEIST",
    "MONOTHEIST",
    "HUMANIST",
};

const double kPlaceholderDoctrine[kReligionTypeCount][kDoctrineDimensionCount] = {
    {0.30, 0.25, 0.20, 0.20, 0.40, 0.15},
    {0.55, 0.40, 0.55, 0.50, 0.40, 0.40},
    {0.85, 0.80, 0.55, 0.65, 0.45, 0.80},
    {0.20, 0.35, 0.30, 0.15, 0.30, 0.65},
};

bool valid_religion_id(int id) {
    return id >= 0 && id < kReligionTypeCount;
}

}  // namespace

bool enabled() {
    const char* env = std::getenv("CIV_RELIGION_TRACE");
    return env != nullptr && std::string(env) == "1";
}

std::array<Row, kReligionTypeCount> collect_rows(const std::vector<Kingdom>& kingdoms) {
    std::array<Row, kReligionTypeCount> rows{};
    std::array<double, kReligionTypeCount> follower_totals{};

    for (int i = 0; i < kReligionTypeCount; ++i) {
        rows[i].religion_id = i;
        rows[i].name = kNames[i];
        rows[i].family = kFamilies[i];
        for (int d = 0; d < kDoctrineDimensionCount; ++d) {
            rows[i].doctrine[d] = kPlaceholderDoctrine[i][d];
        }
    }

    for (const Kingdom& kingdom : kingdoms) {
        if (!kingdom.alive) continue;

        const int official = static_cast<int>(kingdom.politics.religion_type);
        if (valid_religion_id(official)) {
            ++rows[official].kingdoms;
        }

        for (const Settlement& settlement : kingdom.territory.settlements) {
            if (settlement.local_religions.empty()) {
                if (valid_religion_id(official)) {
                    follower_totals[official] += static_cast<double>(settlement.population);
                }
            } else {
                double assigned = 0.0;
                for (int i = 0; i < kReligionTypeCount; ++i) {
                    const double share = CultureWeightSystem::religion_share(
                        settlement, static_cast<ReligionType>(i));
                    const double followers = static_cast<double>(settlement.population) * share;
                    follower_totals[i] += followers;
                    assigned += followers;
                }
                if (assigned <= 1e-9 && valid_religion_id(official)) {
                    follower_totals[official] += static_cast<double>(settlement.population);
                }
            }

            const ReligionType dominant = CultureWeightSystem::dominant_local_religion(
                settlement, kingdom.politics.religion_type);
            const int dominant_id = static_cast<int>(dominant);
            if (valid_religion_id(dominant_id)) {
                ++rows[dominant_id].cities;
            }
        }
    }

    for (int i = 0; i < kReligionTypeCount; ++i) {
        rows[i].followers = static_cast<long long>(std::llround(follower_totals[i]));
    }
    return rows;
}

bool write_sample(const std::vector<Kingdom>& kingdoms,
                  const std::string& output_dir, int turn) {
    if (!enabled()) return false;

    const std::string path = output_dir + "/religion_trace.csv";
    std::ios::openmode mode = std::ios::out;
    mode |= (turn == 0) ? std::ios::trunc : std::ios::app;
    std::ofstream out(path, mode);
    if (!out) return false;

    if (out.tellp() == 0) {
        out << kCsvHeader << "\n";
    }

    const std::array<Row, kReligionTypeCount> rows = collect_rows(kingdoms);
    for (const Row& row : rows) {
        out << turn << ','
            << row.religion_id << ','
            << row.name << ','
            << row.archetype_id << ','
            << row.family << ','
            << row.parent_id << ','
            << row.born_turn << ','
            << row.founder_id << ','
            << row.origin_city_id << ','
            << row.followers << ','
            << row.cities << ','
            << row.kingdoms;
        for (double value : row.doctrine) {
            out << ',' << std::fixed << std::setprecision(3) << value;
        }
        out << "\n";
    }
    out.flush();
    return out.good();
}

}  // namespace ReligionTrace
