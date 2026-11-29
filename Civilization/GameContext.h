// ============================================================
// GameContext.h - 全局运行时状态封装
// 将原本散落在各处的全局可变状态封装为 GameContext 成员
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
// ============================================================
#ifndef CIVILIZATION_GAMECONTEXT_H
#define CIVILIZATION_GAMECONTEXT_H

#include <vector>
#include <array>
#include <random>
#include <queue>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "TradeState.h"

struct GameContext {
    std::vector<std::vector<int>> ownerMap;
    std::vector<std::vector<double>> controlMap;
    std::vector<std::vector<std::array<double, CULTURE_DIM>>> cultureMap;
    std::vector<std::vector<int>> roadMap;
    std::vector<std::vector<int>> warMatrix;
    std::vector<std::vector<WarState>> warStateMatrix;
    std::vector<std::vector<bool>> allianceMatrix;
    std::vector<std::vector<double>> diplomacyMatrix;
    std::vector<EventRecord> globalEventLog;
    struct InternalEvent {
        InternalEventType type;
        int kingdom_id;
        int target_id;
        double value;
        int turn;
        int sub_type;
        std::string extra_data;
    };
    std::queue<InternalEvent> eventQueue;
    std::mt19937 global_rng;
    ClimateEpoch climate_epoch = ClimateEpoch::NORMAL;
    TradeState trade;

    GameContext();

    void init_maps(int width, int height);
    void resize_matrices(size_t new_size);
};

#endif // CIVILIZATION_GAMECONTEXT_H
