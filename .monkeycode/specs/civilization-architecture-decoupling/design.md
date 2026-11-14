# Civilization Architecture Decoupling

Feature Name: civilization-architecture-decoupling
Updated: 2026-09-21

## Description

本文档描述文明模拟器 2.0.0 的架构统一设计，目标是把当前「一个 `GameContext` 聚合全局状态 + 一个 `Kingdom` 聚合全部领域字段 + 无状态自由函数直接互读内部数据」的结构，迁移为分层、契约化、数据驱动的结构。设计覆盖 6 条需求：行为基线与确定性保持、状态解耦、依赖倒置、数据驱动、单一职责、契约设计。

设计遵循三条已确认的范围约束：

- 等价标准为「允许可解释的平衡微调」：重构后输出与 Golden Baseline 的差异必须可归因、可记录，同一构建内仍保持确定性。
- `DefinitionTable` 以 C++ 编译期表承载，运行时不读取外部配置文件。
- 本轮交付序列化契约接口与兼容策略设计，具体存档读写留待后续。

## Architecture

目标架构分为五层。上层通过契约访问下层，下层不反向依赖上层，跨系统交互一律经过 Query 契约。

```mermaid
graph TD
    L1["接入层 游戏层与工具"] --> L2["契约层 Query 与 Command"]
    L2 --> L3["系统层 各领域 System"]
    L3 --> L4["状态层 各 System State"]
    L3 --> L5["数据层 DataRegistry 与 DefinitionTable"]
    L3 --> L0["核心服务 RandomService 与 EventQueue"]
    L2 --> L4
```

分层职责：

- **接入层**：`Simulation` 的回合编排与外部工具，只依赖契约层，不直接触碰 `Kingdom` 或系统内部结构。
- **契约层**：`Query` 只读接口与 `Command` 写接口，是跨系统与对外接入的唯一通道。
- **系统层**：`WarSystem`、`EconomySystem`、`DiplomacySystem` 等领域模块，承担领域逻辑。
- **状态层**：每个系统独占的 `System State`，由对应系统持有并写入。
- **数据层**：`DataRegistry` 与 `DefinitionTable`，集中登记建筑、科技、事件与平衡数值。
- **核心服务**：`RandomService` 统一随机抽取，`EventQueue` 统一延迟事件，二者作为共享基础设施注入各系统。

战斗结算是单一职责改造的重点，拆分为独立计算单元，由 `CombatResolver` 组合。

```mermaid
graph LR
    R["CombatResolver"] --> A["AttackCalc"]
    R --> D["DefenseCalc"]
    R --> C["CasualtyCalc"]
    R --> E["ExhaustionUpdater"]
    A --> X["CombatContext"]
    D --> X
    C --> X
    E --> X
    R --> X
```

`CombatContext` 是一次结算的纯数据输入输出载体，各计算单元读取它并写回结果，彼此之间不互相调用，从而可被单独测试。

## Components and Interfaces

### 契约层

新增目录 `contracts/`，每个接口一个头文件，均为纯虚抽象类。

| 接口 | 职责 | 主要方法 |
|------|------|----------|
| `IWorldQuery` | 只读访问世界地图与静态地理 | `width`、`height`、`layer`、`tile_at` |
| `IKingdomQuery` | 只读访问王国身份与基础属性 | `id`、`name`、`personality`、`ruler` |
| `IWarQuery` | 只读访问战争状态 | `is_at_war`、`war_state`、`war_exhaustion`、`military_strength` |
| `IDiplomacyQuery` | 只读访问外交关系 | `relation`、`is_allied`、`treaty_with` |
| `ITerritoryQuery` | 只读访问领土与控制 | `settlements`、`control_at`、`owner_at` |
| `IPopulationQuery` | 只读访问人口与粮食 | `population`、`cohorts`、`food` |
| `IEconomyQuery` | 只读访问经济与建筑 | `gold`、`tax_rate`、`buildings` |
| `ITechQuery` | 只读访问科技 | `researched`、`research_points` |
| `IPoliticsQuery` | 只读访问政治状态 | `stability`、`cohesion`、`civilization_level` |
| `IGameCommand` | 写入与指令下发 | `set_tax_rate`、`build`、`recruit`、`declare_war`、`make_peace`、`research` |
| `ISerializable` | 序列化契约 | `schema_version`、`serialize_into`、`deserialize_from` |

接口实现方式采用 Adapter：领域系统本身不继承 Query 接口，另设只读适配器持有对 `System State` 的常量引用并实现接口。这样系统实现与契约解耦，同时保证 Query 只能读。

`IWarQuery` 示例：

```cpp
class IWarQuery {
public:
    virtual ~IWarQuery() = default;
    virtual bool is_at_war(int attacker, int defender) const = 0;
    virtual const WarState& war_state(int attacker, int defender) const = 0;
    virtual double war_exhaustion(int kingdom_id) const = 0;
    virtual int military_strength(int kingdom_id) const = 0;
};
```

### 系统层

| 模块 | 变更 |
|------|------|
| `WarSystem` | 从 651 行单文件拆为 `war/AttackCalc`、`war/DefenseCalc`、`war/CombatResolver`、`war/CasualtyCalc`、`war/ExhaustionUpdater`、`war/WarDeclaration`、`war/SurrenderResolver` |
| `PoliticsSystem` | 拆出 `StabilityUpdater`、`RebellionResolver`、`RevolutionResolver`、`SuccessionResolver`、`CohesionUpdater` |
| `EconomySystem` | 拆出 `ResourceGatherCalc`、`BuildingManager`、`TaxCalc` |
| `DiplomacySystem` | 拆出 `RelationUpdater`、`AllianceResolver`、`PeaceNegotiator` |
| `AIDecision` | 改为消费 Query 接口的纯决策单元 |

### 核心服务

```cpp
class RandomService {
public:
    explicit RandomService(uint32_t seed);
    double uniform01();
    int uniform_int(int lo, int hi);
    int draw_count() const;
    void reset_draw_count();
};
```

`RandomService` 记录抽取次数，供确定性与基线审计使用。所有系统通过注入的 `RandomService` 引用抽取随机数，不再直接使用 `std::mt19937`。

`EventQueue` 封装当前 `GameContext::eventQueue` 与 `globalEventLog`，提供 `emit` 与 `drain_due` 两个方法。

### 数据层

```cpp
enum class BalanceKey {
    BASE_POP_GROWTH_RATE,
    REBELLION_PROB,
    REVOLUTION_PROB,
    SUPPLY_STATION_BUILD_COST,
    CONTROL_RECOVERY_RATE,
    // ...
};

template <typename Key, typename Value>
class DefinitionTable {
public:
    constexpr Value at(Key key) const;
    constexpr bool contains(Key key) const;
};
```

`DefinitionTable` 以 `constexpr` 数组登记条目，`at` 在编译期完成下标与键的映射；键缺失时通过断言的编译期失败暴露。`DataRegistry` 扩展为持有 `BuildingTable`、`TechTable`、`EventTable`、`GlobalEventTable`、`BalanceTable` 五张表，并向系统提供统一的只读查询入口。

## Data Models

### System State 划分

| State | 归属系统 | 主要字段 |
|-------|----------|----------|
| `PopulationState` | `PopulationSystem` | 年龄组人口、总人口、粮食、饥荒计时 |
| `EconomyState` | `EconomySystem` | 金币、税率、建筑集合、资源、维护费 |
| `MilitaryState` | `WarSystem` | 士兵、驻军、指挥官、动员状态 |
| `TerritoryState` | `TerritorySystem` | 定居点、扩张成本累积、控制度增量 |
| `TechState` | `TechSystem` | 已研究科技、当前研究、研究点 |
| `PoliticsState` | `PoliticsSystem` | 稳定度、凝聚力、叛乱与革命计时 |
| `CultureState` | `CultureSystem` | 四维文化值、传播计时 |
| `DiplomacyState` | `DiplomacySystem` | 对外关系、同盟、条约计时 |
| `WarDomainState` | `WarSystem` | 每王国的厌战度、交战方集合、战争计时 |
| `RulerState` | `PoliticsSystem` | 君主姓名、年龄、历史、候选名 |
| `CivilizationState` | `PoliticsSystem` | 文明等级、点数、健康度、升降级计时 |
| `DisasterState` | `EventSystem` | NPP 与土壤惩罚 |

`RulerState`、`CivilizationState`、`DisasterState`、`CachedModifiers` 已在当前 `Kingdom` 中成型，迁移时直接落地为对应 State。

### Kingdom 目标形态

```cpp
struct Kingdom {
    int id;
    std::string name;
    Personality personality;
    PopulationState population;
    EconomyState economy;
    MilitaryState military;
    TerritoryState territory;
    TechState tech;
    PoliticsState politics;
    CultureState culture;
    DiplomacyState diplomacy;
    WarDomainState war;
    RulerState ruler;
    CivilizationState civilization;
    DisasterState disaster;
};
```

`Kingdom` 退化为聚合根，只做成员装配与生命周期管理，不再承载计算公式。

### 共享状态

`GameContext` 保留为组合根，持有不可变 `WorldData`、全局地图 `GlobalMaps`、关系矩阵 `RelationMatrices`、`RandomService`、`EventQueue`。地图与矩阵字段由现有 `ownerMap`、`controlMap`、`cultureMap`、`roadMap`、`warMatrix`、`warStateMatrix`、`allianceMatrix`、`diplomacyMatrix` 平移而来，仅调整归属与访问路径。

### 序列化模型

每个 `System State` 实现 `ISerializable`：

```cpp
class ISerializable {
public:
    virtual ~ISerializable() = default;
    virtual uint32_t schema_version() const = 0;
    virtual void serialize_into(SnapshotWriter& out) const = 0;
    virtual void deserialize_from(SnapshotReader& in) = 0;
};
```

`SnapshotWriter` 与 `SnapshotReader` 本轮只给出接口与版本协商策略，不绑定具体字节格式。版本策略为：快照头部记录全局 `schema_version`，读取时按版本区间选择兼容解码路径，未知更高版本以明确错误拒绝。

## Correctness Properties

- **P1 确定性**：同一构建、同一输入与种子下，重复运行产生完全一致的输出。
- **P2 Query 纯净性**：任何 Query 调用不修改 `System State`。
- **P3 单写者**：每个 `System State` 只被其归属系统写入。
- **P4 随机单通道**：全部随机抽取经 `RandomService`，无旁路 `mt19937` 实例。
- **P5 随机可审计**：`draw_count` 可在任意阶段读取，用于与基线比对抽取次数。
- **P6 数值域约束**：人口与金币非负，控制度落在 `[0,1]`，稳定度落在合法区间。
- **P7 表完备性**：逻辑层请求的每个 `BalanceKey` 与数据条目标识都在表中存在。
- **P8 归属一致**：`ownerMap` 中标记的领地与该王国 `TerritoryState` 的定居点集合保持一致。

## Error Handling

| 场景 | 处理 |
|------|------|
| `DefinitionTable` 缺失键 | 编译期断言失败；运行期兜底查询返回明确错误并终止 |
| Command 参数非法 | 返回带错误码的结果，保持状态不变 |
| Command 前置条件不满足 | 返回 `Rejected` 结果并附带原因，保持状态不变 |
| 快照版本高于当前支持 | 以明确错误拒绝加载 |
| 快照版本低于当前支持 | 走对应旧版本兼容解码路径 |
| Query 收到未知王国标识 | 返回空结果或安全默认值，不抛异常穿透回合循环 |

## Test Strategy

| 层级 | 手段 | 覆盖 |
|------|------|------|
| 基线回归 | 固定 `worldmap.bin` 与种子运行，比对 Golden Baseline 并输出差异报告 | 需求 1 |
| 随机审计 | 在关键阶段读取 `draw_count` 并与基线对比 | 需求 1、P4、P5 |
| 单元测试 | 对 `AttackCalc`、`DefenseCalc`、`CasualtyCalc`、`ExhaustionUpdater` 等注入 `CombatContext` 断言输出 | 需求 5 |
| 契约测试 | 用内存中的 Fake State 实现各 Query，验证只读语义与返回值 | 需求 3、P2 |
| 性质测试 | 对 State 随机操作序列验证不变量 P6、P8 | 需求 2 |
| 表完备性测试 | 遍历全部 `BalanceKey` 与数据条目断言存在 | 需求 4、P7 |
| 序列化契约测试 | 对 State 做 `serialize` 与 `deserialize` 往返，断言语义等价 | 需求 6 |

现有 `tests/` 框架（`test_framework.h` 与 `test_main.cpp`）继续沿用，新增用例按上表分文件放置。基线对比工具作为 `Makefile` 新目标接入，并纳入回归命令。

## Migration Plan

迁移采用绞杀者模式，每个阶段结束后运行基线对比，差异记录进本目录的差异说明。

| 阶段 | 内容 | 退出条件 |
|------|------|----------|
| Phase 0 | 建立 Golden Baseline 与差异对比工具 | 一条命令产出可读差异报告 |
| Phase 1 | 引入 Query 契约与只读 Adapter，系统改经契约读取 | 跨系统直接字段访问清零，输出与基线一致 |
| Phase 2 | 拆分 `WarSystem` 战斗结算并接入 Query | `CombatResolver` 及其计算单元完成，单元测试通过 |
| Phase 3 | 抽取各 `System State`，`Kingdom` 退化为聚合根 | `Kingdom` 领域字段单调减少，不变量测试通过 |
| Phase 4 | 落地 `Command` 门面与序列化契约、版本策略 | 契约测试与序列化往返测试通过 |
| Phase 5 | 战斗、经济、政治、人口四条主线的平衡数值迁入编译期 `DefinitionTable` | 四条主线逻辑层不再硬编码平衡数值，表完备性测试通过 |

Phase 1 与 Phase 2 风险最低，优先落地以验证契约与拆分手法；Phase 3 涉及状态搬移与 RNG 顺序，需在每步后执行差异对比。

## References

- Civilization/Simulation.cpp:56 - 回合编排入口 run_simulation
- Civilization/Simulation.cpp:412 - main 入口
- Civilization/WarSystem.cpp:199 - process_wars，单一职责改造目标
- Civilization/WarSystem.cpp:74 - check_surrender
- Civilization/WarSystem.cpp:548 - ally_join_wars
- Civilization/WarSystem.cpp:609 - check_world_war
- Civilization/PoliticsSystem.cpp:38 - update_stability
- Civilization/Kingdom.h:78 - Kingdom 当前聚合结构
- Civilization/Kingdom.h:22 - CachedModifiers
- Civilization/GameContext.h:1 - 全局状态组合
- Civilization/GameContext.cpp:7 - global_rng 初始化
- Civilization/DataRegistry.cpp:20 - 建筑表
- Civilization/DataRegistry.cpp:177 - 科技池
- Civilization/DataRegistry.cpp:779 - 事件模板
- Civilization/Constants.h - 现行平衡常量位置
- Civilization/Makefile - 构建与测试目标
- .monkeycode/specs/civilization-architecture-decoupling/requirements.md - 本特性需求
