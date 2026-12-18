# 宗教六维教义与涌现契约（FR-5A0）

状态：**冻结草案，等待用户审阅**  
适用版本：`3.4.0.0+`  
范围：只定义语义、数值约定、漂移规则和后续实现路径；本文件不修改任何 C++ 代码，不改变 golden。

---

## 0. 一页结论

宗教使用 6 个连续教义维度，统一归一化到 `0.0 ~ 1.0`，运行时限制在 `[0.1, 0.9]`：

| 维度 | 低值 `0.0` | 高值 `1.0` |
|---|---|---|
| `transcendence` | 内在、自然神、祖先 | 超越性、唯一神、彼岸 |
| `exclusivity` | 多元、融合、宽容 | 排他、唯一正统 |
| `hierarchy` | 平权、共同体自治 | 教阶、教会、祭司等级 |
| `militancy` | 和平、不杀生 | 圣战、护教、尚武 |
| `asceticism` | 入世、享乐、世俗 | 禁欲、苦修、出世 |
| `proselytism` | 族群宗教、血缘 | 普世传教、劝皈 |

统一约定：

- **漂移 tick**：每 10 回合一次，`RELIGION_DRIFT_INTERVAL = 10`。
- **单规则强度**：每个触发规则每 tick 对单维施加 `±0.002`。
- **单维预算**：每个 tick 单维总变化限制在 `±0.006`，宗教教义比文化更“粘”。
- **回归中值**：每年向 `0.5` 回归 `0.003`；年判定为 `turn % 4 == 0`，等价于现有 `Simulation.cpp` 的 `current_month == 0`。
- **范围限制**：初始化、漂移、分裂、改革、合并后都 clamp 到 `[0.1, 0.9]`。
- **特性开关**：`CIV_EMERGENT_RELIGIONS=1`；默认关闭，关闭时保持现有 4 教与 golden。
- **身份原则**：`religion_id` 是身份，`family` 只是阶段 A 的机制模板，`doctrine` 是真正的教义。

> 年判定说明：现有 `Simulation.cpp` 使用 `int total_months = turn * 3; int current_month = total_months % 12; if (current_month == 0)`，即 1 回合 = 3 个月、4 回合 = 1 年。等价写法是 `turn % 4 == 0`。旧文档误写成 12 回合取模，本次已修正；现有代码没有年判定偏差。
>
> 本文件定义的是后续 `ReligionSystem` / `ReligionData` / `ReligionInstance` 的契约。
> 当前代码只有 `ReligionType` 四枚举和城市份额，没有教义向量、没有宗教实例、没有原型匹配。

### 0.1 冻结与校准政策

本次冻结的是：

- **语义**：宗教 6 维的定义、方向和边界。
- **初值**：`0.003 / 年` 回归、`±0.002 / tick` 单规则、`±0.006 / tick` 单维上限、`match_radius = 0.16`、`schism_radius = 0.22`、`reform_radius = 0.30`、`archetype_drift_radius = 0.24`。

A2 统计脚本跑完后，如果发现初值不合理（例如 coverage 只有 20%），**允许调整**，但必须：

- 调整记录在 A2 报告中；
- 说明调整理由和影响范围；
- 重新跑 3 seed 验收；
- 不得在代码里静默改常量。

A2 调整后的值才是“最终冻结值”。本次冻结的初值作为 **baseline 对照**，用于判断 A2 的调整是否真的必要。

---

## 1. 维度定义

### 1.1 `transcendence`：超越 ↔ 内在

衡量宗教把神圣放在“彼岸”还是“此岸”。

低值：神圣内在于自然、祖先、土地、火、树、河流、城邦守护神；宗教与日常生活、季节、血缘紧密结合。

高值：神圣超越世界，强调唯一神、彼岸、救赎、灵魂、末世和超越性的道德律令。

历史例子：

- 低值：自然崇拜、祖先祭祀、地方守护神、万物有灵。
- 高值：超越性一神教、救赎宗教、末世论宗教。

边界：

- `transcendence` 不是“虔诚程度”。
- 一个低超越性宗教可以非常虔诚；一个高超越性宗教也可以很世俗化。

### 1.2 `exclusivity`：排他 ↔ 多元

衡量宗教对“其他信仰”的容忍和正统要求。

低值：多神并存、融合、地方神互认、仪式可借用；改宗不是零和。

高值：唯一正统、异端不可容忍、排他性救赎、经典解释权集中。

历史例子：

- 低值：多神教帝国、港口混合信仰、民间宗教融合。
- 高值：排他性一神教、严格正统教会、宗教革命政权。

边界：

- `exclusivity` 不是“暴力程度”；暴力由 `militancy` 表达。
- 高排他 + 低尚武 = 教义上不容忍，但未必发动圣战。
- 低排他 + 高尚武 = 可能是掠夺性的多神帝国。

### 1.3 `hierarchy`：教阶 ↔ 平权

衡量宗教的组织程度和权力集中程度。

低值：地方共同体、家庭祭祀、游方先知、无固定神职、平权集会。

高值：主教制、教阶、修会、经典考试、中央教廷、祭司等级。

历史例子：

- 低值：部落祭祀、地方教团、隐修者网络。
- 高值：国教教会、教廷、祭司官僚、修会体系。

边界：

- `hierarchy` 不是“政治权力”；政治权力由 `clergy_power` 和政体表达。
- 高教阶宗教可以反对国王，也可以被国王控制。

### 1.4 `militancy`：圣战 ↔ 和平

衡量宗教对暴力的正当化程度。

低值：不杀生、和平主义、非暴力抵抗、避世。

高值：圣战、护教、宗教战争、殉道、以暴力净化世界。

历史例子：

- 低值：和平主义教派、隐修传统、商路宗教。
- 高值：圣战传统、军事修会、护教民兵。

边界：

- `militancy` 不是“军事实力”。
- 高尚武宗教可以没有军队；低尚武宗教可以拥有国家军队。
- 宗教战争是否爆发还取决于 `exclusivity`、政治关系和战争类型分类。

### 1.5 `asceticism`：禁欲 ↔ 入世

衡量宗教对肉体、享乐、财富和世俗生活的态度。

低值：入世、享乐、节庆、酒色、财富肯定、世俗生活正当化。

高值：禁欲、苦修、斋戒、独身、贫困誓言、出世。

历史例子：

- 低值：丰产祭、酒神节、商业城市宗教、世俗化国教。
- 高值：苦修教团、隐修院、末世苦行运动。

边界：

- `asceticism` 不是“道德水平”。
- 高禁欲可能带来知识保存和慈善，也可能带来压抑和极端主义。
- 低禁欲可能带来艺术繁荣，也可能带来教会腐败。

### 1.6 `proselytism`：传教 ↔ 族群

衡量宗教是“血缘/族群宗教”还是“普世传教宗教”。

低值：出生即信、族群绑定、不主动劝皈、地方神只保护本地人。

高值：普世真理、主动传教、跨族群改宗、经典翻译、传教士网络。

历史例子：

- 低值：祖先崇拜、城邦守护神、部落宗教。
- 高值：普世一神教、佛教式传教、革命性意识形态宗教。

边界：

- `proselytism` 不是“扩张性”。
- 高传教可以和平，也可以伴随殖民。
- 低传教可以稳定，也可以因为无法整合移民而冲突。

---

## 2. 数值约定

- 所有维度都是 `double`，名义范围 `0.0 ~ 1.0`。
- 运行时有效范围 `[0.1, 0.9]`；初始化、漂移、分裂、改革、合并后都 clamp。
- 距离使用**加权 L1**：

```text
distance(a, b) = Σ w[i] * |a[i] - b[i]| / Σ w[i]
```

首版权重全部为 `1.0`；后续由统计脚本校准，但权重必须版本化，不能悄悄改。

- `match_radius` 是“命名半径”，不是“分裂半径”。
- `schism_radius` 是“从母宗教出生教义偏离到触发分裂的半径”。
- `reform_radius` 是“重大改革半径”，大于 `schism_radius`。
- `family` 是 `ReligionType`，阶段 A 只用于旧机制模板；身份必须用 `religion_id`。

---

## 3. 漂移规则表

实现约定：

- 新增 `Civilization/ReligionSystem.h/.cpp`。
- 入口：`ReligionSystem::process_doctrine_drift(GameContext&, std::vector<Kingdom>&, int turn)`。
- 调用位置：`Civilization/Simulation.cpp::run_simulation()` 主循环内，`update_trade()` / `process_wars()` / `apply_disasters()` 之后，`HistoryExporter::capture_turn()` 之前；每 `RELIGION_DRIFT_INTERVAL = 10` 回合调用一次。
- 漂移对象是 `ReligionInstance.doctrine`，不是每个城市独立漂移。
- 每个宗教实例的漂移信号，来自其**信徒加权**的王国/城市聚合；没有信徒的实例不漂移。
- 规则只读状态；改宗、战争、分裂等副作用由 `ReligionSystem` 的其他函数显式执行。

| ID | 事件 / 信号 | 触发条件 | 维度变化（每 tick） | 数据源 / 触发系统 | C++ 实现路径 |
|---|---|---|---|---|---|
| R1 | 长期战争 | 信徒王国中至少一个处于战争，且 `war.timer >= 3` 或战争持续 `>= 20` 回合 | `militancy +0.002`、`exclusivity +0.001`、`proselytism +0.001`、`asceticism +0.001` | `Kingdom.war`、`ctx.warMatrix`、`ctx.warStateMatrix`、`WarSystem` | `ReligionSystem::apply_war_pressure()` 读取 `WarQueryAdapter::is_at_war()` 与 `Kingdom.war.timer`；在 `Simulation.cpp` 的 drift tick 调用 |
| R2 | 商路繁荣 | 信徒王国境内活跃 `TradeRoute` 总 `wealth` 超过阈值，或最近 20 回合贸易收入上升 | `exclusivity -0.002`、`proselytism +0.002`、`asceticism -0.001` | `ctx.trade_routes`、`TradeSystem::update_trade()` | `ReligionSystem::apply_trade_pressure()` 遍历 `ctx.trade_routes`，按城市归属聚合到宗教实例；`TradeSystem.cpp` 继续负责商路生成与收益 |
| R3 | 大瘟疫 / 大饥荒 | 信徒城市 `plague_timer > 0`，或 `Kingdom.population.food` 低于需求，或最近 20 回合有 `EventType::DISASTER` | `asceticism +0.002`、`transcendence +0.002`、`militancy -0.001`、`proselytism -0.001` | `PopulationState.plague_timer`、`Kingdom.population`、`EventSystem::apply_settlement_plague_wave()`、`EventSystem::apply_disasters()` | `ReligionSystem::apply_disaster_pressure()` 读取人口/瘟疫字段与 `ctx.globalEventLog` 的灾难事件；灾难仍由 `EventSystem.cpp` 执行 |
| R4 | 人文主义 / 理性科技 | 信徒王国拥有 `RENAISSANCE_HUMANISM`，或同时拥有 `PHILOSOPHY` + `LOGIC` + `EDUCATION` | `transcendence -0.002`、`hierarchy -0.002`、`exclusivity -0.002`、`proselytism +0.001` | `TechState.owned`、`TechSystem::update_technology()` | `ReligionSystem::apply_tech_pressure()` 读取 `Kingdom.tech.owned`；科技仍由 `TechSystem.cpp` 更新 |
| R5 | 教阶自我强化 | 宗教实例 `hierarchy > 0.6`，或信徒王国 `clergy_power > 45` | `hierarchy +0.001`、`transcendence +0.002`、`asceticism +0.001`、`exclusivity +0.001` | `ReligionInstance.doctrine[hierarchy]`、`PoliticsState.clergy_power`、`PoliticsSystem::update_classes()` | `ReligionSystem::apply_internal_logic()` 读取实例教义与 `clergy_power`；`PoliticsSystem.cpp` 继续更新阶级权力 |
| R6 | 经文 / 文化作品 | 最近 20 回合有 `WorkType::SCRIPTURE` 创作或传播，且 `cultural_weight >= 30` | `exclusivity +0.002`、`hierarchy +0.002`、`proselytism +0.002`、`militancy +0.001` | `ctx.cultural_works`、`CulturalWorkSystem::process_turn()` | `ReligionSystem::apply_scripture_pressure()` 遍历 `ctx.cultural_works`，按 `origin_religion` / `origin_culture_key` 归属；作品系统仍由 `CulturalWorkSystem.cpp` 维护 |
| R7 | 宗教战争胜利 / 征服 | 最近 20 回合有 `EventType::RELIGIOUS` 的胜利事件，或宗教战争类型 `WarType::RELIGIOUS` 的战胜方 | `militancy +0.002`、`exclusivity +0.002`、`proselytism +0.001` | `ctx.globalEventLog`、`WarSystem::classify_war_type()`、`WarType::RELIGIOUS`、`warStateMatrix` | `ReligionSystem::apply_war_victory_pressure()` 读取战争事件与 `warStateMatrix`；战争分类仍由 `WarSystem.cpp` 产生 |
| R8 | 长期和平 | 信徒王国连续 `>= 40` 回合没有战争 | `militancy -0.002`、`asceticism +0.001`、`hierarchy +0.001` | `ctx.warMatrix`、`WarState`、`WarSystem` | `ReligionSystem::apply_peace_pressure()` 读取 `ctx.warMatrix` 与 `WarState` 的持续时间；战争状态仍由 `WarSystem.cpp` 维护 |
| R9 | 迁徙 / 商路离散社群 | 最近 20 回合有 `EventType::MIGRATION`，或信徒城市有跨文化商路 | `proselytism +0.002`、`exclusivity -0.002`、`hierarchy -0.001` | `EventType::MIGRATION`、`process_climate_refugees()`、`ctx.trade_routes` | `ReligionSystem::apply_diaspora_pressure()` 读取迁徙事件与商路；迁徙仍由 `Simulation.cpp::process_climate_refugees()` 处理 |
| R10 | 教士权力上升 | 信徒王国 `clergy_power > 55`，且 `hierarchy > 0.4` | `hierarchy +0.002`、`transcendence +0.001`、`asceticism +0.001` | `PoliticsState.clergy_power`、`PoliticsSystem::update_classes()` | `ReligionSystem::apply_clergy_pressure()` 读取 `clergy_power`；阶级更新仍在 `PoliticsSystem.cpp` |

补充规则：

- 同一 tick 中，同一维度最多累加 4 条规则；超过 4 条按绝对值从大到小取前 4 条。虽然当前宗教规则没有 C7a/C7b 这种拆分，但统一为 4 条上限，给后续规则拆分和“战争+灾难+经文+教阶”四信号叠加留余量。
- 每条规则使用 `(religion_id, turn, rule_id)` 去重。
- 规则不得消耗 `global_rng`；宗教随机性走 `ReligionRng`。
- 漂移后如果 `distance(current, birth_doctrine) >= schism_radius`，进入分裂检查，不立即改名。

---

## 4. 漂移速率与理由

### 4.1 为什么是每 10 回合

- 宗教教义比文化更“粘”；每回合漂移会让宗教在几十回合内变成另一个宗教。
- 每 10 回合一次，500 回合只有 50 次 tick；足够形成分裂，又不会让历史失去连续性。
- 与 `RELIGION_DRIFT_INTERVAL = 10` 统一，便于统计脚本按 tick 聚合。

### 4.2 具体数值

| 项目 | 数值 | 理由 |
|---|---|---|
| 单规则单维 | `±0.002 / tick` | 50 次 tick 最大 0.10；单一因素不会瞬间改造宗教 |
| 单维单 tick 上限 | `±0.006` | 最多 4 条规则叠加；避免灾难+战争+经文+教阶同时打穿 |
| 宗教范围 | `[0.1, 0.9]` | 避免永远极端化，也给分裂/改革留空间 |
| 年度回归 | `0.003 / 年` | 500 回合 = 125 年；对 0.4 的极端偏差累计回归约 0.12；比 Culture 慢，但仍能有效回归 |

### 4.3 公式

```text
raw[c] = Σ rule_delta[c]
delta[c] = clamp(raw[c], -0.006, +0.006)
value[c] = clamp(value[c] + delta[c], 0.1, 0.9)
```

年度回归：

```text
value[c] += (0.5 - value[c]) * 0.003
value[c] = clamp(value[c], 0.1, 0.9)
```

系数从 `0.001` 提高到 `0.003` 的理由：系数偏小会让极端宗教永久锁定，违背“极端需要持续事件支撑”的设计意图；`0.003` 在 125 年内对 0.4 偏差产生约 0.12 的回归，比 Culture 的 `0.005` 慢，但仍能有效回落。

---

## 5. 新宗教诞生与初始化

### 5.1 三种诞生方式

| 方式 | 触发 | 初始化 | 命名 |
|---|---|---|---|
| 独立诞生 | 世界生成、边疆孤立、商路混合、先知事件 | 从本地文化 + 地理 + 事件种子生成，不直接复制原型 | 匹配原型则用原型名，否则生成新名 |
| 分裂 / 异端 | 偏离母宗教出生教义超过 `schism_radius` | 继承母宗教当前教义 + 每维 `±0.05` 偏移 | `母名·副名` |
| 宗教改革 | 偏离超过 `reform_radius`，或重大政治/技术事件 | 继承母宗教 + 3 个维度 `±0.10` 偏移，允许重置 `hierarchy` | `母名·改革宗` 或新名 |

`archetype_id` 固定性约定：

- **主宗教**的 `archetype_id` 一旦匹配就固定；主宗教的 `name` 和 `archetype_id` 在非分裂/改革事件中不因漂移而改变。
- **分裂/改革产生的子宗教**不继承 `archetype_id`；子宗教在出生时重新匹配，可能匹配到同一原型、新原型，也可能不匹配。
- 子宗教的名称仍使用 `母名·副名`；副名取法见 8.3。

### 5.2 独立诞生初始化

```text
base = 本地城市文化映射到 6 维
     + 地理偏置
     + 初始科技偏置
     + ReligionRng 小抖动（每维 ±0.03）
clamp [0.1, 0.9]
```

文化到宗教的初始映射是**弱映射**，不是硬绑定：

| 文化维度 | 宗教维度倾向 |
|---|---|
| `authority` 高 | `hierarchy +` |
| `community` 高 | `proselytism +`、`exclusivity +` |
| `openness` 高 | `exclusivity -`、`proselytism +` |
| `martial` 高 | `militancy +` |

映射系数首版为 `0.10`，即 `religion = 0.5 + (culture - 0.5) * 0.10`，再叠加地理/科技/抖动。  
这样文化影响宗教，但不会决定宗教。

### 5.3 分裂初始化

```text
child.doctrine[c] = parent.doctrine[c] + offset[c]
offset[c] ∈ [-0.05, +0.05]
至少 2 个维度 |offset| >= 0.03
clamp [0.1, 0.9]
```

偏移方向由分裂原因决定：

| 分裂原因 | 偏移倾向 |
|---|---|
| 教义争论 | `exclusivity +`、`hierarchy +` |
| 苦修运动 | `asceticism +`、`transcendence +` |
| 世俗化 | `asceticism -`、`transcendence -` |
| 战争失败 | `militancy -` 或 `militancy +`（复兴/复仇二选一） |
| 商路融合 | `exclusivity -`、`proselytism +` |

### 5.4 改革初始化

```text
child.doctrine = parent.doctrine
选择 3 个维度，每维 ±0.10
允许 hierarchy 重置到 [0.2, 0.5]（如果改革是“去教阶化”）
clamp [0.1, 0.9]
```

---

## 6. 分裂阈值

### 6.1 四个半径

| 半径 | 初值 | 含义 |
|---|---|---|
| `match_radius` | `0.16` | 出生时与原型匹配、获得原型名的半径 |
| `archetype_drift_radius` | `0.24` | 已匹配原型的宗教偏离原型超过此值时，不立即改名；只在分裂/改革时重新评估 |
| `schism_radius` | `0.22` | 与母宗教**出生教义**的加权 L1 距离达到此值，进入分裂检查 |
| `reform_radius` | `0.30` | 与母宗教出生教义距离达到此值，允许重大改革 |

### 6.2 分裂判定

```text
distance = weighted_l1(current.doctrine, parent.birth_doctrine)
if distance >= schism_radius:
    schism_pressure += 1
else:
    schism_pressure = max(0, schism_pressure - 1)

if schism_pressure >= SCHISM_SUSTAIN_TICKS (20 ticks = 200 回合):
    if followers >= max(500, world_population * 0.01):
        spawn child religion
```

补充：

- `schism_radius` 是“偏离母宗教出生教义”，不是“偏离用户原型”。
- 主宗教的 `archetype_id` 一旦匹配就固定；偏离原型超过 `archetype_drift_radius = 0.24` 时，不立即改名，只在分裂/改革时重新评估。
- 主宗教的 `name` 和 `archetype_id` 在非分裂/改革事件中不因漂移而改变。
- 分裂/改革产生的子宗教继承 `parent_id`，但**不继承** `archetype_id`；子宗教在出生时重新匹配，可能匹配到同一原型、新原型，也可能不匹配。

---

## 7. 五个初始原型

以下原型用于首版测试和统计脚本校准。所有 `match_radius` 初值 `0.16`。

| id | 名字 | family | transcendence | exclusivity | hierarchy | militancy | asceticism | proselytism | traits |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---|
| `dawnfire` | 晨曦火教 | `MONOTHEIST` | 0.88 | 0.82 | 0.55 | 0.72 | 0.45 | 0.85 | 唯一神、火葬、末世论、传教 |
| `voidwalkers` | 虚空行者 | `PAGAN` | 0.78 | 0.25 | 0.20 | 0.15 | 0.85 | 0.20 | 虚空冥想、苦修、静默、祖先 |
| `old_oak` | 古橡教团 | `PAGAN` | 0.22 | 0.20 | 0.25 | 0.15 | 0.35 | 0.15 | 古树、自然节律、地方祭坛、血缘 |
| `reason_seekers` | 求真会 | `HUMANIST` | 0.18 | 0.35 | 0.30 | 0.12 | 0.30 | 0.65 | 理性、辩论、教育、怀疑 |
| `eternal_flame` | 永恒之火 | `POLYTHEIST` | 0.65 | 0.55 | 0.70 | 0.60 | 0.50 | 0.55 | 火祭、祭司等级、护教、多神 |

### 7.1 原型被用户修改时，已有实例不变

如果用户修改 `religions.txt` 中某个原型的 `values`（例如把 `dawnfire` 的 `transcendence` 从 `0.88` 改为 `0.80`），**已匹配该原型的实例的 `name` 和 `archetype_id` 不改变**。

规则：

- 只有**新诞生**的实例用新原型的 `values` 做匹配。
- 已有实例保留其 `name`、`archetype_id` 和当前 `doctrine`；不会因为原型表变化而重新命名或重新归类。
- 如果已有实例在分裂/改革时重新匹配，才使用当前版本的 `religions.txt`。
- 理由：**历史稳定性优先于原型更新**。否则用户改一个数字，整部世界史里的宗教名字都会变，破坏可追溯性。

设计意图：

- `dawnfire` 与 `eternal_flame` 都偏高超越性，但 `family` 不同，用于测试“跨 family 圣战”。
- `dawnfire` 与一个未来 `MONOTHEIST` 原型可以测试“同 family 不同 religion_id 的圣战/同教相残”。
- `voidwalkers` 与 `old_oak` 都是 `PAGAN`，但一个苦修、一个自然，用于测试同 family 内部差异。
- `reason_seekers` 是人文主义基线，用于测试 `transcendence` 下降和 `exclusivity` 下降。

---

## 8. 命名规则

### 8.1 匹配到原型

```text
if distance(instance.doctrine, archetype.values) <= archetype.match_radius
   and nearest_margin >= match_margin:
       instance.archetype_id = archetype.id
       instance.name = archetype.name
```

`match_margin` 初值 `0.04`：最近原型与第二近原型的距离差必须足够大，避免歧义命名。

### 8.2 未匹配

未匹配时使用**新建的宗教词根文件**，不要复用 `data/narrative.txt`：

```text
Civilization/data/religion_names.txt
```

理由：

- `narrative.txt` 是叙事语法/句式，不是专名池。
- 宗教名需要自己的词根、后缀和禁忌，避免和城市名/事件名混淆。
- mod 可以通过 `CIV_RELIGION_NAMES_PATH` 覆盖。

建议格式：

```ini
[roots]
灰烬
静默
晨曦
虚空
古橡
...

[epithets]
北地
海畔
高地
...

[suffixes]
之约
之道
之环
之书
之焰
...
```

生成规则：

```text
name = root + suffix
```

如果 `root + suffix` 重复，追加 `epithet`：

```text
name = epithet + root + suffix
```

### 8.3 匹配到但同原型已有实例

使用：

```text
主名·副名
```

副名优先级：

1. 发源地/地区：`晨曦火教·北地支`
2. 分裂/改革类型：`晨曦火教·苦修派`、`晨曦火教·改革宗`
3. 教义标签：`晨曦火教·末世派`
4. 确定性序号：`晨曦火教·第二支`

副名的“发源地”取法：

```text
1. origin_city_id >= 0 且有 city.name → 用 city.name
2. 否则 origin_kingdom_id >= 0 → 用 kingdom.name
3. 否则 → "第 N 支"（N = 该原型下已有实例数 + 1）
```

原则：**名字一旦生成就固定**，不因后续教义漂移自动改名。  
改名只发生在分裂/改革/合并事件，并写入世界史。

---

## 9. 实现位置与调用顺序

### 9.1 新增文件

```text
Civilization/ReligionData.h
Civilization/ReligionData.cpp          # 原型加载、校验、匹配
Civilization/ReligionSystem.h
Civilization/ReligionSystem.cpp        # 实例生命周期、漂移、分裂、命名
Civilization/ReligionNameGenerator.h
Civilization/ReligionNameGenerator.cpp # 未匹配名称生成
Civilization/data/religions.txt
Civilization/data/religion_names.txt
```

### 9.2 数据结构

```cpp
struct ReligionInstance {
    int id;                          // ctx.next_religion_id++
    std::string name;
    std::string archetype_id;        // 可为空
    ReligionType family;             // 阶段 A 机制模板
    std::array<double, 6> doctrine;
    std::array<double, 6> birth_doctrine;
    int parent_id = -1;
    int born_turn = -1;
    int founder_person_id = -1;
    int origin_city_id = -1;
    int origin_kingdom_id = -1;
    bool is_heresy = false;
    bool is_reform = false;
};
```

阶段 A 新增身份字段：

```cpp
Kingdom.official_religion_id;
Settlement.dominant_religion_id;
Person.religion_id;
```

`local_religions` 暂时保留 `std::map<ReligionType, double>`；阶段 B 再改为 `std::map<std::string, double> local_faiths`。

### 9.3 调用顺序

在 `Civilization/Simulation.cpp::run_simulation()` 中：

```text
每个 turn:
  ...
  update_trade(...)
  process_wars(...)
  process_sieges(...)
  process_occupations(...)
  ...
  if (CIV_EMERGENT_RELIGIONS && turn % RELIGION_DRIFT_INTERVAL == 0)
      ReligionSystem::process_doctrine_drift(ctx, kingdoms, turn)
  ...
  HistoryExporter::capture_turn(ctx, kingdoms, turn)
```

漂移读取的是本回合战争、贸易、灾难之后的状态；分裂/改革事件在 drift 内生成，并写入 `ctx.globalEventLog`。

### 9.4 随机性

使用 `ReligionRng`：

```text
seed = SplitMix64(
    sim_seed
  ^ (uint64_t)turn * 0x9E3779B97F4A7C15
  ^ (uint64_t)religion_id
  ^ (uint64_t)event_tag
)
```

- 选择 **SplitMix64**，不用 FNV-1a 作为主 RNG。
- 理由：SplitMix64 雪崩效果好、实现简单、无第三方依赖，适合从少量种子派生大量独立流；FNV-1a 更适合字符串短哈希，不适合作为序列 RNG。
- 如果需要对 `archetype_id` 字符串做哈希，可以先用 FNV-1a 得到 64 位，再喂给 SplitMix64。
- `ReligionRng` **不得消耗 `ctx.global_rng`**，否则开关一开就会扰动整个世界轨迹，bisect 会失真。

### 9.5 Schema 影响

当前 `kSnapshotSchemaVersion = 39`（`Civilization/contracts/ISerializable.h:18`）。

本方案新增：

- `ReligionInstance` 表（`religion_id`、`name`、`archetype_id`、`family`、`doctrine`、`birth_doctrine`、`parent_id`、`born_turn`、`founder_person_id`、`origin_city_id`、`origin_kingdom_id`、`is_heresy`、`is_reform`）
- `ctx.next_religion_id`
- `Kingdom.official_religion_id`
- `Settlement.dominant_religion_id`
- `Person.religion_id`

因此 Religion 文档自身需要 **schema +1 或 +2**：

- 如果 `ReligionInstance` 表与身份字段一次性落地：从 39 到 **40**。
- 如果拆成“实例表”和“身份字段/索引”两次迁移：从 39 到 **41**。
- 如果先落 Culture（39 → 40），再落 Religion：Religion 至少到 **41**。

旧快照读取时：

- 没有 `ReligionInstance` 表 → 按旧 `ReligionType` 生成 4 个兼容实例。
- 没有 `official_religion_id` / `dominant_religion_id` / `person.religion_id` → 用旧 `religion_type` 映射到兼容实例。
- `next_religion_id` 从已加载实例的最大 id + 1 继续。

---

## 10. 关键决策

### 10.1 `ReligionRng` 使用 SplitMix64

决定：**SplitMix64**。

理由：

- 分布均匀，雪崩效果好。
- 纯整数实现，无第三方库。
- 适合 `seed + counter` 派生独立流。
- 便于测试“同 seed 同结果”。

### 10.2 `religion_id` 分配

决定：**单调递增整数**。

```cpp
int id = ctx.next_religion_id++;
```

不使用 RNG。理由：

- 避免循环依赖（RNG 需要 id，id 又需要 RNG）。
- 快照、调试、日志都稳定。
- 同一 seed 下，创建顺序确定，id 就确定。

`GameContext` 需要新增 `int next_religion_id = 0;`，并加入快照序列化。

### 10.3 名称生成

决定：

- 匹配原型：用原型名。
- 未匹配：用 `Civilization/data/religion_names.txt`，由 `ReligionNameGenerator` 生成。
- 同原型多实例：`主名·副名`。
- 名字生成后固定；漂移不改名。

---

## 11. 阶段 A / 阶段 B 边界

### 阶段 A：可落地双轨制

- 新增 `ReligionInstance`、`religion_id`、`doctrine`
- 保留 `local_religions` 的 enum 份额
- 王国/城市/人物有 `religion_id`
- 战争、外交、异端、迫害按 `religion_id` 判断
- 同 family 不同 id 标记 `sectarian`
- `ReligionType` 仍作为 `family` 机制模板

阶段 A 能做到：

- 两个一神教王国互相圣战
- 同 family 不同 id 的“同教相残”
- 每个城市有一个主导宗教实例
- 原型命名、教义漂移、分裂

阶段 A 做不到：

- 同一城市里多个宗教实例各占份额
- 同城两个一神教派并存

### 阶段 A 必须同步改的身份判定

只加 `religion_id` 字段但不改判定，会得到“假双轨”：数据上有两个一神教，战争系统仍按 family 认为它们同教。阶段 A 至少改这些位置：

| 位置 | 现状 | 阶段 A 目标 |
|---|---|---|
| `Civilization/WarSystem.cpp::classify_war_type()` | 比较 `politics.religion_type` | 先比较 `official_religion_id`；不同 id 且教义距离/尚武度足够时判为 `RELIGIOUS` |
| `Civilization/WarSystem.cpp` 宗教战争叙事 | 用 `ReligionType` 显示 | 用 `ReligionInstance.name` 显示；同 family 不同 id 输出“同教相残/正统讨伐” |
| `Civilization/DiplomacySystem.cpp` 同意识形态判断 | 比较 `religion_type` | 同 `religion_id` 高好感；同 family 不同 id 按 `exclusivity` 给分裂惩罚；不同 family 按 `exclusivity` 给异教惩罚 |
| `Civilization/CultureWeightSystem.cpp::heresy_rate()` | 非官方 family 份额 | 非官方 `religion_id` 份额；同 family 不同 id 也算异端 |
| `Civilization/PersonSystem.cpp` 迫害/改宗判断 | 比较 `person.religion_type` | 比较 `person.religion_id` 与 `kingdom.official_religion_id` |
| `Civilization/OutputSystem.cpp` 国教显示 | `religion_short_name(ReligionType)` | 优先显示 `ReligionInstance.name`，括号内保留 family |

“异端比异教徒更可恨”的实现公式建议：

```text
same_family = a.family == b.family
same_faith  = a.religion_id == b.religion_id
doctrine_gap = weighted_l1(a.doctrine, b.doctrine)
orthodoxy = (a.doctrine[exclusivity] + b.doctrine[exclusivity]) / 2

if same_family && !same_faith:
    sectarian = true
    opinion_penalty = -10.0 - 20.0 * orthodoxy
    war_type = RELIGIOUS   // 叙事标记为“同教相残”
else if !same_family && !same_faith:
    opinion_penalty = -10.0 - 15.0 * orthodoxy
```

### 阶段 B：完整多宗教生态

- `local_religions` 改为 `std::map<std::string, double> local_faiths`
- `ReligionType` 退化为 tradition / tendency 标签
- 机制效果从 `doctrine` 计算，不再 `switch (religion_type)`
- 同城多教派、宗教融合、圣城、先知、改革

---

## 12. 验收与测试契约（后续 A 阶段实现）

### 12.1 单元测试

- `religions.txt` 加载、缺失回退、mod 覆盖
- 六维范围 `[0.1, 0.9]`
- 加权 L1 距离正确
- `match_radius` 边界命中/不命中
- `match_margin` 歧义时不命名
- 名字生成后漂移不改名
- 同 family 不同 `religion_id`：
  - 不是 `same_faith`
  - 可以触发 `RELIGIOUS` 战争
  - 异端判断成立
- 分裂产生子宗教，`parent_id` 正确
- 快照序列化 roundtrip
- 开关关闭时旧行为不变

### 12.2 500 回合验收

```text
CIV_EMERGENT_RELIGIONS=1
map_seed=12345
turns=500

for sim_seed in [12345, 7, 1]:
    assert active_kingdom_count >= 40
```

要求：

- 用固定 `worldmap.bin`
- 用临时输出目录
- 子进程隔离环境变量
- 3 个 seed（`12345 / 7 / 1`）都要通过 `active_kingdom_count >= 40`
- 单 seed 可能碰运气；3 个 seed 都要通过才算真正稳定
- 同 seed 两次运行输出一致
- 如果某个 seed 低于 40，按 `CIV_RELIGION_DRIFT / CONVERSION / SCHISM / WAR / MODIFIERS` 逐项 bisect
- 不允许为了通过测试而下调 40

### 12.3 完整 CIV_RELIGION_* 开关

```text
CIV_EMERGENT_RELIGIONS=1       # 总开关：关闭时保持现有 4 教与 golden
CIV_RELIGION_DRIFT=0/1         # 教义漂移：控制 process_doctrine_drift 与教义向量变化
CIV_RELIGION_CONVERSION=0/1    # 改宗/传教：控制城市/王国份额迁移与传教压力
CIV_RELIGION_SCHISM=0/1        # 分裂：控制 schism 判定、子宗教创建与分裂事件
CIV_RELIGION_WAR=0/1           # 宗教战争/同教相残：控制战争分类、外交惩罚与圣战叙事
CIV_RELIGION_MODIFIERS=0/1     # 教义修正：控制 doctrine -> 国家/城市修正
CIV_RELIGION_NAMING=0/1        # 原型命名：控制 match_radius 匹配、原型名与副名生成
CIV_RELIGION_TRACE=0/1         # 输出统计 CSV：写 religion_instances.csv，供统计脚本校准
```

说明：

- 所有 `CIV_RELIGION_*` 子开关只在 `CIV_EMERGENT_RELIGIONS=1` 时有意义。
- 关闭某个子开关时，其他子系统仍可运行；用于 500 回合崩盘时的逐项 bisect。
- `CIV_RELIGION_NAMING=0` 时宗教实例仍有 `name`，但不使用原型名，全部走生成名。
- `CIV_RELIGION_TRACE=1` 只写统计文件，不改变模拟状态。

### 12.4 冻结决策

- **宗教 6 维语义冻结**：按本文档第 1 节执行；`eschatology` 留到阶段 B。
- **race 字段不引入核心**：核心 `civsim` 没有 race；`races.txt` 继续只由 mod 使用。
- **阶段 A 保留双轨制**：`family` 作为机制模板，`religion_id` 作为身份；阶段 B 再把 `ReligionType` 退化为 tradition / tendency 标签。

---

## 13. 未决问题

1. `schism_radius = 0.22` 和 `reform_radius = 0.30` 是否接受？还是先由统计脚本校准后再冻结？
2. `match_radius` 初值 `0.16` 是否所有原型统一？还是按原型单独配置？
3. `ReligionType` 在阶段 B 是否重命名为 `ReligionTradition`，还是保留名字只改注释？
4. 独立诞生的宗教，初始种子是否允许直接偏向某个原型，还是必须完全从本地文化/事件生成？
