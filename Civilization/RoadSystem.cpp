#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <array>
#include <random>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cfloat>
#include <climits>
#include <limits>
#include <queue>
#include <unordered_set>
#include <unordered_map>
#include <memory>
#include <functional>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <map>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "Kingdom.h"
#include "WorldData.h"
#include "RoadSystem.h"
#include "GlobalState.h"
#include "BuildingData.h"
#include "Common.h"
#include "AIDecision.h"
#include "contracts/ContractAdapters.h"

bool is_settlement_connected_to_capital(GameContext& ctx, const Kingdom& k, const Settlement& s) {
    if (s.is_capital) return true;
    WorldQueryAdapter world(ctx);
    
    Position capital_pos(-1, -1);
    for (const auto& cap : k.territory.settlements) {
        if (cap.is_capital) {
            capital_pos = cap.pos;
            break;
        }
    }
    if (capital_pos.x == -1) return false;
    
    // ���ʱ��������ڶ�ε��ü临�ã�BFS ����˳��������ȫ���䣬
    // ��ȥ��ÿ�ε��ù��� unordered_set/deque �����Ĺ�ϣ���ڴ���俪��
    static std::vector<unsigned int> visited(WORLD_WIDTH * WORLD_HEIGHT, 0);
    static unsigned int visit_gen = 0;
    ++visit_gen;
    if (visit_gen == 0) {
        std::fill(visited.begin(), visited.end(), 0);
        visit_gen = 1;
    }

    static std::vector<Position> q;
    q.clear();
    q.push_back(s.pos);
    visited[linear_index(s.pos.x, s.pos.y, WORLD_WIDTH)] = visit_gen;
    
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};
    
    for (size_t head = 0; head < q.size(); ++head) {
        Position cur = q[head];
        if (cur.x == capital_pos.x && cur.y == capital_pos.y) return true;
        
        for (int d = 0; d < 4; ++d) {
            int nx = cur.x + dx[d];
            int ny = cur.y + dy[d];
            if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
            
            if (world.road_at(nx, ny) != k.id) continue;
            
            int idx = linear_index(nx, ny, WORLD_WIDTH);
            if (visited[idx] == visit_gen) continue;
            visited[idx] = visit_gen;
            q.push_back({nx, ny});
        }
    }
    return false;
}
double get_nearest_supply_station_distance(const Kingdom& k, int x, int y) {
    if (k.supply_stations.empty()) return -1.0;
    int min_dist = INT_MAX;
    for (int idx : k.supply_stations) {
        int sx = idx % WORLD_WIDTH;
        int sy = idx / WORLD_WIDTH;
        int dist = std::abs(x - sx) + std::abs(y - sy);
        if (dist < min_dist) min_dist = dist;
    }
    return static_cast<double>(min_dist);
}
bool build_supply_station(GameContext& ctx, Kingdom& k, const WorldData& world, int x, int y, int turn) {
    // ��������������
    if (k.supply_stations.size() >= Balance::SUPPLY_STATION_MAX_PER_KINGDOM) return false;
    WorldQueryAdapter world_q(ctx);
    // ����Ƿ����ǲ���վ
    int idx = linear_index(x, y, WORLD_WIDTH);
    if (k.supply_stations.find(idx) != k.supply_stations.end()) return false;
    // ����Ƿ��Ǳ�������
    if (world_q.owner_at(x, y) != k.id) return false;
    // ���ø��Ƿ����ж��ӵ�
    for (const auto& s : k.territory.settlements) {
        if (s.pos.x == x && s.pos.y == y) return false;
    }
    // ����Ƿ�Ϊ½���ҿ�ͨ�У��ɷſ���
    if (!is_land(world, x, y)) return false;
    // ���㽨��ɱ������� + ����������
    double cost = Balance::SUPPLY_STATION_BUILD_COST +
                  static_cast<double>(k.supply_stations.size()) * Balance::SUPPLY_STATION_BUILD_COST_INCREASE;
    if (k.economy.gold < cost) return false;

    // �۳����
    k.economy.gold -= cost;
    // ���Ӳ���վ
    k.supply_stations.insert(idx);

    // ��¼�¼�
    std::ostringstream oss;
    oss << k.name << " �� (" << x << ", " << y << ") �����˲���վ��";
    EventRecord event(turn, format_time(turn), EventType::ROAD, k.id, oss.str(), false, x, y);
    ctx.globalEventLog.push_back(event);
    std::cout << "[" << turn << "] " << oss.str() << std::endl;
    return true;
}
void destroy_supply_station_if_occupied(GameContext& ctx, Kingdom& k, const WorldData& world, int x, int y, int turn) {
    int idx = linear_index(x, y, WORLD_WIDTH);
    if (k.supply_stations.find(idx) == k.supply_stations.end()) return;
    WorldQueryAdapter world_q(ctx);
    // ���ø������ڸ����������Ƴ�����վ
    if (world_q.owner_at(x, y) != k.id) {
        k.supply_stations.erase(idx);
        std::ostringstream oss;
        oss << k.name << " �� (" << x << ", " << y << ") �Ĳ���վ���ݻ١�";
        EventRecord event(turn, format_time(turn), EventType::WAR, k.id, oss.str(), false, x, y);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }
}
void maintain_supply_stations(GameContext& ctx, Kingdom& k, int turn) {
    if (k.supply_stations.empty()) return;
    double total_maintenance = k.supply_stations.size() * Balance::SUPPLY_STATION_MAINTENANCE;
    if (k.economy.gold >= total_maintenance) { k.economy.gold -= total_maintenance; return; }
    std::vector<int> stations(k.supply_stations.begin(), k.supply_stations.end());
    std::shuffle(stations.begin(), stations.end(), ctx.global_rng);
    for (int idx : stations) {
        if (k.economy.gold >= k.supply_stations.size() * Balance::SUPPLY_STATION_MAINTENANCE) break;
        if (k.supply_stations.find(idx) == k.supply_stations.end()) continue;
        int x = idx % WORLD_WIDTH, y = idx / WORLD_WIDTH;
        k.supply_stations.erase(idx);
        total_maintenance = k.supply_stations.size() * Balance::SUPPLY_STATION_MAINTENANCE;
        std::ostringstream oss;
        oss << k.name << " ���ʽ������� (" << x << ", " << y << ") �Ĳ���վ��";
        EventRecord event(turn, format_time(turn), EventType::ECONOMIC, k.id, oss.str(), false, x, y);
        ctx.globalEventLog.push_back(event);
        std::cout << "[" << turn << "] " << oss.str() << std::endl;
    }
}
void ai_build_supply_stations(GameContext& ctx, Kingdom& k, const WorldData& world, int turn) {
    // �����������ҡ����ӡ�������С��
    if (k.economy.gold < Balance::SUPPLY_STATION_AI_BUILD_THRESHOLD_GOLD) return;
    if (k.military.army() < Balance::SUPPLY_STATION_AI_BUILD_THRESHOLD_ARMY) return;
    if (k.supply_stations.size() >= Balance::SUPPLY_STATION_MAX_PER_KINGDOM) return;
	// Ч��ģ������ս�Լ�ֵ����ֵ�������޽���ȷ���ԣ���������ʣ�
	AIDecision::Assessment ai = AIDecision::assess(ctx, k);
	if (AIDecision::supply_station_value(ai, k) < Balance::AI_SUPPLY_VALUE_THRESHOLD) return;

    // ѡ���ѡ�������ڷǶ��ӵ�ǲ���վ�ҿ�ͨ��
    std::vector<int> candidates;
    for (int idx : k.territory.tiles) {
        if (k.supply_stations.find(idx) != k.supply_stations.end()) continue;
        int x = idx % WORLD_WIDTH, y = idx / WORLD_WIDTH;
        // ����Ƿ����ж��ӵ�
        bool has_settlement = false;
        for (const auto& s : k.territory.settlements) {
            if (s.pos.x == x && s.pos.y == y) { has_settlement = true; break; }
        }
        if (has_settlement) continue;
        if (!is_land(world, x, y)) continue;
        candidates.push_back(idx);
    }
    if (candidates.empty()) return;
	// ȷ����ѡַ������в���վ���׶�������࣬�γɺ��ڸ��ǣ��������ȡ��
	Position cap = k.get_capital_position();
	int best_idx = candidates.front();
	double best_spacing = -1.0;
	for (int cand : candidates) {
		int cx = cand % WORLD_WIDTH, cy = cand / WORLD_WIDTH;
		double min_d = std::abs(cx - cap.x) + std::abs(cy - cap.y);
		for (int st : k.supply_stations) {
			int sx = st % WORLD_WIDTH, sy = st / WORLD_WIDTH;
			min_d = std::min(min_d, static_cast<double>(std::abs(cx - sx) + std::abs(cy - sy)));
		}
		if (min_d > best_spacing) { best_spacing = min_d; best_idx = cand; }
	}
	int idx = best_idx;
    int x = idx % WORLD_WIDTH, y = idx / WORLD_WIDTH;
    build_supply_station(ctx, k, world, x, y, turn);
}
struct AStarNode {
    int x, y;
    double g_cost;
    double f_cost;
    int parent_idx;
    bool in_closed;
    bool in_open;

    AStarNode() : x(0), y(0), g_cost(0.0), f_cost(0.0), parent_idx(-1),
        in_closed(false), in_open(false) {}
};
double heuristic(int x1, int y1, int x2, int y2) {
    return std::abs(x1 - x2) + std::abs(y1 - y2);
}
bool astar_find_path(GameContext& ctx, int start_x, int start_y, int goal_x, int goal_y,
                     const WorldData& world, std::vector<Position>& path) {
    path.clear();
    if (start_x == goal_x && start_y == goal_y) return true;
    if (!world.inside(start_x, start_y) || !world.inside(goal_x, goal_y)) return false;
    WorldQueryAdapter world_q(ctx);

    int total_cells = WORLD_WIDTH * WORLD_HEIGHT;
    static std::vector<AStarNode> nodes;
    static std::vector<int> visit_epoch;
    static int epoch = 0;
    if (static_cast<int>(nodes.size()) != total_cells) {
        nodes.assign(total_cells, AStarNode());
        visit_epoch.assign(total_cells, 0);
        epoch = 0;
    }
    ++epoch;
    // ����ʼ�������������ʹ��Ľڵ㣬����ÿ�ε����������ŵ�ͼ
    auto touch = [&](int idx) {
        if (visit_epoch[idx] != epoch) {
            visit_epoch[idx] = epoch;
            nodes[idx] = AStarNode();
            nodes[idx].x = idx % WORLD_WIDTH;
            nodes[idx].y = idx / WORLD_WIDTH;
            nodes[idx].g_cost = std::numeric_limits<double>::infinity();
            nodes[idx].f_cost = std::numeric_limits<double>::infinity();
        }
    };

    using PQElement = std::pair<double, int>;
    std::priority_queue<PQElement, std::vector<PQElement>, std::greater<PQElement>> open_list;

    int start_idx = linear_index(start_x, start_y, WORLD_WIDTH);
    int goal_idx = linear_index(goal_x, goal_y, WORLD_WIDTH);

    touch(start_idx);
    nodes[start_idx].g_cost = 0.0;
    nodes[start_idx].f_cost = heuristic(start_x, start_y, goal_x, goal_y);
    nodes[start_idx].parent_idx = -1;
    nodes[start_idx].in_open = true;
    open_list.push({nodes[start_idx].f_cost, start_idx});

    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};

    int explored = 0;
    while (!open_list.empty() && explored < ASTAR_MAX_NODES) {
        explored++;
        auto current = open_list.top();
        open_list.pop();
        int cur_idx = current.second;
        if (nodes[cur_idx].in_closed) continue;
        nodes[cur_idx].in_open = false;
        nodes[cur_idx].in_closed = true;

        if (cur_idx == goal_idx) {
            int idx = goal_idx;
            while (idx != start_idx) {
                path.push_back({nodes[idx].x, nodes[idx].y});
                idx = nodes[idx].parent_idx;
                if (idx == -1) {
                    path.clear();
                    return false;
                }
            }
            std::reverse(path.begin(), path.end());
            return true;
        }

        int cx = nodes[cur_idx].x;
        int cy = nodes[cur_idx].y;

        for (int d = 0; d < 4; ++d) {
            int nx = cx + dx[d];
            int ny = cy + dy[d];
            if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
            int nidx = linear_index(nx, ny, WORLD_WIDTH);
            touch(nidx);
            if (nodes[nidx].in_closed) continue;

            double slope = world.get(LAYER_SLOPE, nx, ny);
            double move_cost = 1.0 + slope * Balance::ROAD_ASTAR_SLOPE;

            double elev = world.get(LAYER_ELEVATION, nx, ny);
            if (elev <= 0.0 && world_q.road_at(nx, ny) == 0) continue;

            double new_g = nodes[cur_idx].g_cost + move_cost;
            if (!nodes[nidx].in_open || new_g < nodes[nidx].g_cost) {
                nodes[nidx].g_cost = new_g;
                nodes[nidx].f_cost = new_g + heuristic(nx, ny, goal_x, goal_y);
                nodes[nidx].parent_idx = cur_idx;
                if (!nodes[nidx].in_open) {
                    nodes[nidx].in_open = true;
                    open_list.push({nodes[nidx].f_cost, nidx});
                }
            }
        }
    }
    return false;
}
void build_roads(GameContext& ctx, Kingdom& k, const WorldData& world, int turn) {
    if (!FeatureToggle::ROADS) return;
    if (k.economy.gold < Balance::ROAD_COST_BASE) return;
    if (k.personality.industriousness <= 0.3) return;

    WorldQueryAdapter world_q(ctx);

    // �ҵ��׶�
    Position capital_pos(-1, -1);
    for (const auto& s : k.territory.settlements) {
        if (s.is_capital) {
            capital_pos = s.pos;
            break;
        }
    }
    if (capital_pos.x == -1) return;

    // ��������δ��ͨ���ӵ�
    std::vector<const Settlement*> unconnected;
    for (const auto& s : k.territory.settlements) {
        if (s.is_capital) continue;
        if (!is_settlement_connected_to_capital(ctx, k, s)) {
            unconnected.push_back(&s);
        }
    }

    if (!unconnected.empty()) {
        // ��δ��ͨ���ӵ㣬�����޽����ӵ�·
        std::uniform_int_distribution<size_t> dist(0, unconnected.size() - 1);
        const Settlement* target = unconnected[dist(ctx.global_rng)];

        std::vector<Position> path;
        bool found = astar_find_path(ctx, capital_pos.x, capital_pos.y,
                                     target->pos.x, target->pos.y, world, path);
        if (!found || path.empty()) return;

        // ��·�����ҵ�һ��δ�޽���·�ĸ���
        Position build_pos(-1, -1);
        for (const Position& p : path) {
            if (world_q.road_at(p.x, p.y) == 0) {
                build_pos = p;
                break;
            }
        }
        if (build_pos.x == -1) return;

        double slope = world.get(LAYER_SLOPE, build_pos.x, build_pos.y);
        double cost = Balance::ROAD_COST_BASE + slope * Balance::ROAD_COST_SLOPE;
        if (k.economy.gold < cost) return;

        k.economy.gold -= cost;
        ctx.roadMap[build_pos.y][build_pos.x] = k.id;
        k.road_tiles.insert(linear_index(build_pos.x, build_pos.y, WORLD_WIDTH));

        std::ostringstream oss;
        oss << k.name << " �� (" << build_pos.x << ", " << build_pos.y << ") �޽��˹ٵ���";
        EventRecord event(turn, format_time(turn),
                          EventType::ROAD, k.id, oss.str(), false,
                          build_pos.x, build_pos.y);
        ctx.globalEventLog.push_back(event);
        return;
    }

        // S2: 根据金币多少调整筑路优先级
    bool gold_low = k.economy.gold < Balance::ROAD_COST_BASE * 2.0;

    if (gold_low) {
        // 优先建造要塞道路（聚落相邻道路）
        const int dx[4] = {1, -1, 0, 0};
        const int dy[4] = {0, 0, 1, -1};
        for (const auto& s : k.territory.settlements) {
            for (int d = 0; d < 4; ++d) {
                int nx = s.pos.x + dx[d];
                int ny = s.pos.y + dy[d];
                if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
                if (world_q.road_at(nx, ny) != 0) continue;
                double slope = world.get(LAYER_SLOPE, nx, ny);
                double cost = Balance::ROAD_COST_BASE + slope * Balance::ROAD_COST_SLOPE;
                if (k.economy.gold < cost) continue;

                k.economy.gold -= cost;
                ctx.roadMap[ny][nx] = k.id;
                k.road_tiles.insert(linear_index(nx, ny, WORLD_WIDTH));

                std::ostringstream oss;
                oss << k.name << " 在 (" << nx << ", " << ny << ") 建造要塞道路";
                EventRecord event(turn, format_time(turn),
                                  EventType::ROAD, k.id, oss.str(), false, nx, ny);
                ctx.globalEventLog.push_back(event);
                return;
            }
        }
    } else {
        // 优先在边境建造军事道路
        const int dx[4] = {1, -1, 0, 0};
        const int dy[4] = {0, 0, 1, -1};
        for (int idx : k.territory.tiles) {
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            if (world_q.road_at(x, y) != 0) continue;
            // 检查是否与敌对领土相邻
            bool is_border = false;
            for (int d = 0; d < 4; ++d) {
                int nx = x + dx[d];
                int ny = y + dy[d];
                if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
                int owner = world_q.owner_at(nx, ny);
                if (owner != 0 && owner != k.id) {
                    is_border = true;
                    break;
                }
            }
            if (!is_border) continue;
            double slope = world.get(LAYER_SLOPE, x, y);
            double cost = Balance::ROAD_COST_BASE + slope * Balance::ROAD_COST_SLOPE;
            if (k.economy.gold < cost) continue;

            k.economy.gold -= cost;
            ctx.roadMap[y][x] = k.id;
            k.road_tiles.insert(linear_index(x, y, WORLD_WIDTH));

            std::ostringstream oss;
            oss << k.name << " 在 (" << x << ", " << y << ") 建造军事道路";
            EventRecord event(turn, format_time(turn),
                              EventType::ROAD, k.id, oss.str(), false, x, y);
            ctx.globalEventLog.push_back(event);
            return;
        }
    }

    // 回退：在领土内随机选择一块未修路的格子修建
    std::vector<int> unroaded;
    for (int idx : k.territory.tiles) {
        if (world_q.road_at(idx % WORLD_WIDTH, idx / WORLD_WIDTH) == 0) {
            unroaded.push_back(idx);
        }
    }
    if (unroaded.empty()) return;

    std::uniform_int_distribution<size_t> dist(0, unroaded.size() - 1);
    int idx = unroaded[dist(ctx.global_rng)];
    int x = idx % WORLD_WIDTH;
    int y = idx / WORLD_WIDTH;

    double slope = world.get(LAYER_SLOPE, x, y);
    double cost = Balance::ROAD_COST_BASE + slope * Balance::ROAD_COST_SLOPE;
    if (k.economy.gold < cost) return;

    k.economy.gold -= cost;
    ctx.roadMap[y][x] = k.id;
    k.road_tiles.insert(idx);

    std::ostringstream oss;
    oss << k.name << " 在 (" << x << ", " << y << ") 修建新的道路";
    EventRecord event(turn, format_time(turn),
                      EventType::ROAD, k.id, oss.str(), false, x, y);
    ctx.globalEventLog.push_back(event);
}
void maintain_roads(GameContext& ctx, Kingdom& k, int turn) {
    if (!FeatureToggle::ROADS) return;
    if (k.road_tiles.empty()) return;

    double total_maintenance = k.road_tiles.size() * Balance::ROAD_MAINTENANCE;
    if (k.economy.gold >= total_maintenance) return; // ����㹻��������

    std::vector<int> road_list(k.road_tiles.begin(), k.road_tiles.end());
    std::shuffle(road_list.begin(), road_list.end(), ctx.global_rng);

    for (int idx : road_list) {
        if (k.economy.gold >= k.road_tiles.size() * Balance::ROAD_MAINTENANCE) break; // �Ѿ�����
        int x = idx % WORLD_WIDTH;
        int y = idx / WORLD_WIDTH;
        ctx.roadMap[y][x] = 0;
        k.road_tiles.erase(idx);
    }
}
