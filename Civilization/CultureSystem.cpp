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
#include "CultureSystem.h"
#include "GlobalState.h"
#include "Common.h"
#include "contracts/ContractAdapters.h"

void spread_culture(GameContext& ctx, std::vector<Kingdom>& kingdoms, const WorldData& world, int turn) {
    if (turn % CULTURE_SPREAD_INTERVAL != 0) return;

    WorldQueryAdapter world_q(ctx);

    constexpr double INTERNAL_COHESION_RATE = 0.02;
    constexpr double FOREIGN_INFLUENCE_RATE = 0.05;
    constexpr double REVERSE_INFLUENCE_RATE = 0.025;

    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};

    // 第一步：内部文化统一
    for (auto& k : kingdoms) {
        if (!k.alive) continue;
        // 建筑/科技的文化变迁修正：加快或减慢本王国领土内的文化同化
        double change_mod = 1.0 + k.mods.culture_change_mod;
        for (int idx : k.territory.tiles) {
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            if (x < 0 || x >= WORLD_WIDTH || y < 0 || y >= WORLD_HEIGHT) continue;
            auto& cell_culture = ctx.cultureMap[y][x];
            for (int c = 0; c < CULTURE_DIM; ++c) {
                cell_culture[c] += (k.culture.values[c] - cell_culture[c]) * INTERNAL_COHESION_RATE * change_mod;
            }
        }
    }

    // 第二步：边境文化渗透
    for (auto& k : kingdoms) {
        if (!k.alive) continue;
        double change_mod = 1.0 + k.mods.culture_change_mod;
        for (int idx : k.territory.tiles) {
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            if (x < 0 || x >= WORLD_WIDTH || y < 0 || y >= WORLD_HEIGHT) continue;

            for (int d = 0; d < 4; ++d) {
                int nx = x + dx[d];
                int ny = y + dy[d];
                if (nx < 0 || nx >= WORLD_WIDTH || ny < 0 || ny >= WORLD_HEIGHT) continue;
                if (!is_land(world, nx, ny)) continue;

                int neighbor_owner = world_q.owner_at(nx, ny);
                if (neighbor_owner == k.id) continue;

                // 邻格文化受当前王国影响
                auto& neighbor_culture = ctx.cultureMap[ny][nx];
                for (int c = 0; c < CULTURE_DIM; ++c) {
                    neighbor_culture[c] += (k.culture.values[c] - neighbor_culture[c]) * FOREIGN_INFLUENCE_RATE * change_mod;
                }

                // 若邻格属于其他王国，反向影响
                if (neighbor_owner >= 0 && neighbor_owner < static_cast<int>(kingdoms.size())) {
                    Kingdom& neighbor_kingdom = kingdoms[neighbor_owner];
                    if (neighbor_kingdom.alive) {
                        double reverse_mod = 1.0 + neighbor_kingdom.mods.culture_change_mod;
                        auto& cur_culture = ctx.cultureMap[y][x];
                        for (int c = 0; c < CULTURE_DIM; ++c) {
                            cur_culture[c] += (neighbor_kingdom.culture.values[c] - cur_culture[c]) * REVERSE_INFLUENCE_RATE * reverse_mod;
                        }
                    }
                }
            }
        }
    }
}
void recover_control(GameContext& ctx, std::vector<Kingdom>& kingdoms, int turn) {
    WorldQueryAdapter world(ctx);
    // 王国领土格控制度恢复
    for (auto& k : kingdoms) {
        if (!k.alive) continue;
        for (int idx : k.territory.tiles) {
            int x = idx % WORLD_WIDTH;
            int y = idx / WORLD_WIDTH;
            if (x < 0 || x >= WORLD_WIDTH || y < 0 || y >= WORLD_HEIGHT) continue;
            if (world.owner_at(x, y) == k.id && world.control_at(x, y) < 1.0) {
                ctx.controlMap[y][x] = std::min(1.0, world.control_at(x, y) + CONTROL_RECOVERY_RATE);
            }
        }
    }

    // 无主格控制度衰减
    for (int y = 0; y < WORLD_HEIGHT; ++y) {
        for (int x = 0; x < WORLD_WIDTH; ++x) {
            if (world.owner_at(x, y) == -1 && world.control_at(x, y) > 0.0) {
                ctx.controlMap[y][x] = std::max(0.0, world.control_at(x, y) - CONTROL_RECOVERY_RATE);
            }
        }
    }
}
