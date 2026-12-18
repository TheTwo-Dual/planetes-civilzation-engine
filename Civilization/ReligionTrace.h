#ifndef CIVILIZATION_RELIGION_TRACE_H
#define CIVILIZATION_RELIGION_TRACE_H

#include <array>
#include <string>
#include <vector>

struct Kingdom;
struct GameContext;

namespace ReligionTrace {

constexpr int kReligionTypeCount = 4;
constexpr int kDoctrineDimensionCount = 6;

struct Row {
    int religion_id = 0;
    std::string name;
    std::string archetype_id;
    std::string family;
    int parent_id = -1;
    int born_turn = -1;
    int founder_id = -1;
    int origin_city_id = -1;
    long long followers = 0;
    int cities = 0;
    int kingdoms = 0;
    std::array<double, kDoctrineDimensionCount> doctrine{};
};

bool enabled();
std::array<Row, kReligionTypeCount> collect_rows(const std::vector<Kingdom>& kingdoms);
std::vector<Row> collect_instance_rows(const GameContext& ctx,
                                       const std::vector<Kingdom>& kingdoms);
bool write_sample(const std::vector<Kingdom>& kingdoms,
                  const std::string& output_dir, int turn);
bool write_sample(const GameContext& ctx, const std::vector<Kingdom>& kingdoms,
                  const std::string& output_dir, int turn);

}  // namespace ReligionTrace

#endif  // CIVILIZATION_RELIGION_TRACE_H
