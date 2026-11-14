// ============================================================
// TechData.h - 科技数据表
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_TECHDATA_H
#define CIVILIZATION_TECHDATA_H

#include <vector>
#include <string>

#include "Enums.h"
#include "Types.h"

struct TechNode {
    TechID id;
    std::string name;
    std::string domain;
    std::vector<TechID> prerequisites;
    TechEra era;
    double weight = 1.0;
    std::vector<Effect> effects;
    std::vector<TechID> conflicts;   // 新增：互斥科技列表
    std::vector<std::string> required_flags;   // 关键科技标签门槛（取代时代硬门槛）
    bool globally_discovered = false;
    int first_discovered_kingdom = -1;
    TechNode() = default;
    TechNode(TechID _id, const std::string& _name, const std::string& _domain,
             const std::vector<TechID>& _pre, TechEra _era, double _weight,
             const std::vector<Effect>& _effects,
             const std::vector<TechID>& _conflicts = std::vector<TechID>(),
             bool _global = false, int _first = -1,
             const std::vector<std::string>& _req_flags = std::vector<std::string>())
        : id(_id), name(_name), domain(_domain), prerequisites(_pre),
          era(_era), weight(_weight), effects(_effects),
          conflicts(_conflicts), required_flags(_req_flags),
          globally_discovered(_global),
          first_discovered_kingdom(_first) {}
};

#endif // CIVILIZATION_TECHDATA_H
