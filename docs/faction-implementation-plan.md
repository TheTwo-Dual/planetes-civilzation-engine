# 阵营系统实施计划（FR-6A0）

状态：**冻结（2026-12-06，G0 已通过）；A1 完成，等待 G1 审阅**
适用版本：`3.4.0.0+`
依赖：`docs/faction-system.md`（FR-6A0 设计）
编码：UTF-8。

---

## 0. 一页计划

阵营系统分两阶段：

- **阶段 A：可落地软协调**——数据模型、形成/解散、盟主/成员、经济协作、制裁/调停、非强制共同防御、RPG 输出。
- **阶段 B：深度整合**——有界文化/宗教影响、阵营级外交、更强防御承诺、合并/分裂/charter 演化。

阶段 A 又拆成 6 个可独立验收的小步：

| 步骤 | 内容 | 是否改变模拟行为 | 默认开关 |
|---|---|---|---|
| A0 | 本文档 + `docs/faction-system.md` 冻结 | 否 | — |
| A1 | 数据模型、独立 RNG、trace 骨架、schema 40→41 | 否 | `CIV_FACTIONS=0` |
| A2 | 形成 / 盟主 / 成员 / 解散 | 只增加阵营状态和叙事 | `CIV_FACTIONS=0` |
| A3 | 经济协作：贸易、护航、救济 | 是，但仅经济路径 | 主开关开启后默认开 |
| A4 | 制裁 / 调停 | 是，但有界外交修正 | 主开关开启后默认开 |
| A5 | 共同防御磋商 | 是，非强制参战 | 主开关开启后默认开 |
| A6 | `world_history` / `legends` / trace | 否 | 主开关开启后输出 |
| B1 | 文化/宗教有界影响 | 是 | 默认关，单独开关 |
| B2 | 阵营级外交/阵营间关系 | 是 | 默认关 |
| B3 | 更强防御承诺/阵营战争 | 是 | 默认关，单独批准 |
| B4 | 合并/分裂/charter 演化 | 是 | 默认关 |
| B5 | 校准与长期稳定性 | 是 | 单独验收 |

原则：

- 每一步都可独立回滚；
- 默认关闭时 golden 逐字节不变；
- 阵营不消耗 `global_rng`；
- 阵营不直接写 `allianceMatrix` / `warMatrix`；
- 阵营不创建/修改宗教、不改国教、不触发改宗；
- 阶段 A 不自动宣战；
- 所有数值标为“初值，待校准”。

### 0.1 验收节奏（冻结）

| 阶段 | 500 回合验收 | 说明 |
|---|---|---|
| A1 | **只跑 `baseline.sh check`** | 不形成阵营、不跑 8/12 次；确认 golden 不变 |
| A2–A6 | 每阶段 **8 次** | 3 seed × 阵营开/关（6 次）+ seed 12345 宗教关/开（2 次） |
| A6 完成后 | **完整 12 次** | 3 seed × 阵营开/关 × 宗教开/关 |

- A2–A6 的 8 次是阶段性门槛，不替代 A6 后的完整 12 次。
- 任何阶段失败都先按子开关 bisect，不允许调阈值掩盖。
- 单元测试、ASan/UBSan 仍按阶段执行；A1 只额外跑 `baseline.sh check` 作为 500 回合门槛。

---

## 1. 前置条件与不变量

### 1.1 前置

- FR-5A3 已通过，`official_religion_id`、`ReligionInstance`、`doctrine` 可用。
- `CultureWeightSystem` 的文化向量可用。
- `Treaty` / `active_treaties` 是同盟事实来源；`allianceMatrix` 只是投影。
- `diplomacyMatrix` 是对称双边好感。
- `WarSystem::ally_join_wars()` 已存在；阵营防御只能走正常参战入口。
- `HistoryExporter` / `OutputSystem` 有稳定的输出入口。

### 1.2 全局不变量

1. 一个存活政权最多属于一个活跃阵营。
2. 一个阵营最多一个 `LEADER`。
3. `LEADER` 必须是存活、非附庸、非 client 的成员。
4. 附庸只能作为宗主的 `CLIENT`；不能独立入阵营、不能当盟主。
5. 阵营成员不能与盟主处于战争状态；发生即暂停成员资格并进入退出。
6. 阵营不直接写 `allianceMatrix`、`warMatrix`、`diplomacyMatrix` 的整行/整列。
7. 阵营不调用 `ReligionSystem::apply_conversion()`，不改 `official_religion_id` / `local_religions` / `has_heresy`。
8. 阵营不消耗 `ctx.global_rng`；所有随机性走 `FactionRng`。
9. 阵营事件有每回合上限；不得刷屏。
10. 关闭 `CIV_FACTIONS` 时，不读取/不写入阵营状态，不产生输出差异。

---

## 2. 文件布局

阶段 A 建议新增：

```text
Civilization/Faction.h
Civilization/Faction.cpp                 # 纯数据、序列化辅助
Civilization/FactionSystem.h
Civilization/FactionSystem.cpp           # 评估、形成、成员、行动、解散
Civilization/FactionRng.h
Civilization/FactionRng.cpp              # SplitMix64，独立 seed
Civilization/FactionNameGenerator.h
Civilization/FactionNameGenerator.cpp    # 阵营命名
Civilization/tests/test_faction_a1.cpp   # 数据模型/trace/开关
Civilization/tests/test_faction_a2.cpp   # 形成/成员/盟主/解散
Civilization/tests/test_faction_a3.cpp   # 经济行动
Civilization/tests/test_faction_a4.cpp   # 制裁/调停
Civilization/tests/test_faction_a5.cpp   # 防御磋商
Civilization/tests/test_faction_a6.cpp   # 输出
```

可选数据文件（阶段 A 可延后）：

```text
Civilization/data/faction_names.txt
```

修改点：

```text
Civilization/GameContext.h               # factions / next ids / actions
Civilization/Simulation.cpp              # 调用 FactionSystem
Civilization/HistoryExporter.h/.cpp      # 阵营快照/锚点/最终摘要
Civilization/OutputSystem.cpp            # legends 阵营段
Civilization/contracts/StateSerializers.h# 如持久化，schema +1
Civilization/Makefile                    # 新源文件
```

---

## 3. 调用顺序

### 3.1 建议插入点

在 `Civilization/Simulation.cpp::run_simulation()` 中：

```text
update_alliances(ctx, kingdoms, world, turn);

FactionSystem::process_politics(ctx, kingdoms, turn);
    // 评估、形成、成员、盟主、经济/制裁/调停行动

process_international_events(ctx, kingdoms, turn);
...
ally_join_wars(ctx, kingdoms, turn);

FactionSystem::process_defense_requests(ctx, kingdoms, turn);
    // 在同盟参战之后、正式战争结算之前处理防御请求

process_wars(ctx, kingdoms, world, turn);
...
HistoryExporter::capture_turn(ctx, kingdoms, turn);
```

理由：

- `update_alliances` 先把 Treaty 投影到 `allianceMatrix`，阵营读到的是本回合真实同盟状态。
- `process_politics` 在 `process_international_events` 前，经济/制裁行动可以影响本回合外交事件。
- `process_defense_requests` 在 `ally_join_wars` 后，避免同一盟友被重复拉入战争；在 `process_wars` 前，参战请求可在本回合结算。
- `FactionSystem` 不调用 `ctx.global_rng`，所以插入位置不会改变其他系统的随机序列。
- 阵营的外交好感修正先暂存；现有 `update_diplomacy_values()` 在战争结算后执行时，再由 `FactionSystem::apply_diplomacy_modifiers()` 对称写入 `diplomacyMatrix`。这样不会绕过现有外交更新路径。

### 3.2 关闭时的行为

```text
if (!FactionSystem::enabled()) return;
```

必须在任何 RNG、任何状态读写、任何事件写入之前返回。这样：

- `CIV_FACTIONS=0` 时没有新状态、没有新事件、没有新输出；
- golden 不变；
- 原有验收结果不变。

---

## 4. 分阶段实施

### A0：设计冻结（G0 已通过）

#### 目标

- 完成 `docs/faction-system.md` 和本文档；
- 冻结 8 项决策；
- 不写代码、不改 golden、不改验收标准。

#### 交付

- `docs/faction-system.md`
- `docs/faction-implementation-plan.md`

#### 验收

- 8 项决策已按推荐方案冻结。
- 细节修正：`FactionStatus` 不设 `FORMING`，成立当回合即 `ACTIVE`。
- G0 已通过，进入 A1。

#### 停止点

A0 已结束；A1 完成后停在 G1。

---

### A1：数据模型、独立 RNG、trace 骨架、schema 41

#### 目标

建立阵营状态、序列化和可观测性，但不形成阵营、不写事件、不改变模拟行为。

#### 交付

- `Faction.h`：`Faction`、`FactionMember`、`FactionCommonAction`、枚举；`FactionStatus` 无 `FORMING`，默认 `ACTIVE`。
- `Faction.cpp`：构造、校验、成员查找、枚举名称。
- `FactionRng.h/.cpp`：SplitMix64；seed 由 `sim_seed`、`turn`、`faction_id`、`purpose` 混合，不读 `global_rng`。
- `GameContext`：`factions`、`faction_actions`、`next_faction_id`、`next_faction_action_id`；`init_maps()` 清零。
- `FactionSystem::enabled()`：读 `CIV_FACTIONS`，默认 false。
- `FactionSystem::trace_enabled()`：读 `CIV_FACTION_TRACE`，默认 false；主开关关闭时永远 false。
- trace 骨架：`faction_trace.csv` 表头、空输出；不写状态。
- `FactionContextSerializer`：schema 41；序列化阵营/成员/行动/计数器；`deserialize_from_version(reader, 40)` 清空并迁移为空阵营。
- `kSnapshotSchemaVersion`：`40 → 41`。
- `Simulation`：仅调用 `FactionSystem::write_trace_header(output_dir)`，不调用任何形成/行动逻辑。

#### 行为

- 默认关闭：完全无操作。
- `CIV_FACTIONS=1, CIV_FACTION_TRACE=1`：只输出表头，不形成阵营、不写事件、不改状态。
- `CIV_FACTIONS=1` 但 trace 关闭：无输出、无状态变化。
- 不调用 `global_rng`。

#### 测试

- 开关关闭时 `factions.empty()`、无输出。
- 开关打开时 trace 表头正确；无数据行。
- `FactionRng` 同 seed 同序列；不同 purpose 不同序列；不消耗 `global_rng`。
- `Faction` 成员查找/重复检测/校验。
- `FactionContextSerializer` roundtrip：阵营、成员、行动、计数器。
- schema 40 迁移：清空阵营/行动，计数器复位。
- `kSnapshotSchemaVersion == 41`。
- 空阵营/空成员不崩溃。

#### 验收

- `make test` 全绿。
- `make test-asan` 全绿。
- `baseline.sh check` 通过；默认关闭时 golden 逐字节不变。
- **A1 不跑 8/12 次 500 回合验收**。
- 无新增 warning。

#### 回滚

- 删除 `FactionSystem::write_trace_header` 调用点即可恢复无输出。
- schema 41 回滚需同时回退 serializer 与 schema 常量；旧 schema 40 数据仍可读为空阵营。

---

### A2：形成 / 盟主 / 成员 / 解散

#### 目标

让 3–5 个阵营和边缘小国出现，但不改变战争、外交、宗教、文化。

#### 交付

- `FactionSystem::process_politics()`：
  - 权力分数；
  - 双边亲和度；
  - 锚点选择；
  - 成员归附；
  - 盟主选择/挑战；
  - 凝聚力；
  - 解散/继承；
  - 事件与 trace。
- `FactionNameGenerator`：确定性命名。
- 事件：`阵营成立`、`阵营加入`、`阵营退出`、`盟主更替`、`阵营解散`。
- trace：每评估回合写一行。

#### 行为

- 只增加阵营状态和叙事；
- 不写 `allianceMatrix`、`warMatrix`、`diplomacyMatrix`；
- 不改宗教/文化；
- 不自动宣战；
- 不创建 Treaty；
- 不消耗 `global_rng`。

#### 测试

- 构造 10–20 个合成政权，验证：
  - 亲和度高的政权形成一个阵营；
  - 敌对政权不加入；
  - 边缘小国保持独立；
  - 核心成员 < 3 的候选不成立；
  - 活跃阵营 <= 5；
  - 一个政权只属于一个阵营；
  - 盟主是存活成员；
  - 盟主挑战阈值和滞回；
  - 盟主灭亡后继承/解散；
  - 成员退出滞回/冷却；
  - 附庸作为 client 跟随宗主；
  - 关闭开关时无状态变化。
- 确定性：同一 seed 两次运行阵营状态一致。

#### 验收

- `make test` / `test-asan` 全绿。
- golden 不变（关闭）。
- 500 回合开启后：期末活跃阵营目标 3–5；每个活跃阵营核心成员 >=3；无成员重复；无盟主死亡后仍挂名。
- 记录初始分布：阵营数、成员数、边缘政权数、盟主更替次数、解散次数。
- 若数量长期偏离目标，只允许在 A2 校准报告中调整阈值，不允许强制加入。

#### 停止点

A2 结束后做一次审阅，确认“3–5 + 边缘小国”的形态符合预期，再进入 A3。

---

### A3：经济协作（贸易、护航、救济）

#### 目标

实现汉萨式核心：经济利益是阵营的主要粘合剂。

#### 交付

- `TRADE_PACT`：
  - 成员间已有 `TradeLane` 的 `profit_multiplier` 小幅提高；
  - 持续 `FACTION_ACTION_DURATION`；
  - 不创建新路线。
- `CONVOY`：
  - 降低成员路线被劫掠概率；
  - 成本由成员国库分摊；
  - 需要至少一条成员路线。
- `RELIEF`：
  - 成员饥荒/瘟疫时转移粮食/国库；
  - 成员稳定小幅恢复；
  - 成本有上限。
- 行动提案/投票/拒绝/失败逻辑。
- 子开关：`CIV_FACTION_ECON`，主开关开启时默认 1，可 bisect。

#### 行为

- 只通过现有贸易/国库/稳定字段生效；
- 不创建 Treaty；
- 不写 `diplomacyMatrix`；
- 不自动战争；
- 不改变宗教/文化。

#### 测试

- `TRADE_PACT` 只影响成员间路线，不影响外部路线。
- `CONVOY` 只降低成员路线劫掠概率，不改变战争结果。
- `RELIEF` 有成本、有上限、不能凭空造粮。
- 拒绝行动：忠诚下降、无强制惩罚。
- 行动冷却和同时一个行动。
- 关闭子开关时无经济效果。

#### 验收

- 8 次 500 回合运行退出码 0。
- 主基线 seed 12345 宗教关/开 >=30。
- 多样性 seed 7 / 1 不低于阵营关闭的同 seed 结果。
- golden 关闭时不变。
- 经济行动频率在目标带内（初值：每阵营每 100 回合 1–3 次）。
- 无“阵营自动让所有成员暴富”的异常。

#### 回滚

- `CIV_FACTION_ECON=0` 只保留形成/成员，不执行经济行动。

---

### A4：制裁与调停

#### 目标

让阵营能对外表达集体利益，但不替代战争/外交。

#### 交付

- `SANCTION`：
  - 目标为外部政权；
  - 对 `diplomacyMatrix` 有界修正；
  - 对目标贸易收益有界修正；
  - 持续 20 回合；
  - 不自动宣战。
- `MEDIATION`：
  - 目标为成员间或成员与外部；
  - 双方好感有界提升；
  - 可触发正常和平条约提议，但不强制签约；
  - 失败降低盟主合法性。
- 子开关：`CIV_FACTION_DIPLO`，主开关开启时默认 1。

#### 行为

- 只通过现有外交/条约/贸易路径；
- 不直接写 `warMatrix`；
- 不覆盖 `diplomacyMatrix`；
- 不改变宗教身份。

#### 测试

- 制裁只影响目标，不影响无关国家。
- 制裁不会自动宣战。
- 调停不会强制和平；和平仍需要 `sign_treaty(PEACE)`。
- 制裁/调停失败降低合法性。
- 关闭子开关时无效果。

#### 验收

- 8 次 500 回合通过。
- 主基线 >=30。
- 多样性不退化。
- golden 不变。
- 制裁/调停事件数量有上限。

---

### A5：共同防御磋商

#### 目标

实现“汉萨式共同防御”：有承诺、有磋商、有拒绝，但不自动参战。

#### 交付

- `COMMON_DEFENSE`：
  - 成员被外部攻击时，盟主可发起磋商；
  - 每个成员计算 `join_prob`；
  - 成员可拒绝；
  - 参战走 `WarSystem` 正常入口；
  - 不创建同盟 Treaty；
  - 不直接写 `allianceMatrix` / `warMatrix`。
- 子开关：`CIV_FACTION_DEFENSE`，主开关开启时默认 1。

#### 行为

- 在 `ally_join_wars` 后、`process_wars` 前处理；
- 对同一场战争不重复参战；
- 不改变 `WarType` 分类；
- 不改变战争胜负公式；
- 不自动把整个阵营拖入战争。

#### 测试

- 成员被攻击时，防御请求只对阵营成员生效。
- 拒绝成员不被宣战；忠诚下降。
- 参战概率受忠诚/亲和/威胁/疲惫影响。
- 已在战争中的成员不重复参战。
- 关闭子开关时无防御请求。
- `allianceMatrix` 在阵营防御前后不被阵营代码直接改写。

#### 验收

- 8 次 500 回合通过。
- 主基线 >=30。
- 多样性不退化。
- 世界大战/战争总数不出现异常爆炸。
- 阵营参战事件可解释、可追溯。

---

### A6：RPG 输出

#### 目标

让玩家/读者从输出中看到“阵营层次”，而不是只看到国家列表。

#### 交付

- `HistoryExporter`：
  - `TurnHistorySnapshot` 增加阵营摘要；
  - 每 20 回合输出“阵营格局”；
  - 锚点：成立/加入/退出/叛逃/盟主更替/共同行动/解散；
  - 最终摘要“阵营兴亡”。
- `OutputSystem::write_legends_file()`：
  - 阵营纪事段；
  - 人物纪事增加“阵营: <name>（<role>）”；
  - 无阵营人物不输出该行。
- `faction_trace.csv`：可选，`CIV_FACTION_TRACE=1`。
- 叙事键/内联文本。
- 事件上限：每回合最多 2 条，每纪元最多 12 条阵营锚点。

#### 行为

- 只读输出，不改变模拟；
- 关闭时无新输出。

#### 测试

- `world_history.txt` 包含阵营格局段和最终摘要。
- `legends.txt` 包含阵营纪事，人物阵营行只在有阵营时出现。
- trace 列稳定、可解析。
- 事件上限生效。
- 关闭开关时输出与旧 golden 一致。

#### 验收

- golden 关闭时不变。
- 开启时 12 次运行输出完整、无崩溃、无重复事件刷屏。
- 输出能回答：有哪些阵营、盟主是谁、成员是谁、何时成立/解散、做过什么共同行动。

---

### B1：文化/宗教有界影响（需单独批准）

#### 目标

让阵营对文化/宗教有“存在感”，但不重演 A3 式 seed 退化。

#### 建议

- `CIV_FACTION_CULTURE=1`：
  - 每评估回合，成员文化向阵营 centroid 漂移 `0.001`；
  - 单次 clamp `±0.003`；
  - 不改变城市文化身份。
- `CIV_FACTION_RELIGION=1`：
  - 同阵营不同宗教的外交惩罚减免 `25%`；
  - 只改 `diplomacyMatrix`；
  - 不改变国教、不改宗、不改变异端。
- 两个开关默认关闭；必须单独跑 12 次验收。

#### 测试/验收

- 关闭时与 A6 一致。
- 开启文化：文化差异缓慢收敛，无跳变。
- 开启宗教：好感修正有界，无改宗/国教变化。
- 12 次 500 回合通过，多样性不退化。
- 若 seed 退化，按 `CIV_FACTION_CULTURE` / `CIV_FACTION_RELIGION` bisect；不允许调阈值掩盖。

---

### B2：阵营级外交 / 阵营间关系

#### 目标

让阵营之间形成“阵营—阵营”关系，而不仅是国家对国家。

#### 建议

- `FactionRelation`：`friendly / neutral / rival / at_odds`；
- 由成员双边关系、贸易、共同敌人、意识形态聚合；
- 只提供外交修正和叙事，不自动战争；
- 阵营间可谈判贸易/互不侵犯，但仍走 `Treaty`；
- 需要单独开关和验收。

---

### B3：更强防御承诺 / 阵营战争（需单独批准）

#### 目标

在用户明确接受后，允许更强的防御承诺甚至阵营战争。

#### 边界

- 仍不自动拖入所有成员；
- 必须有“拒绝/中立/单独和平”路径；
- 需要新的战争合法性/疲惫机制；
- 必须单独跑 12 次验收和长期稳定性；
- 不得改变 A3 宗教路径。

---

### B4：合并 / 分裂 / charter 演化

#### 目标

让阵营本身有生命周期，而不是只有成立/解散。

#### 建议

- 两个阵营平均亲和度高且成员重叠/互补时合并；
- 内部分裂：核心成员亲和度低于阈值，形成子阵营；
- charter 演化：贸易 -> 防御/制衡，或反之；
- 全部阶段 B，默认关闭；
- 需要历史记录和 RPG 叙事。

---

### B5：校准与长期稳定性

#### 目标

用统计而不是直觉校准 3–5 个阵营、边缘小国比例、盟主更替、共同行动频率。

#### 指标

| 指标 | 目标带（初值） |
|---|---:|
| 期末活跃阵营 | 3–5 |
| 阵营覆盖率（成员国/存活政权） | 50%–75% |
| 边缘政权比例 | 25%–50% |
| 每阵营核心成员 | 3–10 |
| 盟主更替（500 回合） | 1–3 次/阵营 |
| 共同行动（500 回合） | 5–15 次/阵营 |
| 解散（500 回合） | 1–3 个 |
| 最长寿阵营 | >=150 回合 |
| 最短命阵营 | >=30 回合 |

- 目标带不是硬门槛；偏离时先诊断，不先调参。
- 每次调整记录在 FR-6A 校准报告。
- 所有阶段验收重跑。

---

## 5. 开关设计

### 5.1 总开关

```text
CIV_FACTIONS=0/1        # 默认 0；关闭时完全无阵营行为
```

### 5.2 阶段 A 子开关

```text
CIV_FACTION_TRACE=0/1      # 只写 faction_trace.csv
CIV_FACTION_ECON=0/1       # 经济行动；主开关开启时默认 1
CIV_FACTION_DIPLO=0/1      # 制裁/调停；主开关开启时默认 1
CIV_FACTION_DEFENSE=0/1    # 防御磋商；主开关开启时默认 1
```

### 5.3 阶段 B 子开关（默认 0）

```text
CIV_FACTION_CULTURE=0/1
CIV_FACTION_RELIGION=0/1
CIV_FACTION_DIPLOMACY=0/1
CIV_FACTION_WAR=0/1
CIV_FACTION_EVOLUTION=0/1
```

规则：

- 子开关只在 `CIV_FACTIONS=1` 时有意义；
- 关闭某个子开关用于 bisect；
- 阶段 B 开关默认关闭，需单独验收；
- 不得用子开关静默改变阶段 A 默认行为。

---

## 6. 序列化与快照

### 6.1 是否需要持久化

需要。阵营状态、成员、盟主、行动、历史会影响后续回合，必须进入快照。

### 6.2 Schema

A1 已冻结持久化。`kSnapshotSchemaVersion` 从 `40` 升到 `41`：

- `FactionContextSerializer` 写入：
  - `next_faction_id` / `next_faction_action_id`；
  - faction id/name/charter/status；
  - founded/dissolved turn；
  - leader id；
  - members（kingdom id、role、joined turn、loyalty、contribution、last vote、cooldown）；
  - culture centroid、religion profile；
  - cohesion/legitimacy；
  - last eval/action turn；
  - active action id；
  - dissolution reason；
  - 行动（id、faction id、type、status、proposer、target、start/expire、support、cost、outcome）。
- 旧快照（schema 40）读取时：`factions` / `faction_actions` 为空，计数器复位为 `1`，不报错。
- 新快照（schema 41）旧代码不兼容时按现有版本规则拒绝/提示。

### 6.3 测试

- 空阵营 roundtrip。
- 多阵营/多成员/盟主/client roundtrip。
- 行动 roundtrip。
- 旧 schema 读取。
- 关闭开关时快照与旧 golden 一致（若 golden 包含快照）。

---

## 7. 测试矩阵

### 7.1 单元测试

| 测试 | 覆盖 |
|---|---|
| `faction_disabled_no_state` | 关闭时无状态/无事件/无输出 |
| `faction_rng_deterministic` | 独立 RNG 同 seed 同序列 |
| `faction_rng_does_not_touch_global` | 不消耗 `global_rng` |
| `faction_affinity_components` | 文化/宗教/政体/贸易/敌人/同盟权重 |
| `faction_anchor_selection` | 锚点去重、上限、制衡锚点 |
| `faction_join_hard_blocks` | 战争/附庸/重复阵营/满员 |
| `faction_member_one_faction` | 一成员一阵营 |
| `faction_leader_alive` | 盟主存活/非附庸 |
| `faction_leader_challenge` | 阈值/滞回/投票 |
| `faction_exit_hysteresis` | 退出滞回/冷却 |
| `faction_vassal_client` | 附庸跟随宗主 |
| `faction_dissolve_conditions` | 凝聚力/人数/盟主灭亡 |
| `faction_econ_trade` | 贸易行动只影响成员 |
| `faction_econ_convoy` | 护航成本/概率 |
| `faction_sanction` | 制裁有界/不宣战 |
| `faction_mediation` | 调停不强制和平 |
| `faction_defense_request` | 非强制参战/拒绝代价 |
| `faction_alliance_matrix_untouched` | 阵营不写 allianceMatrix |
| `faction_war_matrix_untouched` | 阵营不写 warMatrix |
| `faction_religion_untouched` | 不改国教/改宗/异端 |
| `faction_culture_untouched` | 阶段 A 不改文化 |
| `faction_history_output` | world_history/legends/trace |
| `faction_serialization` | roundtrip/旧 schema |
| `faction_determinism` | 同 seed 两次一致 |

### 7.2 500 回合验收

A1 只跑 `baseline.sh check`，不跑 500 回合矩阵。

A2–A6 每阶段跑 8 次：

```text
map_seed = 12345
sim_seed in [12345, 7, 1]
turns = 500
CIV_FACTIONS = 0 and 1          # 3 seeds × 2 = 6 次
CIV_EMERGENT_RELIGIONS = 0 and 1 # 仅 seed 12345 额外 2 次
```

A6 完成后跑完整 12 次：

```text
map_seed = 12345
sim_seed in [12345, 7, 1]
turns = 500
CIV_FACTIONS = 0 and 1
CIV_EMERGENT_RELIGIONS = 0 and 1
```

判定：

- 全部退出码 0；
- 主基线 seed 12345 宗教关/开 >=30；
- seed 7 / 1 阵营开 >= 同 seed 阵营关；
- seed 7 / 1 阵营关 >=1；
- 期末活跃阵营 <=5；目标 3–5；
- 每个活跃阵营核心成员 >=3；
- 无重复成员；
- 无阵营直接改写 `allianceMatrix`；
- 无阵营自动宣战；
- 无阵营改国教/改宗；
- 同 seed 两次运行一致。

### 7.3 Golden

- `CIV_FACTIONS=0`：
  - `baseline.sh capture` / `check` 必须通过；
  - hash 保持 `c2b6a9e3721f49da`（除非其他已批准变更）。
- `CIV_FACTIONS=1`：
  - 不要求与旧 golden 一致；
  - 需要新的 FR-6A 输出样本/报告，但不立即冻结为 golden，除非用户批准。

---

## 8. 校准计划

### 8.1 数据收集

每次 500 回合运行输出：

- 阵营数/成员数/边缘政权数；
- 盟主更替次数；
- 共同行动次数/类型/成功率；
- 成员加入/退出/叛逃次数；
- 解散次数/原因；
- 凝聚力分布；
- 阵营覆盖率；
- 战争/外交/宗教/文化指标（与阵营关闭对照）。

### 8.2 调整顺序

1. 先看形成阈值（`FACTION_EDGE_MIN` / `FACTION_JOIN_MIN`）。
2. 再看成员上限和边缘阈值。
3. 再看凝聚力/解散阈值。
4. 再看盟主挑战阈值。
5. 最后再看共同行动概率/效果。
6. 宗教/文化影响只在 B 阶段调。

### 8.3 禁止

- 不允许为了“3–5 个阵营”强制加入；
- 不允许降低主基线验收阈值；
- 不允许用全局 RNG 抖动制造多样性；
- 不允许静默改常量；
- 不允许在 A 阶段启用文化/宗教改写。

---

## 9. 风险与缓解

| 风险 | 表现 | 缓解 |
|---|---|---|
| 阵营变成超级同盟 | 自动参战、战争扩大 | 阶段 A 不自动宣战；防御只按概率；不写 allianceMatrix |
| 阵营吞并小国 | 只剩 1–2 个阵营 | 成员上限、边缘小国阈值、制衡锚点、最多 5 个 |
| 宗教 bloc | 阵营按宗教分裂 | 宗教权重上限；经济/安全权重更高；阶段 A 只读 |
| seed 退化 | 开启后存活下降 | 默认关闭；按阶段验收；按子开关 bisect；不调阈值掩盖 |
| golden 漂移 | 关闭时输出变化 | 关闭时早退；独立 RNG；不写矩阵；golden check |
| 叙事刷屏 | world_history/legends 过长 | 事件上限/冷却/每纪元锚点上限 |
| 存档不兼容 | 旧快照读取失败 | schema +1；旧 schema 空阵营迁移；roundtrip 测试 |
| 性能 | O(n²) 每 10 回合 | n<=50；只每 10 回合；缓存 power/affinity |
| 盟主终身制 | 阵营僵化 | 挑战阈值/权力占比/失去首都/连续失败 |
| 成员被强制 | 玩家/模拟失去自主 | 软加入/软退出/拒绝代价；不自动战争 |

---

## 10. 停止点与审阅门

| 门 | 内容 | 必须等待 |
|---|---|---|
| G0 | 本文档 + 设计文档 | 已通过，进入 A1 |
| G1 | A1 数据模型/trace | 确认无 golden 变化 |
| G2 | A2 形成/成员/盟主/解散 | 确认 3–5 + 边缘小国形态 |
| G3 | A3 经济行动 | 确认 8 次阶段验收 |
| G4 | A4 制裁/调停 | 确认不自动战争 |
| G5 | A5 防御磋商 | 确认战争不爆炸 |
| G6 | A6 RPG 输出 | 确认输出可读 |
| G7 | B 阶段 | 用户明确批准后才开始 |

---

## 11. 冻结决策（G0 已通过）

| 决策 | 冻结结果 |
|---|---|
| 3–5 | 目标带；允许 2，不超过 5 |
| 阶段 A 共同防御 | 允许低概率参战，最大 `0.85`，不自动；拒绝不宣战 |
| 附庸 | `CLIENT`，计入规模，无投票 |
| 边缘小国 `OBSERVER` | 阶段 B |
| A1 持久化 | 是；schema `40 → 41` |
| 阵营名称 | 阶段 A 生成器生成；数据文件后续再加 |
| 阶段 A 宗教/文化 | 完全不碰，只读 |
| 合并/分裂 | 阶段 B |

无开放决策；后续如需改变，必须新开设计审阅，不得在代码里静默偏离。

---

## 12. 交付清单（阶段 A 全部完成时）

- [ ] `docs/faction-system.md` 已审阅并冻结。
- [ ] `docs/faction-implementation-plan.md` 已审阅。
- [ ] A1–A6 代码和测试完成。
- [ ] `make test` / `test-asan` 全绿。
- [ ] `CIV_FACTIONS=0` golden 逐字节不变。
- [ ] A2–A6 每阶段 8 次阶段验收通过；A6 后完整 12 次通过。
- [ ] 期末活跃阵营 3–5（目标带）且 <=5。
- [ ] 无自动宣战、无 allianceMatrix 直接改写、无宗教/文化改写。
- [ ] `world_history.txt` / `legends.txt` / `faction_trace.csv` 可读。
- [ ] FR-6A 校准报告完成。
- [ ] 用户批准后再进入阶段 B。
