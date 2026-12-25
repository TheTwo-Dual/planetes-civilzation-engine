# Planetes Civilization Engine — Architecture

当前分支：`feature/micro-macro-integration`  
当前版本：`3.4.0.0`（命名文化层）
模拟器入口：`Civilization/Simulation.cpp`  
构建系统：`Civilization/Makefile`（C++14，无第三方库）

---

## 1. 项目边界

本项目是一个**确定性宏观文明历史生成器**，为文字 RPG「Planetes」提供世界史后端。

它不负责：

- 实时渲染或玩家操作
- 逐人物理世界模拟
- 逐件物品、液体、温度、z-level
- 奇幻/魔法内容

它负责：

- 由地图种子和仿真种子生成一段可复现的文明历史
- 输出王国、城市、人物、战争、外交、贸易、文化、宗教、文物、事件链
- 为下游 RPG 提供可直接消费的历史事实和因果链

---

## 2. 目录结构

```text
.
├── ARCHITECTURE.md              # 本文件
├── CHANGELOG.md                 # 版本变更
├── README.txt                   # 快速开始
├── VERSION                      # 当前版本
├── docs/
│   └── rebellion-redesign.md    # 6.8 叛乱建国重设计分析（未实施）
├── mods/
│   ├── legend_of_the_unnamed/   # 《无名者传说》五族内容包与 RPG 规则
│   └── custom_culture/          # 自定义命名文化示例（纯数据）
└── Civilization/
    ├── Simulation.cpp           # 主循环与系统编排
    ├── GameContext.{h,cpp}      # 全局状态、RNG、地图、事件、人物
    ├── Kingdom.{h,cpp}          # 王国聚合状态
    ├── Types.h                  # Person/Settlement/EventRecord 等核心类型
    ├── *System.{h,cpp}          # 经济、人口、政治、战争、外交、文化等系统
    ├── Action*.{h,cpp}          # MA1-MA4 动作总线
    ├── Script*.{h,cpp}          # Z25 微脚本词法/语法/求值/属性解析
    ├── contracts/               # Query / Command / Serialization 契约
    ├── war/                     # 纯函数战斗计算
    ├── data/                    # 内容表、事件、叙事、脚本 Hook 数据
    ├── tests/                   # 42+ 个测试文件
    └── tools/
        ├── baseline.sh          # golden capture/check
        ├── gen_worldmap.sh      # 世界地图生成
        └── worldgen/
            └── Weather-Terrain.cpp   # 地图生成器源码（已入库）
```

`worldmap.bin` 和 `worldmap_rivers.bin` 是生成产物，不进入 Git。  
`tools/baseline.sh check` 在缺少地图时会自动调用 `tools/gen_worldmap.sh` 生成。

---

## 3. 主循环

一回合 = 3 个月。500 回合 = 125 年。

`Simulation.cpp` 的回合流水线：

```text
每回合：
  更新冷却
  随机打乱王国顺序
  对每个王国：
    年龄推进、政体、宗教、阶级
    经济、人口、卫生、领土、建城、军队、科技
    稳定度、凝聚力、叛乱、驻军哗变、叛逃
    王位死亡、革命、文明等级
    道路、补给站、遗迹、国内/隐藏/剧情事件
    灾害、灭绝检查
  全局：
    成年、年度生育、学者生成/流亡/迫害
    附庸纳贡
    文化传播
    联盟、国际事件、强国援助
    科技传播、盟友参战
    战争、围城、占领处理、复仇宣战
    人物性格演化
    压力网络共振
    外交、间谍
    动作总线
    世界战争检查、新王国
    贸易、商队、气候难民
    内部事件队列
    年度事件、瘟疫波
    历史快照
```

系统之间尽量通过以下方式交互：

- 只读查询：`contracts/*Query` + `ContractAdapters`
- 写入：`contracts/IGameCommand` / `GameCommandAdapter`
- 纯函数：`SystemCalc`、`war/`、`AIDecision`
- 事件：`EventRecord` + `GameContext::eventQueue`
- 数据表：`DataRegistry`、`data/*.txt`、`data/scripts/hooks/*`

### 3.1 内容数据外置（FR-4）

内容层与物理法则分离。建筑、科技树、内置事件模板不再写死在 `DataRegistry.cpp`，
而是放在 `Civilization/data/` 下：

| 文件 | 段名 | 内容 |
|------|------|------|
| `data/buildings.txt` | `[building]` | 建筑类型、成本、维护、上限、效果、科技门槛 |
| `data/techs.txt` | `[tech]` | 科技 ID、时代、权重、前置、互斥、标签门槛、效果 |
| `data/event_templates.txt` | `[event_template]` | 事件类型、概率、范围、冷却、条件、效果、文本 |

统一语法为分块 `key = value`，支持 `#` / `;` 注释、空行和 BOM 跳过。重复键
`effect`、`condition`、`prerequisite`、`conflict`、`required_flag` 按文件顺序追加。
`effect` 的内联字段为 `stat=..., value=..., duration=..., target=..., chance=...,
tag=...`；`condition` 为 `stat=..., op=..., value_num|value_bool|value_str=...`。

加载路径与顺序：

```text
init_data_registry()
  init_enum_name_maps()
  globalBuildingData = create_building_data()
  init_tech_pool()
  init_event_templates()
```

- `buildings → techs → event_templates` 的顺序不能调整；`init_tech_pool()` 依赖
  已经加载的建筑表。
- 枚举字符串映射（`BuildingType`、`TechID`、`TechEra`、`EventType`、`EffectStat`、
  `ConditionStat`）在加载前初始化；未知字符串 warning 并跳过该条目。
- 文件缺失、无法打开或没有任何有效条目时，回退到 `DataRegistry.cpp` 内的硬编码
  表，保证系统不崩溃。
- `globally_discovered`、`first_discovered_kingdom`、`last_triggered_turn` 是运行时
  状态，不写入 txt；初始化为 `false` / `-1`。
- 外部文件查找顺序：`CIV_BUILDINGS_PATH` / `CIV_TECHS_PATH` /
  `CIV_EVENT_TEMPLATES_PATH`、`data/`、`../data/`、可执行文件旁 `data/`。

FR-4 只搬移内容，不改变加载顺序和数值，因此 golden 基线保持不变。

---

## 4. 微观人物：Z25 与 Person

`Person` 是具名人物，不是全体人口。

当前人物来源：

- 国王
- 指挥官
- 贵族/平民种子
- 后代
- 学者
- 平民代表（CR-1）

`Person` 包含：

- 需求满意度：财富 / 权力 / 安全
- 偏好权重
- 性格：aggression / greed / caution / industriousness / diplomacy
- 压力 `pressure`、惯性 `inertia`、忠诚
- 家族：父/母/子女
- 记忆：`MemoryEvent`、`memory_event_ids`
- 人物关系：`relations`
- 王国关系：`kingdom_relations`
- 行为冷却、最近动作回合
- 社会心理：`mood`（0~100，默认 50）、永久 `traumas`、`values`（honor / vengeance / survival）

普通人口仍以城市年龄组和统计量存在。  
因此“微观驱动宏观”是**精英人物 + 城市聚合 + 王国系统**，不是逐人人口模拟。

### CR-1：平民代表

城市人口超过 500 时，`PersonSystem::promote_commoners` 最多提拔 1~2 名
`is_commoner_representative` 人物，并从城市人口中扣除其家庭规模。默认地图
城市尺度较小，因此总人口 >500 的王国会选一个城市化聚集区作为回退入口；
每座城市最多 2 名代表，全图最多 64 名代表，避免代表数量随人口无限增长。

平民代表的压力 P 由城市幸福度、地方隐性事件、饥荒、税负、围城、瘟疫、
商路战争中断与王国合法性共同计算；`update_commoner_pressure` 在旧人格系统
之后再次覆盖，保证动作总线读取的是底层压力。

代表动作与 MA 总线共用评分/执行/叙事链路：

- `petition`：向国王请愿，消耗国库与合法性，降低城市压力
- `riot`：P>70 且城市幸福度<30 时冲击官署；成功才写世界历史
- `join_rebellion`：带领家庭投奔邻国异端起义

这些动作不修改王国/城市之外的状态；暴动成功会写入城市隐性事件和
`world_history.txt`，流亡/请愿写入人物生平与城市账本。

### CR-2：社会心理与创伤

`Person` 新增三类心理状态：

- `mood`：0~100 的情绪值，默认 50；每回合按需求满足度、压力、战争、
  饥荒、税负、瘟疫、国库与城市幸福度缓慢变化。
- `traumas`：永久创伤标签，如“目睹屠城”“家破人亡”“被国王背叛”
  “商队被盟国劫掠”“丧子之痛”“战败之耻”“围城饥荒”“流亡”。
- `values`：`honor` / `vengeance` / `survival`。背叛创伤会把高荣誉者
  推向复仇：`honor` 归零、`vengeance` 拉满。

心理状态通过 `UtilityEvaluator` 进入动作总线：低落情绪压低常规合作动作，
放大暴动、暗杀、篡位、宣战等极端动作；每一条永久创伤都会削弱理性计算。
`honor >= 1.0` 时暗杀与背叛盟友的效用为 0；`vengeance` 对仇国宣战提供
+30 效用；`mood < 10` 且 `pressure > 80` 时人物进入疯狂，极端动作获得
显著加成。只有国王、将领等著名人物发疯或积累至少 3 条创伤时，才写入
`world_history.txt`；所有 NPC 的 `legends.txt` 都增加心理状态与创伤行。

快照 schema 从 30 升到 31，`PersonSerializer` 追加 `mood`、`traumas`、
`values`；`traumas` 与 `values` 使用确定性排序，保证重放一致。

#### CR-2 非理性动作

动作总线新增三个原子动作，统一由 `UtilityEvaluator` 评分、`ActionExecutor`
执行，并把事件接入现有 `parent_event_id` 因果链：

- `madness_rampage`：Person 对 Person 或 Settlement。触发条件为
  `mood < 15` 且 `pressure > 85`；崩溃状态下效用为 100，其他人物动作
  被压到 99 以下，确保鱼死网破优先。对人物目标时双方大概率死亡；对城市
  目标时人口锐减、国库与驻军受损、稳定度下降，行为者死亡。叙事绑定
  `madness.kill`（人物目标）或 `madness.war`（城市目标）。
- `martyrdom`：Person 对 Kingdom。要求极深创伤，并且信仰/荣誉极高且国家
  不支持其信仰，或平民代表在高压力下自焚。执行后人物死亡，国家异端状态、
  教士权力、宗教人口占比上升，稳定度下降，并向事件队列压入一场
  `REBELLION`；该延迟事件的 `parent_event_id` 指向殉道事件。
- `desert_and_plunder`：Person 对 Kingdom。要求 `loyalty < 10`、
  `led_troops > 0` 且国家连续欠饷至少 3 回合。执行后将领带兵叛逃，城市
  驻军与国库被清空、人口与幸福度下降，行为者脱离王国成为流寇。

`ActionRegistry` 现在允许同一 `id + actor_scope` 在不同 `target_scope`
下共存，并新增三参数 `find_action` 查询；`madness_rampage` 使用
`PERSON_OR_SETTLEMENT` 目标层，单个动作描述同时覆盖人物与城市。

#### 动作叙事语料与嵌套模板

`NarrativeTranslator` 支持 `{grammar.*}`、`{action.*}`、`{tpl.*}` 三类
嵌套模板递归展开；展开结果再替换 `{attacker}`、`{defender}`、
`{settlement}`、`{person}`、`{dead}` 等参数。2.19 导入 140 条动作叙事：
`action.verb_declare_war` / `massacre` / `vassalize` / `marry` / `raid`
各 20 条，以及 `tpl.combo_war_and_vassalize` / `war_and_massacre` /
`marry_and_vassalize` / `raid_and_marry` 各 10 条。组合模板通过嵌套
`{action.verb_*}` 引用动作动词模板，保证同一事件链的叙事风格一致。

---

## 5. 动作总线：MA1-MA4、CR-3 与 CR-4

### MA1：通用动作

- `ActionRegistry`：注册动作
- `UtilityEvaluator`：计算效用
- `ActionExecutor`：执行状态变更
- `ActionCompositor`：在 Kingdom 层选择 Top 1 / Top 2 组合
- `ActionSystem`：按 Kingdom / Settlement / Person 三层选择动作

### MA2：真实效果

动作不再只写叙事：

- `vassalize`：附庸、纳贡、阻止反向附庸
- `declare_war`：写入战争矩阵
- `marry`：改善外交、写入记忆
- `assassinate`：目标死亡，君主死亡进入继承

### MA3：跨层动作网络

- `secede`：城市独立
- `riot`：平民暴动
- `usurp`：人物篡位
- `flee`：人物/学者叛逃
- `aid`：王国赈灾

### MA4：原子动作与脚本效用

- `massacre`：战时屠城；必须先处于战争状态；冷却已由废墟、重建费与外交反噬取代
- `raid`：边境劫掠；转移城市财富、削减人口与驻军，不自动宣战
- `incite_heresy`：资助异端 + 宗教裂痕

旧宏动作 `subjugate_and_marry`、`siege_and_massacre` 已从注册表与执行器移除。

### CR-3：动作组合器

`ActionCompositor` 按同一 Actor + 同一组合目标收集候选：

1. 选出效用最高的 Top 1。
2. 从同一目标组中移除 Top 1 的动作 id，再选 Top 2。
3. Top 2 严格高于 `40.0` 时，将 `(Action_A, Action_B)` 交给
   `ActionExecutor::execute_combo`。

已登记组合：

| Top 1 | Top 2 | 组合 |
| --- | --- | --- |
| `declare_war` | `massacre` | `tpl.combo_war_and_massacre` |
| `declare_war` | `vassalize` | `tpl.combo_war_and_vassalize` |
| `marry` | `vassalize` | `tpl.combo_marry_and_vassalize` |
| `raid` | `marry` | `tpl.combo_raid_and_marry` |

战争类组合要求 Top 1 为战争动作；若顺序相反，走兜底执行。未登记组合
使用通用兜底：不含战争动作时顺序执行两个原子动作，含战争动作时只执行
Top 1，避免把次要动作升级为额外战争。

### CR-4：高烈度动作的代价

`massacre`：

- 城市人口清零，建筑、工人、建造队列全部摧毁，`ruined=true`。
- 按死亡人口与建筑数计算 `rebuild_cost`；废墟不产生产出、不参与贸易匹配。
- 屠城者进入 20 回合 `massacre_notoriety_until`：全局外交 -50，状态期内每回合继续下降。
- 相邻国家对屠城者的 `declare_war` 效用 +50。
- 执行屠城的统帅获得 `极度血腥` 创伤，`pref_raid` 上升。

`vassalize`：

- 宗主立即支付国库的 20% 作为驻军维持费。
- 附庸国贵族/将领获得隐藏 `revanchism`，每回合累积并计入 P 值。
- 宗主国库低于 25 或常备军不足以维持驻军时，附庸立即独立并宣战。

`UtilityEvaluator` 不再为高烈度动作增加人工扣分：它读取真实国库、目标
重建成本和双方常备军，支付不起或守不住时自然返回 0。

### CR-5：地形、兵种克制与士气

`MilitaryState` 新增 `morale`（0~100，默认 100）。每回合 `update_army_morale`
结算：

- 任一城市被围城，或国库破产/欠饷：全国军队士气 -10。
- 否则由最高统帅的 `martial` 与 `P` 值驱动缓慢恢复。
- 战败按伤亡比例大幅扣士气；胜利小幅恢复。

`war/AttackCalc` / `war/DefenseCalc` 读取双方士气，士气越低有效攻防越低；
`war/CasualtyCalc` 同时按士气放大溃散方伤亡。
`war/CombatContext` 的兵种克制乘数继续生效，并叠加：

- 骑兵在平原获得冲锋加成；在山地/丘陵战斗力减半。
- `LAYER_MOISTURE >= 0.70` 的河流/湿地使攻击骤降，进攻方伤亡倍率上升。
- `Settlement.terrain_type` 记录城市地形，Z25 可读 `settlement.terrain_type`。

溃逃与死战：

- 单场伤亡超过 30%，或士气低于 20：触发溃逃。
- 溃逃军队额外流失人口，统帅可能被俘；防守方溃逃时城市直接易手。
- 守军士气 >=80 且兵力不超过进攻方 2 倍时触发死战不退：双方伤亡 ×1.5。
- 死战且进攻方侵略性 >0.65 时，城市大概率遭到屠城。

惨烈战役（死伤 >=1000）会给幸存统帅增加 `尸山血海` 创伤，并提升
`Person.prestige`；威望会参与后续篡位效用与驻军哗变评分。

脚本 Hook：

```text
Civilization/data/scripts/hooks/examples/hook_action_score.txt
```

仓库内置的是示例 Hook，放在 `Civilization/data/scripts/hooks/examples/`，
默认不加载；用 `CIV_HOOKS_PATH` 指向示例目录，或把文件复制到发现目录后启用。

脚本可读取：

- `person.*`（含 `person.prestige`）
- `kingdom.*`
- `military.morale`
- `settlement.*`（含 `settlement.terrain_type`）
- `action.*`

并可通过：

```text
action.<id>_score += ...
action.score += ...
```

调整最终效用。脚本只支持受限表达式，不执行任意代码。

---

## 6. 因果链：Event ID

`EventRecord` 的关键字段：

```cpp
int event_id;
int parent_event_id;
EventType type;
int primary_kingdom_id;
bool is_international;
```

动作系统会为顶层动作生成【结构性压力】父事件。  
后续事件通过 `parent_event_id` 继承父事件：

- 宣战 -> 围城 -> 哗变
- 暗杀 -> 继承危机
- 城市独立 -> 新王国建国
- 宏动作 -> 联姻/附庸/屠城/异端子事件

这让下游 RPG 可以直接查询：

```text
某次屠城的父事件是什么？
某次叛乱由哪次饥荒/战争/煽动引发？
某位国王的死亡如何进入继承危机链？
```

---

## 7. 确定性与可复现性

### CR-8：季节、冬季战争与改革进度

1 回合 = 3 个月，`Season` 按 `turn % 4` 轮转，`GameContext.current_season`
是所有季节效果的唯一入口。

农业与建设：

- 春夏粮食 ×0.3、秋收 ×2.0、冬季 ×0.0。
- 冬季工地停工，但仍按建造队列消耗粮草；国库为负时进度回退。
- 冬季缺粮会推高平民压力。

战争：

- `season_march_speed` 在冬季返回 0.5；`WarState.campaign_progress`
  每回合按 `100 × 行军速度` 推进，进度满后才发生会战；非冬季每回合会战，冬季隔回合会战。
- 冬季围城防御 +30%，军队粮耗 ×2，士气每回合 -4。
- 冬季 AI 降低开战与劫掠效用，秋季提高劫掠效用。

商队：

- 冬季速度从 20 降到 10。
- 暴风雪失联使用 `(turn, caravan_id, route_id, owner_id)` 派生的局部
  `mt19937`，不消耗 `global_rng`。

税制与政令：

- `PoliticsState` 保存 `pending_tax_*` 与 `pending_policy_*`。
- 改革持续 2~3 回合；期间输出剩余回合，完成后触发 `【税制改革】` /
  `【政令生效】`，内乱时触发 `【政令作废】`。
- 快照 schema 33 序列化全部进度字段。

### CR-6：文化产物实体化与知识毁灭

`CulturalWork` 是实体，不是统计值：

- `WorkType`：`EPIC`、`POEM`、`SCRIPTURE`、`SCULPTURE`。
- 作品字段：`id`、`title`、`creator_id`、`origin_kingdom_id`、`city_id`、
  `turn_created`、`cultural_weight`、`is_destroyed`、`owner_kingdom_id`、
  `origin_religion`、`known_kingdom_ids`。
- `GameContext.cultural_works` 按创建顺序稳定存储；快照 schema 34 序列化全部字段。

创作：

- `create_art` 是 `PERSON -> SETTLEMENT` 动作，注册在 MA 动作总线。
- 效用由创伤数量、屠城/血腥标签、低 mood、高 pressure、学者身份、识字率、
  城市等级与国库共同决定；没有资源时返回 0。
- 类型选择：屠城/血腥创伤 -> 史诗；学者与高识字率 -> 经书；其余 -> 长诗/雕塑。
- 标题借用 Z22 `NameGenerator::generate_epic_event_name`，例如
  `黑沼城_大屠杀` -> 《黑沼城大屠杀挽歌》。
- 创作扣除国库，写入 `【文化巨作】` 事件、人物生平与
  `hook_cultural_work_created`。
- 创作文本从 `grammar.cultural_work.{epic|scripture|poem|sculpture}` 取用。

传播与毁灭：

- 每 10 回合，作品按确定性地缘概率传入邻国，写入 `known_kingdom_ids` 与
  `【流传】` / `【异端经卷】`。
- 同一史诗在两国传阅会混合文化向量并提高外交关系（文化共鸣）。
- 异国经书会提高该国人物压力、`has_heresy`、降低稳定度；极端情况下触发
  `【宗教战争】`，文本由 `tpl.religious_war_caused_by_book` 组合
  `grammar.culture.heresy_scroll` 与 `grammar.culture.religious_war`。
- 屠城调用 `destroy_city_works`：作品标记失传，写入 `【焚书】`，并降低城市
  所属国的稳定度/凝聚力/合法性/识字率；文本由 `tpl.knowledge_destruction`
  组合 `grammar.culture.burn_book` 与 `grammar.culture.lost_forever`。
- 劫掠调用 `transfer_works`：按确定性概率把作品运往胜者首都，写入 `【战利品】`。
- `legends.txt` 新增【文化产物列传】；`world_history.txt` 新增
  `cultural_work`、`knowledge_destruction`、`cultural_loot`、`cultural_heresy`、
  `cultural_spread`、`religious_war` 分类。
- 脚本属性：`kingdom.cultural_works_count`、`work.is_destroyed`、
  `work.cultural_weight`、`work.type`、`work.city_id`、`work.origin_kingdom_id`、
  `work.age`。

### CR-7：数据驱动命名文化

`CultureData` 把“文化向量”从纯随机初始值扩展为可选的数据定义：

- `Civilization/data/cultures.txt` 提供核心文化表；`CIV_CULTURES_PATH` 可指向 mod
  文件。文件格式为 `[culture:id]` 段 + `name/description/values/traits` 与可选
  `food_mod/gold_mod/military_mod/research_mod/growth_mod/diplomacy_mod/culture_change_mod`。
- `CIV_NAMED_CULTURES=1` 时，`create_kingdom()` 在王国命名后按
  `hash(kingdom.name + id)` 稳定选择一个文化，写入 `Kingdom.culture.key` 并覆盖
  初始四维向量；未开启时沿用原有随机文化，golden 不变。
- `Kingdom::update_cached_effects()` 在重置缓存后叠加文化乘数/加值，因此文化传统
  会长期影响粮食、金库、军事、研究、人口、外交与同化速度。
- 叛乱建国继承母国的 `culture.key`；文化作品记录 `origin_culture_key`，随快照
  schema 39 序列化。
- `kingdom_*.bin` 输出 `文化传统: 名称（特质）`；`legends.txt` 的文化产物列传
  输出作品原属文化。
- `mods/custom_culture/` 是纯数据示例：`activate.sh` 只设置
  `CIV_NAMED_CULTURES=1` 与 `CIV_CULTURES_PATH`，不修改 C++ 或核心 golden。

### CR-7A：脚本变量、算术、条件与有限循环

Z25 微脚本在保持旧语法兼容的前提下增加了可控的程序化能力：

- `ScriptLexer::tokenize_expression` 支持 `+ - * /`、括号与一元负号。
- `ScriptExpression` 统一负责算术表达式、比较条件和属性收集；触发求值与效果执行共用同一套规则。
- `let <name> = <expr>` 定义本次脚本运行期变量，不持久化；变量优先于同名属性解析，也可作为效果动作目标。
- `effect_if <condition>:` / `else:` 是效果块，条件复用 `> < >= <= == !=` 比较语法，可嵌套。
- `for_each_settlement_in_kingdom` / `for_each_person_in_kingdom` /
  `for_each_treaty_in_kingdom` 遍历前按 ID 排序；循环内通过
  `loop.settlement.*`、`loop.person.*`、`loop.treaty.*` 读写当前实体。
- `PropertyResolver` 保存可嵌套保存/恢复的 loop 上下文；`loop.settlement.local_issues`
  以数量语义写入，`loop.treaty.trust` 可写。
- 每次脚本执行最多 `MAX_SCRIPT_OPS_PER_RUN = 10000` 个操作，AST 递归深度最多
  `MAX_SCRIPT_DEPTH = 16`；超限向 stderr 输出 warning 并中止，不影响模拟主循环。
- 只读保护继续生效：`person.is_alive`、`kingdom.alive` 及 `loop.person.is_alive`
  等属性只 warning，不写入。
- 不消耗 `global_rng`，循环容器均为 vector/map 并显式按 ID 排序。

### CR-7B：持久脚本变量与外部组合动作规则

在 CR-7A 的运行期变量之外，新增跨回合持久变量与热加载组合规则：

- `GameContext::script_vars` 保存 `std::map<std::string, double>`，键为
  `<script_id>:<name>`；`ScriptEngine` 以 Hook 名、文件名词干或显式
  `set_script_id()` 作为命名空间，因此不同脚本互不污染。
- 脚本语法支持 `script_var.<name> = <expr>`、`+=`、`-=` 与条件读取。
  未写入的变量读作 0；变量不自动递减，冷却等语义必须由脚本显式维护。
- 每个脚本最多 64 个变量，变量名长度不超过 64；写入值 clamp 到
  `[-1e9, 1e9]`，非有限值归零。写入第 65 个新变量会被拒绝。
- 快照 schema 升到 35；`ScriptVarStateSerializer` 按 key 排序序列化/恢复
  `script_vars`，保证 roundtrip 与快照确定性。
- `data/scripts/action_combos.txt` 定义外部组合规则：`[combo]`、`id`、
  `action_a`、`action_b`、`narrative_key`、`condition_all:`、`mode`、
  `allow_war_combo`。默认文件为空，不改变既有基线。
- `ActionComboRegistry` 解析规则时安全跳过缺失字段、未知属性、非法 mode、
  超长/超量条件并输出 warning；规则按 id 排序，文件按 mtime/size 热加载。
- `ActionCompositor::select` 先按 id 顺序匹配外部规则，再回退 CR-3 的
  内置 Top-2 组合逻辑。条件复用 `ScriptExpression` 与 `PropertyResolver`，
  支持 `kingdom.official_religion`、`kingdom.has_religion(MONOTHEIST)` 等。
- 外部规则默认 `mode = sequential`：由独立的
  `execute_external_action_combo` 依次执行 `action_a` 与 `action_b` 的真实
  效果，不修改 MA 的 `ActionExecutor`。含战争动作时仍执行 CR-3 的 Top1
  保护，除非规则显式 `allow_war_combo = true`。
- 每次完整外部组合先写入父事件，再把子动作事件挂到父事件
  `parent_event_id` 下；覆盖既有组合的 `narrative_key` 只影响父事件叙事，
  不会重复执行效果。
- 新增示例 Hook `hook_script_var_cooldown` 演示 `script_var.cooldown == 0`
  触发、写入 10 后保持冷却，不隐式递减。

### 7.1 两个种子

- `MAP_SEED`：世界地图生成种子，默认 `12345`
- `SIM_SEED`：仿真随机种子，默认 `12345`

### 7.2 地图生成

生成器源码：

```text
Civilization/tools/worldgen/Weather-Terrain.cpp
```

脚本：

```bash
Civilization/tools/gen_worldmap.sh [输出路径]
```

`tools/baseline.sh check` 在 `worldmap.bin` 缺失时会自动生成。

已验证：

```text
seed=12345 -> worldmap.bin sha256
3ad248ddfa0b328ab423a6b7aad85731b96c63a759f1802faedd45e999672fe5
```

该文件与仓库历史基线使用的地图字节完全一致。

### 7.3 有序容器

FR-1 将影响决策/输出的无序迭代改为有序：

- `TerritoryState::tiles`、`road_tiles`、`supply_stations` -> `std::set<int>`
- `unlocked_flags` -> `std::set<std::string>`
- `Person::relations`、`kingdom_relations` -> `std::map<int,double>`
- `Person::satisfaction`、`preference` -> `std::map<NeedType,double>`
- `Settlement::local_religions` -> `std::map<ReligionType,double>`
- `Settlement::assigned_workers` -> `std::map<BuildingType,int>`
- `TradeState::records` -> `std::map<int,SettlementRecord>`
- `Kingdom::domain_urgency`、`domain_progress`、灾害惩罚 -> `std::map`
- 邻国集合、共同记忆集合、输出统计等局部容器 -> `std::set` / `std::map`

仅用于 `find/count` 的无序容器保留，因为遍历顺序不影响结果。

### 7.4 随机数

- 生产代码统一使用 `GameContext::global_rng`
- 不使用 `random_device` / `rand()` / 独立随机源
- 测试中验证 RNG 抽取次数
- 插入、删除、重排随机调用会改变 golden

注意：`std::uniform_real_distribution`、`std::normal_distribution`、`std::shuffle`
的具体实现由 libstdc++ 版本决定。因此 golden baseline 绑定到生成它的
GCC/libstdc++ 工具链；CI 固定 `ubuntu-24.04`，不要在未重新捕获基线的情况下
直接升级 CI 镜像。

### 7.5 回归测试

新增：

```text
Civilization/tests/test_determinism_fr1.cpp
```

覆盖：

- 宗教映射不同插入顺序 -> 相同主导宗教/异端率
- 贸易记录不同插入顺序 -> 相同快照
- 领土集合不同插入顺序 -> 相同边界判断
- FR-2：人物 ID 索引在扩容/删除后仍正确
- FR-2：城市人物压力缓存在增删人物后失效并重建

### 7.6 性能底座（FR-2）

ActionSystem 的目标检索不再反复扫描全量实体：

- `GameContext::person_index`：`PersonID -> persons` 下标，`find_person`
  从 O(N) 降为 O(log N)。`add_person` / `remove_person` 自动维护；若调用方
  直接写 `persons`，查找时会线性修复索引。
- `GameContext::person_pressure_cache()`：一次遍历统计每城存活人物压力
  总和/人数；`UtilityEvaluator::settlement_pressure` 直接查缓存。
- `CityNotablesCache`：`ActionSystem::tick` 开始时一次遍历 `ctx.persons`，
  按城市缓存候选人物；`notable_in_city` 只扫描该城市，不再扫描全图。
- `MAX_ACTION_CANDIDATES = 5`、`LARGE_SCALE_KINGDOMS = 32`：存活王国超过
  32 时，王国/城市/暗杀目标先做低成本粗筛，再截断到 Top 5；当前 21 王国
  基线不进入该分支，保证 golden 不变。
- 动作执行可能移动/杀死人物，因此缓存会在每个已执行动作后刷新；这保证
  与逐次全量扫描等价。

基准：

```bash
make -C Civilization benchmark
```

本机 `-O2`、1000 回合、`sim_seed=12345` 的参考值：

```text
benchmark: turns=1000 sim_seed=12345 elapsed_sec=34.6 peak_rss_mb=361.0 rc=0
```

FR-2 前同一环境约 `40.2s`。1000 回合的剩余主要热点是
`recover_control` / `WorldQueryAdapter` 地图控制查询，不在 ActionSystem。

---

## 8. 当前基线

FR-1 前的 MA4 基线：

```text
checks=4855 failures=0
turns=500 sim_seed=12345 map_seed=12345
files=26 hash=4883e56d641acf59
```

FR-1 将空间/人物/贸易/宗教迭代改为确定顺序后，历史分支发生变化，重新捕获基线；
CR-1 接入平民代表后重新捕获；CR-2 接入社会心理、创伤、非理性动作与动作叙事语料后再次重新捕获；
CR-3 将 Kingdom 宏动作替换为原子动作 + Top 1/Top 2 组合后重新捕获；
CR-4 接入废墟、天下共讨与附庸统治成本后再次重新捕获：

```text
checks=6785 failures=0 failed_cases=0
turns=500 sim_seed=12345 map_seed=12345
files=39 hash=4c9388bf2fc29faf
Baseline OK: all output files match golden
```

CR-4 的 500 回合期末存活政权为 28 个，高于 CR-3 的 3 个。

FR-3B 将外交战争状态统一到 `warMatrix`、把条约背叛历史独立为 `betrayal_history`、
修正市场周期事件时间戳与动作金库/战利品/贡赋语义后，历史分支改变并重新捕获。

首次捕获（`2.27.0.0`）出现 500 回合零存活政权。逐项二分定位到 6.12：把经济、人口、
幸福度、人物与政治中的 `war.timer` 全部替换成 `warMatrix` 后，宣战本身就会触发
军队粮耗翻倍、战时节育死亡率、幸福度/士气/凝聚度下降与叛乱压力，国家在首次会战前
即被持续惩罚拖垮。`2.27.0.1` 因此把战争语义拆成两层：

- `warMatrix`：外交战争状态，用于 `AT_WAR` / `AT_PEACE` 事件条件、外交援助、
  科技战时研发折损、冬季士气与网络共振原因。
- `war.timer`：已发生会战次数，继续作为经济、人口、幸福度、人物压力与政治惩罚的强度代理。

```text
checks=7637 failures=0 failed_cases=0
turns=500 sim_seed=12345 map_seed=12345
files=58 hash=8a32427983e9215a
Baseline OK: all output files match golden
```

新轨迹在 500 回合时存活 47 个政权，`kingdom_*.bin` 恢复生成。旧 CR-7B 基线为
`files=55 hash=29758840b04d0380`，仅作为历史记录保留。

FR-3D 将投降割地改为定居点转移、增加 60 回合占领期、建国后人物位置同步，并把
王国上限改为按存活王国数判断；同时保留旧叛乱建国路径。新轨迹重新捕获：

```text
checks=7718 failures=0 failed_cases=0
turns=500 sim_seed=12345 map_seed=12345
files=60 hash=5c606a5448996097
Baseline OK: all output files match golden
```

FR-3D 的 500 回合期末存活政权为 49 个。占领相关字段：
`Settlement.occupied_until_turn`、`former_owner_kingdom_id`、`occupation_resistance`；
每回合由 `WarSystem::process_occupations()` 在围城结算后处理，60 回合后消化。
快照 schema 为 38。

FR-3E 修复 `RulerState::memories` 继承追加问题，改为替换继承，并给国王/将领
记忆加硬上限（128 / 64 条）；1000 回合峰值 RSS 从 2663 MB 降到 552.6 MB。
500 回合重新捕获为：

```text
checks=8510 failures=0 failed_cases=0
turns=500 sim_seed=12345 map_seed=12345
files=73 hash=4170163f7ff0ed4b
Baseline OK: all output files match golden
```

FR-3E 的 500 回合期末存活政权为 64 个。FR-4 把建筑、科技树、事件模板外置到
`data/buildings.txt`、`data/techs.txt`、`data/event_templates.txt`；因为加载顺序和
数值与硬编码完全一致，FR-4 时 golden 保持 `files=73 hash=4170163f7ff0ed4b` 不变。
当前测试数为 `14942 checks / 0 failures / 0 failed cases`。

FR-5A2a 修复三个 P0 灭绝问题（单城共振夺走最后首都、屠城废墟被当作废弃村落删除、
首都丢失后未重新指定首都）。三修复改变了历史分支，当前权威基线为：

```text
checks=14942 failures=0 failed_cases=0
turns=500 sim_seed=12345 map_seed=12345
files=50 hash=c2b6a9e3721f49da
Baseline OK: all output files match golden
```

FR-5A2a 的 500 回合主基线期末存活 39 个政权（`CIV_EMERGENT_RELIGIONS=0`）。
验收标准已改为“单基线 + 多样性”，见 `docs/acceptance-criteria.md`：

- 主基线 seed 12345：关闭和打开 A3 都必须 >= 30 存活；
- 多样性 seed 7 / seed 1：关闭 >= 1，打开不得低于关闭值；
- 不要求 3 个 seed 都 >= 40，也不要求不同 seed 的存活数或历史路径接近。

FR-5A2a 六次运行、A3 打开后的 seed 1 退化（17 -> 14）及
`CIV_RELIGION_CONVERSION=0` 的 bisect 结果见
`docs/reports/fr5a2a_validation.txt`。本次不通过修改阈值或调参来拍平 seed 差异。

6.8 的“城市直接改旗易帜”新路径没有接入主循环：完整接入后 500 回合存活政权降到
5 个，低于 20 的安全下限。逐项二分显示，问题不是占领经济，而是叛乱路径改变后
RNG 抽取顺序、城市拓扑与新生政权人口/建筑/合法性组合共同造成的早期历史分叉。
三个候选方案与数据见 `docs/rebellion-redesign.md`，下一轮讨论后再实施。

`2.13` 的 `26/4883...` 是旧无序迭代下的历史基线，不再作为当前基线。  
当前唯一权威基线是 `Civilization/tools/baseline/golden/` 与 `baseline.sh check` 的结果。

---

## 9. 构建、测试、CI

```bash
make -C Civilization app
make -C Civilization test
make -C Civilization benchmark
Civilization/tools/baseline.sh check
```

Sanitizer：

```bash
make -C Civilization test-asan
```

CI：

```text
.github/workflows/ci.yml
```

包含：

- `make clean && make -j4 test`
- `./tools/baseline.sh check`
- `make -j4 test-asan`（ASan + UBSan）

CI 固定 `runs-on: ubuntu-24.04`。原因是 `<random>` 分布和 `std::shuffle`
的实现随 libstdc++ 版本变化；在 Ubuntu 26.04 / GCC 15 上，地图生成和
500 回合历史会与当前 golden 不同。固定 runner 保证 CI 与基线使用同一
工具链。若升级 runner，必须在该环境重新执行 `tools/baseline.sh capture`
并提交新的 golden。

---

## 10. 工程约束

1. `Civilization/*.h` / `*.cpp` 使用 **UTF-8 无 BOM + LF**。
2. 不要写回 GBK；下游若需要 GBK，应在导出层转码。
3. 修改 `Kingdom.h` 字段顺序等于改 ABI，必须 `make clean` 全量重编译。
4. 所有随机数走 `GameContext::global_rng`。
5. 跨系统只读走 Query，写入走 Command。
6. 任何影响决策/输出的容器遍历必须是有序的。
7. 修改基线后必须重新 `capture`，并清理旧 golden 文件。

---

## 11. 已知边界

- 不是《矮人要塞》式逐人/逐物/逐格模拟
- 没有 z-level、流体、温度、物品品质、身体部位
- 经济是聚合经济，不是逐工坊/逐商品
- 文化/宗教是 4 维向量 + 4 种宗教，不是语言/神话/艺术体系
- 动作目标是精英采样，不是全体人口
- 脚本能力受限，不能注册新系统
- 无头批处理，没有玩家交互界面

这些边界是当前产品定位的一部分，不是 FR-1 的修复目标。
