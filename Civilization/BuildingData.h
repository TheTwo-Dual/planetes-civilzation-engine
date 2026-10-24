// ============================================================
// BuildingData.h - 建筑数据表
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_BUILDINGDATA_H
#define CIVILIZATION_BUILDINGDATA_H

#include <vector>
#include <string>

#include "Enums.h"
#include "Types.h"

struct BuildingData {
    BuildingType type;
    std::string name;
    std::string category;
    double cost;
    double maintenance;
    int max_per_settlement;
    std::vector<Effect> effects;
    std::vector<std::string> tags;

    BuildingData() = default;
    BuildingData(BuildingType t, const std::string& n, const std::string& cat,
                 double c, double m, int max,
                 const std::vector<Effect>& eff, const std::vector<std::string>& tg)
        : type(t), name(n), category(cat), cost(c), maintenance(m),
          max_per_settlement(max), effects(eff), tags(tg) {}
};


#endif // CIVILIZATION_BUILDINGDATA_H
