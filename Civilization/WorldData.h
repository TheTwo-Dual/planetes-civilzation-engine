// ============================================================
// WorldData.h - 世界地图数据
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_WORLDDATA_H
#define CIVILIZATION_WORLDDATA_H

#include <vector>
#include <string>

#include "Constants.h"
#include "Enums.h"

extern const char* const all_layer_names[TOTAL_LAYERS];

struct WorldData {
    int width, height;
    // 一维连续存储：索引 = (layer * height + y) * width + x
    // 相比三层 vector 显著降低内存占用并提升缓存命中率
    std::vector<float> data;
    WorldData() : width(0), height(0) {}
    WorldData(int w, int h) : width(w), height(h),
        data(static_cast<size_t>(WORLD_LAYERS) * static_cast<size_t>(h) * static_cast<size_t>(w), 0.0f) {}
    double get(int layer, int x, int y) const {
        return static_cast<double>(data[index(layer, x, y)]);
    }
    void set(int layer, int x, int y, double val) {
        data[index(layer, x, y)] = static_cast<float>(val);
    }
    bool inside(int x, int y) const {
        return x >= 0 && x < width && y >= 0 && y < height;
    }
private:
    size_t index(int layer, int x, int y) const {
        return (static_cast<size_t>(layer) * static_cast<size_t>(height) + static_cast<size_t>(y))
               * static_cast<size_t>(width) + static_cast<size_t>(x);
    }
};

bool load_world(const std::string& filename, WorldData& world);
bool is_land(const WorldData& world, int x, int y);
bool is_habitable(const WorldData& world, int x, int y);

#endif // CIVILIZATION_WORLDDATA_H
