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
#include "WorldData.h"
#include "GlobalState.h"

const char* const all_layer_names[TOTAL_LAYERS] = {
    "ELEVATION", "TEMP", "PRECIP", "BIOME", "LAND_OCEAN", "TERRAIN",
    "VEGETATION", "SOIL_FERT", "MINERAL", "BEDROCK", "GROUNDWATER",
    "COASTTYPE", "VOLCANIC", "WILDLIFE", "WIND_U", "WIND_V",
    "PET", "SLOPE", "ARIDITY", "NPP", "CRUST_THICK", "DIST_OCEAN",
    "CONTINENTALITY", "MOISTURE"
};
bool load_world(const std::string& filename, WorldData& world) {
    // 先按二进制格式尝试打开并读取文件头，同时兼容旧的文本格式
    std::ifstream inbin(filename, std::ios::binary);
    if (!inbin.is_open()) {
        std::cerr << "无法打开文件 " << filename << std::endl;
        return false;
    }

    char magic_buf[12] = {0};
    inbin.read(magic_buf, 11);
    if (inbin) {
        std::string magic(magic_buf, 11);
        if (magic == "WORLDMAPBIN") {
            int32_t gen_w = 0, gen_h = 0, num_layers = 0;
            inbin.read(reinterpret_cast<char*>(&gen_w), sizeof(gen_w));
            inbin.read(reinterpret_cast<char*>(&gen_h), sizeof(gen_h));
            inbin.read(reinterpret_cast<char*>(&num_layers), sizeof(num_layers));
            if (!inbin) {
                std::cerr << "读取地图文件头失败: " << filename << std::endl;
                return false;
            }
            if (num_layers != WORLD_LAYERS) {
                std::cerr << "文件层数(" << num_layers << ")与程序层数(" << WORLD_LAYERS << ")不符" << std::endl;
                return false;
            }
            int buffer_calc_w = (gen_w - WORLD_WIDTH) / 2;
            int buffer_calc_h = (gen_h - WORLD_HEIGHT) / 2;
            if (buffer_calc_w != BUFFER_SIZE || (gen_w - WORLD_WIDTH) % 2 != 0 ||
                buffer_calc_h != BUFFER_SIZE || (gen_h - WORLD_HEIGHT) % 2 != 0) {
                std::cerr << "地图尺寸/边界与程序设定不匹配 (gen_w=" << gen_w << ", gen_h=" << gen_h
                          << ", expected buffer=" << BUFFER_SIZE << ")" << std::endl;
                return false;
            }

            // 读取每层名称（Weather 输出：uint16_t len + raw bytes）
            std::vector<std::string> layer_names;
            for (int l = 0; l < num_layers; ++l) {
                uint16_t len = 0;
                inbin.read(reinterpret_cast<char*>(&len), sizeof(len));
                if (!inbin) {
                    std::cerr << "读取二进制层长度失败 (layer " << l << ")" << std::endl;
                    return false;
                }
                std::string name;
                name.resize(len);
                inbin.read(&name[0], len);
                if (!inbin) {
                    std::cerr << "读取层名失败 (layer " << l << ")" << std::endl;
                    return false;
                }
                layer_names.push_back(name);
                if (l < TOTAL_LAYERS && name != all_layer_names[l]) {
                    std::cerr << "警告：文件第 " << l << " 层名为 '" << name << "'，期望 '"
                              << all_layer_names[l] << "'，尝试继续读取" << std::endl;
                }
            }

            // 逐层读取并裁剪到世界范围，避免额外的大块中间缓冲
            world = WorldData(WORLD_WIDTH, WORLD_HEIGHT);
            std::vector<double> layer_buf(static_cast<size_t>(gen_h) * static_cast<size_t>(gen_w));
            for (int l = 0; l < num_layers; ++l) {
                inbin.read(reinterpret_cast<char*>(layer_buf.data()),
                           static_cast<std::streamsize>(layer_buf.size() * sizeof(double)));
                if (!inbin) {
                    std::cerr << "读取地图数据失败或数据不完整" << std::endl;
                    return false;
                }
                if (l >= WORLD_LAYERS) continue;
                for (int y = 0; y < WORLD_HEIGHT; ++y) {
                    for (int x = 0; x < WORLD_WIDTH; ++x) {
                        world.set(l, x, y,
                                  layer_buf[static_cast<size_t>(y + BUFFER_SIZE) * static_cast<size_t>(gen_w)
                                            + static_cast<size_t>(x + BUFFER_SIZE)]);
                    }
                }
            }
            inbin.close();
            std::cout << "二进制地图加载成功: " << WORLD_WIDTH << "x" << WORLD_HEIGHT
                      << " 共 " << WORLD_LAYERS << std::endl;
            return true;
        }
    }
    inbin.close();

    // 回退到旧的文本格式
    std::ifstream in(filename);
    if (!in.is_open()) {
        std::cerr << "无法打开文件 " << filename << std::endl;
        return false;
    }

    std::string header;
    in >> header;
    if (header != "WORLDMAP") {
        std::cerr << "文件头既不是文本 WORLDMAP，也不是二进制 WORLDMAPBIN，无法解析: " << header << std::endl;
        in.close();
        return false;
    }

    int gen_w, gen_h, num_layers;
    in >> gen_w >> gen_h >> num_layers;
    if (num_layers != WORLD_LAYERS) {
        std::cerr << "地图文件层数应为 " << WORLD_LAYERS << "，但文件为 " << num_layers << std::endl;
        in.close();
        return false;
    }
    int buffer_calc = (gen_w - WORLD_WIDTH) / 2;
    if (buffer_calc != BUFFER_SIZE || (gen_w - WORLD_WIDTH) % 2 != 0 ||
        (gen_h - WORLD_HEIGHT) / 2 != BUFFER_SIZE || (gen_h - WORLD_HEIGHT) % 2 != 0) {
        std::cerr << "地图尺寸/边界检查不通过，请确认地图与本程序 WORLD_WIDTH/WORLD_HEIGHT/BUFFER_SIZE 匹配" << std::endl;
        in.close();
        return false;
    }

    world = WorldData(WORLD_WIDTH, WORLD_HEIGHT);
    for (int l = 0; l < WORLD_LAYERS; ++l) {
        std::string layer_name;
        in >> layer_name;
        if (layer_name != all_layer_names[l]) {
            std::cerr << "文件第 " << l << " 层名应为 " << all_layer_names[l]
                      << "，但读到 " << layer_name << "，尝试继续读取" << std::endl;
        }
        for (int y = 0; y < gen_h; ++y) {
            for (int x = 0; x < gen_w; ++x) {
                double val;
                in >> val;
                if (y >= BUFFER_SIZE && y < BUFFER_SIZE + WORLD_HEIGHT &&
                    x >= BUFFER_SIZE && x < BUFFER_SIZE + WORLD_WIDTH) {
                    world.set(l, x - BUFFER_SIZE, y - BUFFER_SIZE, val);
                }
            }
        }
    }
    in.close();

    std::cout << "文本地图加载成功: " << WORLD_WIDTH << "x" << WORLD_HEIGHT
              << " 共 " << WORLD_LAYERS << std::endl;
    return true;
}
bool is_land(const WorldData& world, int x, int y) {
    if (!world.inside(x, y)) return false;
    return world.get(LAYER_ELEVATION, x, y) > 0.0;
}
bool is_habitable(const WorldData& world, int x, int y) {
    if (!is_land(world, x, y)) return false;
    int biome = static_cast<int>(world.get(LAYER_BIOME, x, y));
    int terrain = static_cast<int>(world.get(LAYER_TERRAIN, x, y));
    if (biome == static_cast<int>(Biome::ICE_CAP) || biome == static_cast<int>(Biome::GLACIER)) return false;
    if (terrain == static_cast<int>(TerrainClass::HIGH_MOUNTAIN)) return false;
    return true;
}
