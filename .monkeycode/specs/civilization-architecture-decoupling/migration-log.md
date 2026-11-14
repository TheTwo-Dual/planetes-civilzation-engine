# 架构解耦迁移差异说明

记录各阶段迁移后的基线比对结果与任何可解释的行为差异。

固定回归条件：`tools/baseline.sh check`，`turns=500`、`sim_seed=12345`、`map_seed=12345`，
比对 `tools/baseline/golden/` 下输出文件的字节一致性（当前 15 个，含 `trade.bin` 与 `kingdom_8.bin`）。

## Phase 0 基线工具

- 产物：`tools/gen_worldmap.sh`、`tools/baseline.sh`、`tools/baseline/golden/`。
- `make test`：`checks=549 failures=0`。
- 差异：无。连续两次运行输出字节一致（见 commit `6666452`）。

## Phase 1 Query 契约与只读 Adapter

按批次迁移，每批次后均执行 `make test` 与 `baseline.sh check`。

| 批次 | 提交 | 迁移内容 | 测试 | 基线差异 |
|------|------|----------|------|----------|
| 1 | `c835d22` | 新增 `contracts/`（4 个 Query 契约、4 个 Adapter）；`SystemCalc.cpp`、`AIDecision.cpp` 改经契约读取 | checks=617 failures=0 | 无 |
| 2 | `813cfce` | `WarSystem.cpp` 跨系统读全部改经 Adapter（战争/外交矩阵、地图），写入暂留 | checks=617 failures=0 | 无 |
| 3 | `195c31d` | `DiplomacySystem.cpp` 战争状态读改经 `IWarQuery`；新增 `kingdom_count()` | checks=618 failures=0 | 无 |
| 4 | `72e3d14` | Politics/Road/Output/KingdomFactory/Culture/Territory/Tech/Economy/DataRegistry/Types 跨系统读改经 Adapter | checks=618 failures=0 | 无 |

退出条件达成情况：

- 跨系统**只读**字段访问已清零。仍存在的直接字段访问全部是写入或读改写
  （`ownerMap/controlMap/cultureMap/roadMap` 的赋值、`warMatrix/warStateMatrix`
  的赋值、DiplomacySystem 对自有 `allianceMatrix/diplomacyMatrix` 的访问），
  按计划留待 Phase 4 的 Command 门面处理。
- 全阶段输出与基线字节一致，无可解释差异。

## Phase 2 战斗计算单元拆分

- 产物：`war/` 目录，新增 6 个纯计算单元与数据载体：
  - `war/CombatContext.h`：`CombatInputs`、`CombatResult`、`CasualtyInputs`、
    `CasualtyResult`、`ExhaustionInputs` 纯数据 in/out 结构。
  - `war/AttackCalc`：攻击力（部署比例、指挥官侵略性、军力修正、距离衰减、
    建筑加成、地形修正、下限 1.0）。
  - `war/DefenseCalc`：防御力（驻军/巡逻比例、定居点工事加成、指挥官谨慎、
    军力修正、距首都补给加成、地形与海岸修正、建筑加成、下限 1.0）。
  - `war/CombatResolver`：掷 2 次 `rand_factor`，判定胜负与控制度变化
    （含道路系数）。
  - `war/CasualtyCalc`：占领成功掷 `loss_def`/`loss_atk`；失败掷
    `loss_atk_fail`/`loss_def_fail`；输出兵力、百分比、人口与金币变动。
  - `war/ExhaustionUpdater`：厌战增量（时长、战损、稳定度、性格、±5% 噪声）。
- `WarSystem.cpp::process_wars` 改为构造 `CombatInputs` 后调用上述单元，
  所有格子易主、定居点移除、人口与金币结算仍在原位置就地执行。
- 为保持单一 `global_rng` 流一致，显式固定各单元的抽签次数：判定 2 次、
  占领损失 2 次、失败损失 2 次、厌战 1 次；未占领的成功回合不抽签。
- `tests/test_war_units.cpp` 新增 11 个用例（含每个单元的抽签次数校验）。
- `make test`：`checks=632 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。

退出条件达成情况：

- 战斗判定已拆分为独立、可单测的纯函数；`process_wars` 仅负责流程编排与
  状态写入。
- 未引入任何可解释的行为差异，RNG 抽签顺序与旧实现逐一对应。

## Phase 3 System State 抽取

按 State 逐个抽取，每个 State 一个可回滚批次，每批后执行 `make test` 与
`baseline.sh check`。

### 批次 1：TechState（试点）

- 新增 `TechState { double level; std::vector<TechID> owned; }`，`Kingdom`
  以 `TechState tech;` 持有，移除 `double tech_level;` 与
  `std::vector<TechID> owned_techs;` 两个领域字段。
- 全仓引用机械改名：`X.tech_level` → `X.tech.level`、`X.owned_techs` →
  `X.tech.owned`；`Kingdom` 方法内的非限定 `owned_techs` → `tech.owned`。
- 保留对外契约名与函数参数名：`IKingdomQuery::tech_level()`、
  `ContractAdapters` 方法、`SystemCalc::tech_era_factor(double tech_level, ...)`
  参数均不改，避免污染契约与纯函数签名。
- 新增 `tests/test_system_states.cpp`：校验 `TechState` 默认值、
  `owned` 初始为空、以及 `effective_tech()` 由 `tech.level` 驱动。
- 改名采用「整文件按原编码解码 → 正则替换 ASCII 标识符 → 原编码写回」，
  不改动行尾与中文字节，保证基线。
- `make test`：`checks=636 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- `Kingdom` 领域字段计数：-2（单调减少）。

### 批次 2：CultureState

- 新增 `CultureState { std::array<double, CULTURE_DIM> values; }`（保持原字段
  的默认初始化语义，不加 `{}`，避免改变未赋值时的行为），`Kingdom` 以
  `CultureState culture;` 持有，移除裸 `std::array<double, CULTURE_DIM> culture;`。
- 全仓 `X.culture` → `X.culture.values`（含 `Simulation.cpp`、`CultureSystem.cpp`、
  `DiplomacySystem.cpp`、`WarSystem.cpp` 等）；`ctx.cultureMap`、`culture_at`、
  `culture_change_mod` 等同类名不匹配、不受影响。
- `tests/test_system_states.cpp` 增补 `CultureState` 维数不变量。
- `make test`：`checks=637 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- `Kingdom` 领域字段计数：-1（累计 -3，单调减少）。

### 批次 3：PopulationState

- 新增 `PopulationState { double food = 0.0; int max_population = 0; }`，`Kingdom`
  以 `PopulationState population;` 持有，移除 `double food;` 与
  `int max_population;` 两个领域字段。
- 全仓 `X.food` → `X.population.food`、`X.max_population` →
  `X.population.max_population`（用负向先行断言排除方法调用形式，如
  `self.tech_level()`），涉及 `EconomySystem.cpp`、`DiplomacySystem.cpp`、
  `PopulationSystem.cpp`、`Simulation.cpp`、`TerritorySystem.cpp`、`Common.cpp` 等。
- `tests/test_system_states.cpp` 增补 `PopulationState` 默认值不变量。
- `make test`：`checks=639 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- `Kingdom` 领域字段计数：-2（累计 -5，单调减少）。

### 构建健壮性修复：头文件依赖跟踪

- 批次 3 执行中 `make test` 出现段错误：`Kingdom.h` 的布局变更（字段在结构体
  内的先后顺序改变）后，旧 Makefile 只以 `.cpp` 时间戳判定是否重编译，未跟踪头
  文件依赖，导致部分目标文件仍按旧 `Kingdom` 布局编译，链接后出现对象布局不一致
  （读写错位、崩溃）。
- 修复：`CXXFLAGS` 增加 `-MMD -MP` 生成 `.d` 依赖文件，并通过 `-include $(DEPS)`
  纳入头文件依赖；补充 `clean` 目标。
- 修复后执行一次全量重编译，`check = 639 failures = 0`，基线 14/14 字节一致。

### 批次 4：TerritoryState

- 新增 `TerritoryState { std::vector<Settlement> settlements;
  std::unordered_set<int> tiles; int max_territory_size; }`，`Kingdom` 以
  `TerritoryState territory;` 持有，移除裸 `settlements`、`territory` 与
  `max_territory_size` 三个领域字段。
- 原集合字段 `territory` 在 State 内更名为 `tiles`，避免与持有者同名。
- 全仓机械改名（负向先行断言排除方法调用 `X.settlements()`、`X.territory()` 与
  已改名结果）：`X.settlements` → `X.territory.settlements`、
  `X.territory` → `X.territory.tiles`、`X.max_territory_size` →
  `X.territory.max_territory_size`；`Kingdom` 方法内的非限定 `settlements`
  同步指向 `territory.settlements`。契约名 `IKingdomQuery::settlements()` /
  `territory()` 保持不变。
- 迁移脚本改为按「解码后重新编码字节完全一致」判定编码（UTF-8 优先、回退 GBK），
  避免误判 UTF-8 源文件，并保留各文件原生行尾（`Kingdom.h` 为混合 CRLF/LF）。
- `tests/test_system_states.cpp` 增补 `territory_state_defaults` 不变量。
- `make test`：`checks=645 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- `Kingdom` 领域字段计数：-3（累计 -8，单调减少）。

### 批次 5：MilitaryState

- 新增 `MilitaryState { double army = 0.0; }`，`Kingdom` 以 `MilitaryState
  military;` 持有，移除裸 `double army;`。
- 全仓机械改名 `X.army` → `X.military.army`（负向先行断言排除方法调用
  `self.army()`）；`AIDecision` 评估字段 `army_per_pop`、契约名
  `IKingdomQuery::army()` 不受影响。
- `tests/test_system_states.cpp` 增补 `military_state_defaults` 不变量。
- `make test`：`checks=647 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- `Kingdom` 领域字段计数：-1（累计 -9，单调减少）。

### 批次 6：EconomyState

- 新增 `EconomyState { double gold = 0.0; }`，`Kingdom` 以 `EconomyState
  economy;` 持有，移除裸 `double gold;`。
- 全仓机械改名 `X.gold` → `X.economy.gold`（负向先行断言排除方法调用
  `self.gold()`）；`AIDecision` 评估字段 `gold_per_pop`、契约名
  `IKingdomQuery::gold()` 不受影响。
- `tests/test_system_states.cpp` 增补 `economy_state_defaults` 不变量。
- `make test`：`checks=649 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- `Kingdom` 领域字段计数：-1（累计 -10，单调减少）。

### 批次 7：PoliticsState

- 新增 `PoliticsState { double stability; double tax_rate; double cohesion; }`
  （默认值分别取 `Balance::INITIAL_STABILITY / INITIAL_TAX_RATE /
  INITIAL_COHESION`），`Kingdom` 以 `PoliticsState politics;` 持有，一次性移除
  裸 `stability`、`tax_rate`、`cohesion` 三个领域字段。
- 全仓机械改名 `X.stability` → `X.politics.stability`、`X.tax_rate` →
  `X.politics.tax_rate`、`X.cohesion` → `X.politics.cohesion`（负向先行断言排除
  方法调用 `self.stability()`）；契约名 `IKingdomQuery::stability()`、评估字段
  `stability_norm` 不受影响。
- 顺带清理 `TerritoryState` 迁移遗留的悬空注释（原 `max_territory_size` 上方）。
- `tests/test_system_states.cpp` 增补 `politics_state_defaults` 不变量。
- `make test`：`checks=652 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- `Kingdom` 领域字段计数：-3（累计 -13，单调减少）。

### 批次 8：DiplomacyState

- 新增 `DiplomacyState { std::vector<int> allies; }`，`Kingdom` 以
  `DiplomacyState diplomacy;` 持有，移除裸 `std::vector<int> allies;`。
- 全仓机械改名 `X.allies` → `X.diplomacy.allies`；`Personality traits` 不在本批
  范围（设计目标将其提升为顶层 `personality`，另行处理）。
- `tests/test_system_states.cpp` 增补 `diplomacy_state_defaults` 不变量。
- `make test`：`checks=654 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- `Kingdom` 领域字段计数：-1（累计 -14，单调减少）。

### 批次 9：WarDomainState

- 新增 `WarDomainState { int timer; int peace_timer; int total_wars;
  bool in_world_war; }`，`Kingdom` 以 `WarDomainState war;` 持有，移除裸
  `war_timer`、`peace_timer`、`total_wars`、`in_world_war` 四个领域字段。
- 全仓机械改名 `X.war_timer` → `X.war.timer`、`X.peace_timer` →
  `X.war.peace_timer`、`X.total_wars` → `X.war.total_wars`、
  `X.in_world_war` → `X.war.in_world_war`。
- 注：`in_world_war` 迁移前即为死字段（全仓仅声明、无读写），本次仍按设计归入
  `WarDomainState`，保持状态归属完整。
- `tests/test_system_states.cpp` 增补 `war_domain_state_defaults` 不变量。
- `make test`：`checks=658 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- `Kingdom` 领域字段计数：-4（累计 -18，单调减少）。

### 批次 10：聚合根对齐（Phase 3 收尾）

- `Personality traits` → `Personality personality`，全仓 `.traits` 与 `Kingdom.h`
  方法内非限定 `traits` 一并改名。
- `CivilizationState civ` → `CivilizationState civilization`，全仓 `.civ` 与非限定
  `civ`（`Kingdom.cpp::update_cached_effects`、`Kingdom.h::effective_tech`）改名；
  `Balance::CIV_LEVEL_*`、`MAX_CIVILIZATION_LEVEL`、`update_civilization_level`
  等含 `CIV`/`civilization` 的标识不受影响。
- `std::vector<Commander> commanders` 归入 `MilitaryState`，全仓 `.commanders` →
  `.military.commanders`；`active_cmd_index` 暂留顶层。
- 修正 `PoliticsSystem.cpp` 中引用旧字段名的注释。
- `tests/test_system_states.cpp` 增补 `military_state_defaults` 的 commanders 断言
  与 `personality_state_defaults`。
- `make test`：`checks=662 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- `Kingdom` 领域字段计数：-1（累计 -19，单调减少）。

Phase 3 退出条件达成：

- `Kingdom` 领域字段自 Phase 3 起单调减少（`tech`、`culture`、`food`、
  `max_population`、`settlements`、`territory`、`max_territory_size`、`army`、
  `gold`、`stability`、`tax_rate`、`cohesion`、`allies`、`war_timer`、
  `peace_timer`、`total_wars`、`in_world_war`、`commanders` 等均迁入对应 State）。
- 已落地的 System State：`PopulationState`、`EconomyState`、`MilitaryState`、
  `TerritoryState`、`TechState`、`PoliticsState`、`CultureState`、
  `DiplomacyState`、`WarDomainState`，以及既有的 `RulerState`、
  `CivilizationState`、`DisasterState`、`CachedModifiers`。
- `Kingdom` 现为值成员聚合，仅保留装配与生命周期相关字段（身份、`mods` 缓存、
  `unlocked_flags`、`domain_urgency/progress`、`road_tiles`、`supply_stations`、
  `active_cmd_index` 等）。
- 全部批次基线 14/14 字节一致，不变量测试通过。

退出条件达成情况：

- 本批验证了「State 结构落地 + 机械改名 + 基线不变」的抽取手法，
  后续 `Population/Economy/Military/Territory/Politics/Diplomacy/
  WarDomain` 各 State 按同一流程推进。

## Phase 4 Command 门面与序列化契约

- 新增 `contracts/ISerializable.h`：`SnapshotWriter` / `SnapshotReader` 原语接口、
  `ISerializable`（`schema_version` / `serialize_into` / `deserialize_from`）、
  全局 `kSnapshotSchemaVersion = 1`，以及 `write_snapshot_header` /
  `read_snapshot_header` 版本协商（头部版本高于当前版本时明确拒绝、不消费负载）。
- 新增 `contracts/MemorySnapshot.h`（header-only）：内存版 Writer/Reader，供契约与
  往返测试使用；本阶段按设计不落地磁盘字节格式。
- 新增 `contracts/StateSerializers.h`（header-only）：为 9 个 System State
  （`Population` / `Economy` / `Politics` / `WarDomain` / `Diplomacy` / `Culture` /
  `Tech` / `Military` / `Territory`）提供 `ISerializable` 适配器，沿用 Query 侧
  Adapter 模式，State 自身不继承接口。
- 新增 `contracts/IGameCommand.h`：`CommandStatus { Ok, Rejected, InvalidArgument,
  UnknownKingdom }`、`CommandResult` 与 `IGameCommand`（`set_tax_rate` / `recruit` /
  `research` / `declare_war` / `make_peace`）。
- 新增 `contracts/GameCommandAdapter.h/.cpp`：在 `GameContext&` + `std::vector<Kingdom>&`
  之上实现命令，先校验 id 与前置条件，被拒绝的命令不改变任何状态。
- 测试：`tests/test_serialization.cpp` 8 个用例（头部版本协商、各 State 往返、
  共享快照顺序读回）；`tests/test_commands.cpp` 5 个用例（未知王国、税率范围、
  招募金币约束、研究去重与未知科技、宣战/议和状态迁移）。
- `make test`：`checks=763 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- 注：`declare_war` / `make_peace` 只操作关系矩阵、`WarState` 与战争计时/计数，
  不含 `DiplomacySystem` 内联的宣战金币损耗（属平衡数值；Phase 5 按「聚焦四条主线
  高频项」范围未纳入，列为后续独立清理项）。

Phase 4 退出条件达成：

- 契约测试通过：`IGameCommand` 的合法/非法/被拒语义均有断言覆盖。
- 序列化往返测试通过：各 State 经内存快照往返后语义等价，版本高于当前时被拒绝。

## Phase 5 编译期 DefinitionTable

- 新增 `contracts/DefinitionTable.h`（header-only）：`template <typename Key,
  typename Value, std::size_t N> class DefinitionTable`，内部持有 `constexpr`
  条目数组，`at` / `contains` / `size` 均为 `constexpr`；`make_definition_table`
  从数组引用推导条目数。缺失键由表完备性测试兜底，运行时不读取外部配置。
- 新增 `contracts/BalanceTable.h`（header-only）：按设计登记四条主线的高频平衡项。
  - `enum class BalanceKey` + `DefinitionTable<BalanceKey, double> kBalanceDefinitions`
    （74 个双精度项）。
  - `enum class BalanceCountKey` + `DefinitionTable<BalanceCountKey, int>
    kBalanceCounts`（7 个整数项：年龄组数、文明稳固回合、荒废人口阈值、最小人口、
    土壤恢复间隔、支援搜索半径、单建筑工人数），保持整数语义，避免取模/循环边界强转。
  - `DefinitionTable<int, double> kAgeMortality`：年龄组死亡率曲线，替代数组直取。
  - 所有条目值均引用既有 `Balance::` 常量，数值不变，仅将访问方式改为按键查表。
- 迁移四条主线逻辑层（`WarSystem` / `EconomySystem` / `PoliticsSystem` /
  `PopulationSystem` 及 `war/AttackCalc`、`war/DefenseCalc`）：
  `Balance::X` → `kBalanceDefinitions.at(BalanceKey::X)`（或计数表 / 死亡率表）。
- 新增 `tests/test_definition_table.cpp` 5 个用例：双精度表与计数表逐枚举项完备、
  越界键返回 `false`、抽样项与 `Balance::` 常量等值、死亡率表覆盖全部年龄组、
  条目迭代顺序与登记一致。
- `make test`：`checks=876 failures=0`。
- 基线差异：无，14 个输出文件与 golden 字节一致。
- 注：本阶段按既定范围「聚焦四条主线高频项」，迁移对象为逻辑层引用的既有高频
  具名平衡常量；三条遗留系统（经济/政治/人口）内部的局部字面量、以及
  `DiplomacySystem` 内联宣战金币损耗，属后续独立清理项，本阶段不扩大改动面。

Phase 5 退出条件达成：

- 四条主线逻辑层不再直接引用 `Balance::` 常量，改为查询编译期表。
- 表完备性测试通过：全部 `BalanceKey` / `BalanceCountKey` / 年龄组均有条目。

## 编码约定（迁移期）

- 被修改的 GBK 源文件经 `iconv` 转 UTF-8 编辑后再转回 GBK，保证含中文的字符串
  字面量字节不变（否则 GBK 输出会变成 UTF-8，破坏基线）。
- `Types.cpp` 原文件本身即 UTF-8，直接编辑。

## Bug 修复

针对已知 7 个缺陷做定点修复，每个缺陷一个独立提交。全部完成后统一验证。另追加
修复 Bug 8（战争计时器惩罚重复计算，见下）。

| # | 缺陷 | 文件 | 提交 | make test | golden |
|---|------|------|------|-----------|--------|
| 4 | `DefinitionTable::at` 越界读 | `contracts/DefinitionTable.h` | `d49d6c1` | 876/0 | 不变 |
| 7 | `CommandResult` 默认 Ok | `contracts/IGameCommand.h` | `0a9572d` | 876/0 | 不变 |
| 5 | `research` 绕过科技门槛 | `contracts/GameCommandAdapter.cpp` | `2e05eff` | 876/0 | 不变 |
| 6 | `recruit` 未扣人口/未查上限 | `contracts/GameCommandAdapter.cpp` | `293257c` | 876/0 | 不变 |
| 1 | 人口食物分母用单城人口 | `PopulationSystem.cpp` | `a37247f` | 876/0 | 改变 |
| 2 | `total_pop` 死亡结算前取值 | `PopulationSystem.cpp` | `ac68ea5` | 876/0 | 改变 |
| 3 | 性格继承权重和 0.8 致衰减 | `KingdomFactory.cpp` | `d4d43a0` | 876/0 | 改变 |

### Bug 8（追加）：战争计时器稳定度惩罚重复计算

- 缺陷：`PoliticsSystem::update_stability` 对 `k.war.timer` 施加了两次同源惩罚——第 2 节
  「战争持续时的战争疲劳」的 `min(20, timer*0.5)`，以及后文
  `min(10, timer*WAR_STABILITY_DECAY)`（`WAR_STABILITY_DECAY=0.5`）。二者自初始提交
  `849a95f` 起就同时存在。
- 修复：保留带明确小节注释的主惩罚，将其中的字面量 `0.5` 改为命名的
  `BalanceKey::WAR_STABILITY_DECAY`，删除后文重复的计时器惩罚。战争计时器对稳定度的
  影响现为单一的 `min(20, timer*WAR_STABILITY_DECAY)`。
- 回归测试：新增 `systemcalc_stability_war_timer_penalty_single`（`tests/test_systemcalc.cpp`），
  断言 `timer=1` 相对 `timer=0` 恰好扣 `WAR_STABILITY_DECAY`；`make test` checks=877/0。
- golden：当前基线（500 回合，seed 12345）未发生战争（`war.timer` 恒为 0），该惩罚
  未被触发，故 13 个输出文件字节不变，无需重新 `capture`；`check` 保持 13/13 SAME。
- 代码提交：`d7e4fd6`。

### 行为改变批次（Bug 1/2/3）的 golden 差异

- 差异文件：`history.bin`、`international.bin`、`kingdom_0..7.bin`、`roads.bin`、
  `territory.bin`；`fallen_kingdoms.bin` 不变；`kingdom_8.bin` 消失——该窗口内
  第 9 个王国不再出现，模拟以 8 个王国结束。
- 差异原因：修正人口食物分母（改用全国人口做除数）、死亡结算后重新统计
  `total_pop`、停止性格继承权重衰减（`0.5+0.3` → `0.7+0.3`）。
- 处理：差异经确认可解释后重新 `tools/baseline.sh capture`，新 golden 为 13 个文件；
  再次 `tools/baseline.sh check` 全绿（13/13 SAME）。
- golden 新版本提交：`6130030`。

### 说明

- Bug 1 实现细节：全国人口分母在死亡结算循环之前取一次（`total_pop_for_food`），
  避免在逐定居点结算过程中分母随 `s.population` 更新而漂移。
- Bug 6 与 `EconomySystem::recruit_army` 对齐了兵力上限检查与人口扣减；Bug 5 与
  `TechSystem::update_technology` 对齐了前置、标签与互斥校验。
- `tools/baseline.sh` 的 `compare` 已在 `1327818` 修复：`cmp -l | wc -l` 在真实差异处的
  非零退出不再触发 `set -e` 中止，现逐文件输出完整差异；仅长度不同（互为前缀）时
  输出 `length_only=true` 与两侧字节数。`check` 模式的成功/失败判定与退出码保持不变。

## Trade System T0-T5（完成）

贸易系统已闭环。`TradeState` 挂在 `GameContext`，不进 `Kingdom`；删除路径零改动，存活/废墟/易主由 `reconcile_settlements` 对账。

| 阶段 | 提交 | 内容 | make test | golden |
|------|------|------|-----------|--------|
| T0/T1 | `17a9994` | 稳定 `Settlement.id`、登记/对账、支援按 id 查找、每回合 `update_trade` | 908/0 | 13 文件不变 `c7a62a08dbbd177d` |
| T2 | `ecfd958` | Chebyshev `R=2` 半径产出缓存 | 924/0 | 不变 |
| T3 | `1aa4259` | 按 id 排序撮合、`ITradeQuery`、`establish_trade_route` | 961/0 | 不变 |
| T4 | `c884397` | 战争/外交/废墟中断，条件解除后同一路线恢复 | 986/0 | 不变 |
| T5 | `078f195` | Active 利润入账 + `output/trade.bin` snapshot | 1000/0 | 改变，重捕 14 文件 |

### T5 金币结算与 Trade Snapshot

- 产物：`TradeSystem::settle_active_routes` 在 `update_trade` 末尾把 Active 路线利润加到对应王国 `economy.gold`；`write_trade_file` 写出 `output/trade.bin`（`TRADE v1` + S/R/E 行）。
- 数值：`kBaseValue=0.5`、`kValuePerUnit=0.05`、单路线上限 `kMaxProfitPerRoute=2.0`、每国每回合上限 `kMaxProfitPerKingdomTurn=8.0`；只做加法，不抽 `global_rng`，不改 `EconomySystem` 内部公式。
- `make test`：`checks=1000 failures=0`。
- 旧基线比对（`c7a62a08dbbd177d`，13 文件）：
  - `SAME fallen_kingdoms.bin`
  - `DIFF`：`history.bin`、`international.bin`、`kingdom_0..7.bin`、`roads.bin`、`territory.bin`
  - `EXTRA trade.bin`
- 差异原因：贸易利润进入金币后，征兵/扩张/道路/事件链随之偏移；本窗口仍以 8 个存活王国结束，无王国灭亡。
- 处理：确认可解释后执行 `tools/baseline.sh update`。
- 当前金标准：14 个文件（含 `trade.bin`），指纹 `turns=500 sim_seed=12345 map_seed=12345 files=14 hash=a888d6e7fe6ce153`，提交 `078f195`。
- snapshot 摘要：`S=253 R=23248 E=1000`（事件环形缓冲保留最近 1000 条）；路线 Active=22988 / Interrupted=260。

## 逻辑缺陷 1–4（2026-10-31）

| 缺陷 | 提交 | 用例 | 基线 |
|------|------|------|------|
| 1 投降割让未清定居点 | `4a1c33c` | `surrender_clears_settlements_on_ceded_tiles` | 预期 SAME（500 回合窗口无投降） |
| 2 `research` 未刷新缓存 | `2d7d694` | `command_research_refreshes_cached_effects` | 预期 SAME（主循环不走 Adapter） |
| 3 `rebellion_risk_mod` 被覆盖 | `c8af945` | `cached_effects_preserve_rebellion_risk_mod` | DIFF |
| 4 `building_cost_mod` 方向反 | `ff6bf07` | `cached_effects_building_cost_falls_with_civ` | DIFF |

- `make test`：`checks=1073 failures=0`。
- 旧基线比对（`a888d6e7fe6ce153`，14 文件）：
  - `SAME fallen_kingdoms.bin`
  - `DIFF`：`history.bin`、`international.bin`、`kingdom_0..7.bin`、`roads.bin`、`territory.bin`、`trade.bin`
  - `EXTRA kingdom_8.bin`、`kingdom_9.bin`、`kingdom_10.bin`
- 差异原因：文明系数改为相乘保留科技/标签对叛乱风险的贡献，建筑成本改为 `base / effect_mod` 并 clamp `[0.3, 3.0]`，征兵/扩张/道路/建国链偏移；本窗口新增 3 个存活王国。
- 处理：确认可解释后重设 golden。
- 当前金标准：17 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=17 hash=d05505206b91389e`。

## 每城活跃商路上限（2026-11-01）

- `TradeBalance::kMaxActiveRoutesPerSettlement = 5`。`maybe_match_routes` 维护每城 Active 计数，两端均未满才 `establish_trade_route`，成功后双向 +1。不抽 RNG。`establish_trade_route` 命令本身不加此限。
- 用例：`test_route_limit`。`make test`：`checks=1087 failures=0`。
- 旧基线比对（`d05505206b91389e`，17 文件）：
  - `SAME fallen_kingdoms.bin`
  - `DIFF`：`history.bin`、`international.bin`、`kingdom_0..10.bin`、`roads.bin`、`territory.bin`、`trade.bin`
  - `EXTRA kingdom_11.bin`、`kingdom_12.bin`
- 差异原因：O(N^2) 撮合被每城 5 条 Active 上限截断，贸易金币下降，扩张/建国链偏移。
- `civsim-view.py summary`：`S=676 R=1809 E=1000`，Active=1759 Interrupted=50 Closed=0。
- 当前金标准：19 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=19 hash=912baaf3808a3fa3`。

## B1 特色建筑科技 Flag 门槛（2026-11-03）

- `BuildingData.required_flags`；`add_common` 默认空。门槛：`SIEGE_WORKSHOP→gunpowder`、`UNIVERSITY→printing`、`OBSERVATORY→astronomy`、`MINT/GUILD_HALL→banking`、`AQUEDUCT→sanitation`。`manage_settlements` 候选循环无 Flag 则跳过。天文导航用真实串 `astronomy`。
- 用例：`test_building_requires_flag`、`test_building_unlocked_by_flag`、`test_flag_typo_checker`。`make test`：`checks=1115 failures=0`。
- 旧基线比对（`912baaf3808a3fa3`，19 文件）：
  - `SAME fallen_kingdoms.bin`
  - `DIFF`：`history.bin`、`international.bin`、`kingdom_0..11.bin`、`roads.bin`、`territory.bin`、`trade.bin`
  - `MISSING kingdom_12.bin`
- 差异原因：AI 无对应科技 Flag 不能建特色建筑，500 回合建造/扩张/建国链偏移，本窗口少 1 个存活王国。
- 处理：确认可解释后重设 golden。
- 当前金标准：18 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=18 hash=da89f2f9fed411e3`。

## B2 高级外交事件科技 Flag 门槛（2026-11-03）

- `build_event_pool(a, b, at_war)` 从 `process_international_events` 抽出。门槛：`cultural_exchange` 需一方 `printing`/`literate`；`trade_agreement` 需一方 `banking`/`coinage`；`alliance_formation` 需一方 `organized_religion`/`humanism`；`diplomatic_marriage` 需双方都有 `scripture`/`nationalism`。权重抽取仍消耗 1 次 RNG。
- 用例：`test_event_pool_gated_by_flags`。`make test`：`checks=1134 failures=0`。
- 旧基线比对（`da89f2f9fed411e3`，18 文件）：
  - `SAME fallen_kingdoms.bin`
  - `DIFF`：`history.bin`、`international.bin`、`kingdom_0..8.bin`、`roads.bin`、`territory.bin`、`trade.bin`
  - `MISSING kingdom_9.bin`、`kingdom_10.bin`、`kingdom_11.bin`
- 差异原因：早期无 Flag 时高级外交被剔除，结盟/文化交流/贸易协定推迟，扩张与建国链偏移，本窗口少 3 个存活王国。
- 处理：确认可解释后重设 golden。
- 当前金标准：15 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=15 hash=3e54f4222710976f`。

## A1 军队数据结构拆分（2026-11-04）

- `MilitaryState` 删除 `double army`，改为 `infantry/cavalry/archers`，宏观读取 `army() const`。原 `army` 赋值点全部写 `infantry`，骑兵/弓兵保持 0，宏观兵力语义不变。
- `kSnapshotSchemaVersion` 1→2。`MilitaryStateSerializer` 按 `infantry, cavalry, archers` 再写指挥官列表。
- `make test`：`checks=1139 failures=0`。
- 基线：15/15 SAME，指纹仍为 `turns=500 sim_seed=12345 map_seed=12345 files=15 hash=3e54f4222710976f`。

## A2 兵种成本与 AI 配比招募（2026-11-04）

- `TroopType`；`Balance::COST_INFANTRY=2` / `COST_CAVALRY=4` / `COST_ARCHERS=3`，登记进 `BalanceTable`。`recruit_army` 按侵略性/国库招骑兵、交战/威胁招弓兵，金币不够先砍骑弓再砍步兵。不抽 RNG。战斗仍只读 `army()`。
- `IGameCommand::recruit(..., TroopType type = INFANTRY)`。王国文件军队行改为 `军队=总 (步:n, 骑:n, 弓:n)`。
- 用例：`command_recruit_requires_gold` 校验骑兵 4 金/人；`test_ai_recruit_composition`。`make test`：`checks=1152 failures=0`。
- 旧基线比对（`3e54f4222710976f`，15 文件）：
  - `SAME fallen_kingdoms.bin`
  - `DIFF`：`history.bin`、`international.bin`、`kingdom_0..8.bin`、`roads.bin`、`territory.bin`、`trade.bin`
- 差异原因：骑兵/弓兵比原统一步兵贵，AI 爆兵变慢，扩张/建国/战争链偏移；王国文件军队显示格式增加兵种分项。本窗口仍 9 个存活王国。
- 处理：确认可解释后重设 golden。
- 当前金标准：15 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=15 hash=9ae6841ea9188b50`。

## A3 战斗步/骑/弓克制（2026-11-05）

- `Balance::TROOP_COUNTER_* = 0.5`（步克弓、骑克步、弓克骑），登记进 `BalanceTable`。`compute_effective_army` 按敌方兵种比例做乘法加成；兵种合计为 0 时回退 `army`。`compute_attack_power` / `compute_defense_power` 用有效兵力；定居点防守仍用 `defender_garrison`，再乘克制比。不改伤亡/厌战抽签。
- `WarSystem.cpp` 在攻防计算前填入双方 `infantry/cavalry/archers`。
- 用例：`test_troop_counter_logic`（全弓打全步 vs 全步打全弓）。`make test`：`checks=1160 failures=0`。
- 基线：15/15 SAME，指纹仍为 `turns=500 sim_seed=12345 map_seed=12345 files=15 hash=9ae6841ea9188b50`。克制改变攻防数值，本种子未翻转格子胜负。

## A4 战争 RPG 战报与军事倾向（2026-11-06）

- `process_wars` 格子易主时写 `EventType::WAR` 战报：`[进攻国] 的 [主兵种] 军团 击溃了 [防守国] 的 [主兵种] 防线，成功攻占 (X, Y)。`；摧毁定居点再追加 `定居点 [城名] 遭到洗劫！`。每对交战方每回合最多 1 条。不抽 RNG、不改战斗数值。
- `write_kingdom_file` 在国名下追加 `军事倾向: 步兵为主/骑兵大国/弓兵见长`。
- 用例：`test_war_report_generation`。`make test`：`checks=1166 failures=0`。
- 旧基线比对（`9ae6841ea9188b50`，15 文件）：
  - `SAME`：`fallen_kingdoms.bin`、`history.bin`、`international.bin`、`roads.bin`、`territory.bin`、`trade.bin`
  - `DIFF`：`kingdom_0..8.bin`
- 差异原因：王国文件新增 `军事倾向` 行（GBK 正常）。本种子 500 回合无格子易主，故 `history.bin` 不变。
- 处理：确认可解释后重设 golden。
- 当前金标准：15 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=15 hash=ccb1d5dcb66a43e5`。

## 系统设计升级（A/B/C/D 阶段）

T5 闭环后的四轮升级，固定回归条件不变：`turns=500 sim_seed=12345 map_seed=12345`。指纹从 `a888d6e7fe6ce153`（14 文件）走到 `ccb1d5dcb66a43e5`（15 文件）。`make test` 从 1000/0 到 1166/0。

### D 缺陷修复与商路上限

- 投降割让清定居点 `4a1c33c`；`research` 刷新缓存 `2d7d694`；`rebellion_risk_mod` 与文明系数相乘 `c8af945`；`building_cost_mod /= effect_mod` clamp `[0.3,3.0]` `ff6bf07`；golden 重捕 `d03ae3b`。
- 每城 Active 商路上限 5 `b912ad7`。`maybe_match_routes` 两端均未满才建立；命令路径不加此限。不抽 RNG。
- 差异：文明修正改变征兵/扩张/建国链；商路上限截断 O(N^2) 撮合。存活王国数先增后随后续阶段回落。

### C 贸易快照工具

- `Civilization/tools/civsim-view.py` `6e77614`：消费 `TRADE v1`（summary / routes / events）。只读工具，不改模拟。

### B 科技 Flag 门槛

- B1 `2edca85`：`BuildingData.required_flags`。大学 `printing`、天文台 `astronomy`、攻城工坊 `gunpowder`、铸币厂/商会 `banking`、水渠 `sanitation`。18 文件 `hash=da89f2f9fed411e3`。
- B2 `172f714`：`build_event_pool` 门槛。文化交流一方 `printing`/`literate`；贸易协定一方 `banking`/`coinage`；结盟一方 `organized_religion`/`humanism`；联姻双方 `scripture`/`nationalism`。权重抽取仍 1 次 RNG。15 文件 `hash=3e54f4222710976f`。
- 差异：早期无 Flag 时特色建筑与高级外交推迟，扩张/建国链偏移，存活王国减少。

### A 兵种、克制与战报

- A1 `4f879f9`：`MilitaryState` 删除 `army` 字段，改为 `infantry/cavalry/archers`，宏观 `army()`。schema 1→2。原赋值写 `infantry`。15/15 SAME。
- A2 `736c4cd`：成本步 2 / 骑 4 / 弓 3。AI 按侵略性招骑、交战/威胁招弓；金币不够先砍骑弓。`recruit(..., TroopType)`。`hash=9ae6841ea9188b50`。
- A3 `4c30d8e`：步克弓、骑克步、弓克骑，系数 0.5。`compute_effective_army`；兵种为 0 回退 `army`。伤亡/厌战抽签不变。15/15 SAME。
- A4 `1776170`：格子易主写 RPG 战报（每对每回合最多 1 条）；王国文件追加 `军事倾向`。本种子无格子易主，`history.bin` SAME，仅 kingdom 文本 DIFF。`hash=ccb1d5dcb66a43e5`。

## E1 科技驱动政体（2026-11-07）

- `GovernmentType`：TRIBAL / FEUDAL / ABSOLUTISM / REPUBLICAN / DEMOCRACY。默认部落。
- `update_government` 按已研科技取最高档：FEUDALISM → ABSOLUTISM → REPUBLICANISM → DEMOCRACY。主循环与 `research` 命令均在 `update_cached_effects` 前调用。
- 红利写入 `CachedModifiers`：封建维护-0.15/税-0.1；专制叛乱-0.2/研究-0.1；共和金+0.15/军-0.1；民主增长+0.1/研究+0.15。民主战争稳定惩罚翻倍。
- 王国文件追加 `政体: 部落/封建制/专制主义/共和制/民主制`。`PoliticsStateSerializer` 写 `gov_type`，schema 2→3。
- `make test`：`checks=1179 failures=0`。
- 旧基线比对（`ccb1d5dcb66a43e5`，15 文件）：`kingdom_0..8.bin` DIFF（政体行与修正链）；其余 SAME。
- 处理：确认可解释后重设 golden。
- 当前金标准：15 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=15 hash=b4bad79b955b8233`。

## E2 宗教系统（2026-11-08）

- `ReligionType`：PAGAN / POLYTHEIST / MONOTHEIST / HUMANIST。默认泛灵论。
- `update_religion` 按已研科技取最高档：POLYTHEISM → MONOTHEISM → RENAISSANCE_HUMANISM。主循环与 `research` 命令均在 `update_cached_effects` 前调用。
- 红利：多神稳定恢复+0.05/文化变迁+0.1；一神军力+0.1/研究-0.05；人文研究+0.1/叛乱-0.05。
- 外交：同教 +0.5；一神对泛灵/多神 -0.5；双方人文再 +0.5。仍 clamp `[DIPLOMACY_MIN, DIPLOMACY_MAX]`。
- 王国文件追加 `国教: 泛灵论/多神教/一神教/人文主义`。`PoliticsStateSerializer` 写 `religion_type`，schema 3→4。
- `make test`：`checks=1192 failures=0`。
- 外交偏移改变联盟/宣战链，历史改写；存活王国 8（无 `kingdom_8.bin`）。
- 处理：确认可解释后重设 golden。
- 当前金标准：14 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=14 hash=8ed3911024ce87ae`。

## E3 制度摩擦与宗教异端（2026-11-09）

- 政体不再随科技秒变。目标档更高时：金币不足维持现状；`stability >= 60` 且金币 >= 500 平滑转型并扣 500 金；金币够但稳定不足 30% 强转成功，扣 20 稳定并入队 `REVOLUTION`。
- `PoliticsState.has_heresy`。一神且无异端时每回合 5% 爆发，扣 10 稳定并写 RELIGIOUS 日志；异端每回合再扣 2 稳定。人文主义自动清除异端。
- 正统一神对异端一神外交 `delta -= 2.0`；任一方有异端时结盟分数减半。
- 王国文件国教行异端时追加 `（内部爆发异端）`。schema 4→5。
- `make test`：`checks=1212 failures=0`。
- 本种子 500 回合未达转型/异端门槛，golden 14/14 SAME，指纹仍 `8ed3911024ce87ae`。

## F1 阶级与社会结构（2026-11-10）

- `SocialClass`：贵族 / 商人 / 教士。`PoliticsState` 新增 `noble_power` / `merchant_power` / `clergy_power`，默认 30。
- 每回合 `update_classes`：向 33.3 漂移 1%；封建/专制贵族 +0.5；共和商人 +0.5；民主商人 +0.3 贵族 -0.3；一神教士 +0.5；人文教士 -0.5。截断 `[0,100]`。
- 影响力 >60：贵族军力+0.1/税-0.1；商人金+0.15/死亡率+0.1；教士稳定恢复+0.1/科研-0.15。
- 影响力 >80 且政体非该阶级偏好：扣 5~10 稳定，入队 `REBELLION`，写 POLITICAL 日志，该阶级洗牌到 50。教士无偏好政体，过 80 即冲突。
- 王国文件追加 `阶级: 贵族 XX% | 商人 XX% | 教士 XX%`。schema 5→6。
- `make test`：`checks=1231 failures=0`。
- 阶级每回合演化改变稳定/修正，golden 改写。处理：确认可解释后重设。
- 当前金标准：14 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=14 hash=edc263456235bce0`。

## F2 间谍与情报系统（2026-11-10）

- `DiplomacyState.espionage_points` 默认 0，上限 50；每回合 +2，有 `WRITING` 再 +1。
- `PoliticsState.counter_intel` 基础 20。`BUREAUCRACY` 或专制 +10；民主或人文 -5。截断 `[0,100]`。
- `update_espionage` 在 `update_diplomacy` 之后。点数>=20 且关系<30 或交战：消耗 20 点，成功率 `max(0.1, 0.8 - counter_intel/100)`。
- 成功：随机窃科技（50% 从对方未拥有列表）、煽动（-5 稳定，30% 入队叛乱）、破坏后勤（粮-100 金-50）。失败：外交 -10 并公开落网。
- 原国际事件 `spy` 改为调用 `attempt_espionage_mission(..., consume_points=false)`。
- 王国文件追加 `情报网络: 点数 XX | 反间谍能力 XX`。两国以上点数>=30 时国际评估追加「暗流涌动」。schema 6→7。
- `make test`：`checks=1257 failures=0`。
- 偷科技与破坏改写扩张/建国链，存活王国增至 10（出现 `kingdom_8.bin`、`kingdom_9.bin`）。处理：确认可解释后重设。
- 当前金标准：16 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=16 hash=26ac9eaa8f42f997`。

## G1 全球供需动态物价（2026-11-11）

- `TradeState` 增加 `price_food` / `price_metal` / `price_wood`。基价粮 2.0 / 金属 4.0 / 木 1.5。
- `update_market_prices`：需求 = 存活国 `total_population()` 之和；供应 = 未废墟定居点产量之和。`price = clamp(base * demand/supply, base*0.2, base*5)`；供应<=0 取上限。
- 路线利润改为 `(flow.food*price_food + metal*price_metal + wood*price_wood) * 0.01`，仍 cap 单路 2.0、每国每回合 8.0。
- `TRADE v1` 首行后追加 `M price_food price_metal price_wood`。schema 仍为 7。
- `civsim-view.py` / `dump_trade.py` 解析并显示 M 行；利润按市价估算。
- `make test`：`checks=1265 failures=0`。
- 市价利润改写扩张/建国链，存活王国增至 13（出现 `kingdom_10.bin`..`kingdom_12.bin`）。本种子 500 回合三货均顶到 ceil（M 10 20 7.5）。处理：确认可解释后重设。
- 当前金标准：19 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=19 hash=9d55fd687107fa5d`。

## G2 物价平滑与均值回归（2026-11-11）

- `update_market_prices` 不再瞬间贴目标价。`target = base * demand/supply`（供应<=0 取 ceil）；`price += (target-price)*0.2`；`price += (base-price)*0.05`；最后 clamp `[base*0.2, base*5]`。
- 粮价 > 3.0 时 AI 建造 `FARM` 的 desire *1.5。国际评估：粮价>4.0 写「国际粮价高企，民生艰难」；木价>4.0 写「木材短缺，造船业受阻」。schema 仍为 7。
- `make test`：`checks=1290 failures=0`。
- 平滑路径改写扩张/建国链，存活王国 11（`kingdom_0`..`kingdom_10`）。本种子 500 回合三货仍顶到 ceil（M 10 20 7.5），国际评估含粮/木警示。处理：确认可解释后重设。
- 当前金标准：17 个文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=17 hash=6225b55d547b9489`。
