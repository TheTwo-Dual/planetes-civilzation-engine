# Planetes Civilization Engine — Quick Start

当前版本：v3.4.0.0（2026-12-06，命名文化层）
当前分支：`feature/micro-macro-integration`

C++14 程序化文明模拟器，为文字 RPG「Planetes」提供世界史引擎。
架构、动作总线、Z25 微脚本、因果链和确定性约束见 `ARCHITECTURE.md`。
版本变更见 `CHANGELOG.md`。

## 环境要求

- Linux + g++（C++14）
- make
- python3（基线工具）

## 干净 clone 后的完整流程

```bash
git clone <repo>
cd planetes-civilzation-engine

make -C Civilization app
make -C Civilization test

# 自动检测并生成缺失的 worldmap.bin，然后跑 500 回合基线
Civilization/tools/baseline.sh check
```

`worldmap.bin` / `worldmap_rivers.bin` 是生成产物，不入库。
`baseline.sh check` 发现地图缺失时会自动调用 `Civilization/tools/gen_worldmap.sh`。

也可以手动生成地图：

```bash
Civilization/tools/gen_worldmap.sh Civilization/worldmap.bin
```

生成器源码在 `Civilization/tools/worldgen/Weather-Terrain.cpp`。
`MAP_SEED=12345` 生成的地图 sha256 为：

```text
3ad248ddfa0b328ab423a6b7aad85731b96c63a759f1802faedd45e999672fe5
```

## 运行

```bash
cd <run_dir>
<repo>/Civilization/build/civsim 12345 500 --no-log
```

第一个参数是仿真种子，第二个是回合数。运行目录需要 `worldmap.bin` 和 `output/`。

## 内容数据（FR-4）

内容层已经外置到 `Civilization/data/*.txt`。修改建筑属性、科技效果、事件概率或
新增条目后，**不需要重新编译 C++**，重启 `civsim` 即可生效。

| 文件 | 内容 |
|------|------|
| `data/buildings.txt` | 建筑表：`[building]`，含 `effect` / `required_flag` |
| `data/techs.txt` | 科技树：`[tech]`，含 `prerequisite` / `conflict` / `required_flag` / `effect` |
| `data/event_templates.txt` | 内置事件模板：`[event_template]`，含 `condition` / `effect` |
| `data/events.txt` | 剧情事件（与 `event_templates.txt` 是两套系统） |
| `data/narrative.txt` | 叙事语料 |
| `data/names.txt` | 名字池 |
| `data/toponymy.txt` | 地名词根 |

统一语法是分块 `key = value`，支持 `#` / `;` 注释、BOM 跳过、空行。重复键
`effect`、`condition`、`prerequisite`、`conflict`、`required_flag` 按文件顺序
追加，加载顺序与旧硬编码顺序一致。

```ini
[building]
id = FARM
name = 农场
category = agriculture
cost = 30.0
maintenance = 0.2
max_per_settlement = 3
effect = stat=FOOD, value=4.0
```

加载规则：

- `init_data_registry()` 先初始化枚举字符串映射，再按
  `buildings → techs → event_templates` 的顺序加载；该顺序不能调整。
- 文件缺失、无法打开或没有任何有效条目时，自动回退到 `DataRegistry.cpp`
  内的硬编码表，不会崩溃。
- 未知枚举字符串会 warning 并跳过该条目，不影响其他条目。
- 科技/事件的运行时字段（`globally_discovered`、`first_discovered_kingdom`、
  `last_triggered_turn`）不写入 txt，初始化为 `false` / `-1`。
- 路径查找顺序：`CIV_BUILDINGS_PATH` / `CIV_TECHS_PATH` /
  `CIV_EVENT_TEMPLATES_PATH`、`data/`、`../data/`、可执行文件旁 `data/`。

## 性能基准

```bash
make -C Civilization benchmark
```

等价于：

```bash
Civilization/tools/benchmark.sh 1000 12345 12345
```

脚本会自动构建、生成缺失地图，在临时目录运行 1000 回合，并打印
`elapsed_sec` 与 `peak_rss_mb`。

当前参考值（本机 Linux / g++ 14.2，`-O2`）：

```text
benchmark: turns=1000 sim_seed=12345 elapsed_sec=34.6 peak_rss_mb=361.0 rc=0
```

FR-2 前同一环境的 1000 回合约为 `40.2s`；500 回合约 `6.4s`，优化后约
`6.1s`。1000 回合的其余主要耗时在 `recover_control` / 地图控制查询，
不在 ActionSystem 本身。

## 当前状态

- 测试：14942 checks / 0 failures / 0 failed cases。
- 金标准：50 文件（`timeline.csv` / `legends.txt` / `kingdom_*.bin` 等），指纹
  `turns=500 sim_seed=12345 map_seed=12345 files=50 hash=c2b6a9e3721f49da`。
- FR-5A2a 三修复后的 500 回合主基线：seed 12345 默认关闭 39 个存活政权，
  打开 `CIV_EMERGENT_RELIGIONS=1` 为 33 个，均满足新验收标准。
- 当前验收标准见 `docs/acceptance-criteria.md`：主基线 seed 12345 关闭/打开均
  >= 30；多样性 seed 7 / seed 1 关闭 >= 1，打开不得低于关闭值。
- 最新六次运行与 A3 bisect 见 `docs/reports/fr5a2a_validation.txt`。seed 7
  关闭/打开均为 3；seed 1 关闭 17、打开 14，A3 的 conversion 路径仍待后续修复。
- FR-3E 给国王/将领记忆加硬上限（128 / 64 条），并把继承改为替换；1000 回合
  峰值 RSS 从 2663 MB 降到 552.6 MB。
- FR-4 把建筑、科技树、事件模板外置到 `data/buildings.txt`、`data/techs.txt`、
  `data/event_templates.txt`；加载顺序与旧硬编码一致。
- FR-3B 基线为 `files=58 hash=8a32427983e9215a`；FR-1 前的 MA4 基线为
  `4855 / 26 / 4883e56d641acf59`，均仅作为历史记录保留。

## CI 与 Sanitizer

```bash
make -C Civilization test-asan
```

CI 配置在 `.github/workflows/ci.yml`：

- `make clean && make -j4 test`
- `Civilization/tools/baseline.sh check`
- `make -j4 test-asan`（ASan + UBSan）

CI 固定 `ubuntu-24.04`。golden baseline 依赖 libstdc++ 的 `<random>` 实现；
升级 CI 镜像后必须重新捕获基线，否则地图和历史会不同。

## 改动前必读（硬约束）

1. `Civilization/` 下 `.h` `.cpp` 已统一为 **UTF-8（无 BOM）+ LF**。不要写回 GBK，否则运行输出会出现乱码并使 golden 全部失配。若下游需要 GBK，应在导出层转码。
2. 改动 `Kingdom.h` 字段顺序等于改 ABI，必须 `make clean` 后全量重编译。
3. 所有随机数必须走 `GameContext.global_rng`；插入/删除/重排任何随机调用都会改变 golden。
4. 跨系统只读走 Query Adapter，跨系统写入走 Command，禁止直接翻别的系统内部容器。
5. 任何影响决策/输出的容器遍历必须是有序的；不要新增依赖 `unordered_map` / `unordered_set` 遍历顺序的逻辑。
6. 修改基线后必须重新 `capture`；`baseline.sh capture` 会先清理旧 golden 文件。

## 文档地图

| 文件 | 用途 |
|------|------|
| `ARCHITECTURE.md` | 当前架构、动作总线、Z25、因果链、确定性、基线、CI |
| `CHANGELOG.md` | 版本变更 |
| `README.txt` | 本快速开始 |
| `README.md` | 仓库简介 |
| `docs/acceptance-criteria.md` | 当前验收标准：单基线 + 多样性 |
| `docs/reports/fr5a2a_validation.txt` | FR-5A2a 六次验收、golden 与 A3 bisect |
| `docs/workspace-layout.md` | 工作区布局、文件分类、生成物与归档报告 |
| `docs/handoff/README.md` | 当前交接入口：审查、构建验证、功能矩阵、打包与接手清单 |
| `docs/mods-tutorial.md` | 数据 mod 教程：建筑、科技、事件、叙事、脚本与动作组合 |
| `mods/README.md` | 独立 mod 索引与约定 |
| `mods/legend_of_the_unnamed/README.md` | 《无名者传说》五族内容包与 RPG 规则 |
| `docs/reports/` | 历史验证与性能报告 |

`Hello1.txt`、`PLEASE_README.txt`、`Hello2.txt`、`struct.txt` 已不再作为当前事实源；旧文档已删除或不再引用。
