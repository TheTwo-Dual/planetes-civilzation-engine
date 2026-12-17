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

// FR-4: load content tables from data/*.txt. An empty path searches
// CIV_*_PATH, data/, ../data/, and paths next to the executable.
bool load_buildings_from_txt(const std::string& path, std::vector<BuildingData>& out);
bool load_techs_from_txt(const std::string& path, std::vector<TechNode>& out);
bool load_event_templates_from_txt(const std::string& path, std::vector<EventTemplate>& out);

// 名字矩阵：阶级池 + 头衔池。HUMAN_NAMES 保留为贵族池的兼容别名。
extern std::vector<std::string> HUMAN_NAMES;
extern std::vector<std::string> NOBLE_NAMES;
extern std::vector<std::string> COMMONER_NAMES;
extern std::vector<std::string> COMMONER_TITLES;
extern std::vector<std::string> KING_TITLES;
extern std::vector<std::string> COMMANDER_TITLES;

// 从 names.txt 读取 [noble_names] / [commoner_names] / [commoner_titles]
// / [king_titles] / [commander_titles]；[human_names] 作为贵族池兼容入口。
// path 为空时按 CIV_NAMES_PATH、data/names.txt、../data/names.txt、可执行文件旁路径查找。
void load_name_registry(const std::string& path = "");

// 初始化函数
void init_data_registry();
void init_global_events(GameContext& ctx);

#endif
