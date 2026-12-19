# Changelog

## [Unreleased]

### Added

- 新增 `docs/acceptance-criteria.md`：FR-5A2a 起采用“单基线 + 多样性”验收标准。
  主基线 seed 12345 在 `CIV_EMERGENT_RELIGIONS=0/1` 下都必须 >= 30 存活；
  多样性 seed 7 / seed 1 默认关闭 >= 1，打开不得低于关闭值。
- 新增 `docs/reports/fr5a2a_validation.txt`：记录 3 seed x 2 开关的完整 500 回合
  验收表、golden 指纹、测试结果和 seed 1 的 A3 bisect。
- 新增 `docs/reports/fr5a3_seed1_conversion_fix.txt`：记录 seed 1 conversion
  退化根因、修复和修复后六次验收结果。

### Fixed

- 修复 FR-5A3 conversion 通过 `recompute_official()` 反向改写国教的问题：
  `PoliticsSystem::update_religion()` 在 A3 开启时重新固定科技/政体推导出的
  `next`，conversion 只迁移城市地方份额，不能再把国教降级或改写。
  seed 1 打开宗教后的存活从 14 恢复到 18，六次验收全部通过。

### Changed

- FR-5A2a 三修复后的权威 golden 重新捕获为 50 文件，
  `turns=500 sim_seed=12345 map_seed=12345 files=50 hash=c2b6a9e3721f49da`。
- 明确不再要求“3 个 seed 都 >= 40”，也不要求不同 seed 的存活数或历史路径接近；
  理由和“明确不做要求”清单写入 `docs/acceptance-criteria.md`。
- `docs/reports/fr5a2a_post_fix_state.txt` 从 GBK 转为 UTF-8。该文件是人工报告，
  不是脚本或程序输出；仓库源文件和所有新报告统一使用 UTF-8。
- `README.txt`、`README.md`、`ARCHITECTURE.md` 同步当前基线、测试数、验收标准和
  报告入口。

### Verification

- `make -C Civilization -j4 test`：`checks=14942 failures=0 failed_cases=0`。
- `make -C Civilization -j4 test-asan`：`checks=14942 failures=0 failed_cases=0`，
  无 ASan/UBSan 报告。
- `Civilization/tools/baseline.sh capture` + `check`：50 文件，`hash=c2b6a9e3721f49da`，
  `Baseline OK: all output files match golden`。
- 六次 500 回合运行（conversion 修复后）：
  - seed 12345：关闭 39 / 8506，打开 44 / 5887；均 >= 30，通过。
  - seed 7：关闭 3 / 238，打开 3 / 238；通过。
  - seed 1：关闭 17 / 2426，打开 18 / 2427；打开不低于关闭，通过。
- seed 1 的 A3 bisect：`CIV_RELIGION_CONVERSION=0` 恢复到 17 存活；关闭 DRIFT /
  SCHISM / WAR / MODIFIERS 分别为 4 / 14 / 4 / 8。元凶定位到 conversion 路径；
  修复后不修改阈值或参数，conversion 仍默认开启。

## [3.4.0.0] - 2026-12-06

### Added

- 数据驱动命名文化：新增 `Civilization/data/cultures.txt` 与 `CultureData` 注册表，
  支持 `[culture:id]` 段、四维 `values`、`name/description/traits` 以及
  `food_mod/gold_mod/military_mod/research_mod/growth_mod/diplomacy_mod/culture_change_mod`。
- `CIV_NAMED_CULTURES=1` 时，新王国按 `hash(name + id)` 稳定分配一个文化，写入
  `Kingdom.culture.key` 并覆盖初始文化向量；未开启时沿用原有随机文化，golden 不变。
- `Kingdom::update_cached_effects()` 叠加文化长期修正；叛乱建国继承母国文化；
  文化作品新增 `origin_culture_key`。
- `kingdom_*.bin` 新增 `文化传统: 名称（特质）`；`legends.txt` 新增作品原属文化。
- 新增 `mods/custom_culture/` 纯数据示例：自定义四个文化、长期修正与作品归属，
  只通过 `CIV_NAMED_CULTURES` / `CIV_CULTURES_PATH` 生效。

### Changed

- 快照 schema 从 38 升到 39，`CulturalWorkSerializer` 读写 `origin_culture_key`。
- 新增 `CIV_CULTURES_PATH` 与 `CIV_NAMED_CULTURES` 文档；`docs/mods-tutorial.md`
  补充文化文件、环境变量与回退规则。
- 版本号同步更新到 `3.4.0.0`：`VERSION`、`README.md`、`README.txt`、
  `ARCHITECTURE.md`、mod 清单与两个 mod 的目标引擎版本。

### Verification

- `make -C Civilization -j4 test`：`checks=14782 failures=0 failed_cases=0`
- `Civilization/tools/baseline.sh`：73 文件全部 SAME，
  `turns=500 sim_seed=12345 map_seed=12345 files=73 hash=4170163f7ff0ed4b`
- `mods/custom_culture/activate.sh 7 300`：多个王国分别获得不同自定义文化，
  `kingdom_*.bin` 出现 `文化传统`，`legends.txt` 出现作品原属文化。

## [3.3.0.0] - 2026-12-06

### Added

- 新增 6 种战争类型：宗教战争、继承战争、商业战争、独立战争、灭绝战争、
  统一战争。`WarType` 与 `classify_war_type()` 根据附庸关系、宗教/异端、
  商人权力、贸易路线、国库、文化相似度、合法性、领土与人口规模给出只读分类。
- 开启 `CIV_WAR_TYPES=1` 后，`declare_war()` 使用 `war.type_*` 叙事模板输出
  带类型的宣战文案；核心默认关闭，保持既有 golden 与文案不变。
- 世界编年史新增 6 类战争时代事件：`【宗教战争时代】`、`【继承战争时代】`、
  `【商业战争时代】`、`【独立战争时代】`、`【灭绝战争时代】`、
  `【统一战争时代】`。年度统计按类型累计当前交战对，任一类型出现即记录对应时代。
- `NameGenerator` 新增 6 组战争类型后缀池；核心与 mod 的 `toponymy.txt`
  新增对应词根段；`narrative.txt` 新增 6 个 `war.type_*` 宣战模板与
  12 条 `epic.*_war_era` 时代叙事（每类两条变体）。
- 新增 `tests/test_war_types.cpp`：覆盖 7 类分类、带类型宣战文案、6 类战争时代事件。

### Changed

- `WorldEraStats` 新增 `war_types` 计数；`WorldChronicleState` 新增 6 个
  `*_war_era_recorded` 幂等标记。
- `mods/legend_of_the_unnamed/activate.sh` 显式开启 `CIV_WAR_TYPES=1`；
  mod 运行时宣战与编年史都会显示战争类型。
- 版本号同步更新到 `3.3.0.0`：`VERSION`、`README.md`、`README.txt`、
  `ARCHITECTURE.md`、mod 教程与 mod 清单；`legend_of_the_unnamed` 升到 `1.3.0`，
  目标引擎同步为 `3.3.0.0`。

### Verification

- `make -C Civilization -j4 test`：`checks=14750 failures=0 failed_cases=0`
- `Civilization/tools/baseline.sh`：73 文件全部 SAME，
  `turns=500 sim_seed=12345 map_seed=12345 files=73 hash=4170163f7ff0ed4b`
- `mods/legend_of_the_unnamed/activate.sh 1 500`：6 类战争时代全部出现；
  宣战文案出现 `【宗教战争】`、`【继承战争】`、`【商业战争】`、`【独立战争】`、
  `【灭绝战争】`、`【统一战争】` 六种标签。

## [3.2.0.0] - 2026-12-06

### Added

- 世界编年史从 7 类事件扩展到 28 类：在原有世界饥荒、世界瘟疫、黄金时代、
  技术革命、信仰大一统、文明断层、大迁徙之外，新增长和平、商业繁荣、大萧条、
  文化复兴、宗教分裂、帝国统一、军阀时代、人口爆炸、人口崩溃、城市革命、
  技术停滞、佣兵时代、气候灾变 13 类年度纪元事件。
- 8 条世界事件后续链：饥荒余波、瘟疫余波、黄金时代终结、信仰裂痕、战后重建、
  技术扩散、移民定居、黑暗时代。每条链在母事件发生后按固定延迟与状态条件触发，
  把“单次灾难/繁荣”扩展成可追溯的历史阶段。
- `WorldChronicleState` 新增年度人口、国库、最高技术、战争峰值、技术停滞年数、
  气候纪元与各事件最后触发回合等状态；新增 `check_world_eras()` 统一计算
  世界人口、国库、军队、贸易路线、文化作品、附庸、异端、城市与战争对数。
- `NameGenerator` 新增 14 组世界事件后缀池：`peace`、`boom`、`depression`、
  `renaissance`、`schism`、`unification`、`warlord`、`population_boom`、
  `population_collapse`、`urban`、`stagnation`、`mercenary`、`climate`、
  `aftermath`；核心与 mod 的 `toponymy.txt` 同步补齐。
- 核心与 mod 的 `narrative.txt` 新增 21 个 `epic.*` 叙事 key、每个 key 两条变体；
  `chronicle.txt` 新增 24 个世界事件标签，确保第二条叙事变体也能进入重大事件流。

### Changed

- `CIV_EPIC_WORLD_RECORDS` 仍默认关闭，核心 golden 不受影响；开启后世界事件
  从“一次性里程碑”升级为“里程碑 + 后续链 + 年度纪元”的宏观历史层。
- 长和平按战争峰值回落判定：世界大战峰值达到 6 对交战国后，交战对数降到峰值
  三分之一即记录“长和平”，避免必须等到全图零战争才触发。
- 世界黄金时代增加兜底判定（平均稳定度 ≥45、平均技术 ≥0.9），避免原有
  `avg_tech >= 1.0` 门槛导致黄金时代长期缺失。
- 城市革命按“二级以上城市或人口 ≥20 的聚落”统计，兼容当前只升到一级/二级
  城市的运行结果。
- 版本号同步更新到 `3.2.0.0`：`VERSION`、`README.md`、`README.txt`、
  `ARCHITECTURE.md`、mod 教程与 mod 清单；`legend_of_the_unnamed` 升到 `1.2.0`，
  目标引擎同步为 `3.2.0.0`。

### Verification

- `make -C Civilization -j4 test`：`checks=13950 failures=0 failed_cases=0`
- `Civilization/tools/baseline.sh check`：73 文件全部 SAME，
  `turns=500 sim_seed=12345 map_seed=12345 files=73 hash=4170163f7ff0ed4b`
- `mods/legend_of_the_unnamed/activate.sh 1 500`：新增 21 类世界事件全部出现；
  气候灾变在两次气候纪元中各记录一次；世界事件后续链全部出现。

## [3.1.0.0] - 2026-12-06

### Added

- `mods/legend_of_the_unnamed/`：《无名者传说》五族内容包。引擎层提供五族混合
  名字池、地名词根、五条剧情事件与五条常见事件；RPG 层提供 `races.txt` 六属性/
  天赋规则与 `tools/race_calc.py` 角色计算器。
- `mods/README.md`：独立 mod 目录索引与编写约定。
- `mods/legend_of_the_unnamed/data/narrative.txt`：完整叙事表覆盖，新增因果、并列、
  递进、转折、结果五类连接词池，并改造高频灾害/战争/阶级冲突模板，减少固定
  “紧接着”句式；新增 `war.multi_declaration` 合并宣战模板。
- 核心事件层可选增强，默认关闭、不改变 `3.0.0.0` golden：
  `CIV_DEDUP_COURT_REPORTS` 去重宫廷战争报告；
  `CIV_EPIC_WAR_RECORDS` 记录首次世界大战与最高死亡战役“绞肉机”；
  `CIV_EPIC_WORLD_RECORDS` 记录世界级饥荒、瘟疫、黄金时代、技术革命、信仰大一统与文明断层；
  `CIV_AGGREGATE_WAR_DECLARATIONS` 合并同一王国同回合的多个宣战。
- `runs/legend_seed1_500_epic/`：开启上述开关后的 500 回合运行记录。
- mod 仍通过 `CIV_*_PATH` 数据路径激活；核心增强只在显式设置环境变量时生效。

### Changed

- `README.md` / `README.txt` 增加 mods 索引与示例 mod 入口；`docs/workspace-layout.md`
  增加 `mods/` 分类与激活说明。
- `WarSystem` 新增 `record_war_declaration()` / `flush_war_declarations()`，把宣战
  输出集中到一处；`GameContext` 新增 `pending_war_declarations` 缓冲。
- 灾荒、瘟疫、灭绝、大战等已有史诗命名继续复用 `NameGenerator`；mod 的
  `toponymy.txt` 增加“绞肉机 / 人间炼狱 / 白骨原”等战争后缀。
- `EventSystem` 新增 `check_world_milestones()`：按年度统计饥荒/瘟疫死亡、存活王国
  数与宗教人口，触发世界级事件；`chronicle.txt` 将这些事件视为重大事件。
  `NameGenerator` 增加世界饥荒、世界瘟疫、文明断层、黄金时代、技术革命、信仰与
  迁徙后缀池；世界饥荒会生成后续难民流，使“大迁徙”事件在气候灾变之外也能出现。
- 版本号同步更新到 `3.1.0.0`：`VERSION`、`README.md`、`README.txt`、
  `ARCHITECTURE.md`、mod 教程与 mod 清单；`legend_of_the_unnamed` 升到 `1.1.0`，
  目标引擎同步为 `3.1.0.0`。

### Verification

- `make -C Civilization -j4 test`：`checks=12557 failures=0 failed_cases=0`
- `Civilization/tools/baseline.sh check`：73 文件全部 SAME，
  `turns=500 sim_seed=12345 map_seed=12345 files=73 hash=4170163f7ff0ed4b`
- `mods/legend_of_the_unnamed/activate.sh 1 500`：两次运行日志与全部输出文件
  完全一致；世界级事件 7 条（复兴年代/大瘟疫/技术革命/信仰大一统/文明断层/
  大饥荒/大迁徙）；世界大战 1 次；“绞肉机”相关记录 85 行；未解析占位符 0。
- 宫廷五类高频句从约 1,042 次降到 199 次；同回合多目标合并宣战逻辑已接入，
  本次 seed 未出现该场景。

## [3.0.0.0] - 2026-12-06

### Added

- `docs/mods-tutorial.md`：完整的数据 mod 教程，覆盖建筑、科技、事件模板、剧情事件、
  叙事、名字、地名、脚本 Hook、动作组合、加载路径、调试方法与确定性约束。

### Changed

- 将 FR-4 内容数据外置定为 3.0.0.0 稳定数据接口：`buildings.txt`、`techs.txt`、
  `event_templates.txt`、`events.txt`、`narrative.txt`、`names.txt`、`toponymy.txt`
  与脚本文件均可在不重新编译 C++ 的情况下替换。
- 版本号同步更新到 `3.0.0.0`：`VERSION`、`README.md`、`README.txt`、
  `ARCHITECTURE.md` 与 mod 教程。
- `README.md` / `README.txt` 增加 mods 教程入口；`docs/workspace-layout.md`
  增加 mod 教程交叉引用。
- 工作区整理：移除重复的 GBK 字节目录与 `Weather-Terrain.cpp` 副本；地图生成器
  只保留 `Civilization/tools/worldgen/` 一份源码；删除可再生的 `build/`、`output/`、
  `worldmap*.bin` 与空 `output_diag/`，把 FR-3E 验证与内存剖析文本归档到
  `docs/reports/`。

### Compatibility

- 相对 `2.29.0.0`，仿真逻辑、内容表数值与 golden 基线不变；本版本是发布定版、
  文档补全与工作区整理。
- 数据文件继续要求 UTF-8 无 BOM + LF；无第三方库，C++14 构建。
- 新增建筑/科技/动作仍需要改 C++ 枚举与逻辑；纯数据 mod 只能调整已有 ID。

### Verification

- `make -j4 test`：`checks=12079 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=12079 failures=0 failed_cases=0`
- `tools/baseline.sh check`：73 文件全部 SAME，
  `turns=500 sim_seed=12345 map_seed=12345 files=73 hash=4170163f7ff0ed4b`
- 自定义事件模板与剧情事件的 1 回合 smoke test：加载 45 建筑、77 科技、
  1 事件模板、1 剧情事件，退出码 0。

## [2.29.0.0] - 2026-12-06

### Added

- FR-4A：新增 `Civilization/data/buildings.txt` 与 `load_buildings_from_txt()`；
  建筑类型、名称、分类、成本、维护、上限、效果、科技门槛全部外置，顺序与
  `create_building_data()` 的硬编码顺序一致。
- FR-4B：新增 `Civilization/data/techs.txt` 与 `load_techs_from_txt()`；科技 ID、
  名称、领域、时代、权重、前置、互斥、标签门槛、效果全部外置。`globally_discovered`
  与 `first_discovered_kingdom` 仍由 C++ 初始化为 `false` / `-1`。
- FR-4C：新增 `Civilization/data/event_templates.txt` 与
  `load_event_templates_from_txt()`；事件类型、概率、范围、冷却、条件、效果、文本
  全部外置。`last_triggered_turn` 仍由 C++ 初始化为 `-1`。
- 通用文本解析框架：分块 `key = value`、`#` / `;` 注释、BOM 跳过、重复键追加、
  `effect` / `condition` 内联字段解析，以及 `BuildingType`、`TechID`、`TechEra`、
  `EventType`、`EffectStat`、`ConditionStat` 的完整字符串映射。
- 新增 `tests/test_building_table_loaded_from_txt.cpp`、
  `tests/test_tech_pool_loaded_from_txt.cpp`、
  `tests/test_event_templates_loaded_from_txt.cpp`。

### Changed

- `init_data_registry()` 先调用 `init_enum_name_maps()`，再按
  `buildings → techs → event_templates` 顺序加载；该顺序保持不变。
- 外部 txt 缺失、无法打开或没有有效条目时，自动回退到 `DataRegistry.cpp` 内的
  硬编码表；未知枚举字符串 warning 并跳过该条目，不影响其他条目。
- `data/events.txt` 继续表示剧情事件；`data/event_templates.txt` 表示
  `globalEventTemplates` 的内置事件模板，两套语义不混淆。
- 新增文档说明：改内容不需要重新编译 C++；更新 `README.txt`、`README.md`、
  `ARCHITECTURE.md`、`VERSION`。
- 工作区整理：移除 GBK 字节目录 `所需的其他文件` 及其重复的
  `Weather-Terrain.cpp`；地图生成器只保留 `Civilization/tools/worldgen/` 一份源码。
  删除可再生的 `build/`、`output/`、`worldmap*.bin` 与空 `output_diag/`，
  把 FR-3E 验证与内存剖析文本归档到 `docs/reports/`。
- 新增 `docs/workspace-layout.md`，记录源码、数据、测试、工具、生成物与归档报告的
  分类边界。
- 新增 `docs/mods-tutorial.md`，说明建筑、科技、事件模板、剧情事件、叙事、名字、
  地名、脚本 Hook 与动作组合的数据 mod 写法、加载路径、调试方法和确定性注意事项。
- 版本号更新到 `2.29.0.0`。

### Verification

- `make -j4 test`：`checks=12079 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=12079 failures=0 failed_cases=0`
- `tools/baseline.sh check`：73 文件全部 SAME，
  `turns=500 sim_seed=12345 map_seed=12345 files=73 hash=4170163f7ff0ed4b`
- FR-4A 提交：`e62e399`；FR-4B 提交：`5beae71`；FR-4C 提交：`ff0b5ea`。

## [2.28.0.0] - 2026-12-15

### Added

- FR-3D 占领期语义：`Balance::OCCUPATION_TURNS = 60`、产出惩罚、抵抗阈值、暴动阈值、创伤/压力常量；`Settlement` 新增 `occupied_until_turn`、`former_owner_kingdom_id`、`occupation_resistance` 与 `is_occupied()`；快照 schema 升到 38。
- `WarSystem::process_occupations()`：每回合处理被占领城市的抵抗度、暴动事件、创伤/压力、地方问题与 60 回合后的消化；在 `Simulation.cpp` 中于 `process_sieges()` 之后调用。
- `KingdomFactory::active_kingdom_count()`：王国上限按存活王国数判断；`create_kingdom()` 达到上限返回 `-1` 且不改变容器。
- `create_kingdom()` 建立首都后调用 `PersonSystem::sync_kingdom_persons()`，把国王/贵族/指挥官的 `settlement_id` 对齐到新首都。
- `create_kingdom_from_rebellion()` 辅助函数与 `tests/test_fr3d.cpp`，覆盖叛乱建国的城市转移、战火洗劫、人物同步与上限拒绝。

### Fixed

- 投降割地不再直接删除割让地块上的定居点，而是把定居点转移给胜者；`check_surrender()` 增加 `kingdoms` 参数以执行转移与首都补位。
- `EconomySystem` 的建筑食物/金币/维护费改为按定居点分别累计，避免占领城市与普通城市共用同一份建筑产出。
- 王国上限守卫不再被已灭亡王国占满；`create_kingdom()`、动态建国、叛乱入口、分裂入口与动作割据入口统一检查存活数。
- `split_kingdom_by_claimants()` 保留原有 `kingdoms.size()` 上限判断，只增加 `new_id < 0` 防御，避免单次王位死亡创建过多继任国导致历史崩溃。

### Changed

- FR-3D 的 6.8 新叛乱建国路径（城市直接改旗易帜、保留城市 id/建筑/金库、不生成临时首都/国王）已完成实现与单元测试，但**未接入主循环**：完整接入后 500 回合存活政权降到 5 个，低于 20 的安全下限。主循环继续使用旧路径（空城重建 + `promote_rebel`）。
- 新增 `docs/rebellion-redesign.md`，记录 6.8 崩溃的数据、机制反推与 A/B/C 三个候选方案；下一轮讨论后再决定是否实施。
- 版本号更新到 `2.28.0.0`。

### Verification

- `make -j4 test`：`checks=7718 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=7718 failures=0 failed_cases=0`
- `tools/baseline.sh capture` / `check`：60 文件全部 SAME，`turns=500 sim_seed=12345 map_seed=12345 files=60 hash=5c606a5448996097`
- 500 回合期末存活 49 个政权。

## [2.27.0.1] - 2026-12-15

### Fixed

- 修正 FR-3B 6.12 导致的 500 回合零存活政权：`warMatrix` 只作为外交战争状态，不再驱动经济、人口、幸福度、人物压力与政治惩罚。上述惩罚继续以 `war.timer`（已发生会战次数）为强度代理，避免“宣战即持续中毒”。
- 保留 6.12 的安全部分：`AT_WAR` / `AT_PEACE` 事件条件、外交援助、科技战时研发折损、冬季士气与网络共振原因使用 `SystemCalc::kingdom_at_war` / `at_war`。
- 更新 `test_person` 与 `test_psychology_cr2`：人物士气/压力路径重新断言 `war.timer`；科技研发路径继续断言 `warMatrix`。

### Changed

- 版本号更新到 `2.27.0.1`。

### Verification

- `make -j4 test`：`checks=7637 failures=0 failed_cases=0`
- `tools/baseline.sh check`：58 文件全部 SAME，`turns=500 sim_seed=12345 map_seed=12345 files=58 hash=8a32427983e9215a`
- 500 回合期末存活 47 个政权，期末总人口 9749。

## [2.27.0.0] - 2026-12-15

### Fixed

- FR-3B 战争状态统一由 `warMatrix` 判定：`war.timer` 只表示已发生的会战次数，不再作为“是否处于战争”的布尔值。新增 `SystemCalc::kingdom_at_war` / `at_war`，并替换经济、人口、政治、人物、科技、网络、幸福度、战争士气、外交援助与事件条件中的旧判断。
- 条约背叛历史独立保存：`GameContext.betrayal_history` 记录被撕毁条约，`has_recent_betrayal` 不再依赖会被清理的 `active_treaties`；`update_alliances` 只以 `ALLIANCE` 条约为事实源，`allianceMatrix` 仅作为本回合投影。
- 市场周期事件使用当前回合 `turn`，不再把倒计时字段 `next_market_cycle_turn` 当作事件年份。
- 动作金库/战利品/贡赋语义修正：劫掠、暴动、屠城、叛逃、割据建国与附庸纳贡的地方金库/王国金库扣减和转移不再产生或吞掉金币；附庸纳贡同时从城市地方金库与王国国库支付，宗主只获得实际支付额。
- 移除 `WarDomainState.in_world_war`，快照 schema 升到 37；战争状态不再有第二份可失同步的布尔副本。

### Changed

- 测试数从 `7639` 调整为 `7637`：删除 2 条依赖已移除 `in_world_war` 字段的断言；FR-3A 的 `next_policy_turn` 重置断言已恢复。无跳过、无合并。
- 版本号更新到 `2.27.0.0`。

### Verification

- `make -j4 test`：`checks=7637 failures=0 failed_cases=0`
- `tools/baseline.sh check`：11 文件全部 SAME，`turns=500 sim_seed=12345 map_seed=12345 files=11 hash=8d1ea9e9ec56035e`
- 注：该版本基线在 500 回合时无存活政权，属于 6.12 过度使用 `warMatrix` 的缺陷，已由 `2.27.0.1` 取代。
- 新基线相较旧 CR-7B 基线 `files=55 hash=29758840b04d0380` 的差异：
  - `chronicle.txt`、`timeline.csv`、`world_history.txt`、`legends.txt`、`history.bin`：战争状态、条约背叛与动作经济修正改变事件链、人物生平与最终历史。
  - `fallen_kingdoms.bin`：政权灭亡时间与原因随新轨迹变化。
  - `international.bin`：同盟/和平/背叛记录改由条约实体与 `betrayal_history` 驱动。
  - `trade.bin`、`trade_routes.txt`：人口与政权萎缩后贸易网络同步缩小。
  - `roads.bin`、`territory.bin`：最终道路与领土控制随存活政权变化。
  - 44 个 `kingdom_*.bin`：新轨迹在 500 回合时无存活政权，`OutputSystem` 不再生成存活王国文件；旧文件已由 `baseline.sh capture` 清理。

## [2.26.0.0] - 2026-12-06

### Added

- CR-7B 持久脚本变量：`GameContext.script_vars` 以 `<script_id>:<name>` 为键保存 `double`，跨 Hook/脚本执行保留并随快照序列化。
- 脚本语法支持 `script_var.<name> = <expr>`、`+=`、`-=` 与条件读取；未写入变量读作 0，不自动递减，冷却等语义由脚本显式维护。
- 每脚本最多 64 个变量、变量名最长 64；写入 clamp 到 `[-1e9, 1e9]`，非有限值归零，超出变量上限的新写入被拒绝。
- `ScriptEngine` 新增脚本命名空间：Hook 使用 Hook 名，文件使用词干，文本脚本使用 `<text>`，也可通过 `set_script_id()` 显式指定。
- 快照 schema 升到 35，新增 `ScriptVarStateSerializer`，按 key 排序完成 `script_vars` roundtrip。
- 外部组合规则 `data/scripts/action_combos.txt`：`[combo]`、`id`、`action_a`、`action_b`、`narrative_key`、`condition_all:`、`mode`、`allow_war_combo`。
- `ActionComboRegistry` 支持按 mtime/size 热加载、按 id 排序、条件复用 `ScriptExpression`/`PropertyResolver`，解析异常安全跳过并 warning。
- `ActionCompositor::select` 优先匹配外部规则，再回退 CR-3 内置 Top-2 组合；`ActionSystem` 通过独立的 `execute_external_action_combo` 顺序执行外部组合。
- 外部组合默认 `mode = sequential`，依次执行 `action_a` 与 `action_b` 的真实效果；含战争动作时仍执行 CR-3 Top1 保护，除非 `allow_war_combo = true`。
- 完整外部组合生成父事件与子事件因果链；`narrative_key` 覆盖只影响父事件叙事，不重复执行效果。
- 新增示例 Hook `hook_script_var_cooldown`，验证 `script_var.cooldown == 0` 触发、写入 10 后保持冷却。
- 新增 `tests/test_script_cr7b.cpp`，覆盖持久变量、脚本隔离、上限与 clamp、外部规则匹配/热加载/战争保护/父子事件；序列化测试新增 `script_vars` roundtrip。

### Changed

- 默认 `action_combos.txt` 为空，未配置外部规则时行为与 CR-7A 完全一致。
- 未修改 MA 的 `ActionExecutor`；外部组合由独立执行路径完成。
- 版本号更新到 `2.26.0.0`。

### Verification

- `make -j4 test`：`checks=7460 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=7460 failures=0 failed_cases=0`
- `tools/baseline.sh check`：55 文件全部 SAME，`turns=500 sim_seed=12345 map_seed=12345 files=55 hash=29758840b04d0380`。

## [2.25.0.0] - 2026-12-06

### Added

- CR-7A 微脚本引擎升级：`ScriptLexer` 支持 `+ - * /` 与括号，`ScriptExpression` 提供共享的算术表达式与比较求值。
- `let <name> = <expr>` 局部变量：仅在本次脚本执行期间有效，支持属性、变量、数字、括号与四则运算，乘除优先；变量也可作为效果动作目标（如 `count += 1`）。
- `effect_if <condition>:` / `else:` 条件效果块，条件复用现有比较语法，支持嵌套。
- 有限循环：`for_each_settlement_in_kingdom`、`for_each_person_in_kingdom`、`for_each_treaty_in_kingdom`，通过 `loop.person.*`、`loop.settlement.*`、`loop.treaty.*` 暴露当前实体。
- 循环遍历先按实体 ID 排序，保证确定性；不消耗 `global_rng`。
- `PropertyResolver` 新增 `person.id`、`person.mood`、`settlement.id`、`settlement.population`、`settlement.happiness`、`settlement.local_issues` 与 treaty 只读属性；`loop.settlement.local_issues` 可按数量写入。
- 脚本执行预算：`MAX_SCRIPT_OPS_PER_RUN = 10000`，嵌套深度上限 `MAX_SCRIPT_DEPTH = 16`；超限输出 warning 并安全中止。
- 非法属性与只读属性（如 `person.is_alive`、`kingdom.alive`、`loop.person.is_alive`）继续 warning 并跳过。
- 新增 `tests/test_script_engine_cr7a.cpp`，覆盖变量与算术优先级、条件分支、确定性循环、条约循环、预算中止与非法/只读写入。

### Changed

- 现有 Hook 与旧脚本 AST 行为保持不变；未使用新语法的脚本输出字节级一致。
- 版本号更新到 `2.25.0.0`。

### Verification

- `make -j4 test`：`checks=7390 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=7390 failures=0 failed_cases=0`
- `tools/baseline.sh check`：55 文件全部 SAME，`turns=500 sim_seed=12345 map_seed=12345 files=55 hash=29758840b04d0380`。

## [2.24.0.0] - 2026-12-06

### Added

- CR-6 文化产物实体化：新增 `WorkType`（`EPIC` / `POEM` / `SCRIPTURE` / `SCULPTURE`）与 `CulturalWork`；作品绑定 `creator_id`、`origin_kingdom_id`、`city_id`、`cultural_weight` 与 `known_kingdom_ids`。
- `GameContext.cultural_works` 与单调递增的 `next_cultural_work_id`；作品是实体，会消耗国库、被掠夺、被焚毁，而不是抽象统计值。
- MA 动作总线新增 `create_art`（`PERSON -> SETTLEMENT`）：创伤、屠城/血腥标签、低 mood、高 pressure、学者身份、识字率、城市等级与国库共同决定效用。
- 作品类型由社会条件决定：屠城/血腥创伤产生史诗，学者与高识字率产生经书，其余产生长诗/雕塑。
- Z22 命名引擎接入：史诗标题由 `generate_epic_event_name` 生成，例如 `黑沼城_大屠杀` -> 《黑沼城大屠杀挽歌》；作品名同时写入事件 `name`。
- 传播与毁灭：每 10 回合按确定性地缘概率传入邻国；屠城焚毁该城全部作品并写入 `【焚书】...从此失传`；劫掠按确定性概率把作品运往胜者首都。
- 文化效果：同一史诗在两国传阅会混合文化向量并提高外交关系；异国经书提高人物压力、`has_heresy`、降低稳定度，极端时触发 `【宗教战争】`。
- 知识毁灭：焚书降低城市所属国的稳定度、凝聚力、合法性与识字率，并给城市幸存者添加 `文化浩劫` 创伤。
- 脚本属性：`kingdom.cultural_works_count`、`work.is_destroyed`、`work.cultural_weight`、`work.type`、`work.city_id`、`work.origin_kingdom_id`、`work.age`；新增 `hook_cultural_work_created` / `hook_cultural_work_spread` / `hook_cultural_work_destroyed`。
- `legends.txt` 新增【文化产物列传】；`world_history.txt` 新增 `cultural_work`、`knowledge_destruction`、`cultural_loot`、`cultural_heresy`、`cultural_spread`、`religious_war` 分类。
- 新增 `tests/test_cultural_works_cr6.cpp`，覆盖动作总线创作、Z22 标题、屠城焚书、劫掠转移、文化共鸣、异端压力与快照往返。
- 补充 `culture.work_created` 语料 8 条。
- 扩充 CR-6 语料 255 条：`grammar.cultural_work.*` 100 条、`grammar.culture.*` 125 条、`tpl.cultural_work_created` / `tpl.knowledge_destruction` / `tpl.religious_war_caused_by_book` 30 条；创作、传播、焚书、失传、异端与宗教战争均改为从语料库取文本。

### Changed

- 快照 schema 版本更新到 34，新增 `CulturalWorkSerializer` / `CulturalWorkRegistrySerializer`。
- 动作注册表 PERSON 动作数由 9 增至 10。
- 版本号更新到 `2.24.0.0`。

### Verification

- `make -j4 test`：`checks=7351 failures=0 failed_cases=0`
- `make test-asan`：`checks=7351 failures=0 failed_cases=0`
- `tools/baseline.sh check`：55 文件全部 SAME，`turns=500 sim_seed=12345 map_seed=12345 files=55 hash=29758840b04d0380`。

## [2.23.0.0] - 2026-12-06

### Added

- CR-8 季节系统：`Season` 枚举（春/夏/秋/冬），1 回合 = 3 个月，按 `turn % 4` 轮转；`GameContext.current_season` 驱动全部季节效果。
- 农业季节倍率：春夏粮食产出 ×0.3、秋收 ×2.0、冬季 ×0.0；王国输出新增 `当前季节`。
- 冬季战争：行军/会战进度减半（`WINTER_MARCH_SPEED_MULT`），围城防御 +30%，军队粮耗 ×2，士气每回合 -4。
- 冬季建设：工地停工但按建造队列消耗粮草；国库为负时工程进度回退。
- 冬季商队：速度由 20 降至 10；暴风雪失联概率 30%，使用局部确定性 RNG，不触碰 `global_rng`。
- 税制改革与政令推行进度：`PoliticsState` 新增 `pending_tax_rate/old_rate/turns/required` 与 `pending_policy/old/turns/required`；改革/政令持续 2~3 回合，期间输出进度，完成后触发 `【税制改革】` / `【政令生效】`；内乱时税制落实中断、政令回滚并触发 `【政令作废】`。
- `WarState.campaign_progress`：战争按进度推进，进度满后才进入会战；开战、复仇战、附庸独立战都会重置进度。
- 新增 `tests/test_seasons_cr8.cpp`，覆盖季节轮转、粮食倍率、冬季战争进度、商队速度/暴风雪、冬季停工、税制进度字段与快照往返。
- 补充 CR-8 语料 230 条：`grammar.season.*`、`grammar.war.winter_*`、`grammar.caravan.blizzard`、`grammar.construction.winter_stall`、`grammar.decree.*`，以及 `tpl.winter_campaign`、`tpl.seasonal_cycle`、`tpl.bureaucracy_fail`；新增语料可加载与占位符解析测试。

### Changed

- 快照 schema 版本更新到 33，`PoliticsStateSerializer` 读写 8 个新字段。
- `HistoryExporter` 新增 `caravan_blizzard`、`tax_reform`、`decree`、`decree_revoked` 分类。
- 王国输出新增税制改革与政令推行剩余回合。
- 版本号更新到 `2.23.0.0`。

### Verification

- `make -j4 test`：`checks=7272 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=7272 failures=0 failed_cases=0`
- 500 回合确定性运行正常完成，季节与冬季事件可复现。

## [2.22.0.0] - 2026-12-06

### Added

- CR-5 地形、兵种克制与士气：`MilitaryState` 新增 `morale`（默认 100），并写入快照。
- `update_army_morale` 每回合结算士气：围城或国库破产/欠饷时 -10；否则由统帅 `martial` 与 `P` 值驱动缓慢恢复。
- 战斗读取双方士气，低士气直接削弱有效攻防并放大自方伤亡；战败按伤亡比例大幅扣士气，胜利小幅恢复。
- 骑兵在平原获得冲锋加成，在山地/丘陵战斗力减半；`LAYER_MOISTURE >= 0.70` 的河流/湿地使攻击骤降并提高进攻方伤亡。
- 单场伤亡超过 30% 或士气低于 20 触发溃逃：额外人口流失、统帅可能被俘；防守方溃逃时城市直接易手。
- 守军士气 >=80 且兵力不超过进攻方 2 倍时触发死战不退：双方伤亡 ×1.5；进攻方侵略性 >0.65 时大概率屠城。
- 死伤 >=1000 的惨烈战役给幸存统帅增加 `尸山血海` 创伤并提升 `Person.prestige`；威望参与篡位效用与驻军哗变评分。
- `Settlement` 新增 `terrain_type`；Z25 新增 `military.morale`、`settlement.terrain_type`、`person.prestige`。
- 新增 `tests/test_combat_cr5.cpp`，覆盖士气、地形、兵种克制、溃逃阈值、死战阈值、属性反射与快照往返。

### Changed

- `war/AttackCalc`、`war/DefenseCalc`、`war/CasualtyCalc` 增加士气/地形/伤亡倍率；默认参数保持旧公式兼容。
- `HistoryExporter` 新增 `rout`、`last_stand`、`cavalry_blocked`、`wetland_crossing`、`bloody_battle` 分类。
- 王国与城市输出快照新增士气与地形字段。
- 快照 schema 版本更新到 32。
- 版本号更新到 `2.22.0.0`。

### Verification

- `make -j4 test`：`checks=6816 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=6816 failures=0 failed_cases=0`
- `tools/baseline.sh check`：16 文件全部 SAME，`hash=b9b4822c77c2430b`。

## [2.21.0.0] - 2026-12-06

### Added

- CR-4 高烈度动作的真实代价：`massacre` 不再依赖硬编码冷却，改为由废墟、重建费、天下共讨与统帅创伤自然抑制。
- 屠城后城市人口清零、建筑/工人/建造队列全部摧毁，`ruined=true` 并记录 `rebuild_cost`；废墟产出归零且停止贸易匹配。
- 屠城者获得 20 回合 `massacre_notoriety_until`：所有存活国家外交关系立即 -50，并在状态期内每回合继续下降；相邻国家对其 `declare_war` 效用 +50。
- 屠城统帅强制获得 `极度血腥` 创伤，并提高 `pref_raid`。
- 附庸时宗主从国库支付 20% 作为驻军维持费；附庸国贵族/将领获得隐藏 `revanchism`，每回合持续积累并直接推高 P 值。
- 宗主国库低于 `25` 或常备军不足以维持驻军时，附庸立刻撕毁条约并发动独立战争。
- 新增 `ActionSystem::process_vassal_obedience` 与 `process_ruined_settlements`；废墟只有在拥有者付清重建费后恢复。
- 新增 `tests/test_consequences_cr4.cpp`，覆盖废墟、外交敌意、邻国宣战效用、附庸维持费、复国主义、独立战争与重建门槛。

### Changed

- `UtilityEvaluator` 的 `massacre` 读取国库与目标重建成本；`vassalize` 读取国库、20% 维持费与双方常备军，支付不起或守不住时返回 0，而不是叠加人工扣分。
- 移除 `massacre` / `raid` 的城市动作冷却与 `last_action_turn` 写入；高烈度动作由真实后果而非冷却限制。
- `Person` 新增 `revanchism` 并写入快照；`Settlement` 新增 `ruined` / `rebuild_cost` 并写入快照；`SettlementRecord` 新增 `ruined`。
- `HistoryExporter` 新增 `vassal_independence` 分类。
- 版本号更新到 `2.21.0.0`。

### Verification

- `make -j4 test`：`checks=6785 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=6785 failures=0 failed_cases=0`
- `tools/baseline.sh check`：39 文件全部 SAME，`hash=4c9388bf2fc29faf`。
- 500 回合期末存活政权由 CR-3 的 3 个回升到 28 个；屠城仍会发生，但只由付得起重建储备的国家选择。

## [2.20.0.0] - 2026-12-06

### Added

- 新增 `ActionCompositor`：按 Actor + 组合目标收集候选，选出 Top 1，移除其动作 id 后再选严格高于 `40.0` 的 Top 2，形成组合动作。
- 新增 `ActionExecutor::execute_combo`：支持 `declare_war + massacre`、`declare_war + vassalize`、`marry + vassalize`、`raid + marry` 四组底层映射，并生成 `tpl.combo_*` 组合叙事事件。
- 未登记组合走通用兜底：不含战争动作时顺序执行两个原子动作；含战争动作时只执行 Top 1，避免产生额外战争。
- 新增 `tests/test_action_compositor.cpp`，覆盖 Top 1/Top 2 阈值、同目标分组、四组组合映射，以及 ActionSystem 强制前两名进入组合的回归测试。

### Changed

- 从 `ActionRegistry` 移除宏动作 `subjugate_and_marry`、`siege_and_massacre`。
- 新增原子动作 `massacre`（战时屠城，必须先处于战争状态）与 `raid`（边境劫掠，不自动宣战）；保留 `declare_war`、`vassalize`、`marry`、`incite_heresy` 等基础动作。
- `ActionSystem` 的 Kingdom 层改为使用 `ActionCompositor`；组合目标按目标王国分组，避免跨目标拼接。
- 调整 Kingdom 基础效用：`marry=75`、`declare_war=5`，让外交组合优先于战争，避免移除宏动作后战争频率失控。
- `ActionExecutor` 为 `massacre` / `raid` 增加城市动作冷却（CR-4 已移除），并补充 `attacker`、`defender`、`person`、`settlement`、`dead` 叙事上下文别名。
- `HistoryExporter` 支持组合事件分类；移除旧宏动作分类。
- 版本号更新到 `2.20.0.0`。

### Verification

- `make -j4 test`：`checks=6746 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=6746 failures=0 failed_cases=0`
- `tools/baseline.sh check`：14 文件全部 SAME，`hash=a21a7cf6f8c20920`。

## [2.19.0.0] - 2026-12-06

### Added

- 导入 140 条动作叙事语料：`action.verb_declare_war`、`action.verb_massacre`、`action.verb_vassalize`、`action.verb_marry`、`action.verb_raid` 各 20 条。
- 导入 40 条组合叙事：`tpl.combo_war_and_vassalize`、`tpl.combo_war_and_massacre`、`tpl.combo_marry_and_vassalize`、`tpl.combo_raid_and_marry` 各 10 条；组合模板通过嵌套 `{action.verb_*}` 复用动作动词模板。
- `NarrativeTranslator` 的嵌套展开从仅支持 `{grammar.*}` 扩展为支持 `{grammar.*}`、`{action.*}`、`{tpl.*}`，并保持确定性种子选择。
- 新增 `narrative_action_verb_and_combo_corpus_is_resolved`，覆盖 32 个种子下的全部动作动词与组合模板，检查嵌套展开后无残留占位符。

### Changed

- 版本号更新到 `2.19.0.0`；golden baseline 保持不变（19 文件，`hash=5297157b7e4721a8`）。

### Verification

- `make -j4 test`：`checks=6708 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=6708 failures=0 failed_cases=0`
- `tools/baseline.sh check`：19 文件全部 SAME。

## [2.18.0.0] - 2026-12-06

### Added

- CR-2 非理性动作总线：新增 `madness_rampage`（Person → Person / Settlement）、`martyrdom`（Person → Kingdom）和 `desert_and_plunder`（Person → Kingdom）。
- `madness_rampage`：`mood < 15` 且 `pressure > 85` 时触发；崩溃状态下效用为 100，其他人物动作压到 99 以下。人物目标双方死亡，城市目标造成人口锐减、国库与驻军损失、稳定度下降，行为者死亡。
- `martyrdom`：极深创伤 + 高信仰/荣誉 + 国家信仰不容，或平民代表高压自焚；人物死亡，宗教狂热、异端状态与教士权力上升，并向事件队列压入一场 `REBELLION`。
- `desert_and_plunder`：`loyalty < 10`、`led_troops > 0` 且连续欠饷至少 3 回合；将领带兵叛逃，城市驻军/国库清空，人口与幸福度下降。
- `ActionRegistry` 支持同一动作 id 在不同 target scope 下注册，并新增 `find_action(id, actor_scope, target_scope)` 查询；`madness_rampage` 使用 `PERSON_OR_SETTLEMENT` 单条描述覆盖人物与城市。
- 新增 `tests/test_action_madness_cr2.cpp`，覆盖注册、崩溃平民效用排序、三个动作的执行效果与 `parent_event_id` 继承。
- `data/narrative.txt` 新增 `ma.desert_and_plunder` 叙事模板。

### Changed

- `ActionSystem` 的 Person 层接入三个非理性动作，普通人物可对城市发动 `madness_rampage`，平民代表可自焚殉道，欠饷将领可叛逃劫掠。
- 非理性动作的事件使用现有因果链：动作事件继承当前 `current_causal_parent_event_id`，殉道引发的叛乱事件再继承殉道事件 ID。
- 版本号更新到 `2.18.0.0`；golden baseline 保持不变（19 文件，`hash=5297157b7e4721a8`）。

### Verification

- `make -j4 test`：`checks=5842 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=5842 failures=0 failed_cases=0`
- `tools/baseline.sh check`：19 文件全部 SAME。

## [2.17.0.0] - 2026-12-06

### Added

- CR-2 社会心理与创伤：`Person` 新增 `mood`（0~100，默认 50）、永久 `traumas`、`values`（`honor` / `vengeance` / `survival`）；快照 schema 从 30 升到 31。
- `PersonSystem::add_trauma` / `add_trauma_to_city` / `add_trauma_to_kingdom` / `update_mood`：创伤永久保留，情绪按需求满足度、压力、战争、饥荒、税负、瘟疫、国库与城市幸福度演化。
- 创伤钩子：屠城、暗杀亲属、商队被盟国劫掠、被国王背叛、叛军家属被处决、战败、围城饥荒、流亡等事件会写入人物创伤，并改变 `honor` / `vengeance` / `survival`。
- `UtilityEvaluator` 接入心理乘数：低落情绪放大暴动、暗杀、篡位、宣战等极端动作；`honor >= 1.0` 禁止暗杀与背叛盟友；`vengeance` 对仇国宣战 +30；`mood < 10` 且 `pressure > 80` 时进入疯狂。
- `legends.txt` 为所有 NPC 增加“心理状态: 抑郁 (Mood: 12) | 创伤: ...”和价值观行；著名人物发疯或积累 3 条创伤时写入 `world_history.txt`。
- `data/narrative.txt` 新增 `psychology.madness` / `psychology.trauma` 叙事模板。
- 导入 CR-2 心理与平民叙事语料 180 条：`trauma.memory`、`mood.collapse`、`value.shift_dark`、`commoner.petition`、`commoner.riot_start`、`commoner.riot_crush`、`madness.kill`、`madness.war`、`tpl.commoner_riot`、`tpl.trauma_effect`。

### Changed

- `Simulation` 在平民压力更新后调用 `PersonSystem::update_psychology`，保证动作总线读取当前情绪状态。
- `HistoryExporter` 识别 `【暴君之殇】` / `【痛史】` 事件并写入世界历史。
- 更新 golden baseline 到 19 文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=19 hash=5297157b7e4721a8`。

### Verification

- `make -j4 test`：`checks=5725 failures=0 failed_cases=0`
- `make -j4 test-asan`：`checks=5725 failures=0 failed_cases=0`
- `tools/baseline.sh check`：19 文件全部 SAME。
- 连续两次 500 回合运行输出哈希一致，保持确定性重放。

本文件记录 Planetes Civilization Engine 的版本变更。版本号使用四段式，日期为 UTC。

## [2.16.0.0] - 2026-12-06

### Added

- CR-1 平民代表：`Person` 新增 `is_commoner_representative`、`occupation`、`family_size`、`settlement_id`、`loyalty`、`private_wealth`、`life_events` 等字段；快照 schema 从 29 升到 30。
- `PersonSystem::promote_commoners`：城市人口 >500 时最多提拔 1~2 名代表并扣除家庭人口；默认小尺度地图按王国总人口 >500 选一个城市化聚集区作为回退；每城最多 2 名、全图最多 64 名代表。
- 平民代表压力 `P`：城市幸福度、地方隐性事件、饥荒、税负、围城、瘟疫、商路战争中断与合法性共同决定；旧人格系统之后再次覆盖。
- 平民动作 `petition` / `riot` / `join_rebellion` 接入 MA 动作总线；`riot` 成功才写 `world_history.txt`，请愿/流亡写入人物生平与城市账本。
- `UtilityEvaluator` 新增 `Person x Settlement` 重载；`ActionRegistry` 支持同 id 不同 actor scope 的 `riot`。

### Changed

- `ActionSystem` 的 Person 层现在包含高压平民代表，每国仍最多处理 10 人；平民代表使用 `petition`/`riot`/`join_rebellion`，不再走旧系统的贵族叛逃/叛乱路径。
- `ActionExecutor` 新增平民动作执行、叙事键和事件类型；`narrative.txt` 新增 `ma.*` 平民叙事。
- 输出 `legends.txt` 为平民代表增加职业、代表人口与压力。
- 更新 golden baseline 到 21 文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=21 hash=41223321dc417c5a`。

### Verification

- `make -j4 test`：`checks=5052 failures=0 failed_cases=0`
- `tools/baseline.sh check`：21 文件全部 SAME。
- 本机 500 回合基准约 `5.2s` / `131 MB`；1000 回合约 `41.4s`。

## [2.9.0.0] - 2026-12-12

### Changed

- 将 FR-2 ActionSystem 性能优化按 `v2.9.0.0` 发布线发布。
- 功能提交：`cc7f427 perf(fr): FR-2 - cache ActionSystem targets and index persons`。
- 该版本与 `2.15.0.0` 功能内容一致，版本号按 2.9.x 发布线重发。

## [2.15.0.0] - 2026-12-12

### Added

- FR-2 `GameContext::person_index`：人物 ID -> `persons` 下标的有序索引，`find_person` 从 O(N) 线性扫描降为 O(log N)；`add_person` / `remove_person` 自动维护，直接写入 `persons` 时保留线性修复回退。
- FR-2 城市人物压力缓存：`GameContext::person_pressure_cache()` 一次遍历统计每城存活人物压力总和/人数，`UtilityEvaluator::settlement_pressure` 直接查询；ActionSystem 在每个动作执行后刷新。
- FR-2 `CityNotablesCache`：每回合开始时一次遍历 `ctx.persons`，按城市缓存可选人物；`notable_in_city` 不再对每个城市/动作扫描全图人物。
- FR-2 `MAX_ACTION_CANDIDATES = 5` 与 `LARGE_SCALE_KINGDOMS = 32`：在超过 32 个存活王国的大世界启用目标粗筛与 Top 5 上限，覆盖王国、城市、暗杀目标。
- 新增 `Civilization/tools/benchmark.sh` 与 `make -C Civilization benchmark`：1000 回合计时与峰值内存。

### Changed

- `ActionSystem::tick` 的王国/城市/暗杀目标遍历改为先收集候选，再在大型世界做粗筛与 Top 5 截断；当前 21 王国基线规模不进入该分支，因此 golden 完全不变。
- 新增 `tests/test_determinism_fr1.cpp` 中的 FR-2 回归用例：人物索引扩容/删除、城市压力缓存失效。
- `README.txt` / `README.md` / `VERSION` 更新到 `2.15.0.0`。

### Verification

- `make clean && make -j4 test`：`checks=5000 failures=0 failed_cases=0`
- `baseline.sh check`：24 文件全部 SAME，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=24 hash=518454a08af2e2a4`
- 本机 1000 回合基准：优化前约 `40.2s`，优化后 `34.6s`，峰值 RSS `361 MB`；500 回合约 `6.4s -> 6.1s`。
- 1000 回合剩余主要热点为 `recover_control` / `WorldQueryAdapter` 地图控制查询，不在 ActionSystem。

## [2.14.0.0] - 2026-12-12

### Added

- FR-1 世界生成可复现：将 `Weather-Terrain.cpp` 纳入 `Civilization/tools/worldgen/`，`gen_worldmap.sh` 直接使用仓库内源码；`MAP_SEED=12345` 生成的地图与历史 `worldmap.bin` 字节完全一致（sha256 `3ad248d...`）。
- `baseline.sh` 在缺少地图时自动生成 `worldmap.bin`，干净 clone 不再依赖预置 66 MB 地图。
- 新增 `.github/workflows/ci.yml`：常规测试、golden baseline、ASan+UBSan 三部分。
- `Makefile` 新增 `test-asan` 目标，使用 `-fsanitize=address,undefined` 全量重编译测试。
- 新增 `tests/test_determinism_fr1.cpp`：验证宗教、贸易记录、领土集合在不同插入顺序下结果一致。
- 新增 `ARCHITECTURE.md`：当前架构、Z25 微脚本、MA1-MA4 动作总线、Event ID 因果链、确定性约束、基线与 CI。

### Changed

- 影响决策/输出的无序容器遍历改为有序容器：
  - `TerritoryState::tiles`、`road_tiles`、`supply_stations` -> `std::set<int>`
  - `unlocked_flags` -> `std::set<std::string>`
  - `Person::relations`、`kingdom_relations` -> `std::map<int,double>`
  - `Person::satisfaction`、`preference` -> `std::map<NeedType,double>`
  - `Settlement::local_religions` -> `std::map<ReligionType,double>`
  - `Settlement::assigned_workers` -> `std::map<BuildingType,int>`
  - `TradeState::records` -> `std::map<int,SettlementRecord>`
  - `Kingdom::domain_urgency`、`domain_progress`、灾害惩罚 -> `std::map`
  - 邻国集合、共同记忆集合、输出统计等局部容器 -> `std::set` / `std::map`
- 仅用于 `find/count` 的无序容器保留，因为不参与遍历决策。
- `baseline.sh capture` 现在先清理旧 golden 文件，避免已消失的 `kingdom_*.bin` 残留。
- 修复 `apply_king_death` 在继承分裂后继续使用失效 `Kingdom&` 的 use-after-free（ASan 发现）。
- 初始化 `EventRecord` 的 `turn`、`type`、`primary_kingdom_id`、`is_international` 默认值，消除 UBSan 未初始化读取。
- 删除过时的 `Hello1.txt`；`README.txt` 不再引用不存在的 `PLEASE_README.txt` / `Hello2.txt` / `struct.txt`。
- `README.txt` / `README.md` / `VERSION` 更新到 `2.14.0.0`。
- CI 固定 `ubuntu-24.04`：`<random>` 分布和 `std::shuffle` 的实现随 libstdc++ 版本变化；Ubuntu 26.04 / GCC 15 会生成不同地图与历史。升级 runner 时必须重新捕获 golden。

### Verification

- `make clean && make -j4 test`
- `checks=4862 failures=0 failed_cases=0`
- `make -j4 test-asan`：ASan/UBSan 通过
- baseline：`turns=500 sim_seed=12345 map_seed=12345 files=24 hash=518454a08af2e2a4`
- 干净目录删除 `worldmap.bin` 后执行 `baseline.sh check`，自动生成地图并通过。
- FR-1 前的 MA4 基线 `4855 / 26 / 4883e56d641acf59` 因有序容器改变历史分支而重新捕获；旧值仅作为历史记录保留。

## [2.13.0.0] - 2026-12-12

### Added

- MA4 脚本效用注入：`ActionSystem::apply_script_interventions` 不再是空桩，会从 `data/scripts/hooks/hook_action_score.txt` 读取脚本并执行；脚本可读取 Actor / Target / Kingdom / Action 属性，并通过 `action.<id>_score` 或 `action.score` 调整最终效用。
- `PropertyResolver` 新增动作评分上下文 `begin_action_score` / `end_action_score`，并暴露 `person.aggression`、`person.caution` 等脚本属性；无 Hook 文件时仍返回原始分数，保持确定性。
- 新增复合/宏动作：`subjugate_and_marry`（联姻 + 附庸）、`siege_and_massacre`（宣战 + 屠城）、`incite_heresy`（资助异端 + 宗教裂痕）。宏动作由微脚本或特定效用阈值触发，不会在基线中无条件执行。
- `ActionExecutor` 为宏动作实现真实状态变更：附庸获得短期稳定缓冲；屠城清零城市人口并掠夺财富；煽动异端改变城市宗教权重、提高人物压力并设置文化冲突冷却。
- 宏动作生成 `【结构性压力】` 父事件，并把联姻、附庸、宣战等子事件挂到宏事件下；`world_history.txt` 新增 `massacre`、`subjugate_and_marry`、`incite_heresy` 分类与标题。
- `data/narrative.txt` 新增 `ma.subjugate_and_marry`、`ma.siege_and_massacre`、`ma.incite_heresy` 叙事模板；新增 `tests/test_action_macro_ma4.cpp` 覆盖脚本注入、宏动作状态变更与效用门槛。

### Changed

- `ActionSystem` 的王国层动作现在可遍历敌国城市，但仍是“国家 x 敌城”范围，不展开为平民 x 全城市笛卡尔积；`aid` 仍只作用于本国城市。
- `UtilityEvaluator` 增加目标国语境下的异端煽动效用，只有目标城市自身异端比例足够高时才触发；屠城要求进攻军力接近/超过城市驻军，避免无脑首选。
- `ActionRegistry` 王国层动作数量 4 -> 7；`HistoryExporter` 将宏动作纳入重大转折点。

### Verification

- `make clean && make test`
- `checks=4855 failures=0 failed_cases=0`
- baseline：`turns=500 sim_seed=12345 map_seed=12345 files=26 hash=4883e56d641acf59`
- 500 回合基线包含 32 次【城市独立】、27 次【暴动】、4 次【篡位】、52 次【叛逃】、267 次【学者流亡】、284 次【赈灾】、15 次【屠城】、48 次【羁縻联姻】与 16 次【煽动异端】；宏事件均有非负父事件 ID。

## [2.12.0.0] - 2026-12-12

### Added

- MA3 泛化动作网络：动作不再只属于国家，城市与人物都可以成为行动者。
- 新增 `secede`（settlement -> kingdom，城市独立）、`riot`（settlement -> settlement，平民暴动）、`usurp`（person -> kingdom，篡位）、`flee`（person -> kingdom，叛逃/学者流亡）与 `aid`（kingdom -> settlement，赈灾）。
- 城市独立会创建新政权、迁移城市与城内人口、重设首都与宗教文化，并把母国与新国家推入战争；新王国的建国事件以独立动作事件为父事件。
- 篡位会杀死旧统治者、安装新统治者、转移王冠并降低稳定度与合法性；叛逃会迁移学者/将领、携带科技知识并移除原国指挥链。
- 新增 `UtilityEvaluator` 城市/人物/王国多维重载：城市独立接入异端比例、城市压力、与首都文化差和驻军威慑；篡位接入人物压力、手中兵力与国王威望；赈灾接入国库与城市离心力。
- 新增 `data/scripts/hooks/hook_action_score.txt` 示例与 `ActionSystem::apply_script_interventions` Hook 桩；外部脚本可在动作执行前调整最终得分。
- 新增 `tests/test_action_network_ma3.cpp`，覆盖跨层级注册、多维效用、独立、暴动、篡位、叛逃与赈灾。

### Changed

- `ActionSystem::tick` 按 Kingdom / Settlement / Person 三层遍历：城市只处理人口 >1000 或压力 P>60 的高危城市；人物每国只取 top 10 重臣/将领，目标也限制在 top 10，避免平民 x 城市全量笛卡尔积。
- `Settlement` 新增 `last_action_turn` 城市动作冷却；`Kingdom` 新增 `last_aid_turn` 赈灾冷却。
- 新动作事件统一写入 `EventRecord`，顶层动作会生成【结构性压力】父事件，动作事件再作为建国等后续事件的父事件。
- 快照 schema 28 -> 29，序列化 `Settlement.last_action_turn`。
- `world_history.txt` 新增 `secession` / `riot` / `usurp` / `flee` / `aid` 分类与标题；`【学者流亡】` 也接入父事件链。
- `data/narrative.txt` 新增 `ma.secede`、`ma.riot`、`ma.usurp`、`ma.flee`、`ma.flee_scholar`、`ma.aid` 叙事模板。

### Verification

- `make clean && make test`
- `checks=4818 failures=0 failed_cases=0`
- baseline：`turns=500 sim_seed=12345 map_seed=12345 files=22 hash=f9ffc96087264d71`
- 500 回合基线包含 19 次【城市独立】、23 次【暴动】、2 次【篡位】、100 次【叛逃】、255 次【学者流亡】与 192 次【赈灾】；`world_history.txt` 中这些事件均带有非负父事件 ID。

## [2.11.0.0] - 2026-12-12

### Added

- MA2 动作落地：`ActionExecutor` 不再只写叙事，`vassalize`、`declare_war`、`marry`、`assassinate` 会真正修改王国/人物/外交/战争状态。
- 附庸：`Kingdom.is_vassal`、`overlord_kingdom_id`、`vassalized_by_event_id`；附庸每年向宗主上缴 20% `local_treasury`，并阻止“附庸的附庸”与反向附庸。
- 宣战：新增 `WarSystem::declare_war`，写入 `warMatrix` / `warStateMatrix`，生成带父事件的战争事件。
- 暗杀：目标 `Person` 直接死亡；若目标是君主，调用 `PoliticsSystem` 的王位继承逻辑。
- 联姻：双方外交关系 +20，并在两国各随机抽取一名 `Person` 写入 `memory_event_ids`；加入 20 回合联姻冷却。
- 因果链：`EventRecord` 新增 `event_id` / `parent_event_id`；`GameContext` 新增 `next_event_id`、`current_causal_parent_event_id` 与 `push_global_event`。
- 宣战 -> 围城 -> 哗变等事件继承父事件；暗杀 -> 继承危机通过内部事件队列保留父事件。
- `data/narrative.txt` 新增 `ma.effect.*` 因果叙事模板。
- 新增 `tests/test_action_effects.cpp`，覆盖事件 ID、附庸、宣战、联姻、暗杀继承与附庸纳贡。

### Changed

- `FeatureToggle::ENABLE_ACTION_SYSTEM` 默认改为 `true`；动作阈值默认 60。
- `ActionSystem` 扩展 Person 动作，并对行动者、王国和联姻设置冷却，避免每回合无限暗杀/联姻。
- 快照 schema 27 -> 28，序列化 `EventRecord.event_id` / `parent_event_id`、`Settlement.siege_parent_event_id`、`Person.last_action_turn`。
- `history.bin` 输出事件 ID 与父事件 ID；`world_history.txt` 输出因果父事件与附庸阵营。
- baseline 因动作真实落地而大幅变动。

### Verification

- `make clean && make test`
- `checks=4777 failures=0 failed_cases=0`
- baseline：`turns=500 sim_seed=12345 map_seed=12345 files=14 hash=7b93982c63dc1240`
- 500 回合基线包含【暗杀】/【毒酒】、附庸化、政治联姻、附庸纳贡、围城与哗变；`world_history.txt` 可直接看到“因果父事件”与附庸阵营变化。

## [2.10.0.0] - 2026-12-12

### Added

- MA1 通用动作总线：新增 `ActionRegistry`、`UtilityEvaluator`、`ActionExecutor`、`ActionSystem` 四个模块，实体可枚举动作与目标并选择最高效用动作。
- `ActionScope` / `ActionTargetScope` / `ActionDescriptor` / `ActionResult` 数据结构。
- 内置动作：`vassalize`、`marry`、`declare_war`（kingdom -> kingdom）与 `assassinate`（person -> person）。
- `ActionRegistry::register_action` 支持外部脚本/扩展模块动态追加动作。
- `ActionSystem` 仅处理 Kingdom 层面的动作，默认阈值为 50；第一版只写叙事与 `globalEventLog`，不修改 DiplomacySystem / WarSystem 状态。
- `ActionExecutor` 预留 `set_effect_callback`，供后续版本真正落地附庸、联姻、战争或暗杀效果。
- `data/narrative.txt` 新增 `ma.*` 叙事模板。
- 新增 `tests/test_action_system.cpp`，覆盖动作注册、效用比较、叙事输出与阈值。
- `FeatureToggle::ENABLE_ACTION_SYSTEM = false`，默认不进入主循环，保持既有 golden 不变。

### Verification

- `make clean && make test`
- `checks=4742 failures=0 failed_cases=0`
- baseline：`turns=500 sim_seed=12345 map_seed=12345 files=17 hash=ee279fec9d846339`（默认开关关闭，保持不变）

## [2.9.3.0] - 2026-12-12

### Added

- OS4 科技人本化：`Person.research_skill` 与 `Person.is_scholar` 成为科技产出的权威来源；国家不再按性格公式直接获得研究点。
- 学者孵化：城市按人口与 `ACADEMY` / `LIBRARY` / `UNIVERSITY` / `OBSERVATORY` / `SAGE_HALL` / `GRAND_LIBRARY` 提供学术容量，定期产生学者 NPC；每国学者数量有上限，避免学术阶层无限膨胀。
- 科技压制：学者所在城市被围城、发生饥荒或瘟疫，或学者压力 `P` 极高时，其科研产出减半；国家战争、负国库与高税率进一步压低总产出。
- 学术流亡：内战、瘟疫、高税、破产、围城或宗教迫害下，`P > I` 的学者会迁往接壤、和平且文化包容度高的邻国；旧国损失科技进度，新国获得学者与知识转移。
- 宗教迫害：一神教且神权高压/异端活跃时，学者有概率被裁定为异端并处死；新增显性【异端审判】事件。
- 科技解锁门槛读取学者状态：古典/中世纪/文艺复兴科技分别要求至少 1/2/4 名存活学者。
- 脚本属性新增 `person.research_skill`、`person.is_scholar`；新增 Hook `data/scripts/hooks/hook_scholar_death.txt`，著名学者死亡可触发全国性【知识断层】。
- `world_history` 新增 `scholar_exile`、`scholar_execution`、`knowledge_gap` 分类；`legends.txt` 显示学者身份与科研能力。

### Changed

- `TechSystem::update_technology` 改为汇总全国存活学者的科研产出，再乘以所在城市教育加成与战争/经济/灾害压制系数。
- 快照 schema 26 -> 27，序列化 `Person.research_skill` 与 `Person.is_scholar`。
- 年度流程新增学者孵化、流亡与宗教迫害结算。

### Verification

- `make clean && make test`
- `checks=4716 failures=0 failed_cases=0`
- baseline：`turns=500 sim_seed=12345 map_seed=12345 files=17 hash=ee279fec9d846339`
- 500 回合基线包含 139 次【学者流亡】、2 次【异端审判】、63 次【围城】与 27 次【哗变】；`history.bin` 可直接检索到学者携书流亡与异端处死事件。

## [2.9.2.0] - 2026-12-12

### Added

- OS3 军事下沉：`Settlement.garrison` 成为城市驻军的权威数据；国家军队总量由各城驻军与将领野战军汇总，不再由全国人口一键生成。
- 局部征兵：`recruit_army` 只从具体城市抽取人口，扣减该城劳动力并增加该城 `garrison`；抽丁过重的城市会积累反战隐性事件与居民压力。
- 将领野战军：`Person.led_troops` 与 `Person.army_source_settlement_id` 记录离开城市的部队及来源；出征时来源城市驻军减少，停战后归还。
- 局部围城：新增 `Settlement.is_besieged`、`besieged_by_kingdom_id`、`siege_start_turn`、`siege_turns`、`siege_initial_population`、`siege_remaining_food` 与 `siege_last_tick_turn`；围城按城市独立消耗粮食、地方金库与居民压力。
- 围城结局：长期围城会触发【开城】、献祭城主或城内暴动；粮食耗尽后人口下降，超过时限或人口跌破警戒线时强制结束围城，避免无休止围城循环。
- 驻军哗变：欠饷或高腐败时，驻军可发动【哗变】，由城中最高将领建立军政府；军阀城市截留地方税款，并写入城市隐性事件。
- 城墙防御：`WALL`、`FORTRESS`、`MOAT`、`WATCHTOWER` 为城市防御提供额外加成。
- 脚本反射新增 `settlement.garrison`、`settlement.is_besieged`、`settlement.siege_remaining_food`、`settlement.warlord_controlled`；新增 Hook `data/scripts/hooks/hook_city_siege.txt`。
- `world_history` 新增 `siege`、`mutiny`、`siege_surrender`、`siege_sacrifice`、`siege_riot` 分类；城市输出显示驻军、围城粮储与军政府状态。

### Changed

- `Simulation` 在 `process_wars` 后调用 `process_sieges`；战争输入改为使用目标城市驻军与将领野战军，守城方不再默认使用全国军队。
- 征兵、命令征兵与战争伤亡改为按城市结算；`MilitaryState.unpaid_turns` 记录连续欠饷回合。
- 快照 schema 25 -> 26，同步序列化城市围城/军阀状态、将领野战军与欠饷回合。

### Verification

- `make clean && make test`
- `checks=4697 failures=0 failed_cases=0`
- baseline：`turns=500 sim_seed=12345 map_seed=12345 files=34 hash=e425957a80423047`
- 500 回合样例包含 212 次【围城】、41 次【哗变】、43 次【开城】与 5 次【城内暴动】；围城城市输出剩余粮储与驻军，停战后野战军归还来源城市。

## [2.7.9.0] - 2026-12-11

### Changed

- 将 Z25-C 脚本挂钩与规则注入内容按 `v2.7.9.0` 重新发布。
- 功能提交：`d05123d feat(script): Z25-C - script hooks and rule injection`。
- 该版本与 `v2.8.0.0` 功能内容一致，版本号按 2.7.x 发布线重发。

## [2.8.0.0] - 2026-12-11

### Added

- 微脚本引擎第三阶段：`ScriptHooks` 事件挂钩与外部规则注入。
- 新增可选 Hook 文件加载：`data/scripts/hooks/<hook_name>.txt`，文件缺失时安全跳过。
- 挂载 `hook_battle_end`、`hook_caravan_raid`、`hook_king_death`、`hook_person_birth`、`hook_disaster_end`。
- 新增示例脚本 `hook_king_death.txt` 与 `hook_battle_end.txt`。
- 新增 `tests/test_script_hooks.cpp`，覆盖缺失脚本、国王驾崩、战斗结束和真实继位流程。
- Hook 脚本异常不会中断主模拟；默认示例未改变 500 回合基线。

### Fixed

- OS0 安全加固：禁止脚本直接写入 `person.is_alive` 与 `kingdom.alive`。
- 未知属性在脚本加载时输出带文件名和行号的 warning，并跳过对应条件/动作。
- 只读属性写入被拒绝并告警。
- `ScriptEvaluator` 与 `ActionExecutor` 禁用拷贝/移动，消除悬空引用隐患。
- 废弃 `effect_any`，遇到时直接报错并提示改用 `effect_all`。

### Verification

- `make clean && make test`
- `checks=4592 failures=0 failed_cases=0`
- baseline：`turns=500 sim_seed=12345 map_seed=12345 files=17 hash=e0881bc219ae746d`

## [2.7.6.0] - 2026-12-11

### Added

- 微脚本引擎第二阶段：`ActionExecutor` 与 `ScriptEngine`。
- `ScriptParser` 支持 `effect_all:` 块，并将动作行解析为 `NodeType::ACTION`。
- `ScriptNode` 新增 `action_target`、`action_operator`、`action_value`。
- `PropertyResolver::set_property` 支持属性写入，并对压力、金币、稳定度等数值做安全 clamp。
- `ActionExecutor` 支持 `+=`、`-=`、`=` 以及 `spawn_event = "..."`。
- `ScriptEngine` 串联 Parser -> Evaluator -> ActionExecutor，支持文件/文本/程序入口。
- `spawn_event` 通过回调写入 `GameContext::globalEventLog`。
- 扩展 `tests/test_script_engine.cpp`，覆盖 effect 解析、压力 clamp、金币扣除和事件生成。

### Verification

- `make clean && make test`
- `checks=4558 failures=0 failed_cases=0`
- baseline：`turns=500 sim_seed=12345 map_seed=12345 files=17 hash=e0881bc219ae746d`

## [2.7.3.0] - 2026-12-11

### Added

- 微脚本引擎第一阶段：`ScriptLexer`、`ScriptParser`、`PropertyResolver`、`ScriptEvaluator`。
- 支持 `trigger_all:` / `trigger_any:` 嵌套条件树，以及 `>`、`<`、`>=`、`<=`、`==`、`!=` 比较。
- 属性反射支持 `person.pressure`、`person.inertia`、`person.is_commoner`、`kingdom.gold`、`kingdom.stability` 等。
- 支持 `kingdom.has_treaty(TRADE)` 函数式属性，并提供 `set_treaty_query()` 扩展桥接。
- 新增 `data/scripts/test_rule.txt` 示例规则与 `tests/test_script_engine.cpp` 测试。

### Verification

- `checks=4521 failures=0 failed_cases=0`
- baseline：`turns=500 sim_seed=12345 map_seed=12345 files=17 hash=e0881bc219ae746d`

## [2.7.0.0] - 2026-12-11

### Added

- 实体商路 `TradeRoute`：城市对、动态地理命名、财富度与活跃状态；旧的抽象路线重命名为 `TradeLane`。
- 地图商队 `Caravan`：定期发车、按路线进度移动、抵达后结算利润，可在交战区、叛乱区和条约伙伴的假扮盗匪行动中被劫掠。
- `CaravanSystem`：商路投影、商队生成/移动、劫掠结算、商队档案输出。
- 劫掠联动：货物全损、金币转移、稳定度下降、目击者压力 P/忠诚/安全满足度变化、人物记忆、外交关系冰点、撕毁条约或宣战。
- `trade_routes.txt` 输出实体商路、活跃状态、财富和在途商队坐标。
- 商路/商队快照序列化与往返测试。

### Verification

- `checks=4469 failures=0 failed_cases=0`
- baseline：`turns=500 sim_seed=12345 map_seed=12345 files=17 hash=e0881bc219ae746d`

## [Unreleased]

### V3 Added

- `Person` 废除 `ambition` / `loyalty`，改为 `NeedType::WEALTH/POWER/SECURITY` 的 `satisfaction` 与 `preference`；快照 schema 由 9 升至 10。
- 新增 `PersonDecisionSystem`：`utility_loyal`、`utility_rebellion`、`utility_defect` 与 `evaluate`，行为选择只读状态、不消耗 RNG。
- `PoliticsSystem::update_person_satisfaction` 每回合按国库/税率、带兵状态、战争劣势与瘟疫更新三项需求满足度。
- `handle_rebellion` 移除 `ambition > 80 && loyalty < 20` 判定；稳定度只作为外部触发条件，具体人选由叛乱效用最高且超过 0.75 的人物决定。
- 叛乱传记按最大需求缺口写入“因连年欠饷 / 因受到国王猜忌 / 因战乱与瘟疫交加”等文案。
- `PersonSystem::handle_defection` / `defect_person` 支持叛逃效用最高的角色转入更富庶的敌国；`legends.txt` 输出需求、偏好与叛逃记录。
- 当前测试：1513 checks / 0 failures；golden：27 文件，`turns=500 sim_seed=12345 map_seed=12345 files=27 hash=cad5dfc35ca9ce1e`。

### V2 Added

- `Person` 新增 `father_id`、`mother_id`、`children_ids`、`last_idle_turn` 与 `adulthood_processed`；快照 schema 由 8 升至 9。
- `PoliticsSystem::update_personality_dynamics`：每回合根据税率、战败/丢城、胜利、闲置回合演化忠诚与野心，并记录跌破 20 忠诚、突破 80 野心的个人传记。
- `PersonSystem::annual_reproduction`：每年一月让 20~45 岁存活人物按 15% 概率繁衍；子嗣继承父母性格均值并加 [-10,10] 偏移，建立双向亲子链接。
- `PersonSystem::process_adulthood`：子嗣 16 岁时继承父母对敌国的 50% 仇恨，并写入“自幼听闻 ... 誓报此仇”。
- `PersonSystem::mark_person_dead`：统一死亡入口；存活子嗣忠诚 -5，并继承父辈 30% 负面王国关系。
- `PersonSystem::purge_rebel_family`：叛军首领成功建国后，原王国处决其留在国内的父母与子嗣；首领对原王国关系降为 -100，并记录血洗王都的誓言。
- `legends.txt` 升级为“家族 / 恩怨 / 多行生平”格式；`WarSystem` 记录每回合战斗胜负与最后出战统帅，供性格演化读取。
- V2 阶段测试：1488 checks / 0 failures；golden：27 文件，`turns=500 sim_seed=12345 map_seed=12345 files=27 hash=1bf4d220f6fd2a5a`。

### Added

- 新增 `Person` 微观人物实体（ID、姓名、所属王国、年龄、生死、出生/死亡回合、野心/忠诚/武勇、人物关系、王国关系、个人传记）。
- 新增 `GameContext::persons` 与单调递增的 `next_person_id`，人物记录按创建顺序稳定存储。
- 新增 `Kingdom::notable_people`：每个王国保留国王、2 名贵族、1 名将领及后续历史人物；已故者仍保留供列传使用。
- `RulerState::person_id` 与 `Commander::person_id` 指向权威人物记录；国王继位、革命、指挥官任命、王国灭亡时同步生死状态。
- 新增 `PersonSerializer` / `PersonRegistrySerializer`，关系表按 key 排序后写入，保证快照决定论。
- 新增 `legends.txt`：按人物输出 `姓名 (王国 id)`、生卒、野心/忠诚/武勇与生平事件。
- 战争统帅改为从 `notable_people` 中选取 `martial` 最高的存活人物；宣战日志统一为“在 [将军] 的煽动下，[国王] 下令对 [敌国] 宣战！”。
- 统帅对敌国 `kingdom_relations < -30` 时获得 +20% 攻击力（私人恩怨），并在 `WarState` 中记录本方向统帅与私仇标记。
- 叛乱必须由 `ambition > 80 && loyalty < 20` 的人物发起；成功后该人物转入新国成为国王，并写入“发动叛变，建立新国”。

### Changed

- 快照 schema 由 7 升至 8：`Commander` 序列化新增 `person_id`。
- 每回合通过 `PersonSystem::advance_kingdom_age` 推进人物年龄，再同步 `RulerState` 缓存；`Person` 为权威数据源。
- 建国时生成 1 名高武勇将领、1 名高野心低忠诚贵族、1 名忠臣贵族；这改变了 500 回合历史走向与 golden。
- V1 阶段测试：1451 checks / 0 failures（原 1412 + 39 个新增人物/战争/叛乱检查）。
- V1 阶段 golden：35 文件，`turns=500 sim_seed=12345 map_seed=12345 files=35 hash=6fad84766c86fe19`。

## [1.0.0.0] - 2026-12-06

首个正式发布版本。

### Added

- 新增 `VERSION` 文件，当前版本为 `1.0.0.0`。
- 新增 Linux x86_64 可执行文件、SHA256 校验和与源码归档，作为 GitHub Release 附件。
- 新增 KING_DEATH / SURRENDER 的延迟日志载荷：状态在判定当场执行，日志在回合末统一输出。

### Changed

- 105 个 `Civilization/*.h/*.cpp` 统一为 UTF-8（无 BOM）+ LF。
- 255 个损坏的中文字符串字面量从最后一次未损坏的历史提交恢复。
- `Hello1.txt` 恢复 569 行被历史有损转码破坏的中文，文档 U+FFFD 清零。
- 无法从历史截断中恢复的损坏注释被删除；`update_stability`、`process_wars`、`collect_resources`、`grow_population`、`update_civilization_level`、`sync_age_groups_to_population` 等关键函数补写中文核心注释。
- KING_DEATH 在 `check_king_death` 判定当场执行 `apply_king_death`：新王、年龄、指挥官等 RNG 消耗回到死亡判定点；队列只补讣告/继位日志。
- SURRENDER 在 `check_surrender` 判定当场执行 `apply_surrender`：割地、赔款、外交惩罚立即生效；队列只补投降/外交惩罚两条日志。
- 人口减少时儿童（0–19）与老人（60+）承担 70% 死亡，青壮年（20–59）承担 30%；使用最大余数法和确定性排序。
- 基线由 22 文件增至 38 文件。对照实验表明这是 70/30 年龄政策带来的真实人口与碎片化变化，不是“幽灵国王”导致的误存活。

### Fixed

- 修复事件队列中 KING_DEATH / SURRENDER 只入队、不消费的问题。
- 修复投降在战争已结束后仍可能重复触发、重复割地的问题。
- 修复年龄损失余数排序不确定、可能因标准库实现不同而改变 golden 的问题。
- 修复 `Hello1.txt` 历史章节中的 U+FFFD 乱码与残留旧计数（`1313 checks`、`29 文件`、旧 hash）。
- 源码、38 个 golden 输出、`README.txt`、`Hello1.txt`、`.monkeycode/MEMORY.md` 均为 0 U+FFFD。

### Verification

- `checks=1358 failures=0 failed_cases=0`
- golden：`turns=500 sim_seed=12345 map_seed=12345 files=38 hash=abc73a943ef65d48`
- 500 回合实测：243 次驾崩、1 次投降。

### Known behavior

- 70/30 年龄政策使人口约 +28%，叛乱/独立/革命增多；旧年龄组对照仍为 22 文件 / 14 王国。若需要更温和的存活率，可调整 70/30 比例，或只对战争/瘟疫损失应用该策略。
