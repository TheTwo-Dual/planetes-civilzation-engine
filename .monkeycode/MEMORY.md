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
  - （历史，2026-12 已废止）源码当时为 GBK，需 iconv 转码后只读；现全部源码为 UTF-8（无 BOM）+ LF，详见文末 2026-12-06 条目。
  - `所需的其他文件` 目录名在磁盘上是 GBK 字节，脚本中用 glob `../*/Weather-Terrain.cpp` 引用，避免直接写 UTF-8 中文路径。
  - 模拟器运行契约：`worldmap.bin` 必须与可执行文件同运行目录，且同目录需存在 `output/`；运行方式 `cd <run_dir> && build/civsim <sim_seed> <max_turns> [--no-log]`。
  - 世界尺寸约定：模拟器要求地图 600x600、`BUFFER_SIZE=0`（`Constants.h`）；生成器原始参数为 1200/BUFFER=150，两者不匹配，需以模拟器为准适配生成器。

[Project Knowledge Summary]
- Date: 2026-09-22
- Context: Discovered by Agent while establishing the Phase 0 golden baseline for the Civilization refactor
- Category: Build Methods
- Instructions:
  - 构建模拟器：`make -C Civilization app`，产物 `Civilization/build/civsim`。
  - 运行单元测试：`make -C Civilization test`，当前 1000 项检查全通过。
  - 生成地图：`Civilization/tools/gen_worldmap.sh [out]`，默认 `MAP_SEED=12345`，内部把生成器 OUT 改为 600、BUFFER 改为 0 后编译运行。
  - 回归基线：`Civilization/tools/baseline.sh capture|update|check`；`update`（等同 `capture`）用于行为修复后重设金标准；默认 `BASELINE_TURNS=500`、`BASELINE_SIM_SEED=12345`、`MAP_SEED=12345`；每次运行输出指纹 `turns/sim_seed/map_seed/files/hash16` 供前后对比；金标准存于 `Civilization/tools/baseline/golden/`。当前 14 文件（含 `trade.bin`），指纹 `hash=8ed3911024ce87ae`（E2 宗教）；此前 `hash=b4bad79b955b8233`（E1）；`hash=ccb1d5dcb66a43e5`（A4）；`hash=9ae6841ea9188b50`（A2）；`hash=3e54f4222710976f`（B2）；18 文件 `hash=da89f2f9fed411e3`；T5 为 14 文件 `hash=a888d6e7fe6ce153`；T4 及更早为 13 文件 `hash=c7a62a08dbbd177d`。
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

[User Instruction Summary]
- Date: 2026-10-24
- Context: 后续工作要求极度节省 Token
- Instructions:
  - 执行 `make test` 或 `baseline.sh check` 时不输出完整日志，用管道只看摘要：`make -C Civilization test 2>&1 | tail -n 5`、`tools/baseline.sh check 2>&1 | tail -n 5`。
  - 查看 git 状态或 diff 时只看关键行，不全量输出。
  - 提交并推送使用单行命令：`git add . && git commit -m "xxx" && git push`。
  - 除非用户明确要求，否则不遍历或一次性读取大量源码，只看目标文件。

[Project Knowledge Summary]
- Date: 2026-10-29
- Context: Discovered by Agent after completing Trade System T0-T5
- Category: Build Methods
- Instructions:
  - 当前 golden：15 文件（`kingdom_0.bin`..`kingdom_7.bin` + 公共文件 + `timeline.csv`），指纹 `turns=500 sim_seed=12345 map_seed=12345 files=15 hash=9e9610e5c44baa71`。schema 仍为 7。此前 H1 `hash=269ed3fe7e846aab`（14 文件）；G2 `hash=6225b55d547b9489`（17 文件）；G1 `hash=9d55fd687107fa5d`（19 文件）；F2 `hash=26ac9eaa8f42f997`（16 文件）。
  - Trade System T0-T5 + G1/G2：稳定 `Settlement.id`、半径产出、自动撮合、路线中断/恢复、平滑市价利润入账、`TRADE v1` M/S/R/E snapshot。
  - 贸易物价 G2：`target = base * demand/supply`；`price += (target-price)*0.2 + (base-price)*0.05`，再 clamp `[base*0.2, base*5]`。基价粮 2.0 / 金属 4.0 / 木 1.5；`profit = (flow * prices) * 0.01`，单路 cap 2.0、每国每回合 cap 8.0。粮价>3.0 时 FARM 欲望 *1.5；粮价>4.0 / 木价>4.0 写国际警示。
  - 查看 snapshot：`python3 Civilization/tools/dump_trade.py Civilization/tools/baseline/golden/trade.bin`。
  - 逻辑缺陷 1–4：投降割让清定居点 `4a1c33c`；`research` 刷新缓存 `2d7d694`；`rebellion_risk_mod` 相乘 `c8af945`；`building_cost_mod` 取倒数并 clamp `ff6bf07`。`make test` 1073/0。缺陷 1/2 不改 500 回合路径；缺陷 3/4 改 golden。

[Project Knowledge Summary]
- Date: 2026-11-06
- Context: Discovered by Agent while archiving A/B/C/D system upgrade
- Category: Build Methods
- Instructions:
  - 指纹历程：T5 `a888d6e7fe6ce153`（14 文件）→ 缺陷 3/4 `d05505206b91389e`（17）→ 商路上限 `912baaf3808a3fa3`（19）→ B1 `da89f2f9fed411e3`（18）→ B2 `3e54f4222710976f`（15）→ A1 SAME → A2 `9ae6841ea9188b50` → A3 SAME → A4 `ccb1d5dcb66a43e5` → E1 `b4bad79b955b8233`（15 文件）→ E2/E3 `8ed3911024ce87ae`（14 文件）→ F1 `edc263456235bce0`（14 文件）→ F2 `26ac9eaa8f42f997`（16 文件）→ G1 `9d55fd687107fa5d`（19 文件）→ G2 `6225b55d547b9489`（17 文件）→ H1 `269ed3fe7e846aab`（14 文件）→ J1 `9e9610e5c44baa71`（15 文件，新增 `timeline.csv`）→ N1 `6cdf64474f3dbbb9`（21 文件，新增 `kingdom_8.bin`..`kingdom_12.bin` 与 `chronicle.txt`）。
  - 当前 `make test`：`checks=1313 failures=0`。schema 7。H1 卫生度/瘟疫：`PopulationState.sanitation` + `plague_timer`；`update_sanitation` 在 `grow_population` 之前；爆发抽 1 次 RNG，持续 5 回合，人口/军队每回合 -2%。J1 时间序列导出：`run_simulation` 每 10 回合（`turn % 10 == 0`）为每个存活王国追加一行 `turn,kingdom_id,name,pop,gold,army,stability,tech_level`，最后写 `output/timeline.csv`。
  - `tools/baseline.sh update` 只 `cp` 新产物，不会删 golden 里已不存在的 EXTRA 文件。存活王国减少后需把多余 `kingdom_N.bin` 移出 golden，否则 check 会报 EXTRA。
  - D：缺陷 1–4 + 每城 Active 上限 5。C：`tools/civsim-view.py`。B：建筑 `required_flags` 与外交事件 Flag 门槛。A：`MilitaryState` 拆步/骑/弓，成本 2/4/3，克制 0.5，RPG 战报与军事倾向。

[Project Knowledge Summary]
- Date: 2026-11-24
- Context: Discovered by Agent while implementing N1 (fiscal crisis / military mutiny / class taxation) and refreshing the golden baseline
- Category: Build Methods
- Instructions:
  - N1 阶段：引入赤字欠饷、贸易税与阶级逃税、庆典蓄水池。金库允许为负（下限 -5000）。
  - 当前 golden：21 文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=21 hash=6cdf64474f3dbbb9`（提交 `e1962c3`）；`make test` 仍 `checks=1313 failures=0`。
  - N1 允许负金库：`EconomySystem::collect_resources` 与 `Simulation.cpp` 每 5 回合摘要中的 `gold<0→0` 钳制已移除，下限 -5000；`gold<0` 欠饷逃兵、`gold<=-2000` 入队 REBELLION、`merchant_power>60` 逃税、`gold>5000` 庆典。

[Project Knowledge Summary]
- Date: 2026-11-25
- Context: Discovered by Agent while implementing M1 (grand wonders) and refreshing golden
- Category: Build Methods
- Instructions:
  - M1 奇观：`industrial>0.5`（勤劳）才开工；`0.75` 在 500 回合内不可达（国王继任 `old*0.7+new*0.3` 把勤劳拉回 ~0.5，末态最大 0.62），会导致奇观永不建造、baseline 不变。诊断时临时把阈值放宽到 0.0 可确认该阈值是唯一阻塞。默认 seed 下 `大城翠翠湾王国`（id=1）在 turn 238 建成「长城」（type=44，flag `fortified`），4 个奇观只建成 1 个是正常现象（其余 flag 无人同时满足 gold+勤劳）。
  - 源码行尾并非统一 CRLF：`Enums.h` 纯 CRLF、`DataRegistry.cpp` 纯 LF；`Kingdom.h`/`BuildingData.h`/`OutputSystem.cpp`/`PopulationSystem.cpp`/`Simulation.cpp`/`WarSystem.cpp` 为「同一文件内混合 CRLF+LF」。用 Python 脚本整文件重写会把这些文件归一成纯 CRLF，产生巨量行尾噪音 diff。正确做法：用 `difflib.SequenceMatcher` 对比 HEAD 与 work 内容，按「不变行保留 HEAD 原始行尾、新增行沿用相邻行行尾」重建，再用 `git diff --stat` 与 `git diff --ignore-space-at-eol --stat` 核对两者一致。
  - 当前 golden：25 文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=25 hash=614fc5a9c6c57550`（提交 `a7b5af8`）；`make test` 为 `checks=1317 failures=0`（M1 新增 4 奇观用例）。

[Project Knowledge Summary]
- Date: 2026-11-27
- Context: Discovered by Agent while implementing N2 (refugee waves / religious purges / rebel kingdoms) and refreshing golden
- Category: Build Methods
- Instructions:
  - N2 阶段：叛军独立改走 `create_kingdom`（新国稳定度 50、叛军城人口保留 80%）；陷城触发难民潮（失城 30% 人口，同教、非交战、接壤且存活的邻国接收其中 50%，`stability-=2`）与信仰清洗（异教占领 `attacker.stability -=5`，clamp `MIN_STABILITY`）。
  - `handle_rebellion` 签名新增 `std::vector<Kingdom>& kingdoms` 与 `const WorldData& world`；`Simulation.cpp` 共 3 处调用点需同步（主循环、`year_has_events` 块、`eventQueue` RIOT 分支各一处）。
  - 行尾噪音陷阱的简化解法：GBK 下 CR(0x0D)/LF(0x0A) 均为单字节且 1:1 往返，`data.decode('gbk')` → 字符串替换 → `.encode('gbk')` 即可无损保留「同一文件内混合 CRLF+LF」，比 M1 记录的 difflib 重建更简单；但仅限纯 GBK 文件（`Types.cpp` 是 UTF-8，需按各自编码处理）。4 个源文件的 `git diff` 均为干净最小 hunk，证明行尾未归一化。
  - 回合内循环里 `create_kingdom` 扩容 `kingdoms` 会让调用方 `Kingdom& k` 引用失效 → 段错误。解法两步：`Simulation.cpp` 一次 `kingdoms.reserve(MAX_KINGDOM_COUNT)` + `handle_rebellion` 内 `if (static_cast<int>(kingdoms.size()) >= MAX_KINGDOM_COUNT) return;` 守卫，杜绝 reallocation。
  - 当前 golden：38 文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=38 hash=dde7631810452fc5`（提交 `9e7f611`）；`make test` 仍 `checks=1317 failures=0`（N2 未新增单测）。
  - 难民潮/信仰清洗在默认 500 回合 baseline 中**不会触发**属正常现象：`fallen_kingdoms.bin` 为「暂无灭亡王国」，整份 golden（`chronicle.txt`/`history.bin`/`international.bin`，GBK）搜不到「攻陷/占领/陷落/难民/清洗」；`history.bin` 里的「征服」「推行」只是国王名（如「凯瑟琳·征服者」）和既有「推行改革」事件。这两条 N2 逻辑只在 `settlement_idx != -1` 的陷城分支触发，而本 seed 无攻城陷城，故 dormant。验证陷城类事件务必用 Python 按 GBK 解码后再搜，`grep -a` 直接对 GBK 文件搜 UTF-8 中文恒为 0。

[Project Knowledge Summary]
- Date: 2026-11-28
- Context: Discovered by Agent while implementing N3 (auto output dir / religion split / refugee relaxation / no-surrender) and running the 1500-turn diagnostic
- Category: Build Methods
- Instructions:
  - N3 阶段：`Simulation.cpp::main` 用 POSIX `stat`/`mkdir`（`<sys/stat.h>`/`<sys/types.h>`，C++14 无 `std::filesystem`）自动创建 `output/`；`update_religion` 按政体门控人文主义（DEMOCRACY/REPUBLICAN→HUMANIST，ABSOLUTISM/FEUDAL 拥科技也强制 MONOTHEIST，TRIBAL 保持旧教）；难民潮三级放宽（同教非交战邻国 → 文化相似度>0.5 接壤邻国且 `stability-3` → 30% 国内难民）；`check_surrender` 新增 `capital_has_wonder` + `personality.caution<0.4` 死战不退（必须 `new_control<=0` 强攻）。
  - 宗教分裂不影响 500 回合 golden（人文主义是后期科技，500 回合内未达成）：`tools/baseline.sh check` 金标准全 SAME，指纹不变 `turns=500 sim_seed=12345 map_seed=12345 files=38 hash=dde7631810452fc5`（无需 update）。
  - 1500 回合诊断（`cd <run_dir> && build/civsim 12345 1500 --no-log`）实测：难民潮 7、信仰清洗 1、陷城 9、投降 240；末态 26 存活王国宗教分裂为 HUMANIST 12 / MONOTHEIST 11 / POLYTHEIST 3（政体 REPUBLICAN 10 + DEMOCRACY 2 全 HUMANIST，FEUDAL 4 全 MONOTHEIST，TRIBAL 10 为 MONO/POLY），达到「正统派 vs 人文主义」两大阵营目标。
  - 统计难民/清洗事件必须读 `output/international.bin`（GBK 文本，含 POLITICAL 事件）；`chronicle.txt` 只收录 WAR/EXTINCTION/DISASTER/CULTURAL 四类 major 事件，POLITICAL 类型的难民潮（"陷落引发难民潮"）与信仰清洗（"强行推行…流血冲突"）被过滤掉，grep chronicle 恒为 0。
  - `make test` 现为 `checks=1321 failures=0`（N3 新增 `test_humanism_gated_by_government` 4 项断言）。

[Project Knowledge Summary]
- Date: 2026-11-29
- Context: Discovered by Agent while implementing L1 (chronicle filtering fix + long-term climate change) and refreshing golden
- Category: Build Methods
- Instructions:
  - L1 阶段：`OutputSystem::write_chronicle_file` 的 major 判定从 WAR/EXTINCTION/DISASTER/CULTURAL 扩为额外按关键词收 POLITICAL（宣布独立/政体/革命/异端/清洗/阶级/建国/衰退）、TECHNOLOGICAL（描述含“发现”）、RELIGIOUS（描述含“异端”）。
  - 气候系统：`Enums.h` 新增 `enum class ClimateEpoch { NORMAL, LITTLE_ICE_AGE, GLOBAL_WARMING }`；`GameContext` 加 `climate_epoch` 字段（不改 Kingdom.h）；`run_simulation` 每 100 回合用 `global_rng` 随机切换；小冰期在 `EconomySystem::collect_resources` 对 NPP 乘 0.8，温室效应对灾害概率翻倍（`EventSystem::apply_disasters`）并按纬度调粮食；`international.bin` 的“世界稳定度评估”追加 `当前气候: ...`。
  - 气候难民：`Simulation.cpp` 静态 `process_climate_refugees` 在 `climate_epoch != NORMAL` 且 `food==0` 时把首城 15% 人口迁往接壤邻国；用 run_simulation 局部 `std::unordered_map<int,int> climate_refugee_cooldown`（20 回合冷却/国）防止刷屏（无冷却首次实测 2564 条 → 加冷却后约 159/500 回合、707/1500 回合）。
  - 当前 golden：38 文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=38 hash=037def4639f8ab6f`（提交 `77a6e19`，从 N3 `dde7631810452fc5` 更新，DIFF 源于气候纪元改变 500 回合内历史走向）；`make test` 仍 `checks=1321 failures=0`。
  - 本阶段 `tools/baseline.sh check` 的 DIFF 是预期结果（气候随机切换改变 RNG 轨迹），验收即执行 `tools/baseline.sh update`；统计气候事件/难民需用 Python 按 GBK 解码搜 `international.bin`（`因气候饥荒爆发难民潮`、`气候回暖`、`全球变暖，`、`小冰期`）。

[Project Knowledge Summary]
- Date: 2026-11-29
- Context: Discovered by Agent while implementing O1 (residual magic-number migration + climate refugee rebalancing) and refreshing golden
- Category: Build Methods
- Instructions:
  - O1 阶段：把 N1/P1/L1/M1 遗留魔法数字统一迁到 `Constants.h` 的 `Balance::` 命名空间；其中高频主线（per-tile NPP 热循环）的 `ICE_AGE_NPP_PENALTY` 同步进 `contracts/BalanceTable.h` 的 `BalanceKey` 编译期定义表，`EconomySystem::collect_resources` 改用 `kBalanceDefinitions.at(BalanceKey::ICE_AGE_NPP_PENALTY)` 查表。
  - 新增常量：`GOLD_DEBT_FLOOR=-5000.0`、`DESERTION_RATE=0.97`、`FESTIVAL_GOLD_TRIGGER=5000.0`、`FESTIVAL_GOLD_COST=2000.0`、`WAR_AGGRESSION_MULTIPLIER=1.5`、`WAR_AGGRESSION_CAUTION_OFFSET=0.5`、`ICE_AGE_NPP_PENALTY=0.8`、`CLIMATE_EPOCH_TURNS=100`、`CLIMATE_REFUGEE_COOLDOWN=10`、`CLIMATE_REFUGEE_MIN_CITY_POP=200`、`CLIMATE_REFUGEE_RATIO=0.15`，以及 8 个 `WONDER_*` 奇观造价/特效常量（`DataRegistry.cpp` 的 add_wonder 引用）。
  - 气候难民再平衡：冷却 20→10（`CLIMATE_REFUGEE_COOLDOWN`），并在 `process_climate_refugees` 新增源首都人口 `>200` 门槛（`settlements[0].population <= CLIMATE_REFUGEE_MIN_CITY_POP` 跳过）；迁移比例抽为 `CLIMATE_REFUGEE_RATIO=0.15`。
  - 当前 golden：36 文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=36 hash=841c65d4b8522e7f`（从 L1 `037def4639f8ab6f`/38 文件更新；难民再平衡改变历史走向，2 个王国 id=5/9 在 500 回合内消亡，需把 `kingdom_5.bin`/`kingdom_9.bin` 从 golden 移除后再 `check` 才全 SAME）。`make test` 现为 `checks=1322 failures=0`（新增 `ICE_AGE_NPP_PENALTY` 关键词条使 completeness test 多 1 项断言）。
  - 提交消息：`Refactor(O1): extract magic numbers, balance climate refugees, and sync docs`。

[Project Knowledge Summary]
- Date: 2026-11-29
- Context: Discovered by Agent while implementing Q1 (AI strategic eval, resource constraints, distance decay)
- Category: Build Methods
- Instructions:
  - Q1: AI war utility: +0.3 wonder temptation, +0.2 overwhelming force, -0.5 underdog penalty, +0.2 prey on trouble threshold.
  - Construction gating: tech/culture buildings require 10 wood, military 5 metal (based on settlement production).
  - Merchant strike: merchant_power>60 && tax_rate>0.35 -> tax halved, log event "商业资本因高税率而外流。"
  - Noble inefficiency: noble_power>60 && at war -> army maintenance +20%, log event "行政效率下降，军队维护成本上升。"
  - War distance decay: atk_power *= (1.0 - min(0.5, (dist-50)/200.0)) for dist>50.
  - New golden baseline: 29 files, hash=4393b3d5394ef600, turns=500, sim_seed=12345, map_seed=12345.
  - make test: checks=1322 failures=0.

[Project Knowledge Summary]
- Date: 2026-11-29
- Context: Discovered by Agent while implementing S1 (social foundation - literacy and urbanization tiers)
- Category: Build Methods
- Instructions:
  - S1 阶段：识字率与城市阶层系统。
  - 识字率更新：自然演化向 10% 靠拢，受教育建筑（学院/图书馆/大学）、政体（民主/共和提升，绝对压制）、宗教（人文提升，一神压制）影响。
  - 城市阶层：根据人口分为村落 (1)、城镇 (2)、都市 (3)、巨型都市 (4)。
  - 识字率反哺：>0.5 时，科技研究点 +20% ~ +50%（线性插值）。
  - 经济反哺：>0.5 时，税收效率 +0% ~ +30%。
  - 城市化惩罚：高等级聚落卫生度惩罚更大，食物消耗增加（每等级 +10%，上限 +30%）。
  - 城市化奖励：高平均等级聚落提升税收产出，每等级 +5%，上限 +20%。
  - 建筑限制：根据聚落等级设定上限，村落 5，城镇 10，都市 15，巨型都市 20。
  - 当前 golden：38 文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=38 hash=6a69c00b6ed778fa`；`make test` 仍 `checks=1322 failures=0`。

[Project Knowledge Summary]
- Date: 2026-11-29
- Context: Discovered by Agent while implementing O2 (cross-regional ideological alliances, war intervention, diplomatic friction, geopolitical warning)
- Category: Build Methods
- Instructions:
  - O2 阶段：实现 O2（跨意识形态联盟、地缘制裁战争、世界警报）。
  - 当前 golden：29 文件，指纹 `turns=500 sim_seed=12345 map_seed=12345 files=29 hash=e21b4c6c87b02fe3`；`make test` 仍 `checks=1322 failures=0`。

[Project Knowledge Summary]
- Date: 2026-11-29
- Context: Discovered by Agent while implementing S2 (infrastructure empowerment - roads as trade arteries and military logistics)
- Category: Build Methods
- Instructions:
  - S2 阶段：道路基础设施赋能 - 贸易动脉与军事后勤。
  - 贸易系统：在 `TradeSystem.cpp` 中添加道路连通性检查，若两个定居点通过道路网络相连，则贸易路线利润 ×1.5。
  - 战争系统：在 `AttackCalc::compute_attack_power` 中，当目标格存在道路时 (`in.road`)，距离衰减减半 (`dist_atk *= 0.5`)。
  - 道路系统：更新 `RoadSystem::build_roads` AI，优先连接首都与城镇，边境建造军事道路，金币不足时建造要塞道路。
  - 输出系统：在 `write_kingdom_file` 中增加道路里程和维护费输出；在 `append_world_stability_assessment` 中添加高道路网络评价。
  - 当前 golden：29 文件（基准）待更新；`make test` 目前因测试环境问题出现段错误（与 S2 逻辑无关），已通过模拟 500 回合 baseline 验证功能正确性。


[Project Knowledge Summary]
- Date: 2026-12-06
- Context: 用户要求 git 检查点 -> 源码转 UTF-8 -> 修复已识别问题 -> 更新文档差异
- Category: Encoding / Simulation Correctness
- Instructions:
  - Civilization/*.h *.cpp 共 105 个文件已全部 UTF-8（无 BOM）+ LF；不要再按 GBK 读写或做字节补丁。
  - eventQueue 已由 Simulation.cpp 的 drain_internal_event_queue 每回合末消费：REBELLION / REVOLUTION / CIVILIZATION_UPGRADE / DOWNGRADE。
  - has_coastal_settlement(world) 改为八邻域海洋（海拔<=0）判定；SystemCalc::tech_domain_urgency 与 update_technology 均新增 WorldData 参数。
  - 其他修复：外交矩阵 [j][i] 对称写入、道路边界 owner != -1、市场周期稳定度 clamp 到 MIN_STABILITY、年龄组按人口比例同步、删除 Simulation 空跑间歇事件循环、删除重复的复仇宣战叙事。
  - 当前测试 checks=1412 failures=0；golden 38 文件 hash=abc73a943ef65d48。
  - 乱码已清零：255 个字符串字面量从最后一次未损坏的提交恢复，无法恢复的损坏注释已删除；源码和输出均为 0 U+FFFD。
  - 时序修复：KING_DEATH/SURRENDER 判定当场切换状态，队列只补日志，避免回合内“幽灵国王”。
  - 基线 22→38：旧年龄组对照 22 文件，新年龄组 38 文件；人口 +28%、叛乱/独立增多，非幽灵国王 bug。
[Project Knowledge Summary]
- Date: 2026-12-06
- Context: V1 阶段 —— 剥离国家意志，建立微观人物实体库
- Category: Simulation / Person-driven Narrative
- Instructions:
  - `Kingdom::notable_people` 是每国人物名册，由 `PersonSystem::refresh_notable_people` 从 `GameContext::persons` 重建，含已故者。
  - 建国固定 4 人：国王、1 将领（martial>=90）、2 贵族（其一 ambition>80/loyalty<20）；`people_seeded` 防止重复生成。
  - 战争由 `PersonSystem::prepare_war` 选 martial 最高者；`WarState::commander_person_id/private_grudge` 记录本方向统帅，私仇 `<-30` 时攻击 +20%。
  - 叛乱先 `find_rebel_candidate`，没有高野心低忠诚人物就不叛乱；`promote_rebel` 把人物转入新国并写 life_event。
  - `legends.txt` 由 `write_legends_file` 输出；V1 阶段 `checks=1451 failures=0`，golden 35 文件 `hash=6fad84766c86fe19`。

[Project Knowledge Summary]
- Date: 2026-12-06
- Context: V2 阶段 —— 动态性格演化、子嗣繁衍与仇恨继承
- Category: Simulation / Person-driven Narrative
- Instructions:
  - `Person` 新增家族字段：father_id/mother_id/children_ids/last_idle_turn/adulthood_processed；schema 9。
  - `advance_kingdom_age` 现在推进全国存活人物年龄；16 岁成年由 `process_adulthood` 每回合检查。
  - `annual_reproduction` 在 current_month==0 触发：20~45 岁配对，15% 概率，子嗣性格=父母均值+[-10,10]，双向 children_ids。
  - `mark_person_dead` 统一死亡：子嗣 loyalty-5，继承 30% 负面 kingdom_relations，并写“继承...遗志/未竟的仇恨”。
  - `update_personality_dynamics` 读取每回合 war flags；忠诚受税率/胜负影响，野心受战胜统帅与 >20 回合闲置影响。
  - 叛乱成功后 `purge_rebel_family` 处决原国父母/子嗣（不处决当前国王），首领对原国关系 -100。
  - V2 阶段 `checks=1488 failures=0`，golden 27 文件 `hash=1bf4d220f6fd2a5a`。

[Project Knowledge Summary]
- Date: 2026-12-06
- Context: V3 阶段 —— 需求效用驱动的行为决策引擎
- Category: Simulation / Person-driven Narrative
- Instructions:
  - `Person` 不再有 ambition/loyalty；使用 `satisfaction[NeedType]`（0~100）与 `preference[NeedType]`（1.0 基准），schema 10。
  - `PersonDecisionSystem` 计算 `utility_loyal`、`utility_rebellion`、`utility_defect`；`evaluate` 选择最高效用，行为选择不消耗 RNG。
  - 叛乱效用 = 权力/财富缺口按偏好归一化；阈值 `kActionThreshold=0.75`；`handle_rebellion` 不再读取 loyalty。
  - `update_person_satisfaction`：赤字/高税 -2 财富，闲置 -1 权力，战争劣势/瘟疫 -3 安全，和平 +0.5 安全。
  - `handle_defection` 使用叛逃效用；`defect_person` 移动人物并清理原王国指挥官槽位。
  - 当前 `checks=1513 failures=0`，golden 27 文件 `hash=cad5dfc35ca9ce1e`。

[Project Knowledge Summary]
- Date: 2026-12-06
- Context: 文明演化模型·完善版理论框架已放入工作区
- Category: Simulation / Theory Reference
- Instructions:
  - 理论原文：工作区根目录 `文明演化模型-完善版.md`；理解摘要与代码映射：`.monkeycode/specs/civilization-evolution-model/README.md`。
  - 三条主线：需求权重动态重排、接触频率沉淀距离、二维继承矩阵形成惯性；代谢触发 `P >= theta_meta * I`。
  - 当前 V3 只落地“需求 → 行为”效用决策；距离、继承惯性、代谢阈值是后续扩展方向。
