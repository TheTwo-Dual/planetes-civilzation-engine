#ifndef DATA_REGISTRY_H
#define DATA_REGISTRY_H

#include <vector>
#include <string>
#include "Enums.h"
#include "Types.h"
#include "BuildingData.h"
#include "TechData.h"

// 前两个容器依赖类型在 EventSystem.h 之前声明，避免与 Kingdom.h 的包含循环冲突
extern std::vector<BuildingData> globalBuildingData;
extern std::vector<TechNode> globalTechPool;

#include "EventSystem.h"
#include "GameContext.h"

// 后两个容器依赖 EventSystem.h 中的类型
extern std::vector<EventTemplate> globalEventTemplates;
extern std::vector<GlobalEvent> globalGlobalEvents;

// 名字库（仅包含程序中实际存在的向量）
extern const std::vector<std::string> HUMAN_NAMES;
extern const std::vector<std::string> KING_TITLES;
extern const std::vector<std::string> COMMANDER_TITLES;

// 初始化函数
void init_data_registry();
void init_global_events(GameContext& ctx);

#endif
