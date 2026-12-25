# Mods 教程

适用版本：`3.2.0.0`

适用分支：`feature/micro-macro-integration`

本项目的 mod 是**数据 mod**：通过替换 `Civilization/data/` 下的文本表，改变
建筑、科技、事件、叙事、名字、地名、脚本 Hook 和动作组合。没有 DLL/so 插件，
也没有正式的 mod 清单、加载顺序或冲突合并机制。

完整示例见 `mods/legend_of_the_unnamed/`：它同时演示了名字/地名/事件替换、
`CIV_*_PATH` 激活脚本，以及如何把 RPG 属性规则留在下游层而不改动 C++ 核心。

先记住三条规则：

1. **整表替换**：`buildings.txt`、`techs.txt`、`event_templates.txt` 只要成功
   读到至少一条有效记录，就会替换整张内置表；不是往内置表里追加。
2. **不能凭空新增枚举 ID**：建筑和科技只能使用 `Enums.h` 中已有的
   `BuildingType` / `TechID`。要新增类型必须改 C++ 并重新编译。
3. **mod 会改变历史**：内容表是仿真的输入，改表就会改变随机数消耗和输出；
   不要拿 mod 运行结果去和原版 golden 基线比较。

---

## 1. 五分钟最小 mod

做一个只新增剧情事件、不改 C++ 的 mod。

```bash
cd /path/to/planetes-civilzation-engine

mkdir -p mods/hello_mod
cp Civilization/data/events.txt mods/hello_mod/events.txt
```

在 `mods/hello_mod/events.txt` 末尾追加：

```ini
[event]
id = mod_border_harvest
type = economic
min_turn = 20
cooldown = 100
condition_population_gt = 200
condition_stability_ge = 50
effect_food = 40
effect_gold = 20
narrative = {kingdom} 的边境迎来丰收，粮仓与国库都充盈起来。
```

编译并运行：

```bash
make -C Civilization -j4 app
cd Civilization
CIV_EVENTS_PATH=../mods/hello_mod/events.txt ./build/civsim 12345 500
```

启动日志应出现：

```text
[EventLoader] loaded 3 story event(s) from ../mods/hello_mod/events.txt
```

第 20 回合后，满足人口和稳定度条件的王国会触发这条事件。

---

## 2. 可 mod 与不可 mod 的边界

| 内容 | 能否只改数据 | 说明 |
|---|---|---|
| 建筑数值、名称、效果 | 是 | 只能改已有 `BuildingType` 的条目 |
| 科技数值、前置、互斥、效果 | 是 | 只能改已有 `TechID` 的条目 |
| 内置事件模板 | 是 | 可新增任意整数 `id`，但整表替换 |
| 剧情事件 | 是 | `id` 是字符串，可新增 |
| 叙事模板 | 是 | `key=value`，可无限新增 |
| 名字池、头衔池 | 是 | 分节追加/替换 |
| 地名词根 | 是 | 分节追加/替换 |
| 脚本 Hook 效果 | 是 | 只能改已有 Hook 文件，不能新增 Hook 触发点 |
| 动作组合 | 是 | `action_a` / `action_b` 必须是已注册动作 |
| 新增建筑类型 | 否 | 需要改 `Enums.h`、枚举名表和 C++ 逻辑 |
| 新增科技 ID | 否 | 需要改 `Enums.h`、枚举名表和科技逻辑 |
| 新增动作 ID | 否 | 需要改 `ActionRegistry` 和执行器 |
| 多 mod 自动合并 | 否 | 同一个文件只能有一个版本生效 |

---

## 3. 加载顺序与查找路径

`init_data_registry()` 的启动顺序：

```text
枚举名映射
→ buildings.txt
→ techs.txt
→ event_templates.txt
→ events.txt
→ names.txt
→ toponymy.txt
```

脚本 Hook 在运行时按需加载；`action_combos.txt` 会按文件 mtime/size 热加载。

### 3.1 环境变量

| 环境变量 | 文件 |
|---|---|
| `CIV_BUILDINGS_PATH` | `buildings.txt` |
| `CIV_TECHS_PATH` | `techs.txt` |
| `CIV_EVENT_TEMPLATES_PATH` | `event_templates.txt` |
| `CIV_EVENTS_PATH` | `events.txt` |
| `CIV_NAMES_PATH` | `names.txt` |
| `CIV_NARRATIVE_PATH` | `narrative.txt` |
| `CIV_TOPONYMY_PATH` | `toponymy.txt` |
| `CIV_ACTION_COMBOS_PATH` | `action_combos.txt` |
| `CIV_CULTURES_PATH` | `cultures.txt` |

事件层与文化的可选增强默认关闭，不设置时核心输出与 `3.0.0.0` golden 一致：

| 环境变量 | 作用 |
|---|---|
| `CIV_DEDUP_COURT_REPORTS=1` | 同一王国每 5 回合只输出一次宫廷战争报告 |
| `CIV_EPIC_WAR_RECORDS=1` | 记录首次世界大战与最高死亡战役“绞肉机” |
| `CIV_EPIC_WORLD_RECORDS=1` | 记录世界级饥荒、瘟疫、黄金时代、技术革命、信仰大一统、文明断层与大迁徙 |
| `CIV_AGGREGATE_WAR_DECLARATIONS=1` | 合并同一王国同回合对多个目标的宣战 |
| `CIV_NAMED_CULTURES=1` | 启用数据驱动的命名文化，并按稳定哈希分配给新王国 |

命名文化文件格式见 `mods/custom_culture/README.md`；只有同时设置
`CIV_NAMED_CULTURES=1` 时，`CIV_CULTURES_PATH` 才会改变模拟结果。

没有设置环境变量时，按以下顺序查找：

```text
data/<file>
../data/<file>
<可执行文件目录>/data/<file>
<可执行文件目录>/../data/<file>
```

因此：

- 在 `Civilization/` 目录运行，默认读 `Civilization/data/`。
- 在仓库根目录运行 `Civilization/build/civsim`，也会通过
  `<exe>/../data` 找到 `Civilization/data/`。
- 环境变量里的相对路径是相对于**当前工作目录**的。

### 3.2 回退规则

| 文件 | 文件缺失 | 文件存在但无有效条目 |
|---|---|---|
| `buildings.txt` | 回退内置建筑表 | 回退内置建筑表 |
| `techs.txt` | 回退内置科技树 | 回退内置科技树 |
| `event_templates.txt` | 回退内置事件模板 | 回退内置事件模板 |
| `events.txt` | 不加载剧情事件，内置模板仍可用 | 不加载剧情事件 |
| `cultures.txt` | 不启用命名文化，沿用随机初始文化 | 不启用命名文化，沿用随机初始文化 |
| `names.txt` | 保留内置名字池 | 未识别的分节不会覆盖内置池 |
| `toponymy.txt` | 使用内置词根 | 缺失分节使用内置词根 |
| `narrative.txt` | 缺失键返回 `An event happened.` | 缺失键返回 `An event happened.` |
| `action_combos.txt` | 清空外部组合规则 | 无有效规则时等价于清空 |

> 重要：`buildings.txt` 只要有一条有效记录，整张表就只剩这一条。想改一个
> 建筑，必须复制完整文件再改，不能只写一个 `[building]`。

---

## 4. 文本格式总则

- 编码：**UTF-8，无 BOM**。
- 换行：**LF**；不要 CRLF。
- 分节：`[section]`。
- 键值：`key = value`，键名大小写不敏感（`DataRegistry` 会转小写）。
- 重复键：`effect`、`condition`、`prerequisite`、`conflict`、`required_flag`
  可以重复出现，按出现顺序追加。
- 注释：`buildings.txt` / `techs.txt` / `event_templates.txt` / `events.txt`
  支持整行 `#` 或 `;` 注释；不支持行尾注释。
- 数字：小数点用 `.`；不要写 `1,000`、单位或百分号。
- 布尔：`true/false`、`1/0`、`yes/no`、`on/off` 均可。
- 未知键：多数解析器会 warning 后忽略；但事件模板的条件/效果写错会让整条
  事件失效，详见各节。

---

## 5. 建筑：`buildings.txt`

### 5.1 字段

| 键 | 必填 | 类型 | 说明 |
|---|---|---|---|
| `id` | 是 | `BuildingType` 枚举名 | 必须是已有建筑 ID |
| `name` | 是 | 字符串 | 显示名 |
| `category` | 否 | 字符串 | 分类标签，如 `agriculture`、`economy`、`military` |
| `cost` | 否 | double | 建造花费 |
| `maintenance` | 否 | double | 维护费 |
| `max_per_settlement` | 否 | int | 每城上限 |
| `effect` | 否 | 逗号字段 | 可重复，见下 |
| `required_flag` | 否 | 字符串 | 可重复，需要已解锁的标签 |
| `is_wonder` | 否 | bool | 是否奇观 |

`effect` 的字段：

```ini
effect = stat=FOOD, value=4.0, duration=0, target=self, chance=1.0, tag=
```

| 字段 | 说明 |
|---|---|
| `stat` | `EffectStat` 枚举名，必填 |
| `value` | 数值；修正类效果通常是 `0.05` 表示 +5% |
| `duration` | 当前只解析、不参与通用结算，建议写 `0` |
| `target` | 兼容字段，默认 `self` |
| `chance` | `0..1`，小于 1 时按概率生效并消耗 RNG |
| `tag` | `UNLOCK_FLAG` 用标签名；其他效果可留空 |

常用 `stat`：

```text
FOOD GOLD STABILITY POPULATION ARMY RESEARCH_POINTS
FOOD_MOD GOLD_MOD TAX_MOD GROWTH_MOD RESEARCH_RATE_MOD
BUILDING_COST_MOD MAINTENANCE_MOD MILITARY_POWER_MOD
DEFENSE_BONUS ATTACK_BONUS TRADE_MOD ROAD_SPEED_MOD
REBELLION_RISK_MOD WAR_EXHAUSTION_MOD CULTURE_CHANGE_MOD
POPULATION_CAP_MOD STABILITY_REGEN_MOD MORTALITY_MOD
UNLOCK_FLAG TRIGGER_EVENT DIPLOMACY
```

### 5.2 示例：调整农场

先复制完整表：

```bash
cp Civilization/data/buildings.txt mods/my_mod/buildings.txt
```

只改 `FARM` 这一节：

```ini
[building]
id = FARM
name = 试验农场
category = agriculture
cost = 25.0
maintenance = 0.15
max_per_settlement = 4
effect = stat=FOOD, value=6.0, duration=0, target=self, chance=1.0, tag=
effect = stat=GROWTH_MOD, value=0.02, duration=0, target=self, chance=1.0, tag=
```

启动：

```bash
cd Civilization
CIV_BUILDINGS_PATH=../mods/my_mod/buildings.txt ./build/civsim 12345 500
```

日志应出现：

```text
[DataRegistry] loaded 45 building(s) from ../mods/my_mod/buildings.txt
```

如果只加载到 1 条，说明文件里只有一节；这不是合并，而是把其他建筑删掉了。

### 5.3 建筑 ID 限制

可用 ID 就是 `data/buildings.txt` 中现有的 45 个 `id`，顺序与
`Enums.h` 的 `BuildingType` 一致，从 `FARM = 0` 到 `GREAT_WALL = 44`。
写成 `id = MY_FARM` 会被判为 unknown，条目被跳过；如果所有条目都无效，
整个文件回退到内置表。

---

## 6. 科技：`techs.txt`

### 6.1 字段

| 键 | 必填 | 类型 | 说明 |
|---|---|---|---|
| `id` | 是 | `TechID` 枚举名 | 必须是已有科技 ID |
| `name` | 是 | 字符串 | 显示名 |
| `domain` | 否 | 字符串 | 分类，如 `General`、`Agriculture`、`Military` |
| `era` | 否 | `ANCIENT` / `CLASSICAL` / `MEDIEVAL` / `RENAISSANCE` | 默认 `ANCIENT` |
| `weight` | 否 | double | 抽取权重，默认 `1.0` |
| `prerequisite` | 否 | `TechID` | 可重复，前置科技 |
| `conflict` | 否 | `TechID` | 可重复，互斥科技 |
| `required_flag` | 否 | 字符串 | 可重复，解锁标签门槛 |
| `effect` | 否 | 逗号字段 | 可重复，格式同建筑 |

`globally_discovered` 和 `first_discovered_kingdom` 是运行时字段，写在文件里会
被忽略并 warning。

### 6.2 示例：加强文字

复制完整表：

```bash
cp Civilization/data/techs.txt mods/my_mod/techs.txt
```

改 `WRITING`：

```ini
[tech]
id = WRITING
name = 文字
domain = General
era = CLASSICAL
weight = 1.5
prerequisite = PRIMITIVE_COUNTING
effect = stat=RESEARCH_RATE_MOD, value=0.2, duration=0, target=self, chance=1.0, tag=
effect = stat=UNLOCK_FLAG, value=0.0, duration=0, target=self, chance=1.0, tag=literate
```

启动：

```bash
cd Civilization
CIV_TECHS_PATH=../mods/my_mod/techs.txt ./build/civsim 12345 500
```

日志：

```text
[DataRegistry] loaded 77 tech(s) from ../mods/my_mod/techs.txt
```

### 6.3 科技 ID 限制

可用 ID 是 `data/techs.txt` 中的 77 个现有科技，对应 `Enums.h` 的
`TechID`，从 `ORAL_TRADITION = 0` 到 `PRINTING_PRESS = 76`。
不能只靠数据新增 `MY_TECH`。

---

## 7. 内置事件模板：`event_templates.txt`

这张表控制每回合/每城可能触发的通用事件，和 `events.txt` 的剧情事件不是一回事。

### 7.1 字段

| 键 | 必填 | 类型 | 说明 |
|---|---|---|---|
| `id` | 是 | int >= 0 | 事件 ID；建议 mod 使用 `1000..9999` |
| `name` | 是 | 字符串 | 显示名，部分灾害逻辑按名字识别 |
| `type` | 否 | `EventType` | 默认 `SOCIAL` |
| `probability` | 否 | double | `0..1`，默认 `1.0` |
| `scope` | 否 | 字符串 | `domestic` 或 `hidden`，默认 `domestic` |
| `cooldown` | 否 | int >= 0 | 按“事件 ID + 王国 ID”记录冷却 |
| `record` | 否 | bool | 默认 `true`；国内事件要求为 true |
| `is_international` | 否 | bool | 输出/标记用，默认 `false` |
| `message` | 否 | 字符串 | 事件文本，`{kingdom}` 会替换成国名 |
| `condition` | 否 | 逗号字段 | 可重复 |
| `effect` | 否 | 逗号字段 | 可重复，格式同建筑 |

`condition` 字段：

```ini
condition = stat=STABILITY, op=>=, value_num=50.0
```

- `stat`：`ConditionStat` 枚举名。
- `op`：`>`、`<`、`>=`、`<=`、`==`、`!=`。
- 值三选一：`value_num`、`value_bool`、`value_str`。

常用条件：

| `stat` | 值类型 | 含义 |
|---|---|---|
| `FOOD` / `GOLD` / `POPULATION` / `ARMY` / `STABILITY` | `value_num` | 国家数值 |
| `TECH_LEVEL` / `CIVILIZATION_LEVEL` / `TAX_RATE` | `value_num` | 科技/文明/税率 |
| `FOOD_PER_POP` | `value_num` | 人均粮食 |
| `TURN` | `value_num` | 当前回合 |
| `AT_PEACE` / `AT_WAR` | `value_bool` | 是否和平/战争 |
| `HAS_FLAG` | `value_str` | 是否拥有标签 |
| `HAS_BUILDING` / `HAS_TECH` | `value_num` | 枚举序号，不是名字字符串 |
| `CULTURE_SIMILARITY` | — | 当前事件表路径下不可用，恒为 false |

> `HAS_BUILDING` / `HAS_TECH` 的字符串值不会按名字匹配；请用 `value_num`
> 写枚举序号。例如 `condition = stat=HAS_BUILDING, op= ==, value_num=0`
> 表示 `FARM`（`op` 的值是 `==`）。

### 7.2 示例：新增丰收事件

复制完整表：

```bash
cp Civilization/data/event_templates.txt mods/my_mod/event_templates.txt
```

在末尾追加：

```ini
[event_template]
id = 9001
name = 边境丰收
type = ECONOMIC
probability = 0.02
scope = domestic
cooldown = 50
record = true
is_international = false
message = {kingdom} 的边境迎来丰收，粮仓充盈。
condition = stat=STABILITY, op=>=, value_num=50.0
effect = stat=FOOD, value=40.0, duration=0, target=self, chance=1.0, tag=
effect = stat=STABILITY, value=2.0, duration=0, target=self, chance=1.0, tag=
```

启动：

```bash
cd Civilization
CIV_EVENT_TEMPLATES_PATH=../mods/my_mod/event_templates.txt ./build/civsim 12345 500
```

### 7.3 `scope` 的语义

| `scope` | 处理路径 | 说明 |
|---|---|---|
| `domestic` | `process_domestic_events` | 每国每回合检查，`record` 必须为 true |
| `hidden` | `process_hidden_events` | 每国每回合检查，不写入事件日志 |
| 其他值 | 不处理 | 文件能加载，但不会被国内/隐藏事件循环选中 |

`type = DISASTER` 且 `scope = domestic` 的事件还会进入灾害通道；灾害通道只对
内置灾害名（如 `火山爆发`、`洪水`、`干旱`、`瘟疫`、`暴风雪`）做地理强度判定。
自定义灾害名可以走普通国内事件，但不会自动获得聚落级灾害破坏效果。

---

## 8. 剧情事件：`events.txt`

剧情事件每 10 回合扫描一次，按王国独立冷却，适合做历史节点、长期危机、黄金时代。

### 8.1 字段

| 键 | 必填 | 说明 |
|---|---|---|
| `id` | 是 | 字符串，文件内唯一 |
| `narrative` | 二选一 | 直接写文本，支持 `{kingdom}` |
| `narrative_key` | 二选一 | 引用 `narrative.txt` 的键 |
| `type` | 否 | 事件类型，默认 `social` |
| `min_turn` | 否 | 最早触发回合，默认 `0` |
| `cooldown` | 否 | 按“事件 ID + 王国 ID”的冷却，默认 `0` |
| `probability` | 否 | `0..1`，默认 `1.0` |
| `condition_<stat>_<op>` | 否 | 可重复，见下 |
| `effect_<key>` | 否 | 可重复，见下 |

条件后缀：

```text
gt  >
ge  >=
lt  <
le  <=
eq  ==
ne  !=
```

可用条件 `stat`：

```text
population sanitation gold stability food army
tech_level civilization_level tax_rate person_pressure
```

`person_pressure` 是特殊条件：本国只要存在一个存活人物满足比较式就为真。

可用效果 `key`：

| key | 语义 |
|---|---|
| `population_pct` | 按比例改变每城人口，如 `-0.2` |
| `population` | 绝对人口变化，按城市人口比例分摊 |
| `pressure_bonus` | 本国所有存活人物压力加减 |
| `research_pct` | 研究修正，叠加到 `story_research_mod` 和 `mods.research_mod` |
| `sat_wealth_bonus` | 提高重视财富的人物的财富满意度 |
| `gold_pct` | 国库按比例变化，如 `-0.1` |
| `gold` | 国库绝对值变化 |
| `stability` | 稳定度变化，自动 clamp |
| `food` | 粮食变化 |
| `sanitation` | 卫生度变化，自动 clamp 到 `0..100` |
| `army` | 步兵数量变化 |

### 8.2 示例：边境丰收

```ini
[event]
id = mod_border_harvest
type = economic
min_turn = 20
cooldown = 100
condition_population_gt = 200
condition_stability_ge = 50
effect_food = 40
effect_gold = 20
narrative = {kingdom} 的边境迎来丰收，粮仓与国库都充盈起来。
```

### 8.3 示例：引用叙事模板

```ini
[event]
id = mod_black_frost
type = disaster
min_turn = 60
cooldown = 200
condition_sanitation_lt = 45
effect_population_pct = -0.15
effect_pressure_bonus = 10
narrative_key = tpl.mod_black_frost
```

在 `narrative.txt` 中增加：

```ini
tpl.mod_black_frost = 黑霜席卷 {kingdom}，{settlement} 的粮仓被冻毁，{dead} 人死亡。
```

`narrative_key` 可用参数包括：

```text
kingdom settlement place turn cause reason dead
person name target victim new_kingdom
attacker defender allies_count ally_count
start end avg_P avg_I extra_desc
```

如果 `id` 是 `black_death` / `plague`，文本会自动加 `【黑死病】` 前缀；
`famine` 加 `【饥荒】`；`golden_age` 加 `【黄金时代】`。

---

## 9. 叙事：`narrative.txt`

格式：

```ini
key = 文本
```

- `#` 开头是注释；`;` 在这里**不是**注释。
- 同一个 key 可以出现多次，作为随机变体。
- `{kingdom}`、`{settlement}` 等占位符由调用方替换。
- 文本里可以嵌套 `{grammar.*}`、`{action.*}`、`{tpl.*}` 模板；最多递归 16 层。
- `get_narrative_random` 用确定性哈希选变体，不消耗 `global_rng`。
- 缺失 key 返回 `An event happened.`。

示例：

```ini
tpl.mod_border_harvest = {kingdom} 的边境迎来丰收。
tpl.mod_border_harvest = {kingdom} 的谷仓第一次堆到屋顶。
tpl.mod_border_harvest = {settlement} 的农夫说，这是十年难遇的好年景。
```

---

## 10. 名字与地名

### 10.1 `names.txt`

分节，每行一个名字；`#` / `;` 注释：

```ini
[noble_names]
阿尔弗雷德
伊莎贝拉

[commoner_names]
约翰
玛丽

[commoner_titles]
铁锤
独眼

[king_titles]
大帝
智者

[commander_titles]
常胜将军
铁卫
```

规则：

- `[human_names]` 是 `[noble_names]` 的兼容别名。
- 某个分节非空时，替换对应的内置池；缺失或空的分节保留内置池。
- 不能在名字行里写 `key=value`。

### 10.2 `toponymy.txt`

```ini
[geo_noble_prefix]
圣光
皇家

[geo_commoner_prefix]
血斧
铁锤

[geo_terrain_suffix]
平原
山脉

[event_war_suffix]
血战
围城战

[event_disaster_suffix]
黑色瘟疫
大饥荒

[event_extinction_suffix]
亡国
覆灭
```

`toponymy.txt` 只把 `#` 开头行当注释；不要写行尾注释。它的解析器
**不跳过 BOM**；请务必保存为 UTF-8 无 BOM。

---

## 11. 脚本 Hook

Hook 是 C++ 在固定事件点调用的脚本文件：

```text
Civilization/data/scripts/hooks/<hook_name>.txt
```

该目录默认不包含内置 Hook。仓库自带的示例放在：

```text
Civilization/data/scripts/hooks/examples/
```

示例不会被自动加载；要启用某个 Hook，把文件复制到上面的发现目录，或设置：

```bash
cd Civilization
CIV_HOOKS_PATH=data/scripts/hooks/examples ./build/civsim 12345 500
```

当前可用的 Hook：

| Hook | 典型上下文 |
|---|---|
| `hook_action_score` | 王国动作评分，可改 `action.<id>_score` / `action.score` |
| `hook_battle_end` | 战斗结束，人物上下文 |
| `hook_city_siege` | 围城，人物上下文 |
| `hook_city_culture_clash` | 城市文化冲突，人物上下文 |
| `hook_king_death` | 国王死亡，人物/王国上下文 |
| `hook_scholar_death` | 学者死亡，人物/王国上下文 |
| `hook_disaster_end` | 灾害结束，人物/王国上下文 |
| `hook_person_birth` | 人物出生，人物上下文 |
| `hook_caravan_raid` | 商队被劫，人物上下文 |

Hook 名由 C++ 固定，不能只靠新建文件新增触发点。没有对应文件时是 no-op。
`CIV_HOOKS_PATH` 指向包含 Hook 文件的目录；显式路径优先于默认发现目录。

### 11.1 语法

```ini
[script]
id = mod_pressure_relief
scope = person

trigger_all:
    person.pressure > 80

effect_all:
    person.pressure -= 10
    spawn_event = "mod: 高压人物得到缓解"
```

常用块：

```text
trigger_all:        所有条件都满足
trigger_any:        任一条件满足
effect_all:         顺序执行效果
effect_if <expr>:   条件效果
else:               上一分支不成立
let <name> = <expr> 本次脚本运行期变量
for_each_person_in_kingdom:
for_each_settlement_in_kingdom:
for_each_treaty_in_kingdom:
```

支持 `= += -=`，以及 `+ - * /`、括号和比较运算。`spawn_event = "..."`
会直接生成一条叙事事件。

### 11.2 常用属性

```text
person.pressure mood inertia loyalty age martial aggression caution
person.research_skill is_scholar is_commoner dangerous_rebel
person.private_wealth prestige is_alive(只读)

settlement.population happiness local_issues local_issues_count
settlement.local_treasury heresy_rate culture_diff_to_capital
settlement.demographic_weight culture_weight religion_weight elite_weight
settlement.dominant_religion culture_clash_pressure garrison
settlement.terrain_type is_besieged siege_remaining_food warlord_controlled

kingdom.gold treasury crown_tax stability tax_rate legitimacy
kingdom.official_religion culture_weight_total population
kingdom.cultural_works_count alive(只读) id

military.morale
action.<id>_score
action.score
work.is_destroyed cultural_weight type city_id origin_kingdom_id age
loop.person.* loop.settlement.* loop.treaty.*
```

函数式属性：

```text
kingdom.has_religion(MONOTHEIST)
kingdom.has_treaty(TRADE)
```

### 11.3 持久变量

```ini
[script]
id = mod_cooldown
scope = kingdom

trigger_all:
    script_var.cooldown == 0

effect_all:
    script_var.cooldown = 10
    kingdom.stability += 2
```

`script_var.*` 跨回合持久，按 `<script_id>:<name>` 隔离。它**不会自动递减**；
冷却语义要由脚本自己维护。每次脚本执行最多 10000 个操作、递归深度 16；
变量最多 64 个。脚本异常会被 Hook 层吞掉，不会中断模拟。

`data/scripts/test_rule.txt` 是测试用例，不会被运行时自动加载。

---

## 12. 动作组合：`action_combos.txt`

文件：

```text
Civilization/data/scripts/action_combos.txt
```

或通过 `CIV_ACTION_COMBOS_PATH` 指定。文件按 mtime/size 热加载，改完不需要重启。

### 12.1 格式

```ini
[combo]
id = mod_raid_and_heresy
action_a = raid
action_b = incite_heresy
narrative_key = tpl.mod_raid_and_heresy
condition_all:
    kingdom.official_religion == 1
mode = sequential
allow_war_combo = true
```

| 键 | 说明 |
|---|---|
| `id` | 规则唯一 ID，按字典序排序 |
| `action_a` / `action_b` | 必须是 `ActionRegistry` 中已注册的动作 |
| `narrative_key` | 可选，父事件叙事 |
| `condition_all` | 条件表达式，可写块或单行 |
| `mode` | 目前只支持 `sequential` |
| `allow_war_combo` | 含战争动作时是否允许两个都执行 |

可用动作包括：

```text
vassalize marry declare_war massacre raid incite_heresy aid
secede riot assassinate usurp flee petition join_rebellion
madness_rampage martyrdom desert_and_plunder create_art
```

含 `declare_war` / `massacre` / `raid` 的组合，如果 `allow_war_combo = false`，
只执行第一个动作；设为 `true` 才会依次执行两个动作。两个动作的目标类型要兼容，
否则组合不会被选中。

条件表达式复用脚本属性解析器，例如：

```ini
condition_all:
    kingdom.official_religion == 1
    kingdom.gold > 500
    kingdom.has_treaty(TRADE) == true
```

配套叙事：

```ini
tpl.mod_raid_and_heresy = {attacker} 的军队洗劫了 {target}，随后煽动当地异端。
```

---

## 13. 运行、调试与验证

### 13.1 只启用部分文件

只设置你要替换的文件即可，其余走默认：

```bash
cd Civilization

CIV_BUILDINGS_PATH=../mods/my_mod/buildings.txt \
CIV_TECHS_PATH=../mods/my_mod/techs.txt \
CIV_EVENT_TEMPLATES_PATH=../mods/my_mod/event_templates.txt \
CIV_EVENTS_PATH=../mods/my_mod/events.txt \
CIV_NAMES_PATH=../mods/my_mod/names.txt \
CIV_NARRATIVE_PATH=../mods/my_mod/narrative.txt \
CIV_TOPONYMY_PATH=../mods/my_mod/toponymy.txt \
CIV_ACTION_COMBOS_PATH=../mods/my_mod/action_combos.txt \
./build/civsim 12345 500
```

### 13.2 看启动日志

正常加载：

```text
[DataRegistry] loaded 45 building(s) from ...
[DataRegistry] loaded 77 tech(s) from ...
[DataRegistry] loaded 37 event template(s) from ...
[EventLoader] loaded 3 story event(s) from ...
```

出现以下信息说明回退或跳过：

```text
not found; falling back to built-in ...
contains no valid [building] entries; falling back ...
unknown building id '...'; entry skipped
invalid event condition ...; event skipped
[ActionCombo] ... rule skipped
```

### 13.3 最小验证

```bash
cd Civilization
./build/civsim 12345 1
```

- 能正常退出、没有 `[DataRegistry]` / `[EventLoader]` 错误，说明表至少能解析。
- `--no-log` 会抑制加载日志；排查表格式时不要加它。
- 再跑 20~50 回合，确认目标事件实际触发。
- 脚本 Hook 可以临时替换对应 Hook 文件，在 `spawn_event` 文本里打标记，
  确认触发点。

### 13.4 不要拿 mod 去对 golden

`tools/baseline.sh check` 对原版内容表是权威回归；mod 改变了内容，输出必然不同。
开发 mod 时：

- 不要修改 `Civilization/tools/baseline/golden/`。
- 不要把 mod 运行结果当作新的 golden 提交。
- 只有在**有意修改原版内容**时，才按项目流程重新 `capture` 并更新
  `CHANGELOG.md`。

---

## 14. 推荐 mod 目录

```text
mods/my_mod/
├── README.md
├── buildings.txt
├── techs.txt
├── event_templates.txt
├── events.txt
├── names.txt
├── narrative.txt
├── toponymy.txt
├── action_combos.txt
└── hooks/
    └── hook_scholar_death.txt
```

`hooks/` 不会被自动发现；使用 `CIV_HOOKS_PATH` 指向该目录，或把文件复制到：

```text
Civilization/data/scripts/hooks/
```

并备份原文件。内置示例位于 `Civilization/data/scripts/hooks/examples/`，
默认不加载。建议 mod 的 `README.md` 写清楚：

```text
目标版本：3.2.0.0
替换文件：buildings.txt、events.txt
是否改变 golden：是
推荐运行：CIV_BUILDINGS_PATH=... CIV_EVENTS_PATH=... ./build/civsim 12345 500
```

---

## 15. 常见错误

| 现象 | 原因 | 修复 |
|---|---|---|
| 只剩 1 个建筑/科技 | 文件里只写了一节，整表被替换 | 复制完整表再改 |
| `unknown building id` | 写了不存在的枚举 ID | 用现有 45 个建筑 ID |
| `unknown tech id` | 写了不存在的枚举 ID | 用现有 77 个科技 ID |
| 事件完全不触发 | `scope` 不是 `domestic`/`hidden`，或 `record=false` | 改回支持的 scope，国内事件设 `record=true` |
| 事件解析失败 | 条件/效果键拼错，`op` 非法，缺 `value_num` | 看 stderr 的 `invalid condition/effect` |
| `HAS_BUILDING` 永远 false | 用了 `value_str=FARM` | 改用 `value_num` 枚举序号 |
| 剧情事件不触发 | `min_turn` 未到、每 10 回合才扫描、冷却未过 | 调低 `min_turn`，检查回合数和 cooldown |
| 中文乱码 | 文件是 GBK 或带 BOM | 另存为 UTF-8 无 BOM |
| Hook 没反应 | 文件名不是固定 Hook 名、放错目录，或没有设置 `CIV_HOOKS_PATH` | 用固定 Hook 名；放 `data/scripts/hooks/` 或设置 `CIV_HOOKS_PATH` |
| 动作组合不执行 | 动作 ID 不存在、目标类型不兼容、战争动作被保护 | 用已注册动作，必要时 `allow_war_combo=true` |
| 改完要重编译吗 | 内容表只在启动时加载 | 重启 `civsim`；`action_combos.txt` 例外，热加载 |

---

## 16. 兼容性与确定性

- 内容表是仿真的输入。修改建筑、科技、事件会改变随机数调用次数和顺序，
  进而改变后续历史；这是预期行为。
- 保持条目顺序，除非你明确想改变抽取/遍历顺序。
- 叙事模板的 `get_narrative_random` 不消耗 RNG；事件概率、效果 `chance`、
  动作组合等会消耗 RNG。
- 所有文件使用 UTF-8 无 BOM + LF；`toponymy.txt` 对 BOM 尤其敏感。
- 修改 `Civilization/data/*.txt` 后不需要重新编译 C++；修改 `Enums.h`、
  `ActionRegistry` 或任何 `.cpp/.h` 才需要重编译。
- 需要新增建筑/科技/动作时，按以下顺序改代码：
  1. `Enums.h` 增加枚举值（放在 `NUM_*` 之前）。
  2. `DataRegistry.cpp` 的 `kBuildingEnumNames` / `kTechIdNames` 增加名字映射。
  3. 在对应系统里补逻辑。
  4. `make -C Civilization clean && make -C Civilization -j4 test`。
  5. 重新评估 golden；这类改动不是纯数据 mod。
