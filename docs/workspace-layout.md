# 工作区布局与分类

最后整理：2026-12-06  
当前分支：`feature/micro-macro-integration`

本文档说明仓库中哪些文件是事实源、哪些是生成物、哪些是历史归档，避免把
构建产物、运行输出和基线文件混在一起。

## 1. 顶层目录

| 路径 | 分类 | 是否入库 | 说明 |
|------|------|----------|------|
| `Civilization/` | 主工程 | 是 | C++14 模拟器、数据、测试、工具 |
| `mods/` | 独立 mod | 是 | 内容包、RPG 规则、mod 专属数据与工具 |
| `docs/` | 文档 | 是 | 设计说明、历史分析、验证报告 |
| `.github/` | CI | 是 | GitHub Actions 配置 |
| `.monkeycode/` | 项目记忆/规格 | 是 | 长期约束、迁移日志与需求 |
| `README.txt` / `README.md` | 快速开始 | 是 | 使用入口 |
| `ARCHITECTURE.md` | 架构 | 是 | 主循环、契约、确定性、基线 |
| `CHANGELOG.md` | 变更记录 | 是 | 版本历史 |
| `VERSION` | 版本 | 是 | 当前版本号 |

## 2. `Civilization/` 源码分类

| 分类 | 文件/目录 | 说明 |
|------|-----------|------|
| 入口与全局状态 | `Simulation.*`、`GameContext.*`、`WorldData.*`、`Types.*`、`Constants.h`、`GlobalState.h` | 主循环、世界状态、核心类型 |
| 王国与人物 | `Kingdom.*`、`KingdomFactory.*`、`PersonSystem.*`、`PersonDecisionSystem.*` | 王国聚合、建国、人物与决策 |
| 系统层 | `*System.cpp/.h` | 经济、人口、政治、战争、外交、文化、贸易、网络、道路、科技等 |
| 动作总线 | `Action*.*`、`AIDecision.*`、`UtilityEvaluator.*` | MA1-MA4、动作组合与效用评分 |
| Z25 微脚本 | `Script*.*` | 词法、语法、求值、属性解析、Hook |
| 内容与事件 | `DataRegistry.*`、`EventLoader.*`、`BuildingData.h`、`TechData.h`、`EventSystem.*` | 内容表、剧情事件、事件模板 |
| 契约 | `contracts/` | Query / Command / Serialization |
| 战斗纯函数 | `war/` | 攻击、防御、伤亡、疲惫 |
| 测试 | `tests/` | 单元测试与回归测试 |
| 工具 | `tools/` | 基线、地图生成、分析脚本 |
| 内容数据 | `data/` | 建筑、科技、事件、叙事、名字、地名词根 |

## 3. 内容数据

修改以下文件后不需要重新编译 C++，重启 `civsim` 即可：

| 文件 | 用途 |
|------|------|
| `Civilization/data/buildings.txt` | 建筑表 |
| `Civilization/data/techs.txt` | 科技树 |
| `Civilization/data/event_templates.txt` | 内置事件模板 |
| `Civilization/data/events.txt` | 剧情事件 |
| `Civilization/data/narrative.txt` | 叙事语料 |
| `Civilization/data/names.txt` | 名字池 |
| `Civilization/data/toponymy.txt` | 地名词根 |

`Civilization/data/scripts/` 存放脚本 Hook 与动作组合规则。

## 4. 工具与基线

| 路径 | 分类 | 说明 |
|------|------|------|
| `Civilization/tools/baseline.sh` | 工具 | golden 基线 capture / check |
| `Civilization/tools/baseline/golden/` | 权威基线 | 50 个 golden 输出，必须保留 |
| `Civilization/tools/gen_worldmap.sh` | 工具 | 生成 `worldmap.bin` 与 `worldmap_rivers.bin` |
| `Civilization/tools/worldgen/Weather-Terrain.cpp` | 源码 | 唯一地图生成器源码 |
| `Civilization/tools/benchmark.sh` | 工具 | 性能基准 |
| `Civilization/tools/civsim_analyzer.py` | 工具 | 生成分析图表 |
| `Civilization/tools/civsim-view.py` | 工具 | 输出查看器 |

## 5. 生成物（不入库，可删除/重建）

| 路径 | 生成方式 | 说明 |
|------|----------|------|
| `Civilization/build/` | `make -C Civilization app/test` | 对象文件与可执行文件 |
| `Civilization/output/` | 运行 `civsim` | 时间线、历史、王国快照、分析图 |
| `Civilization/worldmap.bin` | `tools/gen_worldmap.sh` | 600×600 世界地图 |
| `Civilization/worldmap_rivers.bin` | 同上 | 河流地图 |
| `Civilization/output_diag/` | 诊断运行 | 诊断日志，已加入 `.gitignore` |

这些路径由 `Civilization/.gitignore` 忽略。`tools/baseline.sh check` 会按需重新
生成地图，因此删除地图不影响回归检查。

## 6. 归档报告

| 路径 | 来源 |
|------|------|
| `docs/reports/fr3e_validation.txt` | FR-3E 500/1000/2000 回合验证 |
| `docs/reports/fr5a2a_post_fix_state.txt` | FR-5A2a 修复后状态与 2^3 消融 |
| `docs/reports/fr5a2a_validation.txt` | FR-5A2a 六次验收与 A3 bisect |
| `docs/reports/fr5a3_validation.txt` | FR-5A3 历史验证（后续状态见新报告） |
| `docs/reports/fr6a0_a3_relief_attribution.txt` | A3 RELIEF 副作用归因 |
| `docs/reports/fr6a0_a5_common_defense.txt` | A5 共同防御验收 |
| `docs/reports/fr6a0_a6_rpg_output.txt` | A6 RPG 输出验收 |
| `docs/handoff/` | 当前交接入口：审查、构建验证、功能矩阵、打包与接手清单 |
| `docs/reports/mem_profile_1000.txt` | 1000 回合内存摘要 |
| `docs/reports/mem_profile_1000_detail.txt` | 1000 回合内存明细 |

这些是小型文本证据，已从可删除的 `output/` 移到 `docs/reports/` 长期保留。

数据 mod 的完整写法见 `docs/mods-tutorial.md`，包括建筑、科技、事件模板、
剧情事件、叙事、名字、地名、脚本 Hook 与动作组合。

## 7. Mods 目录

| 路径 | 说明 |
|------|------|
| `mods/README.md` | 独立 mod 索引与约定 |
| `mods/legend_of_the_unnamed/` | 《无名者传说》五族内容包：数据、RPG 规则、计算器与文档 |

每个 mod 使用独立子目录，不直接改 `Civilization/data/`。需要整表替换的文件必须
复制完整表后再修改；`mods/legend_of_the_unnamed/activate.sh` 演示了如何用
`CIV_*_PATH` 环境变量激活。

## 8. 整理规则

1. 源码、测试、数据、golden 基线是事实源，不随运行输出一起删除。
2. 运行产物统一放 `Civilization/output/`；不要把二进制快照或分析图提交到 Git。
3. 地图是生成物；需要时用 `tools/gen_worldmap.sh` 重建。
4. 修改内容数据不需要重编译；修改 C++ 后按 `make -C Civilization test` 验证。
5. 任何影响输出的改动都必须重新跑 `tools/baseline.sh check`；若基线有意变化，
   用 `capture` 重新捕获并记录到 `CHANGELOG.md`。
