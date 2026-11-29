// ============================================================
// Constants.h - 全局常量与平衡参数
// 拆分自文明模拟器 2.0.0（C++14），零逻辑变更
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
	
	constexpr double CARRYING_CAPACITY_PER_TILE = 0.5;    // 每格领土支持人口数
    constexpr double CARRYING_CAPACITY_PER_TECH = 100.0;  // 每级科技增加承载力
    constexpr double CARRYING_FACTOR_SCALE       = 2.0;   // 承载力衰减速度（越大衰减越快）
    constexpr double MIN_GROWTH_RATE             = 0.001; // 最低增长率（0.1%）
    constexpr double MAX_FAMINE_RATIO            = 0.3;   // 最大饥荒死亡率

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
	
	constexpr bool   WAR_LOSS_PERCENTAGE_ENABLED = true;   // 是否启用百分比损耗
    constexpr double WAR_LOSS_PCT_MIN = 0.01;               // 最小损失百分比（1%）
    constexpr double WAR_LOSS_PCT_MAX = 0.10;               // 最大损失百分比（10%）
    constexpr double WAR_LOSS_PCT_BASE_ATK_ADVANTAGE = 0.04; // 基础调节因子
    constexpr double WAR_LOSS_PCT_BASE_DEF_ADVANTAGE = 0.07;
    constexpr double WAR_LOSS_ABSOLUTE_SCALE = 0.3;         // 绝对值损失缩放因子（降低绝对值损失）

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
	
	constexpr double CIV_LEVEL_UPGRADE_THRESHOLD_OFFSET = 1.0;    // 升级所需额外超出量（原0.5）
    constexpr double CIV_LEVEL_DOWNGRADE_THRESHOLD_OFFSET = 1.0;   // 降级所需低于量（原0.5）
    constexpr int    CIV_LEVEL_STABILIZE_TURNS = 10;               // 稳固回合数
    constexpr double CIV_LEVEL_BASE_UPGRADE_COST = 3.0;            // 每级基础需求（原3.0）
    constexpr double CIV_LEVEL_PER_LEVEL_INCREMENT = 1.5;          // 每级递增（原1.5）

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
	constexpr double EXPANSION_COST_EXPONENT_BASE = 100.0;    // 基准领土规模（格）
    constexpr double EXPANSION_COST_EXPONENT      = 1.8;      // 指数幂次（1.8表示比平方略缓，但比线性增长快）
    constexpr double EXPANSION_COST_MIN_MULTIPLIER = 1.0;     // 最小倍率（不低于1）

	constexpr double NEW_SETTLEMENT_COST   = 60.0;
	constexpr int    NEW_SETTLEMENT_POP    = 50;
	constexpr double NEW_SETTLEMENT_SCORE_THRESH = 5.0;

	constexpr double AUTO_SETTLE_TERRITORY_PER_SETTLEMENT_THRESHOLD = 50.0;   // 原 30.0
    constexpr double AUTO_SETTLE_POP_PER_SETTLEMENT_THRESHOLD      = 250.0;   // 原 150.0
    constexpr int    AUTO_SETTLE_COOLDOWN_TURNS                    = 10;      // 冷却回合数
    constexpr double AUTO_SETTLE_EXTRA_COST_GOLD                   = 30.0;    // 额外消耗金币
    constexpr double AUTO_SETTLE_EXTRA_COST_FOOD                   = 20.0;    // 额外消耗食物

	constexpr double REBELLION_PROB        = 0.08;
	constexpr double REBELLION_STABILITY_THRESHOLD = 30.0;
	constexpr double REVOLUTION_PROB       = 0.1;
	constexpr double REVOLUTION_STABILITY_THRESHOLD = 10.0;

	constexpr double KING_DEATH_AGE_BASE   = 50.0;
	constexpr double KING_DEATH_AGE_PER_YEAR = 0.025;
	constexpr double KING_DEATH_WAR_BONUS  = 0.05;	
	constexpr int    KING_NAME_HISTORY_SIZE = 5;   // 记录最近几任国王名字用于去重
    constexpr double KING_NAME_USE_PROBABILITY = 0.3; // 使用称号/姓氏的概率（剩余为普通名）
    
    constexpr double GARRISON_DISTANCE_DECAY_RATE = 0.02;  // 每格距离衰减系数
    constexpr double GARRISON_MIN_RATIO = 0.1;             // 最低驻军比例（相对于人口）
    constexpr double GARRISON_MAX_RATIO = 0.3;             // 最高驻军比例（相对于人口）
    constexpr double GARRISON_CAPITAL_BONUS = 1.5;         // 首都驻军加成
    
    constexpr double DISTANCE_PENALTY_FACTOR       = 50.0;   // 距离每50格，攻击力减半
    constexpr double NON_SETTLEMENT_DEFENSE_RATIO  = 0.1;    // 非定居点防守力量为全国军队的10%
    constexpr double ATTACK_DEPLOYMENT_RATIO       = 0.2;    // 攻击方可调动的军队比例
    constexpr double GARRISON_DEFENSE_BONUS        = 0.5;    // 定居点驻军额外防御加成（每格驻军加成）
    
    // ===== 灾害恢复常量 =====
    constexpr int DISASTER_RECOVERY_TURNS = 20;      // 灾害后环境恢复所需回合数
    constexpr double NPP_DISASTER_REDUCTION = 0.3;    // 灾害后NPP降低比例（最高30%）
    constexpr double SOIL_DISASTER_REDUCTION = 1.0;   // 灾害后土壤肥力降低值
    constexpr double DISASTER_RECOVERY_RATE = 0.02;   // 每回合恢复速度（2%）

    // ===== 军队维护与远征消耗常量 =====
    constexpr double ARMY_GOLD_MAINTENANCE = 0.2;     // 每单位军队每回合金币维护费
    constexpr double ARMY_EXTRA_FOOD_COST_PER_DIST = 0.0005;  // 远征每距离单位食物额外消耗
    constexpr double ARMY_EXTRA_GOLD_COST_PER_DIST = 0.0005;  // 远征每距离单位金币额外消耗

    // ===== 补给站相关常量 =====
    constexpr double SUPPLY_STATION_BUILD_COST = 300.0;      // 建造一个补给站的金币成本
    constexpr double SUPPLY_STATION_MAINTENANCE = 2.0;       // 每个补给站每回合维护费
    constexpr double SUPPLY_STATION_BUILD_COST_INCREASE = 50.0; // 每多建一个补给站，成本增加
    constexpr int    SUPPLY_STATION_MAX_PER_KINGDOM = 20;    // 最大补给站数量
    constexpr double SUPPLY_STATION_AI_BUILD_THRESHOLD_GOLD = 1000.0;  // AI 建造所需金币阈值
    constexpr double SUPPLY_STATION_AI_BUILD_THRESHOLD_ARMY = 200.0;   // AI 建造所需军队阈值
    constexpr double SUPPLY_STATION_AI_BUILD_PROB = 0.02;    // 每回合建造概率
    
        // ===== 驻军支援相关常量 =====
    constexpr double GARRISON_SUPPORT_THRESHOLD = 30.0;      // 低于此驻军值触发支援请求
    constexpr double GARRISON_SOURCE_MIN = 20.0;             // 源定居点至少保留的驻军
    constexpr double SUPPORT_TRAVEL_SPEED = 10.0;            // 每回合移动格数（曼哈顿距离）
    constexpr double SUPPORT_TRANSFER_RATIO = 0.5;           // 转移比例（源驻军的50%）
    constexpr int    SUPPORT_MAX_SEARCH_RADIUS = 100;        // 最大搜索距离（格）

    // ===== 人口增长与死亡率 =====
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
    // 建造耗时
    constexpr int BASE_BUILD_TURNS = 2;
    constexpr int BUILD_TURNS_PER_POP_FACTOR = 50;
    constexpr int MAX_BUILD_TURNS = 10;
    constexpr double BUILD_TIME_POP_WEIGHT = 0.02;
    constexpr int BASE_DEMOLISH_TURNS = 1;
    constexpr int DEMOLISH_TURNS_PER_BUILDING_LEVEL = 1;

    // 幸福度
    constexpr double INITIAL_HAPPINESS = 50.0;
    constexpr double HAPPINESS_MIN = 0.0;
    constexpr double HAPPINESS_MAX = 100.0;
    constexpr double HAPPINESS_FOOD_GOOD_THRESHOLD = 2.0;
    constexpr double HAPPINESS_FOOD_BAD_THRESHOLD = 0.5;
    constexpr double HAPPINESS_FOOD_GOOD_BONUS = 10.0;
    constexpr double HAPPINESS_FOOD_BAD_PENALTY = -15.0;
    constexpr double HAPPINESS_FOOD_MIDDLE_RANGE = 5.0; // 未使用，可忽略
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
    // 社会凝聚力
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

	// ===== 科技系统平衡常量 =====
	constexpr double TECH_WAR_RESEARCH_PENALTY   = 0.5;    // 战时研究速度惩罚系数
	constexpr double TECH_BOTTLENECK_START_LEVEL = 5.0;    // 科技瓶颈起始等级
	constexpr double TECH_BOTTLENECK_PER_LEVEL   = 0.15;   // 每超出 1 级的额外惩罚
	constexpr double TECH_BOTTLENECK_MIN_PENALTY = 0.2;    // 瓶颈惩罚下限

	constexpr double DEFAULT_FOOD_PER_POP        = 1.5;    // 缺省人均粮食(用于评估)
	constexpr double DEFAULT_GOLD_PER_POP        = 5.0;    // 缺省人均金币(用于评估)
	constexpr int    EXPANSION_URGENCY_WINDOW    = 15;     // 距上次扩张多少回合内视为扩张期

	constexpr double THREAT_PER_WAR              = 0.6;    // 每个交战国贡献的威胁
	constexpr double DIPLOMACY_NEUTRAL_BASE      = 50.0;   // 外交中立基准值
	constexpr double HOSTILITY_MAX               = 0.8;    // 敌意贡献上限
	constexpr double HOSTILITY_SCALE             = 0.3;    // 敌意威胁换算系数
	constexpr double THREAT_MAX                  = 1.5;    // 综合威胁上限

	constexpr double URGENCY_BASE                = 10.0;   // 各领域基础紧迫度
	constexpr double URGENCY_MIN                 = 1.0;    // 紧迫度下限
	constexpr double URGENCY_WEIGHT              = 0.01;   // 紧迫度对评分的权重
	constexpr double URGENCY_LOW_TECH_LEVEL      = 3.0;    // 早期科技补足阈值
	constexpr double URGENCY_LOW_TECH_SCALE      = 15.0;
	constexpr double URGENCY_FOOD_TARGET         = 1.5;    // 人均粮食目标
	constexpr double URGENCY_FOOD_SCALE          = 60.0;
	constexpr double URGENCY_INDUSTRY_BASE       = 12.0;   // 工业基础紧迫度略高
	constexpr double URGENCY_GOLD_RICH_THRESHOLD = 300.0;  // 视为资金充裕的门槛
	constexpr double URGENCY_GOLD_RICH_BONUS     = 18.0;
	constexpr double URGENCY_EXPANDING_BONUS     = 15.0;
	constexpr double URGENCY_THREAT_SCALE        = 45.0;
	constexpr double URGENCY_WAR_BONUS           = 20.0;
	constexpr double URGENCY_NAVAL_BASE          = 12.0;   // 沿海国家海军基础紧迫度
	constexpr double URGENCY_NAVAL_GOLD_TARGET   = 5.0;
	constexpr double URGENCY_NAVAL_SCALE         = 4.0;
	constexpr double URGENCY_NAVAL_LAND          = 2.0;    // 内陆国家海军紧迫度
	constexpr double URGENCY_ECONOMY_GOLD_TARGET = 5.0;
	constexpr double URGENCY_ECONOMY_SCALE       = 15.0;
	constexpr double URGENCY_CULTURE_TARGET      = 50.0;   // 凝聚力目标
	constexpr double URGENCY_CULTURE_SCALE       = 1.2;
	constexpr double URGENCY_POLITICS_TARGET     = 50.0;   // 稳定度目标
	constexpr double URGENCY_POLITICS_SCALE      = 1.5;
	constexpr double URGENCY_POLITICS_THREAT     = 10.0;
	constexpr double URGENCY_MEDICINE_TARGET     = 0.010;  // 死亡率目标
	constexpr double URGENCY_MEDICINE_SCALE      = 2000.0;
	constexpr double URGENCY_WAR_AGRI_MULT       = 0.9;    // 战时农业紧迫度倍率
	constexpr double URGENCY_WAR_CULTURE_MULT    = 0.6;
	constexpr double URGENCY_WAR_NAVAL_MULT      = 0.8;

	constexpr double ERA_LEVEL_CLASSICAL         = 1.5;    // 进入古典时代的科技等级
	constexpr double ERA_LEVEL_MEDIEVAL          = 3.5;    // 进入中世纪的科技等级
	constexpr double ERA_LEVEL_RENAISSANCE       = 6.0;    // 进入文艺复兴的科技等级
	constexpr double ERA_TARGET_ANCIENT          = 0.0;    // 各时代目标层级
	constexpr double ERA_TARGET_CLASSICAL        = 1.0;
	constexpr double ERA_TARGET_MEDIEVAL         = 2.0;
	constexpr double ERA_TARGET_RENAISSANCE      = 3.0;
	constexpr double ERA_AHEAD_TOLERANCE         = 0.5;    // 超前判定容差
	constexpr double ERA_AHEAD_FACTOR            = 0.6;    // 超前时代评分惩罚
	constexpr double ERA_NORMAL_FACTOR           = 1.15;   // 正常时代评分加成

	constexpr int    TECH_TOP_CANDIDATES         = 3;      // 每个领域随机抽取的候选数
	constexpr double TECH_GLOBAL_DISCOVERY_MULT  = 0.5;    // 已被全球发现后的概率倍率
	constexpr double TECH_DISCOVERY_MAX_PROB     = 0.8;    // 单次发现概率上限
	constexpr int    TECH_TRANSFER_MAX_PER_CALL  = 3;      // 单次科技传播上限
	constexpr double TECH_SPREAD_DIPLO_BASE      = 0.5;    // 传播概率外交基准
	constexpr double TECH_SPREAD_DIPLO_SCALE     = 0.5;    // 传播概率外交权重
	constexpr double TECH_SPREAD_CIV_LEVEL_SCALE = 0.1;    // 传播概率文明等级权重
	constexpr double TECH_SPREAD_MAX_PROB        = 0.5;    // 传播概率上限

	// ---------- AI 效用决策模型 ----------
	constexpr double AI_WAR_THREAT              = 0.5;    // 每场战争折算的威胁
	constexpr double AI_HOSTILITY_THREAT        = 0.5;    // 边境敌意折算的威胁
	constexpr double AI_HOSTILITY_NORMALIZER    = 1.0;    // 敌意归一化基准
	constexpr double AI_ARMY_PER_POP_TARGET     = 0.12;   // 目标兵力/人口比
	constexpr double AI_ARMY_GAP_WEIGHT         = 0.6;    // 兵力缺口对安全需求的权重
	constexpr double AI_FOOD_TARGET             = 2.0;    // 人均粮食目标
	constexpr double AI_GOLD_TARGET             = 5.0;    // 人均金币目标
	constexpr double AI_EXPANSION_GOLD_TARGET   = 8.0;    // 触发扩张的人均金币
	constexpr double AI_MOBILIZE_FLOOR          = 0.15;   // 最低动员意愿
	constexpr double AI_WARTIME_MOBILIZE_FLOOR  = 0.60;   // 战时动员意愿下限
	constexpr double AI_WILL_BASE               = 0.50;   // 意愿=基础+勤勉权重*勤勉
	constexpr double AI_WILL_INDUSTRY_W         = 0.50;
	constexpr double AI_SUPPLY_SECURITY_W       = 0.45;   // 补给站价值：安全权重
	constexpr double AI_SUPPLY_EXPANSION_W      = 0.25;   // 补给站价值：扩张权重
	constexpr double AI_SUPPLY_ARMY_W           = 0.30;   // 补给站价值：兵力权重
	constexpr double AI_SUPPLY_VALUE_THRESHOLD  = 0.35;   // 低于该价值不修建
	constexpr double AI_BUILD_DUPLICATE_PENALTY = 0.40;   // 重复同类建筑的边际惩罚
	constexpr double AI_WAR_BASE                = 0.10;   // 宣战效用基准
	constexpr double AI_WAR_AGGRESSION_W        = 0.30;   // 侵略性权重
	constexpr double AI_WAR_CULTURE_W           = 0.20;   // 文化差异权重
	constexpr double AI_WAR_ADVANTAGE_W         = 0.30;   // 军力优势权重
	constexpr double AI_WAR_ADVANTAGE_SPAN      = 1.00;   // 军力比归一化跨度
	constexpr double AI_WAR_CIV_W               = 0.03;   // 文明等级的克制权重
	constexpr double AI_WAR_EXPOSURE_W          = 0.25;   // 自身受威胁的克制权重
	constexpr double AI_WAR_HAZARD_SCALE        = 0.80;   // 效用->每回合宣战概率
	constexpr double AI_PEACE_ARMY_W            = 0.30;   // 和平意愿：军力劣势权重
	constexpr double AI_PEACE_STABILITY_W       = 0.25;   // 和平意愿：稳定度权重
	constexpr double AI_PEACE_EXHAUSTION_W      = 0.35;   // 和平意愿：厌战权重
	constexpr double AI_PEACE_EXHAUSTION_NORM   = 100.0;  // 厌战归一化
	constexpr double AI_PEACE_DIPLO_W           = 0.20;   // 和平意愿：外交性格权重
	constexpr double AI_PEACE_AGGRESSION_W      = 0.10;   // 和平意愿：侵略性格权重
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
}




namespace FeatureToggle {
	constexpr bool RUINS                = true;
	constexpr bool ROADS                = true;
	constexpr bool ALLIANCES            = true;
	constexpr bool DYNAMIC_KINGDOMS     = true;
	constexpr bool RESOURCE_DEGRADATION = true;
	constexpr bool ENABLE_CONSOLE_LOG   = true;

	// 调试变量：控制模拟输出文件的格式
	//   0 = 运行模式，输出文件仅 .bin
	//   1 = 调试运行模式，输出 .bin 与 .txt 两种格式
	//   2 = 调试模式，输出文件仅 .txt，并将控制台 stdout 内容另存为 output/console.txt
	constexpr int  DEBUG_MODE           = 0;
}

#endif // CIVILIZATION_CONSTANTS_H
