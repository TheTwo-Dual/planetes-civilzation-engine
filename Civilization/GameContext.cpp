// ============================================================
// GameContext.cpp - 全局运�?�时状�?�封装实�?
// 拆分�?文明模拟�? 2.0.0（C++14），零�?�辑变更
// ============================================================
#include "GameContext.h"

GameContext::GameContext() : global_rng(SIMULATION_RANDOM_SEED) {}

void GameContext::init_maps(int width, int height) {
    ownerMap.assign(height, std::vector<int>(width, -1));
    controlMap.assign(height, std::vector<double>(width, 0.0));
    std::array<double, CULTURE_DIM> zero_culture = {0.0, 0.0, 0.0, 0.0};
    cultureMap.assign(height, std::vector<std::array<double, CULTURE_DIM>>(width, zero_culture));
    roadMap.assign(height, std::vector<int>(width, 0));
    warMatrix.clear();
    allianceMatrix.clear();
}

void GameContext::resize_matrices(size_t new_size) {
    for (auto& row : warMatrix) row.resize(new_size, 0);
    warMatrix.resize(new_size, std::vector<int>(new_size, 0));
    for (auto& row : allianceMatrix) row.resize(new_size, false);
    allianceMatrix.resize(new_size, std::vector<bool>(new_size, false));
    for (auto& row : warStateMatrix) row.resize(new_size, WarState());
    warStateMatrix.resize(new_size, std::vector<WarState>(new_size, WarState()));
    for (auto& row : diplomacyMatrix) row.resize(new_size, Balance::DEFAULT_DIPLOMACY);
    diplomacyMatrix.resize(new_size, std::vector<double>(new_size, Balance::DEFAULT_DIPLOMACY));
}
