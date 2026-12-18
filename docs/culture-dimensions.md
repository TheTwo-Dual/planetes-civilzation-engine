# 文化四维语义与漂移契约（FR-5A0）

状态：**冻结草案，等待用户审阅**  
适用版本：`3.4.0.0+`  
范围：只定义语义、数值约定和后续实现路径；本文件不修改任何 C++ 代码，不改变 golden。

---

## 0. 一页结论

文化使用 4 个连续维度，统一归一化到 `0.0 ~ 1.0`，运行时限制在 `[0.1, 0.9]`：

| 维度 | 低值 `0.0` | 高值 `1.0` |
|---|---|---|
| `authority` | 平等、自治、契约 | 权威、等级、服从 |
| `community` | 个人、家族、私产 | 集体、共同体、公共义务 |
| `openness` | 封闭、传统、排外 | 开放、创新、吸收 |
| `martial` | 和平、内敛、商业 | 尚武、扩张、荣誉 |

统一约定：

- **漂移 tick**：每 10 回合一次，`CULTURE_DRIFT_INTERVAL = 10`。
- **单规则强度**：每个触发规则每 tick 对单维施加 `±0.003`。
- **单维预算**：每个 tick 单维总变化限制在 `±0.009`，防止多规则叠加造成跳变。
- **回归中值**：每年（`turn % 12 == 0`，沿用现有年边界）向 `0.5` 回归 `0.002`。
- **范围限制**：每次漂移、初始化和混合后都 clamp 到 `[0.1, 0.9]`。
- **特性开关**：新增语义漂移放在 `CIV_SEMANTIC_CULTURE=1` 后面；默认关闭，关闭时保持现有 golden 轨迹。

> 注意：当前代码已有文化传播、年度回归和命名文化覆盖，但没有“语义漂移”。
> 本文件定义的是后续 `CultureDriftSystem` 的契约，不是对现状的描述。

---

## 1. 维度定义

### 1.1 `authority`：权威 / 等级 ↔ 平等 / 自治

`authority` 衡量一个社会把“决定权”放在哪里。

低值社会倾向于契约、地方自治、议事、习惯法和横向协商；高值社会倾向于王权、官僚等级、统一法令、身份秩序和自上而下的服从。

历史例子：

- 低值：城邦议事会、部落联盟、商路自治城市、共和国。
- 高值：官僚帝国、神权王国、封建等级制、中央集权国家。

语义边界：

- `authority` 不是“稳定度”，也不是“镇压能力”。
- 一个高权威社会可以很稳定，也可以因为继承危机而崩溃。
- 一个低权威社会可以很繁荣，也可以因为无法动员而灭亡。

### 1.2 `community`：集体 / 共同体 ↔ 个人 / 家族 / 私产

`community` 衡量“个人让渡给共同体多少”。

低值社会强调家族、私产、个人契约、行会自治和私人网络；高值社会强调公共义务、集体仪式、村落共同体、国家动员和“我们”高于“我”。

历史例子：

- 低值：商业城邦、边境拓荒者、雇佣兵社会、家族寡头。
- 高值：灌溉农业共同体、宗教修会、军事屯田、集体祭祀社会。

语义边界：

- `community` 不是“善良程度”。
- 高 `community` 可能带来互助，也可能带来对异端和离群者的更强排斥。
- 低 `community` 可能带来活力，也可能带来公共品供给不足。

### 1.3 `openness`：开放 / 创新 / 吸收 ↔ 封闭 / 传统 / 排外

`openness` 衡量社会对外来人口、技术、商品、信仰和观念的吸收速度。

低值社会重视祖制、地方边界、血统纯度和仪式纯洁；高值社会重视贸易、翻译、移民、技术借用和宗教融合。

历史例子：

- 低值：山地孤岛、封闭教团、排外部落、严格种姓社会。
- 高值：港口商盟、移民城市、翻译运动中心、多神教帝国。

语义边界：

- `openness` 不是“科技等级”。
- 一个高 `openness` 社会可能技术落后，但吸收速度快。
- 一个低 `openness` 社会可能技术先进，但排斥外来改良。

### 1.4 `martial`：尚武 / 扩张 / 荣誉 ↔ 和平 / 内敛 / 商业

`martial` 衡量社会对暴力、军事荣誉和领土扩张的正当化程度。

低值社会倾向于商业、谈判、内敛、非暴力解决；高值社会倾向于军事荣誉、边境扩张、复仇义务和“以战立国”。

历史例子：

- 低值：商港、修会、农耕平原、外交联盟。
- 高值：草原联盟、山地氏族、军事贵族、扩张帝国。

语义边界：

- `martial` 不是“军事实力”。
- 一个低 `martial` 国家可以拥有强大雇佣军。
- 一个高 `martial` 国家可以因为过度扩张而崩溃。

---

## 2. 数值约定

- 所有维度都是 `double`，名义范围 `0.0 ~ 1.0`。
- 运行时有效范围 `[0.1, 0.9]`；初始化、漂移、混合、分裂后都 clamp。
- 不使用负数、不使用超过 1 的值。
- 语义方向只由本文件的表定义；代码不赋予额外含义。
- 文化相似度继续使用现有 `CultureWeightSystem::culture_difference()` 的 L1 距离；新增语义漂移不改变相似度公式。

---

## 3. 漂移规则表

实现约定：

- 新增 `Civilization/CultureDriftSystem.h/.cpp`。
- 入口：`CultureDriftSystem::process_turn(GameContext&, std::vector<Kingdom>&, int turn)`。
- 调用位置：`Civilization/Simulation.cpp::run_simulation()` 主循环内，`spread_culture()` 之后、`CulturalWorkSystem::process_turn()` 之前；每 `CULTURE_DRIFT_INTERVAL = 10` 回合调用一次。
- 每个规则先计算“本 tick 的原始增量”，再按维度求和，最后统一 clamp 到 `±0.009` 和 `[0.1, 0.9]`。
- 规则只读状态，不直接改事件、不直接宣战、不直接改人口。

| ID | 事件 / 信号 | 触发条件 | 维度变化（每 tick） | 数据源 / 触发系统 | C++ 实现路径 |
|---|---|---|---|---|---|
| C1 | 长期战争 | `Kingdom.war.timer >= 3` 或 `ctx.warStateMatrix` 中处于战争且持续 `>= 20` 回合 | `martial +0.003`、`community +0.001`、`authority +0.001`、`openness -0.001` | `Kingdom.war`、`ctx.warMatrix`、`ctx.warStateMatrix`、`WarSystem` | `CultureDriftSystem::apply_war_pressure()` 读取 `Kingdom.war.timer` 与 `WarQueryAdapter::is_at_war()`；在 `Simulation.cpp` 每 10 回合调用 |
| C2 | 商路繁荣 | 王国境内至少有 1 条 `TradeRoute.is_active`，且总 `wealth` 超过 `max(50, 人口 * 0.02)` | `openness +0.003`、`martial -0.002`、`authority -0.001` | `ctx.trade_routes`、`TradeSystem::update_trade()` | `CultureDriftSystem::apply_trade_pressure()` 遍历 `ctx.trade_routes`，按两端城市归属聚合到王国；由 `Simulation.cpp` 在主循环 `update_trade()` 之后的下一个 drift tick 读取 |
| C3 | 饥荒 / 瘟疫 | `Kingdom.population.food < 需求`，或任一城市 `plague_timer > 0`，或最近 20 回合有 `EventType::DISASTER` | `community +0.002`、`authority +0.002`、`openness -0.002` | `Kingdom.population`、`PopulationState.plague_timer`、`EventSystem::apply_disasters()`、`EventSystem::apply_settlement_plague_wave()` | `CultureDriftSystem::apply_disaster_pressure()` 读取人口/卫生/瘟疫字段与 `ctx.globalEventLog` 最近灾难事件；灾难本身仍由 `EventSystem.cpp` 处理 |
| C4 | 扩张 / 边疆 | 最近 20 回合领土格数增长超过 `max(5, 当前格数 * 0.05)` | `martial +0.003`、`openness +0.001`、`community -0.001` | `Kingdom.turn_start_tiles`、`Kingdom.territory.tiles`、`TerritorySystem::expand_territory()` | `CultureDriftSystem::apply_expansion_pressure()` 用 `turn_start_tiles` 与 `territory.tiles.size()` 的差值；需要 20 回合环形缓存，放在 `Kingdom` 的 drift 状态里 |
| C5 | 外来文化接触 | 边境格 `ctx.cultureMap` 与本国 `culture.values` 的 L1 距离 `> 0.15`，或最近 20 回合有 `EventType::CULTURAL` 的跨国事件 | `openness +0.002`、`authority -0.001` | `ctx.cultureMap`、`CultureSystem::spread_culture()`、`EventType::CULTURAL` | `CultureDriftSystem::apply_foreign_contact()` 读取 `ctx.cultureMap` 边境差值与 `ctx.globalEventLog`；文化传播仍由 `CultureSystem.cpp` 执行 |
| C6 | 文化作品 | 最近 20 回合内有新建或传播的 `CulturalWork`，且 `cultural_weight >= 30` | `openness +0.002`、`community +0.001`、`authority -0.001` | `ctx.cultural_works`、`CulturalWorkSystem::process_turn()` | `CultureDriftSystem::apply_cultural_work_pressure()` 遍历 `ctx.cultural_works`，按 `origin_kingdom_id` / `owner_kingdom_id` 归属；作品系统仍由 `CulturalWorkSystem.cpp` 维护 |
| C7 | 政体与科技 | 政体为 `DEMOCRACY` / `REPUBLICAN`，或拥有 `PHILOSOPHY` / `EDUCATION` / `BUREAUCRACY` / `PROFESSIONAL_ARMY` 等科技 | 民主/共和：`authority -0.002`、`openness +0.001`；专制/封建：`authority +0.002`；教育/哲学：`openness +0.001`；职业军/军事科技：`martial +0.002` | `PoliticsState.gov_type`、`TechState.owned`、`PoliticsSystem::update_government()`、`TechSystem::update_technology()` | `CultureDriftSystem::apply_institution_pressure()` 读取 `Kingdom.politics.gov_type` 与 `Kingdom.tech.owned`；政体/科技仍由 `PoliticsSystem.cpp` / `TechSystem.cpp` 更新 |
| C8 | 宗教主导 | 官方宗教的 `hierarchy` / `exclusivity` 高，或官方宗教为 `HUMANIST` | 高教阶/高排他：`authority +0.001`、`community +0.001`、`openness -0.001`；人文主义：`openness +0.002`、`authority -0.001` | `PoliticsState.religion_type`、未来 `Kingdom.official_religion_id`、`ReligionInstance.doctrine` | `CultureDriftSystem::apply_religion_pressure()` 读取 `PoliticsState.religion_type`；阶段 A 后改为读取 `official_religion_id` 对应的 `ReligionInstance.doctrine`；宗教更新仍在 `PoliticsSystem.cpp::update_religion()` 与后续 `ReligionSystem.cpp` |

补充规则：

- 同一 tick 中，同一维度最多累加 3 条规则；超过 3 条按绝对值从大到小取前 3 条，避免“事件越多越极端”。
- 每条规则都必须是**幂等**的：同一 tick 重复调用不会重复累加；用 `(kingdom_id, turn, rule_id)` 去重。
- 规则不得消耗 `global_rng`；如需随机抖动，使用 `CultureRng`（见第 7 节）。

---

## 4. 漂移速率与理由

### 4.1 为什么是每 10 回合，而不是每回合

- 当前主循环已经是逐回合调用大量系统；每回合漂移会让 4 维文化在 50 回合内快速翻转，历史感变差。
- 每 10 回合一次，500 回合只有 50 次 tick，便于统计和调试。
- 与现有 `CULTURE_SPREAD_INTERVAL = 5` 解耦：传播可以每 5 回合，语义漂移每 10 回合。

### 4.2 具体数值

| 项目 | 数值 | 理由 |
|---|---|---|
| 单规则单维 | `±0.003 / tick` | 50 次 tick 最大 0.15；单一长期因素能改变社会，但不会一代人内翻转 |
| 单维单 tick 上限 | `±0.009` | 最多 3 条规则叠加；防止灾难+战争+宗教同时把维度打穿 |
| 文化范围 | `[0.1, 0.9]` | 避免永远极端化，也给后续事件留空间 |
| 年度回归 | `0.002 / 年` | 500 回合约 41 年，累计回归约 0.08；既保留传统，又防止永久锁死 |

### 4.3 公式

```text
raw[c] = Σ rule_delta[c]
delta[c] = clamp(raw[c], -0.009, +0.009)
value[c] = clamp(value[c] + delta[c], 0.1, 0.9)
```

年度回归单独执行：

```text
value[c] += (0.5 - value[c]) * 0.002
value[c] = clamp(value[c], 0.1, 0.9)
```

---

## 5. 回归中值

- 文化每**年**向 `0.5` 回归 `0.002`。
- 回归发生在 `Simulation.cpp` 现有 `current_month == 0` 分支中；当前代码对城市使用 `0.001`，对无城市王国的官方文化使用 `0.01`。
- 后续统一为 `0.002`，但必须放在 `CIV_SEMANTIC_CULTURE=1` 后面；关闭时保留现有数值，避免 golden 变化。
- 回归不是“遗忘”，而是“极端文化需要持续事件支撑”；长期没有战争、贸易、灾难的社会会缓慢回到中间值。

---

## 6. 初始值

### 6.1 核心原则

新王国的文化初始值来自三层，优先级从低到高：

1. **基础值**：`0.5, 0.5, 0.5, 0.5`
2. **地理 / 科技基线**：按首都位置和初始科技加偏置
3. **命名文化覆盖**：`CultureData::assign_initial_culture()` 成功时，直接覆盖 4 维

### 6.2 地理基线

数据源：`WorldData` 的 `LAYER_BIOME`、`LAYER_ELEVATION`、`LAYER_DIST_OCEAN`、`LAYER_ARIDITY`、`LAYER_NPP`；入口在 `KingdomFactory.cpp::create_kingdom()`。

| 地理条件 | 维度变化 |
|---|---|
| 沿海 / 低 `LAYER_DIST_OCEAN` | `openness +0.05`、`martial +0.02`、`community -0.01` |
| 高地 / 高 `LAYER_ELEVATION` | `authority +0.05`、`community +0.03`、`openness -0.03` |
| 干旱 / 高 `LAYER_ARIDITY` | `martial +0.05`、`community +0.02`、`openness -0.02` |
| 肥沃 / 高 `LAYER_NPP` | `community +0.05`、`authority +0.03` |
| 森林 biome | `community +0.04`、`openness -0.02`、`martial -0.02` |
| 草原 biome | `martial +0.04`、`openness +0.02` |

所有偏置相加后 clamp 到 `[0.1, 0.9]`。这些权重是首版默认值，后续用统计脚本校准。

### 6.3 初始科技基线

| 科技 | 维度变化 |
|---|---|
| `TRIBAL_WARRIORS` / `BRONZE_WEAPONS` | `martial +0.02` |
| `WRITING` / `PHILOSOPHY` / `EDUCATION` | `openness +0.02`、`authority -0.01` |
| `MONOTHEISM` | `authority +0.02`、`community +0.01` |

### 6.4 种族问题

当前核心 `civsim` **没有 `Person.race` 或 `Kingdom.race` 字段**；`mods/legend_of_the_unnamed/races.txt` 只服务下游 RPG，不会被 `civsim` 自动加载。

因此本阶段：

- 核心初始值只使用地理 + 科技 + 命名文化。
- 种族基线不进入核心实现。
- 如果未来需要“种族文化基线”，应通过 `CultureData` 增加 `race_id` / `initial_bias`，或给 `Kingdom` 增加显式 `race_key`；不要假装当前已有种族字段。

### 6.5 新城市与叛乱

- 新城市：`CultureWeightSystem::initialize_new_settlement_culture()` 继续复制最近城市 + 确定性噪声；之后 clamp `[0.1, 0.9]`。
- 叛乱建国：`KingdomFactory.cpp::create_kingdom_from_rebellion()` 继续使用 `moved.local_culture`，并继承母国 `culture.key`。
- 分裂建国：`ActionExecutor.cpp::execute_secede()` 继续使用 `moved.local_culture`，并继承母国 `culture.key`。

---

## 7. 实现位置与调用顺序

### 7.1 新增文件

```text
Civilization/CultureDriftSystem.h
Civilization/CultureDriftSystem.cpp
```

职责：

- 收集本 tick 的规则信号
- 计算每维原始增量
- 应用上限、范围限制、回归
- 输出调试 trace（仅 `CIV_CULTURE_TRACE=1`）

### 7.2 调用顺序

在 `Civilization/Simulation.cpp::run_simulation()` 中：

```text
每个 turn:
  ...
  if (turn % CULTURE_SPREAD_INTERVAL == 0)
      spread_culture(...)
  if (CIV_SEMANTIC_CULTURE && turn % CULTURE_DRIFT_INTERVAL == 0)
      CultureDriftSystem::process_turn(ctx, kingdoms, turn)
  CulturalWorkSystem::process_turn(...)
  ...
```

建议放在 `spread_culture()` 之后，这样本 tick 的文化传播已经完成，漂移读取的是较新的文化分布。

### 7.3 数据流

```text
WarSystem / TradeSystem / EventSystem / CulturalWorkSystem / PoliticsSystem / TechSystem
        ↓ 只读状态
CultureDriftSystem::collect_signals()
        ↓
CultureDriftSystem::apply_delta()
        ↓
Kingdom.culture.values / Settlement.local_culture
        ↓
CultureWeightSystem::recompute_official()
```

### 7.4 随机性

- 文化漂移默认**不使用随机数**，只使用确定性事件信号。
- 如果未来需要“地方变体抖动”，使用独立 `CultureRng`：
  - `seed = SplitMix64(sim_seed ^ turn ^ kingdom_id ^ rule_id)`
  - 不消耗 `ctx.global_rng`，避免影响非文化系统。

---

## 8. 开关、兼容与验收

### 8.1 开关

```text
CIV_SEMANTIC_CULTURE=1   # 启用语义漂移；默认关闭
CIV_CULTURE_TRACE=1      # 输出文化漂移 trace；默认关闭
```

关闭时：

- 不调用 `CultureDriftSystem`
- 不改变现有 `spread_culture`、年度回归、命名文化覆盖
- golden 必须保持不变

### 8.2 测试契约（后续 A 阶段实现）

- 4 维始终在 `[0.1, 0.9]`
- 单 tick 单维变化不超过 `±0.009`
- 长期战争下 `martial` 单调上升（在无其他反向规则时）
- 长期商路繁荣下 `openness` 上升、`martial` 下降
- 关闭开关时输出与当前 golden 一致
- 同 seed 两次运行，文化 trace 完全一致

---

## 9. 未决问题

1. 地理基线权重是否要按 `WorldData` 的实际 biome 枚举值再细化？
2. 是否允许 `authority` 受政体影响，还是只受“官僚科技 + 宗教”影响？
3. 文化 4 维的语义是否冻结为本文档版本？如果冻结，现有 `Civilization/data/cultures.txt` 的 6 个文化需要按新语义重新调值。
4. 是否要把“种族”作为核心字段引入，还是继续只由 mod 的 `CultureData` 表达？
