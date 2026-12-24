# 程序审查报告

审查日期：2026-12-24  
审查对象：`planetes-civilzation-engine` 工作区  
审查基线：`feature/micro-macro-integration` / `416916e` / `3.4.0.0`  
审查方式：目录与构建脚本检查、主循环阅读、系统分层与数据流核对、测试/golden/ASAN
复核、文档与工作区一致性检查、A6 输出抽样验证。本文档是交接用的**结论性审查**，
不是逐行代码注释或安全审计报告。

## 1. 结论摘要

- 程序可以完整构建、测试、运行和复现 golden。
- 当前权威测试为 `15316 checks / 0 failures / 0 failed cases`；ASAN/UBSAN 同样通过。
- 当前权威 golden 为 50 个文件，`turns=500 sim_seed=12345 map_seed=12345
  files=50 hash=c2b6a9e3721f49da`。
- FR-6A0 A1–A6 已实现；A6 是纯输出层，不改变模拟状态、RNG、外交/战争矩阵或事件预算。
- 未发现阻断运行的 P0 级代码缺陷。
- 主要风险不在模拟代码，而在**文档漂移、生成物/包边界、golden 与工具链绑定、
  A6 人工验收未接入 CI**。
- 源码、golden 文本和当前输出实测均为 **UTF-8 无 BOM + LF**；历史记忆中的 GBK
  描述已过期，不能按 GBK 重新读写源码。

## 2. 项目边界与定位

项目是文字 RPG「Planetes」的**确定性宏观文明历史生成器**。它生成世界史事实、
人物纪事、战争/外交/贸易/文化/宗教/阵营结果和可追溯事件链，不负责实时渲染、
玩家操作、逐人/逐物/逐格物理模拟或奇幻内容。

核心输入：

- 地图种子 `MAP_SEED`，默认 `12345`。
- 仿真种子 `SIM_SEED`，默认 `12345`。
- 回合数，默认 500；一回合 = 3 个月。
- `Civilization/worldmap.bin` 与 `worldmap_rivers.bin`。
- `Civilization/data/` 下的内容表、叙事、名字、脚本。
- 可选的 `CIV_*` 环境变量和 mod 数据路径。

核心输出：

- `output/world_history.txt`：纪元历史、系统状态、重大转折点、阵营格局/兴亡。
- `output/legends.txt`：人物、文物、文化作品、阵营纪事。
- `output/chronicle.txt`：世界编年史。
- `output/international.bin`、`history.bin`、`trade.bin`、`timeline.csv`。
- `output/kingdom_*.bin`、`roads.bin`、`territory.bin`、`fallen_kingdoms.bin`、
  `trade_routes.txt`。
- 可选 `output/faction_trace.csv`、`output/religion_trace.csv`。

## 3. 总体架构

```text
main()
  -> run_simulation()
     -> load_world(worldmap.bin)
     -> init_data_registry() / CultureData / ReligionSystem
     -> initialize_first_kingdom()
     -> per turn:
          advance reforms / climate / memory decay
          per kingdom:
            age, government, religion, classes, economy, population,
            territory, buildings, army, technology, stability, rebellion,
            king death, civilization level, roads, ruins, events, disasters
          annual / periodic:
            adulthood, reproduction, scholars, commoners, culture spread
          global:
            cultural works, alliances, factions, international events,
            tech spread, ally join wars, faction common defense,
            wars, sieges, occupations, revenge declarations,
            personality/psychology, network resonance, diplomacy,
            espionage, action system, world war, new kingdoms, trade,
            caravans, climate refugees, internal event queue
          output checkpoint / history snapshot
     -> final exporters
```

### 3.1 状态与所有权

| 层 | 主要类型 | 责任 |
|---|---|---|
| 全局上下文 | `GameContext` | RNG、地图矩阵、事件日志、人物、阵营、宗教实例、条约、商路、脚本变量 |
| 王国聚合 | `Kingdom` | 经济、人口、军事、政治、领土、文化、科技、人物名册、缓存修正 |
| 人物 | `Person` | 需求、压力、惯性、性格、心理、家族、关系、生平 |
| 聚落 | `Settlement` | 人口年龄组、地方文化/宗教、建筑、生产、地形 |
| 世界地图 | `WorldData` | 地形、海拔、湿度、河流、资源层 |
| 快照 | `contracts/StateSerializers.h` | schema 41 的序列化/反序列化 |
| 输出 | `OutputSystem` / `HistoryExporter` | 只读导出，不改变模拟状态 |

### 3.2 系统分层

| 领域 | 代表文件 | 说明 |
|---|---|---|
| 入口/编排 | `Simulation.cpp`、`Simulation.h` | 回合流水线、输出顺序 |
| 经济 | `EconomySystem.*`、`SystemCalc.*` | 资源、税收、国库、生产、市场 |
| 人口/卫生 | `PopulationSystem.*` | 年龄组、生育、死亡、卫生、瘟疫 |
| 政治/叛乱 | `PoliticsSystem.*`、`PersonSystem.*` | 政体、合法性、稳定、叛乱、王位、继承 |
| 军事/战争 | `WarSystem.*`、`war/` | 宣战、会战、围城、占领、士气、地形 |
| 外交 | `DiplomacySystem.*`、`contracts/*` | 矩阵、条约、同盟、附庸、外交事件 |
| 贸易/商队 | `TradeSystem.*`、`CaravanSystem.*` | 路线、价格、利润、劫掠、暴风雪 |
| 文化/文物 | `CultureSystem.*`、`CulturalWorkSystem.*`、`ArtifactSystem.*` | 文化传播、作品、文物 |
| 宗教 | `ReligionSystem.*`、`ReligionTrace.*` | 宗教实例、漂移、改宗、分裂、战争 |
| 人物网络 | `NetworkSystem.*` | 多维距离、压力共振、集体行动 |
| 动作总线 | `Action*.*`、`AIDecision.*`、`UtilityEvaluator.*` | 原子动作、组合、效用、执行 |
| 微脚本 | `Script*.*`、`PropertyResolver.*` | 词法/语法/求值/Hook、持久变量 |
| 阵营 | `Faction.*`、`FactionSystem.*`、`FactionRng.*` | A1–A6 阵营生命周期、行动、输出 |
| 内容数据 | `DataRegistry.*`、`EventLoader.*`、`data/` | 建筑、科技、事件模板、叙事、名字 |
| 输出 | `OutputSystem.*`、`HistoryExporter.*` | 文本/二进制快照、历史、纪事 |

### 3.3 确定性与随机数

- 生产模拟的随机数默认走 `GameContext::global_rng`；插入/删除随机调用会改变 golden。
- 独立流只用于明确隔离的子系统：`ReligionRng`、`FactionRng`、商队暴风雪局部 RNG。
- 影响决策/输出的容器遍历必须有序；`unordered_map` 只用于查找，不用于顺序敏感遍历。
- golden 依赖 libstdc++ 的 `<random>` 实现；CI 固定 `ubuntu-24.04`。
- 修改 `Kingdom.h` 字段顺序等于改 ABI，必须 `make clean` 全量重编译。

### 3.4 内容数据与契约

- `data/buildings.txt`、`techs.txt`、`event_templates.txt`、`events.txt`、
  `narrative.txt`、`names.txt`、`toponymy.txt` 可替换而不重新编译。
- 数据路径优先级：`CIV_*_PATH`、`data/`、`../data/`、可执行文件旁 `data/`。
- 跨系统只读通过 Query Adapter，写入通过 Command；纯函数战斗在 `war/`。
- 事件通过 `EventRecord` / `parent_event_id` 形成因果链；脚本 Hook 受操作数和深度上限约束。

## 4. 当前功能状态

### 4.1 FR-6A0 阵营系统

| 阶段 | 状态 | 内容 |
|---|---|---|
| A1 | 完成 | 数据模型、schema 41、独立 `FactionRng`、trace 骨架 |
| A2 | 完成 | 形成、盟主、成员加入/退出、解散、数量上限 5 |
| A3 | 完成 | 贸易协定、护航、救济 |
| A4 | 完成 | 制裁、调停 |
| A5 | 完成 | 共同防御磋商、正常 `WarSystem` 参战入口、拒绝降忠诚 |
| A6 | 完成 | `world_history` 阵营格局/兴亡、`legends` 阵营纪事、人物阵营行、锚点与上限 |

A6 的关键边界：

- 不写 `allianceMatrix` / `warMatrix` / `diplomacyMatrix`。
- 不创建/删除 Treaty，不自动宣战，不强制和平。
- 不改宗教/文化身份，不消耗 `global_rng`。
- 每回合阵营事件沿用上限 2；输出层每纪元阵营锚点上限 12。
- `CIV_FACTIONS=0` 时所有 A6 输出不出现，golden 逐字节不变。

### 4.2 其他主要功能

- 文化命名层 `3.4.0.0`：`CIV_NAMED_CULTURES` + `data/cultures.txt`。
- 宗教实例层 FR-5A3：`CIV_EMERGENT_RELIGIONS` 及 A3 子开关。
- 战争类型：`CIV_WAR_TYPES`。
- 史诗世界记录：`CIV_EPIC_WORLD_RECORDS`、`CIV_EPIC_WAR_RECORDS`。
- 宫廷报告去重/宣战合并：`CIV_DEDUP_COURT_REPORTS`、`CIV_AGGREGATE_WAR_DECLARATIONS`。
- 动作总线、微脚本、文化作品、文物、道路、商队、气候难民、共同防御等。

## 5. 验证结果（本次审查复核）

| 项目 | 结果 |
|---|---|
| `make -C Civilization test` | `15316 checks / 0 failures / 0 failed cases` |
| `make -C Civilization test-asan` | 通过，无 ASan/UBSan 报告 |
| `Civilization/tools/baseline.sh check` | 50 文件全部 SAME，`hash=c2b6a9e3721f49da` |
| 8×500 验收 | 全部 exit 0；存活数 39/35/44/40/17/17/3/3 |
| 主基线 | seed 12345 / religion 0 / factions 1 = 35（>=30） |
| A6 主基线输出 | `阵营格局` 15 段、`阵营兴亡` 1 段、阵营纪事 2 个、人物阵营行 607 条 |
| A6 trace | 14 列；主基线 8 行（含 header） |

## 6. 审查发现

### F1 — 文档状态漂移（中）

`README.txt`、`ARCHITECTURE.md`、`CHANGELOG.md` 中仍有 `14942` 等旧测试数，目录
清单和测试文件数量也早于 A6。它们不影响运行，但会误导接手者。处理建议：

1. 以本目录和实际命令输出为准；
2. 下一次功能性提交时统一更新历史文档；
3. 不要把“文档里的旧数字”当作 golden 失败证据。

### F2 — 生成物与交接包边界（中）

工作区同时存在：

- 事实源：源码、测试、数据、golden、mods、docs。
- 可重建生成物：`Civilization/build/`、`Civilization/output/`、`worldmap*.bin`。
- 历史运行记录：`runs/`（被 `.gitignore` 忽略，但是人工保留的示例）。
- 版本库元数据：`.git/`。

直接把整个目录打成 tar 会把 300MB+ 的临时内容一起带走。交接包应明确排除
`.git/`、`build/`、`output/`，是否包含 `runs/` 和地图由包类型决定；见
`04-workspace-and-archive.md`。

### F3 — golden 与工具链绑定（中）

golden 依赖生成它的 GCC/libstdc++ 和地图字节。更换 Ubuntu/GCC 后直接跑 baseline
可能全量 DIFF，不一定是代码回归。必须先确认 `worldmap.bin` SHA-256 和编译器，
再判断是否重新 capture。

### F4 — A6 验收未接入 CI（中）

CI 目前覆盖 `make test`、baseline、ASAN，不覆盖 8 次 A6 输出验收。A6 的验收报告是
`docs/reports/fr6a0_a6_rpg_output.txt`，属于人工/阶段性验收。后续若 A6 输出再改，
应把 8 次运行和输出断言加入脚本或 CI。

### F5 — A6 历史动作状态是“最终状态”而非“纪元时点状态”（低）

`world_history.txt` 的“共同行动”行按最终 `ctx.faction_actions` 过滤回合，因此一个
在纪元内开始、后来过期/失败的动作会显示最终状态，而不是该纪元末的瞬时状态。
这不影响 A6 的只读边界，但阅读历史时要知道这一语义。若要严格时点一致，应在
`TurnHistorySnapshot` 中保存动作快照。

### F6 — 阵营解散后的空段（低）

阵营曾经成立后，即使当前纪元没有活跃阵营，A6 仍会输出
`【阵营格局】` + “（本纪元无活跃阵营）”。这是有意的历史完整性输出，不是事件
刷屏；如果下游只想要活跃段，可在消费端过滤。

### F7 — 注释/编码残留（低）

`Constants.h` 等历史文件中存在个别乱码注释（例如 `ԭ 30.0`），但源码和输出实测
没有 U+FFFD，测试/golden 正常。不要用 GBK 批量重写文件；如清理，只做局部注释修复。

### F8 — 缺少许可证文件（信息）

仓库根目录未发现 `LICENSE`。如果该仓库要对外发布或交接给外部团队，应在发布前
补许可证和第三方/内容授权说明。本次交接包不改变许可证状态。

## 7. 建议的后续优先级

1. 统一当前事实文档的测试数、目录清单和 handoff 链接。
2. 把 A6 8 次验收和关键输出断言纳入脚本/CI。
3. 决定 `runs/` 是继续保留还是迁出到外部归档。
4. 若下游需要 GBK，只在导出层转码；不要在源码层改编码。
5. 任何行为改动后重新跑 `make test`、`test-asan`、`baseline.sh check` 和
   6/8 次验收，不要只改 golden 让检查变绿。
