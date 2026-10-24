# Requirements Document

Feature: civilization-architecture-decoupling
Updated: 2026-09-21

## Introduction

本需求面向 `/workspace/Civilization` 文明模拟器 2.0.0 的内部架构统一。当前实现由一个 `GameContext` 聚合全局状态、一个 `Kingdom` 聚合全部领域字段，各 `*System.cpp` 以无状态自由函数形式直接读写这些内部数据，数值与公式散落在 `Constants.h` 与各系统实现中。本需求要求在不改变模拟行为的前提下，将架构收敛到状态解耦、依赖倒置、数据驱动、单一职责、契约设计五条原则上，使内核可独立测试、可调整平衡、可被稳定接入。

## Glossary

- **Simulator**：本仓库中的文明模拟程序（`Civilization` 下的 C++14 工程）。
- **Turn**：模拟的最小推进单位，每个 Turn 对应 3 个月，最多 `MAX_TURNS` 个。
- **Determinism**：在固定 `worldmap.bin`、固定随机种子、固定最大回合数下，Simulator 输出文件逐字节可复现。
- **Golden Baseline**：由重构前版本在固定输入下产生、用于回归比对的全部输出文件集合。
- **System**：承担单一领域职责的模块，例如 `WarSystem`、`EconomySystem`、`DiplomacySystem`。
- **System State**：某个 System 独占拥有的领域状态数据。
- **Kingdom**：游戏内的王国实体。
- **Query**：只读契约，外部或跨系统通过 Query 获取状态。
- **Command**：写契约，外部通过 Command 向内核下发指令。
- **DefinitionTable**：集中登记数值、条件与效果的数据注册表。
- **Registry**：`DataRegistry` 提供的注册与查表入口。
- **RNG Draw**：一次对 `global_rng` 的随机数抽取。

## Requirements

### Requirement 1

**User Story:** AS 维护者, I want 重构前后模拟输出可验证地等价, so that 结构改造不会引入隐性行为漂移。

#### Acceptance Criteria

1. WHEN Simulator 在同一构建下以固定 `worldmap.bin`、固定随机种子与固定最大回合数重复运行, THE Simulator SHALL 产生完全一致的输出文件。
2. WHEN 重构后以固定 `worldmap.bin`、固定随机种子与固定最大回合数运行, THE 回归工具 SHALL 生成重构输出与 Golden Baseline 的逐文件差异报告。
3. IF 差异报告非空, THE 设计文档 SHALL 记录每处差异的成因、涉及模块与对平衡的预期影响。
4. WHILE 执行任一子系统重构, THE 重构 SHALL 保持 RNG Draw 的次数与先后顺序，出现顺序变化时 SHALL 在差异报告中列为可解释偏差。
5. THE 工程 SHALL 提供一条命令即可运行 Golden Baseline 对比的工具。

### Requirement 2

**User Story:** AS System 开发者, I want 每个 System 拥有独立 System State, so that 修改一个领域时无需触碰 Kingdom 的全部字段。

#### Acceptance Criteria

1. THE Kingdom SHALL 以引用或句柄方式持有各 System State。
2. WHEN 某个 System 初始化, THE System SHALL 在自身 System State 内维护其领域字段。
3. IF 同一字段被两个及以上 System 读写, THE 设计 SHALL 将该字段提升为共享只读数据或显式 Query 接口。
4. THE System State 定义 SHALL 与对应 System 位于同一模块。
5. THE Kingdom 持有字段的数量 SHALL 随重构推进单调减少。

### Requirement 3

**User Story:** AS System 开发者, I want System 之间通过显式接口交互, so that 任一 System 可被独立替换与单独测试。

#### Acceptance Criteria

1. THE System SHALL 通过 `IWarQuery`、`IDiplomacyQuery` 等显式 Query 接口读取其他 System 的状态。
2. WHEN 一个 System 需要其他 System 的数据, THE System SHALL 调用对应 Query 接口。
3. THE 每个 Query 接口 SHALL 只暴露只读方法。
4. THE 构建校验 SHALL 报告绕过 Query 接口直接访问其他 System State 的引用。

### Requirement 4

**User Story:** AS 平衡调参者, I want 影响平衡的数值与条件集中在 DefinitionTable, so that 调整平衡时无需修改逻辑代码。

#### Acceptance Criteria

1. THE DefinitionTable SHALL 集中登记影响平衡的数值、条件与效果。
2. WHEN 逻辑层需要一个平衡数值, THE 逻辑层 SHALL 通过 Registry 查询该数值。
3. THE 逻辑层 SHALL 只保留结构性常量，例如地图尺寸与数组维度。
4. IF Registry 缺少逻辑层请求的条目, THE 加载过程 SHALL 以明确错误信息终止。
5. WHEN 新增或修改一条平衡数值, THE 变更 SHALL 只涉及 DefinitionTable。
6. THE DefinitionTable SHALL 以 C++ 编译期常量表实现，运行时不读取外部配置文件。

### Requirement 5

**User Story:** AS 维护者, I want 战斗结算拆分为独立计算单元, so that 每个环节可单独测试与单独调整。

#### Acceptance Criteria

1. THE 战斗结算 SHALL 拆分为 `AttackCalc`、`DefenseCalc`、`CombatResolver`、`CasualtyCalc`、`ExhaustionUpdater` 等独立单元。
2. WHEN 执行一次战斗结算, THE `CombatResolver` SHALL 依次调用各计算单元完成结算。
3. THE 每个计算单元 SHALL 为不依赖全局状态的可独立调用单元。
4. THE 每个计算单元 SHALL 拥有独立单元测试。
5. THE 单个函数体长度 SHALL 控制在 80 行以内。

### Requirement 6

**User Story:** AS 接入方, I want 通过稳定契约访问状态与下发指令, so that 内核演进不影响外部接入。

#### Acceptance Criteria

1. THE 内核 SHALL 对外暴露 Query 与 Command 两类契约。
2. THE Query 契约 SHALL 只执行只读访问。
3. WHEN 外部下发一条 Command, THE Command 处理器 SHALL 校验参数并返回明确的成功或失败结果。
4. THE 内核 SHALL 定义覆盖全部 System State 字段的序列化契约接口。
5. THE 序列化契约 SHALL 携带版本字段，并定义旧版本数据的兼容读取策略。
6. THE 本轮交付范围 SHALL 限于序列化契约接口与兼容策略设计。
7. THE 契约 SHALL 在新增能力时保持对既有调用方的兼容。
