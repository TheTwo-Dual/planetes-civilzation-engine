#ifndef CIVILIZATION_CULTUREWEIGHT_H
#define CIVILIZATION_CULTUREWEIGHT_H

#include <array>
#include <map>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"

struct Kingdom;
struct Settlement;
struct GameContext;

// OS2: 通用人口/等级/精英权重系统。
// 国家官方文化、宗教、局部撕裂与脚本属性都从这里取同一个权重定义。
struct CultureWeightSystem {
    static double settlement_weight(const Settlement& settlement);
    static double elite_settlement_weight(const Settlement& settlement);
    static double religion_share(const Settlement& settlement, ReligionType religion);
    static double dominant_local_religion_share(const Settlement& settlement);
    static ReligionType dominant_local_religion(const Settlement& settlement,
                                                ReligionType fallback);
    static double heresy_rate(const Settlement& settlement, ReligionType official);
    static double heresy_rate(const GameContext& ctx,
                              const Settlement& settlement,
                              int official_religion_id);
    static double culture_difference(const std::array<double, CULTURE_DIM>& a,
                                     const std::array<double, CULTURE_DIM>& b);
    static double culture_diff_to_capital(const Kingdom& kingdom,
                                          const Settlement& settlement);
    static const Settlement* capital_settlement(const Kingdom& kingdom);
    static void normalize_religion_map(std::map<ReligionType, double>& religions);
    static void initialize_settlement_culture(Settlement& settlement,
                                              const Kingdom& kingdom);
    static void initialize_new_settlement_culture(Settlement& settlement,
                                                  const Kingdom& kingdom);
    static std::map<ReligionType, double> weighted_religion_totals(
        const Kingdom& kingdom);
    static ReligionType dominant_religion(const Kingdom& kingdom);
    static void recompute_official(Kingdom& kingdom);
    static void blend_local_culture(Kingdom& kingdom,
                                    const std::array<double, CULTURE_DIM>& target,
                                    double rate);
};

// 重镇异端脱离阈值（城市权重 = population * (1 + tier * 0.5)）。
// 无王国上下文时使用绝对阈值；有上下文时取“平均权重 1.25 倍”与 120 的较大者，
// 避免小国人口普遍很低时永远无法出现重镇起义。
double culture_weight_separatist_threshold();
double culture_weight_separatist_threshold(const Kingdom& kingdom);

#endif  // CIVILIZATION_CULTUREWEIGHT_H
