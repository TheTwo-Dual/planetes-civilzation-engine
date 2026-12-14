// ============================================================
// CulturalWorkSystem.h - CR-6 文化产物实体与知识毁灭
// 作品由人物在具体城市创作，绑定 city_id；战争可掠夺或焚毁。
// ============================================================
#ifndef CIVILIZATION_CULTURALWORKSYSTEM_H
#define CIVILIZATION_CULTURALWORKSYSTEM_H

#include <string>
#include <vector>

#include "Types.h"

struct GameContext;
struct Kingdom;
struct Person;
struct Settlement;

namespace CulturalWorkSystem {

double creation_cost(WorkType type);
const char* work_type_name(WorkType type);
std::string work_type_display_name(WorkType type);

// 根据创伤、学者密度、识字率与国库选择作品类型。
WorkType choose_work_type(const Person& creator, const Settlement& city,
                          const Kingdom& kingdom);

// 借用 Z22 命名引擎生成《...》中的标题（不含书名号）。
std::string generate_title(const Person& creator, const Settlement& city,
                           WorkType type);

// 由 create_art 动作调用。成功返回作品 id，失败返回 -1。
int create_work(GameContext& ctx, Person& creator, Settlement& city,
                Kingdom& kingdom, int turn);

// 每 ART_SPREAD_INTERVAL 回合处理传播、文化共鸣与异端压力。
void process_turn(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn);

// 屠城：该城所有未毁作品标记为失传，并写入焚书事件。
int destroy_city_works(GameContext& ctx, int city_id, int turn,
                       int destroyer_kingdom_id, const std::string& destroyer_name,
                       const std::string& city_name, const Position& pos,
                       std::vector<Kingdom>* kingdoms = nullptr,
                       int dead_count = 0);

// 劫掠：按确定性概率把该城作品转移到胜者首都。
int transfer_works(GameContext& ctx, int city_id, Kingdom& winner, int turn);

int count_active_works(const GameContext& ctx, int kingdom_id);

}  // namespace CulturalWorkSystem

#endif  // CIVILIZATION_CULTURALWORKSYSTEM_H
