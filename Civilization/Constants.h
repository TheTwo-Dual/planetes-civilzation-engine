// ============================================================
// Constants.h - ȫ�ֳ�����ƽ�����
// ���������ģ���� 2.0.0��C++14�������߼����
// ============================================================
#ifndef CIVILIZATION_CONSTANTS_H
#define CIVILIZATION_CONSTANTS_H

constexpr int WORLD_WIDTH          = 600;
constexpr int WORLD_HEIGHT         = 600;
constexpr int BUFFER_SIZE          = 0;
constexpr int GEN_WIDTH            = WORLD_WIDTH  + 2 * BUFFER_SIZE;
constexpr int GEN_HEIGHT           = WORLD_HEIGHT + 2 * BUFFER_SIZE;
constexpr int WORLD_LAYERS         = 24;
constexpr int CULTURE_DIM          = 4;
constexpr int MAX_TURNS            = 20000;
constexpr int MONTHS_PER_TURN      = 3;
constexpr int INITIAL_KINGDOMS     = 1;
constexpr int MAX_KINGDOM_COUNT    = 30;
constexpr int MAX_SETTLEMENTS_PER_KINGDOM = 200;
constexpr double ARMY_POP_RATIO_LIMIT   = 0.3;
constexpr double ARMY_BASE_LIMIT        = 50.0;
constexpr double MAX_GOLD               = 100000.0;
constexpr double MAX_FOOD               = 100000.0;
constexpr double MAX_ARMY               = 50000.0;
constexpr double MAX_POPULATION         = 1000000.0;
constexpr double MAX_STABILITY          = 100.0;
constexpr double MIN_STABILITY          = 0.0;
constexpr double MAX_TECH_LEVEL         = 10.0;
constexpr int    MAX_CIVILIZATION_LEVEL = 10;
constexpr double ROAD_MAINTENANCE_PER_TILE   = 0.5;
constexpr double ROAD_BUILD_COST_BASE        = 5.0;
constexpr double ROAD_BUILD_COST_SLOPE_FACTOR= 20.0;
constexpr double ROAD_ASTAR_SLOPE_FACTOR     = 10.0;
constexpr double EXPANSION_COST_GOLD         = 2.0;
constexpr double EXPANSION_COST_FOOD         = 1.0;
constexpr double ARMY_FOOD_CONSUMPTION       = 0.5;
constexpr double NEW_SETTLEMENT_COST         = 60.0;
constexpr int    NEW_SETTLEMENT_INITIAL_POP  = 80;
constexpr double RESEARCH_BASE               = 0.05;
constexpr double CIVILIZATION_TECH_BONUS_PER_LEVEL = 0.2;
constexpr double DYNAMIC_KINGDOM_BASE_PROB   = 0.03;
constexpr double CONTROL_RECOVERY_RATE       = 0.05;
constexpr int    CULTURE_SPREAD_INTERVAL     = 5;
constexpr int    CIVILIZATION_CHECK_INTERVAL = 200;
constexpr double AREA_PER_TILE_KM2           = 2500.0;
constexpr int    OUTPUT_CHECKPOINT_INTERVAL  = 20;
constexpr int    ASTAR_MAX_NODES             = 5000;
constexpr int    MAX_EXPANSION_PER_TURN      = 10;
constexpr int    MAX_NEW_SETTLEMENT_PER_TURN = 1;
constexpr int    MAX_BUILDINGS_PER_TURN      = 2;
constexpr int    MAX_RESEARCH_TRIGGER_PER_TURN = 3;
constexpr int    MAX_ROAD_BUILD_PER_TURN     = 1;
constexpr int    MAX_DOMESTIC_EVENTS_PER_TURN = 3;
constexpr int    MAX_HIDDEN_EVENTS_PER_TURN  = 1;
constexpr int    MAX_DISASTERS_PER_TURN      = 1;
constexpr unsigned int SIMULATION_RANDOM_SEED = 12345;
constexpr double ALLIANCE_BREAK_BASE_PROB    = 0.015;
constexpr double ALLIANCE_SCORE_THRESHOLD    = 0.75;
constexpr double ALLY_JOIN_WAR_PROB          = 0.8;
constexpr int    WORLD_WAR_MIN_PARTICIPANTS  = 4;

namespace Balance {
	constexpr double INITIAL_GOLD          = 1000.0;
	constexpr double INITIAL_FOOD          = 1000.0;
	constexpr double INITIAL_ARMY          = 120.0;
	constexpr double INITIAL_STABILITY     = 80.0;
	constexpr double INITIAL_TAX_RATE      = 0.2;
	constexpr double INITIAL_TECH_LEVEL    = 1.0;

	constexpr double NEW_KINGDOM_GOLD      = 200.0;
	constexpr double NEW_KINGDOM_FOOD      = 200.0;
	constexpr double NEW_KINGDOM_ARMY      = 30.0;
	constexpr double NEW_KINGDOM_STABILITY = 55.0;

	constexpr double BASE_POP_GROWTH_RATE  = 0.08;
	constexpr int    MIN_SETTLEMENT_POP    = 1;
	constexpr int    DESERTED_POP_THRESHOLD= 5;
	
	constexpr double CARRYING_CAPACITY_PER_TILE = 0.5;    // ÿ������֧���˿���
    constexpr double CARRYING_CAPACITY_PER_TECH = 100.0;  // ÿ���Ƽ����ӳ�����
    constexpr double CARRYING_FACTOR_SCALE       = 2.0;   // ������˥���ٶȣ�Խ��˥��Խ�죩
    constexpr double MIN_GROWTH_RATE             = 0.001; // ��������ʣ�0.1%��
    constexpr double MAX_FAMINE_RATIO            = 0.3;   // ��󼢻�������

	constexpr double NPP_TO_FOOD_FACTOR    = 0.005;
	constexpr double MINERAL_GOLD_BASE     = 5.0;
	constexpr double HUNTING_GOLD_FACTOR   = 2.0;
	constexpr double TAX_BASE_RATE         = 0.15;

	constexpr double BASE_BUILDING_COST    = 30.0;
	constexpr double DEFAULT_BUILDING_MAINT= 0.5;

	constexpr double WAR_DECLARATION_BASE  = 0.03;
	constexpr double PEACE_BASE_PROB       = 0.05;
	constexpr double WAR_EXHAUSTION_FACTOR = 0.05;
	constexpr double ARMY_LOSS_MIN_DEFENDER= 8.0;
	constexpr double ARMY_LOSS_MAX_DEFENDER= 20.0;
	constexpr double ARMY_LOSS_MIN_ATTACKER= 3.0;
	constexpr double ARMY_LOSS_MAX_ATTACKER= 10.0;
	
	constexpr bool   WAR_LOSS_PERCENTAGE_ENABLED = true;   // �Ƿ����ðٷֱ����
    constexpr double WAR_LOSS_PCT_MIN = 0.01;               // ��С��ʧ�ٷֱȣ�1%��
    constexpr double WAR_LOSS_PCT_MAX = 0.10;               // �����ʧ�ٷֱȣ�10%��
    constexpr double WAR_LOSS_PCT_BASE_ATK_ADVANTAGE = 0.04; // ������������
    constexpr double WAR_LOSS_PCT_BASE_DEF_ADVANTAGE = 0.07;
    constexpr double WAR_LOSS_ABSOLUTE_SCALE = 0.3;         // ����ֵ��ʧ�������ӣ����;���ֵ��ʧ��

	constexpr double STABILITY_BASE        = 70.0;
	constexpr double STABILITY_FOOD_GOOD   = 1.5;
	constexpr double STABILITY_FOOD_BAD    = 0.5;
	constexpr double STABILITY_WAR_PENALTY = 8.0;
	constexpr double STABILITY_TAX_THRESHOLD = 0.3;
	constexpr double STABILITY_TAX_PENALTY = 50.0;

	constexpr double RESEARCH_BASE_POINTS  = 0.012;
	constexpr double TECH_DISCOVERY_BASE   = 0.02;
	constexpr double TECH_SPREAD_PROB      = 0.02;

	constexpr double CIV_LEVEL_TECH_MOD    = 0.2;
	constexpr double CIV_LEVEL_REBELLION_RED = 0.1;
	constexpr double CIV_LEVEL_WAR_DEC_RED = 0.03;

	constexpr double SOIL_DEGRADE_PROB     = 0.02;
	constexpr double MINERAL_DEPLETE_PROB  = 0.005;
	constexpr double FOREST_DEGRADE_PROB   = 0.01;
	constexpr int    SOIL_RECOVER_INTERVAL = 50;
	
	constexpr double CIV_LEVEL_UPGRADE_THRESHOLD_OFFSET = 1.0;    // ����������ⳬ������ԭ0.5��
    constexpr double CIV_LEVEL_DOWNGRADE_THRESHOLD_OFFSET = 1.0;   // ���������������ԭ0.5��
    constexpr int    CIV_LEVEL_STABILIZE_TURNS = 10;               // �ȹ̻غ���
    constexpr double CIV_LEVEL_BASE_UPGRADE_COST = 3.0;            // ÿ����������ԭ3.0��
    constexpr double CIV_LEVEL_PER_LEVEL_INCREMENT = 1.5;          // ÿ��������ԭ1.5��

	constexpr double ALLIANCE_SCORE_THRESH = 0.75;
	constexpr double ALLIANCE_BREAK_PROB   = 0.015;
	constexpr double ALLY_JOIN_WAR_PROB    = 0.8;

	constexpr double DOMESTIC_EVENT_BASE   = 0.01;
	constexpr double HIDDEN_EVENT_BASE     = 0.05;
	constexpr double DISASTER_BASE         = 0.002;
	constexpr double INTERNATIONAL_EVENT_BASE = 0.005;

	constexpr double ROAD_MAINTENANCE      = 0.1;
	constexpr double ROAD_COST_BASE        = 3.0;
	constexpr double ROAD_COST_SLOPE       = 0.1;
	constexpr double ROAD_ASTAR_SLOPE      = 2.0;

	constexpr double EXPAND_COST_GOLD      = 0.5;
	constexpr double EXPAND_COST_FOOD      = 0.3;
	constexpr double EXPAND_CONTROL_INIT   = 0.5;
	
	constexpr double EXPANSION_EFFICIENCY_DECAY_RATE = 500.0;
	constexpr double EXPANSION_COST_EXPONENT_BASE = 100.0;    // ��׼������ģ����
    constexpr double EXPANSION_COST_EXPONENT      = 1.8;      // ָ���ݴΣ�1.8��ʾ��ƽ���Ի����������������죩
    constexpr double EXPANSION_COST_MIN_MULTIPLIER = 1.0;     // ��С���ʣ�������1��

	constexpr double NEW_SETTLEMENT_COST   = 60.0;
	constexpr int    NEW_SETTLEMENT_POP    = 50;
	constexpr double NEW_SETTLEMENT_SCORE_THRESH = 5.0;

	constexpr double AUTO_SETTLE_TERRITORY_PER_SETTLEMENT_THRESHOLD = 50.0;   // ԭ 30.0
    constexpr double AUTO_SETTLE_POP_PER_SETTLEMENT_THRESHOLD      = 250.0;   // ԭ 150.0
    constexpr int    AUTO_SETTLE_COOLDOWN_TURNS                    = 10;      // ��ȴ�غ���
    constexpr double AUTO_SETTLE_EXTRA_COST_GOLD                   = 30.0;    // �������Ľ��
    constexpr double AUTO_SETTLE_EXTRA_COST_FOOD                   = 20.0;    // ��������ʳ��

	constexpr double REBELLION_PROB        = 0.08;
	constexpr double REBELLION_STABILITY_THRESHOLD = 30.0;
	constexpr double REVOLUTION_PROB       = 0.1;
	constexpr double REVOLUTION_STABILITY_THRESHOLD = 10.0;

	constexpr double KING_DEATH_AGE_BASE   = 50.0;
	constexpr double KING_DEATH_AGE_PER_YEAR = 0.025;
	constexpr double KING_DEATH_WAR_BONUS  = 0.05;	
	constexpr int    KING_NAME_HISTORY_SIZE = 5;   // ��¼������ι�����������ȥ��
    constexpr double KING_NAME_USE_PROBABILITY = 0.3; // ʹ�óƺ�/���ϵĸ��ʣ�ʣ��Ϊ��ͨ����
    
    constexpr double GARRISON_DISTANCE_DECAY_RATE = 0.02;  // ÿ�����˥��ϵ��
    constexpr double GARRISON_MIN_RATIO = 0.1;             // ���פ��������������˿ڣ�
    constexpr double GARRISON_MAX_RATIO = 0.3;             // ���פ��������������˿ڣ�
    constexpr double GARRISON_CAPITAL_BONUS = 1.5;         // �׶�פ���ӳ�
    
    constexpr double DISTANCE_PENALTY_FACTOR       = 50.0;   // ����ÿ50�񣬹���������
    constexpr double NON_SETTLEMENT_DEFENSE_RATIO  = 0.1;    // �Ƕ��ӵ��������Ϊȫ�����ӵ�10%
    constexpr double ATTACK_DEPLOYMENT_RATIO       = 0.2;    // �������ɵ����ľ��ӱ���
    constexpr double GARRISON_DEFENSE_BONUS        = 0.5;    // ���ӵ�פ����������ӳɣ�ÿ��פ���ӳɣ�
    
    // ===== �ֺ��ָ����� =====
    constexpr int DISASTER_RECOVERY_TURNS = 20;      // �ֺ��󻷾��ָ�����غ���
    constexpr double NPP_DISASTER_REDUCTION = 0.3;    // �ֺ���NPP���ͱ��������30%��
    constexpr double SOIL_DISASTER_REDUCTION = 1.0;   // �ֺ���������������ֵ
    constexpr double DISASTER_RECOVERY_RATE = 0.02;   // ÿ�غϻָ��ٶȣ�2%��

    // ===== ����ά����Զ�����ĳ��� =====
    constexpr double ARMY_GOLD_MAINTENANCE = 0.2;     // ÿ��λ����ÿ�غϽ��ά����
    constexpr double ARMY_EXTRA_FOOD_COST_PER_DIST = 0.0005;  // Զ��ÿ���뵥λʳ���������
    constexpr double ARMY_EXTRA_GOLD_COST_PER_DIST = 0.0005;  // Զ��ÿ���뵥λ��Ҷ�������

    // ===== ����վ��س��� =====
    constexpr double SUPPLY_STATION_BUILD_COST = 300.0;      // ����һ������վ�Ľ�ҳɱ�
    constexpr double SUPPLY_STATION_MAINTENANCE = 2.0;       // ÿ������վÿ�غ�ά����
    constexpr double SUPPLY_STATION_BUILD_COST_INCREASE = 50.0; // ÿ�ཨһ������վ���ɱ�����
    constexpr int    SUPPLY_STATION_MAX_PER_KINGDOM = 20;    // ��󲹸�վ����
    constexpr double SUPPLY_STATION_AI_BUILD_THRESHOLD_GOLD = 1000.0;  // AI ������������ֵ
    constexpr double SUPPLY_STATION_AI_BUILD_THRESHOLD_ARMY = 200.0;   // AI �������������ֵ
    constexpr double SUPPLY_STATION_AI_BUILD_PROB = 0.02;    // ÿ�غϽ������
    
        // ===== פ��֧Ԯ��س��� =====
    constexpr double GARRISON_SUPPORT_THRESHOLD = 30.0;      // ���ڴ�פ��ֵ����֧Ԯ����
    constexpr double GARRISON_SOURCE_MIN = 20.0;             // Դ���ӵ����ٱ�����פ��
    constexpr double SUPPORT_TRAVEL_SPEED = 10.0;            // ÿ�غ��ƶ������������پ��룩
    constexpr double SUPPORT_TRANSFER_RATIO = 0.5;           // ת�Ʊ�����Դפ����50%��
    constexpr int    SUPPORT_MAX_SEARCH_RADIUS = 100;        // ����������루��

    // ===== �˿������������� =====
    constexpr int AGE_GROUP_COUNT = 9;
    constexpr int MAX_AGE = 80;
    constexpr double BASE_MORTALITY[AGE_GROUP_COUNT] = {0.002,0.001,0.001,0.002,0.003,0.005,0.01,0.02,0.05};
    constexpr double STABILITY_MORTALITY_THRESHOLD = 30.0;
    constexpr double STABILITY_MORTALITY_FACTOR = 0.5;
    constexpr double FOOD_MORTALITY_THRESHOLD = 0.5;
    constexpr double FOOD_MORTALITY_FACTOR = 0.8;
    constexpr double MEDICAL_MOD_FACTOR = 0.9;
    constexpr double WAR_MORTALITY_FACTOR = 1.5;
    constexpr double MAX_MORTALITY = 0.5;
    constexpr double ARMY_FOOD_PER_UNIT = 0.2;
    constexpr double ARMY_GOLD_PER_UNIT = 0.15;
    constexpr double COST_INFANTRY = 2.0;
    constexpr double COST_CAVALRY = 4.0;
    constexpr double COST_ARCHERS = 3.0;
    constexpr double TROOP_COUNTER_INF_VS_ARC = 0.5;
    constexpr double TROOP_COUNTER_CAV_VS_INF = 0.5;
    constexpr double TROOP_COUNTER_ARC_VS_CAV = 0.5;
    constexpr double WAR_ARMY_COST_MULTIPLIER = 2.0;
    constexpr double RECRUIT_STABILITY_PENALTY = 5.0;
    constexpr double WAR_STABILITY_DECAY = 0.5;
    constexpr double STABILITY_RECOVERY_HALF = 0.5;
    constexpr double TAX_LOW_GOLD_THRESHOLD = 200.0;
    constexpr double TAX_MAX_RATE = 0.5;
    constexpr double TAX_INCREASE_STEP = 0.02;
    constexpr double TAX_HIGH_GOLD_THRESHOLD = 1000.0;
    constexpr double TAX_MIN_RATE = 0.05;
    constexpr double TAX_DECREASE_STEP = 0.01;
    constexpr double ADMIN_COST_PER_TILE = 0.02;
    constexpr double DEFAULT_DIPLOMACY = 50.0;
    constexpr double DIPLOMACY_WAR_PENALTY = -2.0;
    constexpr double DIPLOMACY_ALLIANCE_BONUS = 1.0;
    constexpr double DIPLOMACY_NEUTRAL_CHANGE = 0.5;
    constexpr double DIPLOMACY_MIN = 0.0;
    constexpr double DIPLOMACY_MAX = 100.0;
    constexpr double WORKER_RATIO = 0.6;
    constexpr int WORKERS_PER_BUILDING = 1;
    // �����ʱ
    constexpr int BASE_BUILD_TURNS = 2;
    constexpr int BUILD_TURNS_PER_POP_FACTOR = 50;
    constexpr int MAX_BUILD_TURNS = 10;
    constexpr double BUILD_TIME_POP_WEIGHT = 0.02;
    constexpr int BASE_DEMOLISH_TURNS = 1;
    constexpr int DEMOLISH_TURNS_PER_BUILDING_LEVEL = 1;

    // �Ҹ���
    constexpr double INITIAL_HAPPINESS = 50.0;
    constexpr double HAPPINESS_MIN = 0.0;
    constexpr double HAPPINESS_MAX = 100.0;
    constexpr double HAPPINESS_FOOD_GOOD_THRESHOLD = 2.0;
    constexpr double HAPPINESS_FOOD_BAD_THRESHOLD = 0.5;
    constexpr double HAPPINESS_FOOD_GOOD_BONUS = 10.0;
    constexpr double HAPPINESS_FOOD_BAD_PENALTY = -15.0;
    constexpr double HAPPINESS_FOOD_MIDDLE_RANGE = 5.0; // δʹ�ã��ɺ���
    constexpr double HAPPINESS_GARRISON_OPTIMAL = 0.2;
    constexpr double HAPPINESS_GARRISON_PENALTY_RATE = 0.5;
    constexpr double HAPPINESS_GARRISON_EXCESS_BONUS = 5.0;
    constexpr double HAPPINESS_WAR_PENALTY = -15.0;
    constexpr double HAPPINESS_WAR_BORDER_MULTIPLIER = 1.5;
    constexpr double HAPPINESS_BUILDING_BONUS_PER = 2.0;
    constexpr double HAPPINESS_STABILITY_THRESHOLD = 30.0;
    constexpr double HAPPINESS_STABILITY_PENALTY_RATE = 0.5;
    constexpr int HAPPINESS_POP_DENSITY_THRESHOLD = 500;
    constexpr double HAPPINESS_POP_DENSITY_PENALTY_RATE = 0.02;
    constexpr double HAPPINESS_REBELLION_TRIGGER = 20.0;
    constexpr double HAPPINESS_REBELLION_PROB_MULTIPLIER = 2.0;
    // ���������
    constexpr double INITIAL_COHESION = 60.0;
    constexpr double COHESION_MIN = 0.0;
    constexpr double COHESION_MAX = 100.0;
    constexpr double COHESION_CHANGE_MAX_PER_TURN = 2.0;
    constexpr double COHESION_STABILITY_FACTOR = 0.3;
    constexpr double COHESION_HAPPINESS_FACTOR = 0.2;
    constexpr double COHESION_CULTURE_VARIANCE_PENALTY = 10.0;
    constexpr double COHESION_CIV_LEVEL_BONUS = 2.0;
    constexpr double COHESION_DIPLOMACY_BONUS = 10.0;
    constexpr double COHESION_WAR_PENALTY_PER_TURN = 1.0;
    constexpr double COHESION_REBELLION_PENALTY = 10.0;
    constexpr double COHESION_ARMY_MORALE_BONUS = 0.002;
    constexpr double COHESION_REBELLION_PROB_MOD = 0.002;
    constexpr double COHESION_STABILITY_RECOVERY_MOD = 0.005;

	// ===== �Ƽ�ϵͳƽ�ⳣ�� =====
	constexpr double TECH_WAR_RESEARCH_PENALTY   = 0.5;    // սʱ�о��ٶȳͷ�ϵ��
	constexpr double TECH_BOTTLENECK_START_LEVEL = 5.0;    // �Ƽ�ƿ����ʼ�ȼ�
	constexpr double TECH_BOTTLENECK_PER_LEVEL   = 0.15;   // ÿ���� 1 ���Ķ���ͷ�
	constexpr double TECH_BOTTLENECK_MIN_PENALTY = 0.2;    // ƿ���ͷ�����

	constexpr double DEFAULT_FOOD_PER_POP        = 1.5;    // ȱʡ�˾���ʳ(��������)
	constexpr double DEFAULT_GOLD_PER_POP        = 5.0;    // ȱʡ�˾����(��������)
	constexpr int    EXPANSION_URGENCY_WINDOW    = 15;     // ���ϴ����Ŷ��ٻغ�����Ϊ������

	constexpr double THREAT_PER_WAR              = 0.6;    // ÿ����ս�����׵���в
	constexpr double DIPLOMACY_NEUTRAL_BASE      = 50.0;   // �⽻������׼ֵ
	constexpr double HOSTILITY_MAX               = 0.8;    // ���⹱������
	constexpr double HOSTILITY_SCALE             = 0.3;    // ������в����ϵ��
	constexpr double THREAT_MAX                  = 1.5;    // �ۺ���в����

	constexpr double URGENCY_BASE                = 10.0;   // ������������ȶ�
	constexpr double URGENCY_MIN                 = 1.0;    // ���ȶ�����
	constexpr double URGENCY_WEIGHT              = 0.01;   // ���ȶȶ����ֵ�Ȩ��
	constexpr double URGENCY_LOW_TECH_LEVEL      = 3.0;    // ���ڿƼ�������ֵ
	constexpr double URGENCY_LOW_TECH_SCALE      = 15.0;
	constexpr double URGENCY_FOOD_TARGET         = 1.5;    // �˾���ʳĿ��
	constexpr double URGENCY_FOOD_SCALE          = 60.0;
	constexpr double URGENCY_INDUSTRY_BASE       = 12.0;   // ��ҵ�������ȶ��Ը�
	constexpr double URGENCY_GOLD_RICH_THRESHOLD = 300.0;  // ��Ϊ�ʽ��ԣ���ż�
	constexpr double URGENCY_GOLD_RICH_BONUS     = 18.0;
	constexpr double URGENCY_EXPANDING_BONUS     = 15.0;
	constexpr double URGENCY_THREAT_SCALE        = 45.0;
	constexpr double URGENCY_WAR_BONUS           = 20.0;
	constexpr double URGENCY_NAVAL_BASE          = 12.0;   // �غ����Һ����������ȶ�
	constexpr double URGENCY_NAVAL_GOLD_TARGET   = 5.0;
	constexpr double URGENCY_NAVAL_SCALE         = 4.0;
	constexpr double URGENCY_NAVAL_LAND          = 2.0;    // ��½���Һ������ȶ�
	constexpr double URGENCY_ECONOMY_GOLD_TARGET = 5.0;
	constexpr double URGENCY_ECONOMY_SCALE       = 15.0;
	constexpr double URGENCY_CULTURE_TARGET      = 50.0;   // ������Ŀ��
	constexpr double URGENCY_CULTURE_SCALE       = 1.2;
	constexpr double URGENCY_POLITICS_TARGET     = 50.0;   // �ȶ���Ŀ��
	constexpr double URGENCY_POLITICS_SCALE      = 1.5;
	constexpr double URGENCY_POLITICS_THREAT     = 10.0;
	constexpr double URGENCY_MEDICINE_TARGET     = 0.010;  // ������Ŀ��
	constexpr double URGENCY_MEDICINE_SCALE      = 2000.0;
	constexpr double URGENCY_WAR_AGRI_MULT       = 0.9;    // սʱũҵ���ȶȱ���
	constexpr double URGENCY_WAR_CULTURE_MULT    = 0.6;
	constexpr double URGENCY_WAR_NAVAL_MULT      = 0.8;

	constexpr double ERA_LEVEL_CLASSICAL         = 1.5;    // ����ŵ�ʱ���ĿƼ��ȼ�
	constexpr double ERA_LEVEL_MEDIEVAL          = 3.5;    // ���������͵ĿƼ��ȼ�
	constexpr double ERA_LEVEL_RENAISSANCE       = 6.0;    // �������ո��˵ĿƼ��ȼ�
	constexpr double ERA_TARGET_ANCIENT          = 0.0;    // ��ʱ��Ŀ��㼶
	constexpr double ERA_TARGET_CLASSICAL        = 1.0;
	constexpr double ERA_TARGET_MEDIEVAL         = 2.0;
	constexpr double ERA_TARGET_RENAISSANCE      = 3.0;
	constexpr double ERA_AHEAD_TOLERANCE         = 0.5;    // ��ǰ�ж��ݲ�
	constexpr double ERA_AHEAD_FACTOR            = 0.6;    // ��ǰʱ�����ֳͷ�
	constexpr double ERA_NORMAL_FACTOR           = 1.15;   // ����ʱ�����ּӳ�

	constexpr int    TECH_TOP_CANDIDATES         = 3;      // ÿ�����������ȡ�ĺ�ѡ��
	constexpr double TECH_GLOBAL_DISCOVERY_MULT  = 0.5;    // �ѱ�ȫ���ֺ�ĸ��ʱ���
	constexpr double TECH_DISCOVERY_MAX_PROB     = 0.8;    // ���η��ָ�������
	constexpr int    TECH_TRANSFER_MAX_PER_CALL  = 3;      // ���οƼ���������
	constexpr double TECH_SPREAD_DIPLO_BASE      = 0.5;    // ���������⽻��׼
	constexpr double TECH_SPREAD_DIPLO_SCALE     = 0.5;    // ���������⽻Ȩ��
	constexpr double TECH_SPREAD_CIV_LEVEL_SCALE = 0.1;    // �������������ȼ�Ȩ��
	constexpr double TECH_SPREAD_MAX_PROB        = 0.5;    // ������������

	// ---------- AI Ч�þ���ģ�� ----------
	constexpr double AI_WAR_THREAT              = 0.5;    // ÿ��ս���������в
	constexpr double AI_HOSTILITY_THREAT        = 0.5;    // �߾������������в
	constexpr double AI_HOSTILITY_NORMALIZER    = 1.0;    // �����һ����׼
	constexpr double AI_ARMY_PER_POP_TARGET     = 0.12;   // Ŀ�����/�˿ڱ�
	constexpr double AI_ARMY_GAP_WEIGHT         = 0.6;    // ����ȱ�ڶ԰�ȫ�����Ȩ��
	constexpr double AI_FOOD_TARGET             = 2.0;    // �˾���ʳĿ��
	constexpr double AI_GOLD_TARGET             = 5.0;    // �˾����Ŀ��
	constexpr double AI_EXPANSION_GOLD_TARGET   = 8.0;    // �������ŵ��˾����
	constexpr double AI_MOBILIZE_FLOOR          = 0.15;   // ��Ͷ�Ա��Ը
	constexpr double AI_WARTIME_MOBILIZE_FLOOR  = 0.60;   // սʱ��Ա��Ը����
	constexpr double AI_WILL_BASE               = 0.50;   // ��Ը=����+����Ȩ��*����
	constexpr double AI_WILL_INDUSTRY_W         = 0.50;
	constexpr double AI_SUPPLY_SECURITY_W       = 0.45;   // ����վ��ֵ����ȫȨ��
	constexpr double AI_SUPPLY_EXPANSION_W      = 0.25;   // ����վ��ֵ������Ȩ��
	constexpr double AI_SUPPLY_ARMY_W           = 0.30;   // ����վ��ֵ������Ȩ��
	constexpr double AI_SUPPLY_VALUE_THRESHOLD  = 0.35;   // ���ڸü�ֵ���޽�
	constexpr double AI_BUILD_DUPLICATE_PENALTY = 0.40;   // �ظ�ͬ�ཨ���ı߼ʳͷ�
	constexpr double AI_WAR_BASE                = 0.10;   // ��սЧ�û�׼
	constexpr double AI_WAR_AGGRESSION_W        = 0.30;   // ������Ȩ��
	constexpr double AI_WAR_CULTURE_W           = 0.20;   // �Ļ�����Ȩ��
	constexpr double AI_WAR_ADVANTAGE_W         = 0.30;   // ��������Ȩ��
	constexpr double AI_WAR_ADVANTAGE_SPAN      = 1.00;   // �����ȹ�һ�����
	constexpr double AI_WAR_CIV_W               = 0.03;   // �����ȼ��Ŀ���Ȩ��
	constexpr double AI_WAR_EXPOSURE_W          = 0.25;   // ��������в�Ŀ���Ȩ��
	constexpr double AI_WAR_HAZARD_SCALE        = 0.80;   // Ч��->ÿ�غ���ս����
	constexpr double AI_PEACE_ARMY_W            = 0.30;   // ��ƽ��Ը����������Ȩ��
	constexpr double AI_PEACE_STABILITY_W       = 0.25;   // ��ƽ��Ը���ȶ���Ȩ��
	constexpr double AI_PEACE_EXHAUSTION_W      = 0.35;   // ��ƽ��Ը����սȨ��
	constexpr double AI_PEACE_EXHAUSTION_NORM   = 100.0;  // ��ս��һ��
	constexpr double AI_PEACE_DIPLO_W           = 0.20;   // ��ƽ��Ը���⽻�Ը�Ȩ��
	constexpr double AI_PEACE_AGGRESSION_W      = 0.10;   // ��ƽ��Ը�������Ը�Ȩ��
	// ---------- O1: residual magic numbers migrated to Balance ----------
	constexpr double GOLD_DEBT_FLOOR                 = -5000.0;  // minimum treasury (debt floor)
	constexpr double DESERTION_RATE                  = 0.97;     // military desertion rate per turn in debt
	constexpr double FESTIVAL_GOLD_TRIGGER           = 5000.0;   // gold needed to trigger a festival
	constexpr double FESTIVAL_GOLD_COST              = 2000.0;   // gold consumed by a festival
	constexpr double WAR_AGGRESSION_MULTIPLIER       = 1.5;      // personality aggression weight in war utility
	constexpr double WAR_AGGRESSION_CAUTION_OFFSET   = 0.5;      // caution denominator offset in war utility
	constexpr double ICE_AGE_NPP_PENALTY             = 0.8;      // NPP multiplier during little ice age
	constexpr int    CLIMATE_EPOCH_TURNS             = 100;      // turns between climate epoch shifts
	constexpr int    CLIMATE_REFUGEE_COOLDOWN        = 10;       // min turns between refugee waves per kingdom
	constexpr int    CLIMATE_REFUGEE_MIN_CITY_POP    = 200;      // source city population threshold
	constexpr double CLIMATE_REFUGEE_RATIO           = 0.15;     // fraction of city moved as refugees
	constexpr double WONDER_PYRAMID_COST             = 12000.0;
	constexpr double WONDER_PYRAMID_STABILITY_BONUS  = 20.0;
	constexpr double WONDER_LIBRARY_COST             = 10000.0;
	constexpr double WONDER_LIBRARY_RESEARCH_MOD     = 0.5;
	constexpr double WONDER_COLOSSUS_COST            = 9000.0;
	constexpr double WONDER_COLOSSUS_GOLD            = 10.0;
	constexpr double WONDER_WALL_COST                = 11000.0;
	constexpr double WONDER_WALL_DEFENSE_BONUS       = 1.0;
	// Q1: Resource constraints and AI enhancements
    constexpr double AI_WONDER_TEMPTATION   = 0.3;
    constexpr double AI_WAR_OVERWHELM_BONUS = 0.2;
    constexpr double AI_WAR_OVERWHELM_RATIO = 1.5;
    constexpr double AI_WAR_UNDERDOG_PENALTY= 0.5;
    constexpr double AI_WAR_UNDERDOG_RATIO  = 0.5;
    constexpr double AI_WAR_PREY_BONUS      = 0.2;
    // U1: causal memory / revenge
    constexpr double MEMORY_REVENGE_HATRED_THRESHOLD = -30.0;
    constexpr double AI_WAR_REVENGE_BONUS            = 0.6;
    constexpr int    MEMORY_DECAY_INTERVAL           = 20;
    constexpr double MEMORY_DECAY_AMOUNT             = 5.0;
    constexpr int    COMMANDER_MEMORY_DECAY_INTERVAL  = 50;  // 将领记忆衰减更慢，50回合才衰减5点
    constexpr double FACTION_WARHAWK_COMMANDER_THRESHOLD = -20.0;  // 降为-20触发主战派
    // U2: hatred accumulation (blood feud)
    constexpr double MEMORY_HATRED_CONQUEST          = -20.0;
    constexpr double MEMORY_HATRED_CAPITAL           = -50.0;
    constexpr int    MEMORY_HATRED_LARGE_CITY_POP    = 200;
    constexpr double MEMORY_HATRED_DECLARED          = -10.0;  // 被宣战的无故侵犯
    constexpr double MEMORY_HATRED_BORDER_TILE       = -2.0;   // 边境地块被攻占的持续摩擦
    constexpr double EXILE_HATRED_TRANSFER           = -20.0;  // 流亡将领带来的仇恨
    // U2: faction politics
    constexpr double AI_WAR_WARHAWK_BONUS            = 0.4;
    constexpr double AI_WAR_DOVE_PENALTY             = 0.5;
    constexpr double FACTION_DOVE_STABILITY_PENALTY  = 10.0;
    constexpr double FACTION_DOVE_MERCHANT_POWER     = 50.0;
    constexpr double FACTION_DOVE_GOODWILL_THRESHOLD = 20.0;
    constexpr int    FACTION_CHECK_INTERVAL          = 10;
    constexpr double WOOD_BUILDING_COST     = 10.0;
    constexpr double METAL_BUILDING_COST    = 5.0;

    // Q2: Ideological alliances and geopolitical conflicts
    constexpr double IDEOLOGICAL_ALLIANCE_DIPLO_THRESHOLD   = 60.0;
    constexpr double IDEOLOGY_ALLY_WAR_BONUS_PROB           = 0.95;
    constexpr double IDEOLOGY_WAR_DECL_PROB                 = 0.9;
    constexpr int    IDEOLOGY_WAR_DECL_THRESHOLD            = 15;
    constexpr double IDEOLOGY_CONFLICT_DIPLO_PENALTY        = -1.0;
}




namespace FeatureToggle {
	constexpr bool RUINS                = true;
	constexpr bool ROADS                = true;
	constexpr bool ALLIANCES            = true;
	constexpr bool DYNAMIC_KINGDOMS     = true;
	constexpr bool RESOURCE_DEGRADATION = true;
	constexpr bool ENABLE_CONSOLE_LOG   = true;

	// ���Ա���������ģ������ļ��ĸ�ʽ
	//   0 = ����ģʽ������ļ��� .bin
	//   1 = ��������ģʽ����� .bin �� .txt ���ָ�ʽ
	//   2 = ����ģʽ������ļ��� .txt����������̨ stdout ��������Ϊ output/console.txt
	constexpr int  DEBUG_MODE           = 0;
}

#endif // CIVILIZATION_CONSTANTS_H
