#ifndef CIVILIZATION_NAMEGENERATOR_H
#define CIVILIZATION_NAMEGENERATOR_H

#include <string>

struct GameContext;
struct Kingdom;
struct WorldData;

// Z22: NPC 主导的地名与史诗事件命名。词根来自独立文件 data/toponymy.txt，
// 缺失时使用内置兜底词根，绝不阻塞模拟。
class NameGenerator {
public:
    static void load(const std::string& path = "");
    static void reset();

    static std::string generate_geo_name(bool is_commoner,
                                         const std::string& terrain);
    static std::string generate_epic_event_name(const std::string& attacker,
                                                const std::string& settlement,
                                                const std::string& type);
    // Z24: 用两端城市名与商品类型生成商路名。
    static std::string generate_trade_route_name(const std::string& city_a,
                                                 const std::string& city_b,
                                                 const std::string& good);
    static std::string terrain_suffix_from_class(int terrain_class,
                                                 bool is_capital);
};

// 按命名者的阶级和所在格地形生成聚落名；用于建城与屠城易主。
std::string generate_npc_settlement_name(GameContext& ctx, const Kingdom& kingdom,
                                         const WorldData& world, int x, int y,
                                         bool is_capital);

#endif  // CIVILIZATION_NAMEGENERATOR_H
