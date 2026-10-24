# User Instruction Memory

This file records user instructions, preferences, and teachings for reference in future interactions.

## Format

### User Instruction Entry
User instruction entries should follow this format:

[User Instruction Summary]
- Date: [YYYY-MM-DD]
- Context: [Mentioned scenario or time]
- Instructions:
  - [Content of user teaching or instruction, described line by line]

### Project Knowledge Entry
Entries discovered by the Agent during task execution should follow this format:

[Project Knowledge Summary]
- Date: [YYYY-MM-DD]
- Context: Discovered by Agent while performing [specific task description]
- Category: [Operations & Deployment|Build Methods|Testing Methods|Troubleshooting & Debugging|Workflow & Collaboration|Environment Configuration]
- Instructions:
  - [Specific knowledge points, described line by line]

## Deduplication Strategy
- Before adding a new entry, check for similar or identical instructions.
- If a duplicate is found, skip the new entry or merge it with the existing one.
- When merging, update the context or date information.
- This helps avoid redundant entries and keeps the memory file tidy.

## Entries

[User Instruction Summary]
- Date: 2026-09-21
- Context: 明确 Civilization 项目（`/workspace/Civilization`）重构时必须统一遵循的架构原则
- Instructions:
  - 状态解耦：每个系统维护独立的 `State` 结构，`Kingdom` 仅持有各系统的引用/句柄，避免上帝对象。
  - 依赖倒置：系统间通过显式接口（`IWarQuery`、`IDiplomacyQuery` 等）交互，禁止直接访问其他系统的内部数据结构。
  - 数据驱动：所有数值、条件、效果通过数据注册表（`DataRegistry` / `DefinitionTable`）集中管理，逻辑层只做查表与执行，实现配置与代码分离。
  - 单一职责：每个函数/模块只承担一个职责，战斗结算拆分为 `AttackCalc`、`DefenseCalc`、`CombatResolver`、`CasualtyCalc`、`ExhaustionUpdater` 等独立单元。
  - 面向接入的契约设计：对外暴露稳定的读写接口（`Query` / `Command`），游戏层通过契约访问状态与下发指令，保证可扩展性、可序列化、向后兼容。

[Project Knowledge Summary]
- Date: 2026-09-22
- Context: Discovered by Agent while establishing the Phase 0 golden baseline for the Civilization refactor
- Category: Environment Configuration
- Instructions:
  - Civilization 源码为 GBK 编码，读取前需用 `iconv -f GBK -t UTF-8` 转码（切勿改回写原文件）；`所需的其他文件/Weather-Terrain.cpp` 为 UTF-8。
  - `所需的其他文件` 目录名在磁盘上是 GBK 字节，脚本中用 glob `../*/Weather-Terrain.cpp` 引用，避免直接写 UTF-8 中文路径。
  - 模拟器运行契约：`worldmap.bin` 必须与可执行文件同运行目录，且同目录需存在 `output/`；运行方式 `cd <run_dir> && build/civsim <sim_seed> <max_turns> [--no-log]`。
  - 世界尺寸约定：模拟器要求地图 600x600、`BUFFER_SIZE=0`（`Constants.h`）；生成器原始参数为 1200/BUFFER=150，两者不匹配，需以模拟器为准适配生成器。

[Project Knowledge Summary]
- Date: 2026-09-22
- Context: Discovered by Agent while establishing the Phase 0 golden baseline for the Civilization refactor
- Category: Build Methods
- Instructions:
  - 构建模拟器：`make -C Civilization app`，产物 `Civilization/build/civsim`。
  - 运行单元测试：`make -C Civilization test`，当前 881 项检查全通过。
  - 生成地图：`Civilization/tools/gen_worldmap.sh [out]`，默认 `MAP_SEED=12345`，内部把生成器 OUT 改为 600、BUFFER 改为 0 后编译运行。
  - 回归基线：`Civilization/tools/baseline.sh capture|update|check`；`update`（等同 `capture`）用于行为修复后重设金标准；默认 `BASELINE_TURNS=500`、`BASELINE_SIM_SEED=12345`、`MAP_SEED=12345`；每次运行输出指纹 `turns/sim_seed/map_seed/files/hash16` 供前后对比；金标准存于 `Civilization/tools/baseline/golden/`（当前 13 文件，指纹 `hash=c7a62a08dbbd177d`）。
  - `worldmap.bin`、`worldmap_rivers.bin`、`build/`、`output/` 均不入库，由 `Civilization/.gitignore` 忽略。
  - 修改 `Kingdom.h` 等核心头文件后必须全量重编译；Makefile 已启用 `-MMD -MP` 头文件依赖跟踪与 `-include $(DEPS)`，`clean` 可用。改动结构体字段顺序会改变对象布局，若混用旧目标文件会出现读写错位并导致段错误。

[Project Knowledge Summary]
- Date: 2026-10-24
- Context: Discovered by Agent while backing up the restored Phase 0-5 + Bug 1-8 snapshot to GitHub
- Category: Operations & Deployment
- Instructions:
  - 异地备份仓库：`https://github.com/TheTwo-Dual/planetes-civilzation-engine.git`（private），GitHub 用户 `TheTwo-Dual`。
  - 远程 `origin` 已配置；开发主分支为 `main`。
  - 2026-10-24 恢复快照：Phase 0-5 + Bug 1-8，`make test` 为 `checks=881 failures=0`，golden 13/13 SAME，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=13 hash=c7a62a08dbbd177d`。

[User Instruction Summary]
- Date: 2026-10-24
- Context: 恢复快照已推送后，明确后续开发与备份流程
- Instructions:
  - 以后的开发和提交直接在 `main` 分支上进行。
  - 每次 commit 后都 push 到远程 `origin`。
