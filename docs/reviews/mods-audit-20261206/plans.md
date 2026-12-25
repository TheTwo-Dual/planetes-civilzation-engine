# 逐问题计划

> 状态：全部为“仅计划”，未修改任何代码。每个计划后的反思见 `reflections.md`。

## R-01 统一工作目录与 Hook 加载

- 优先级：P1
- 目标：同一地图、seed、回合和数据集合，在支持的工作目录下得到同一结果。
- 根因：`ScriptHooks.cpp` / `ActionSystem.cpp` 只按当前目录查找 `data/scripts/hooks`，`baseline.sh` 临时目录不复制 Hook，`activate.sh` 则 `cd Civilization`。
- 步骤：
  1. 先决定核心 Hook 是正式行为还是示例数据。
  2. 统一路径解析优先级：显式环境变量 → 可执行文件相对路径 → 当前目录相对路径。
  3. 让 `baseline.sh` 与正常运行使用同一核心数据集合。
  4. 增加“正常目录 vs 临时目录”的 no-mod fingerprint 对照测试。
  5. 如改变加载行为，记录是否重捕 golden。
- 验收：no-mod seed 12345/500 在两种目录 fingerprint 一致；mod 与 no-mod 使用同一 cwd 和数据集合。
- 风险：可能改变 golden；必须先决策，不能直接改代码。

## R-02 修正 golden 表述

- 优先级：P2
- 目标：把“激活 mod 不改变 golden”改成准确表述。
- 步骤：搜索 `README.md` 与 `engine-mapping.md` 的 golden 表述；改写为“不改核心 C++ / 未激活 golden 不变 / 激活后是独立内容分支”；补充 39→37、29→6 的对照；检查 custom_culture 的条件表述。
- 验收：不再出现无条件的“不改变原版 golden”；每处 golden 都对应明确运行条件。
- 风险：只改文档，低风险；需避免触碰 FR-5A0。

## R-03 补全 CIV_WAR_TYPES 文档

- 优先级：P2
- 目标：脚本、README、manifest、engine-mapping 对 `CIV_WAR_TYPES` 的描述一致。
- 步骤：更新 activate 变量列表、手动命令、验证命令、`mod.json` notes、engine-mapping；说明它只影响宣战叙事文本，不影响战争判定。
- 验收：所有运行入口都包含 `CIV_WAR_TYPES=1`；文档明确它是文本开关。
- 风险：只改文档，低风险。

## R-04 统一 target_engine

- 优先级：P2
- 目标：消除 `mod.json` 的 `3.2.0.0` 与 README 的 `3.4.0.0` 冲突。
- 步骤：确认它是“最低兼容版本”还是“目标版本”；若是目标版本改为 `3.4.0.0`；若是最低版本则增加明确字段并在 README 说明；检查是否有工具读取该字段。
- 验收：manifest、README、mods 目录清单一致；JSON 合法。
- 风险：外部工具可能依赖字段名；优先修正值而非改字段名。

## R-05 更新 culture schema 说明

- 优先级：P2
- 目标：把 `custom_culture/README.md` 的 schema 39 说明改成“引入版本 39，当前版本 41”。
- 步骤：改写相关句子；检查 mod 相关文档的类似表述；用现有测试确认当前 schema 41；不改 FR-5A0 文档。
- 验收：README 不再声称当前 schema 是 39；读者能区分引入版本和当前版本。
- 风险：只改文档，低风险。

## R-06 增加 mod 数据回归测试

- 优先级：P2
- 目标：让 mod 数据在 CI 中可验证。
- 步骤：
  1. 新增 `mods/validate_mods.sh` 或 C++ 测试，尽量复用真实 loader。
  2. 校验 legend：42 个事件模板、7 个剧情事件、narrative 核心 key 覆盖、names/toponymy 必需分节、race_calc 通过。
  3. 校验 custom_culture：4 个文化、values 范围、modifier 可解析。
  4. 校验 activate.sh 路径和关键环境变量。
  5. 接入 CI，失败输出具体期望/实际值。
- 验收：一个命令校验全部 mod；删除核心 key 或改错数量会失败；不依赖调用者 cwd。
- 风险：不要复制解析逻辑；测试可能受 R-01 的 cwd 问题影响，需先统一运行约定。

## R-07 修正矮人事件文档

- 优先级：P3
- 目标：让 `dwarf_runeforge_boom` 的金币效果在文档和数据之间一致。
- 步骤：确认设计意图（剧情事件 -5% 还是模板 +25）；若数据正确则改 `docs/races.md:87` 并区分剧情/模板事件；若文档正确则改 `events.txt` 并评估平衡；跑 smoke 确认仍加载 7 个事件。
- 验收：文档不再说剧情事件金币增长而数据是 -5%；事件加载数量不变。
- 风险：优先文档修正，改数据需单独评估分支影响。

## R-08 明确 names/toponymy 策略

- 优先级：P3
- 目标：明确是“完整复制后追加”还是“精选替换”。
- 步骤：统计核心/mod 分节差异；确认设计目标；若精选则更新 README 说明；若完整复制则补回核心条目；在 R-06 中加入分节校验。
- 验收：README 与文件实际策略一致；不再同时存在“必须完整复制”和“精选删减”的歧义。
- 风险：补回核心条目会改变名字池和 RNG；优先文档说明。

## R-09 更新过时的 3.0.0.0 golden

- 优先级：P3
- 目标：把 `README.md:151` 的 `3.0.0.0 golden` 更新为当前版本或删除版本号。
- 步骤：确认当前版本 3.4.0.0；改为“当前核心 golden”或“3.4.0.0 golden”；检查同文件其他旧版本号；与 R-02 一起审阅。
- 验收：README 不再把 3.0.0.0 当作当前基线；与 mods/README 目标版本一致。
- 风险：只改文档，低风险。

## R-10 统一 mods 交付约定

- 优先级：P3
- 目标：让 `mods/README.md` 的约定与 `custom_culture` 的实际交付一致。
- 步骤：决定最低交付标准；若要求 manifest，为 custom_culture 增加 `mod.json`；若工具/文档按需，修改约定措辞；在目录清单标注组成。
- 验收：约定可执行；新 mod 能按文档判断所需文件。
- 风险：增加 manifest 可能引入新校验；先定标准再添加。

## R-11 修正脚本权限

- 优先级：P3
- 目标：让 `activate.sh` 和 `race_calc.py` 对组用户/其他用户可读可执行。
- 步骤：检查 `git ls-files -s` 是否为 100755；检查工作区实际权限；修正为 755；在 README 说明前提；如条件允许做非所有者 smoke。
- 验收：`stat` 至少 755；其他用户可执行；Git 模式与工作区一致。
- 风险：权限修改不影响代码内容；某些挂载可能忽略权限。

## R-12 评估事件 RNG 隔离

- 优先级：P2
- 目标：判断是否需要让新增事件内容不扰动核心 RNG 流。
- 背景：现有 EventSystem 使用 `ctx.global_rng` 掷概率；新增模板/剧情事件会改变调用顺序，因此内容 mod 会改变全局历史。
- 步骤：记录当前行为；比较方案 A“接受内容分支，用多 seed 分布比较”和方案 B“为事件使用稳定派生 RNG”；评估方案 B 对 golden、确定性、性能的影响；先写设计决策，不直接改代码。
- 验收：有明确“内容 mod 是否允许改变分支”的决策；若改 RNG，有 golden 影响评估和回滚方案。
- 风险：改 RNG 会大范围改变历史，风险高；方案 A 风险低但必须配合 R-13。

## R-13 建立多 seed 验收

- 优先级：P3
- 目标：用多个 seed 的分布判断 mod 稳定性，而不是单 seed 存活数。
- 步骤：选至少 5 个 seed；固定地图 seed、回合、目录、Hook 数据集合；记录存活政权、人口、文件数、崩溃、异常日志；对 no-mod/legend/custom_culture 做矩阵；定义通过标准。
- 验收：至少 5 个 seed 的对比表；结论注明运行目录、Hook 状态、数据集合；能区分随机分支与系统性回归。
- 风险：运行时间长；可先 1 回合 smoke + 3 个 seed 500 回合，再扩展。
