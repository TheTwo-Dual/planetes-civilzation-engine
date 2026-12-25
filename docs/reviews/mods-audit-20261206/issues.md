# 问题清单

## 严重性说明

- **P1**：会导致测试结论错误、同一输入结果不一致，或无法判断 mod 是否真的回归。
- **P2**：文档/元数据错误、缺少自动化保护，或会误导使用者。
- **P3**：一致性、可维护性、可移植性问题，不阻塞当前运行。

---

## R-01 [P1] 运行目录会改变核心 Hook 加载结果

**现象**

同一 seed、同一回合，无 mod 在 baseline 临时目录为 39 个存活政权，在 `Civilization/` 目录为 29 个。`legend` 在无 Hook 临时目录为 37 个，在正常目录为 6 个。

**证据**

- `Civilization/ScriptHooks.cpp:16-20` 只查找 `data/scripts/hooks/...` 和 `Civilization/data/scripts/hooks/...`。
- `Civilization/ActionSystem.cpp:184-185` 同样只使用当前目录相对路径。
- `Civilization/tools/baseline.sh` 的 `run_sim` 只复制 `worldmap.bin` 到临时目录。
- `mods/legend_of_the_unnamed/activate.sh:19` 和 `mods/custom_culture/activate.sh:19` 都 `cd` 到 `Civilization/`。
- 对照：临时目录复制 Hook 后无 mod 为 29；正常目录无 mod 为 29；临时目录不复制 Hook 为 39。

**影响**

- 同一输入因工作目录不同产生不同历史。
- baseline golden 没有覆盖正常目录 + 核心 Hook 的路径。
- 不能直接用 baseline 的 39 对比 mod 的 6 来归因 mod。

**验收标准**

- 任意支持的工作目录下，同一地图、seed、回合、数据集合得到同一 fingerprint。
- 无 mod 与 mod 的对照测试使用同一数据/目录约定。
- 若改变加载行为，明确决定是否重捕 golden，并在文档中记录。

---

## R-02 [P2] `legend` 文档声称“不改变原版 golden”，激活后实际会改变

**证据**

- `mods/legend_of_the_unnamed/docs/engine-mapping.md:15` 和 `:97` 有“不改变/不影响原版 golden”的表述。
- 实际：无 Hook 下 39 → 37；正常目录下 29 → 6。
- names/toponymy/events 本身就是数据替换，激活后必然改变内容分支。

**影响**

使用者可能期待激活 mod 后仍与 golden 逐字节一致。

**验收标准**

文档明确区分：
- 不修改核心 C++；
- 未激活时 golden 不变；
- 激活后是独立内容分支，不应与 golden 逐字节比较。

---

## R-03 [P2] `CIV_WAR_TYPES` 未写入文档和 `mod.json`

**证据**

- `activate.sh:36` 设置 `CIV_WAR_TYPES=1`。
- `README.md:37-48` 的变量列表、`:66-75` 手动命令、`:171-179` 验证命令没有它。
- `mod.json:33` 的 notes 没有它。
- `docs/engine-mapping.md:89-97` 只列四个可选增强。

**影响**

按 README 手动运行时不会启用类型化宣战文本；脚本运行和文档运行结果不一致。

**验收标准**

- README、`mod.json`、`engine-mapping.md` 都列出 `CIV_WAR_TYPES=1`。
- 说明它只影响宣战叙事文本，不影响战争判定/模拟行为。

---

## R-04 [P2] `mod.json` 的 `target_engine` 与文档不一致

**证据**

- `mod.json:5`：`"target_engine": "3.2.0.0"`。
- `README.md:141` 和 `mods/README.md:9`：`3.4.0.0`。

**影响**

未来 mod 管理器可能误判兼容性；目标版本语义不清。

**验收标准**

- 统一目标版本，或明确区分“最低兼容版本”和“目标版本”。
- 文档、manifest、目录清单一致。

---

## R-05 [P2] `custom_culture` README 的 schema 39 已过时

**证据**

- `mods/custom_culture/README.md:32` 写“随快照 schema 39 一起序列化”。
- 当前测试断言快照 schema 为 41。

**影响**

读者会把“引入版本”误解为“当前版本”。

**验收标准**

- 改为“schema 39 引入；当前 schema 41”，或等价表述。
- 不修改 FR-5A0 冻结文档。

---

## R-06 [P2] mod 数据没有自动化回归测试

**现状**

`make test` 覆盖核心逻辑，但没有自动验证：
- legend 的 42 个事件模板、7 个剧情事件；
- narrative 的核心 key 覆盖；
- names/toponymy 必需分节；
- activate.sh 的路径和标志；
- custom_culture 的真实数据文件。

**影响**

后续编辑可能悄悄删除核心 key、破坏加载数量或让脚本路径失效。

**验收标准**

- 一个可在 CI 运行的 mod 数据校验入口。
- 失败时能指出具体文件、缺失 key、期望/实际数量。

---

## R-07 [P3] 矮人事件文档的金币方向写反

**证据**

- `mods/legend_of_the_unnamed/docs/races.md:87` 说 `dwarf_runeforge_boom` 表现为金币、稳定度、研究点增长。
- `data/events.txt` 中该事件有 `effect_gold_pct=-0.05`。
- `event_templates.txt` 的 9002 模板才是 `effect gold +25`。

**影响**

文档误导读者；也可能是数据写错。

**验收标准**

- 先决定设计意图：剧情事件扣金币，还是模板事件加金币。
- 文档与数据至少有一处修正，并写明两者区别。

---

## R-08 [P3] names/toponymy 是精选替换，不是完整核心表复制

**证据**

- `mods/README.md:16` 要求整表替换必须复制完整表。
- `names.txt`：`king_titles` 50 → 12，`commoner_titles` 38 → 22，`noble_names` 65 → 57。
- `toponymy.txt` 也有前缀条目减少。

**影响**

如果不是有意设计，会损失核心命名多样性；如果是精选设计，需要明确说明。

**验收标准**

- 明确“完整复制后追加”或“精选替换”的策略。
- README 与文件实际策略一致。

---

## R-09 [P3] README 仍写 `3.0.0.0 golden`

**证据**

- `mods/legend_of_the_unnamed/README.md:151`。

**影响**

版本信息过期，读者误以为当前仍是 3.0 基线。

**验收标准**

- 更新为当前 `3.4.0.0` golden，或删除过时版本号。

---

## R-10 [P3] `mods/README.md` 的约定与 `custom_culture` 不一致

**证据**

- `mods/README.md:3` 说每个 mod 自带 README、数据、工具和文档。
- `custom_culture` 没有 `mod.json`、`tools/`、`docs/`。

**影响**

约定不可执行，后续 mod 不知道该按什么标准交付。

**验收标准**

- 要么补齐 `custom_culture` 的 manifest/工具/文档；
- 要么修改约定为“README + 数据必需，工具/文档按需”。

---

## R-11 [P3] 脚本权限为 711

**证据**

- `activate.sh` 和 `race_calc.py` 当前为 `-rwx--x--x`。

**影响**

组用户/其他用户可能无法读取脚本，导致执行失败。

**验收标准**

- 脚本权限至少 755；Git 模式与工作区权限一致。

---

## R-12 [P2] 内容 mod 的事件增量会改变 RNG 流，无法做到“只加内容不改模拟”

**证据**

正常目录（有 Hook）下的分项实验：

| 只加载的内容 | 存活政权 |
|---|---:|
| names/toponymy | 33 |
| event_templates | 27 |
| events | 46 |
| events + event_templates | 6 |

事件模板/剧情事件会增加 RNG 调用或改变其顺序，导致全局分支改变。

**影响**

- 内容 mod 的平衡性难以与核心基线直接比较。
- “只加事件、不改行为”在现有 EventSystem 下并不成立。

**验收标准**

- 明确接受“内容 mod 会改变分支”，或设计可隔离的确定性事件 RNG。
- 任何 RNG 设计变更必须单独评估 golden 影响。

---

## R-13 [P3] 单 seed 结果不足以判断 mod 平衡性

**证据**

- legend seed 12345 正常目录：6 个存活政权。
- legend seed 7 正常目录：37 个存活政权。
- 无 mod seed 7 正常目录：4 个存活政权。

**影响**

用单 seed 的 6 可能会错误判断 mod 崩坏；用单 seed 的 37 也可能误判稳定。

**验收标准**

- 至少多 seed（建议 5 个）矩阵；
- 明确通过/失败阈值，例如存活政权分布、人口分布、无崩溃、无异常日志。
