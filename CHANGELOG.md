# Changelog

本文件记录 Planetes Civilization Engine 的版本变更。版本号使用四段式，日期为 UTC。

## [Unreleased]

### Added

- 新增 `Person` 微观人物实体（ID、姓名、所属王国、年龄、生死、出生/死亡回合、野心/忠诚/武勇、人物关系、王国关系、个人传记）。
- 新增 `GameContext::persons` 与单调递增的 `next_person_id`，人物记录按创建顺序稳定存储。
- `RulerState::person_id` 与 `Commander::person_id` 指向权威人物记录；国王继位、革命、指挥官任命、王国灭亡时同步生死状态。
- 新增 `PersonSerializer` / `PersonRegistrySerializer`，关系表按 key 排序后写入，保证快照决定论。

### Changed

- 快照 schema 由 7 升至 8：`Commander` 序列化新增 `person_id`。
- 每回合同步国王年龄到人物记录；不改变任何输出文件。
- 当前测试：1412 checks / 0 failures（原 1358 + 54 个新增人物/序列化检查）。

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
