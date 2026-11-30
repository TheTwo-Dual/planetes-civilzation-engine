// ============================================================
// GameContext.h - ȫ�ֵ����״̬װ״
// ԭ�鬻��ɢ���ڸ��ֳٲȫ��ֿɱ״̬װװΪ GameContext ����Ա
// ��������ģ���� 2.0.0��C++14�������߼����
// ============================================================
#ifndef CIVILIZATION_GAMECONTEXT_H
#define CIVILIZATION_GAMECONTEXT_H

#include <vector>
#include <array>
#include <random>
#include <queue>
#include <unordered_map>

#include "Constants.h"
#include "Enums.h"
#include "Types.h"
#include "TradeState.h"

enum class MarketCycle : int { BALANCED = 0, SELLERS = 1, BUYERS = 2 };
enum class Policy : int { MERCHANT = 0, WAR_LORD = 1, ENLIGHTENED = 2 };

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
    MarketCycle market_cycle = MarketCycle::BALANCED;
    int next_policy_turn = 20;
    int next_market_cycle_turn = 50;
    std::unordered_map<int, Policy> kingdom_policies;

    GameContext();

    void init_maps(int width, int height);
    void resize_matrices(size_t new_size);
};

#endif // CIVILIZATION_GAMECONTEXT_H

