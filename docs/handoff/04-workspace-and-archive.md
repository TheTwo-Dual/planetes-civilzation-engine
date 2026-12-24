# 工作区分类、归档与交接包

本文档说明哪些内容必须保留、哪些可以重建、交接包如何生成以及如何验证。

## 1. 工作区分类

### 1.1 事实源（必须保留）

| 路径 | 说明 |
|---|---|
| `Civilization/*.h`、`*.cpp` | 模拟器源码，约 59k 行（不含 worldgen） |
| `Civilization/tests/` | 72 个测试文件，当前 15316 checks |
| `Civilization/data/` | 建筑、科技、事件、叙事、名字、地名词根、脚本 |
| `Civilization/contracts/`、`Civilization/war/` | Query/Command/Serialization 与纯函数战斗 |
| `Civilization/tools/baseline/golden/` | 50 个权威 golden 文件，约 67MB |
| `mods/` | 独立内容包与 RPG 规则 |
| `docs/` | 设计、验收、历史报告与本次 handoff 文档 |
| `ARCHITECTURE.md`、`README.txt`、`README.md`、`CHANGELOG.md`、`VERSION` | 项目文档与版本 |
| `.github/workflows/ci.yml` | CI 定义 |
| `.monkeycode/` | 项目记忆/规格（可选，但建议随仓库保留） |

### 1.2 可重建生成物（不建议进交接包）

| 路径 | 生成方式 | 大小量级 |
|---|---|---:|
| `Civilization/build/` | `make -C Civilization app/test` | 约 9MB |
| `Civilization/output/` | 运行 `civsim` | 约 42MB（当前样本） |
| `Civilization/worldmap.bin` | `tools/gen_worldmap.sh` | 约 66MB |
| `Civilization/worldmap_rivers.bin` | 同上 | 约 20MB |
| `runs/` | 历史 500 回合运行记录 | 约 51MB |
| `dist/` 或外部 `dist/` | 打包脚本 | 按包类型 |

`runs/` 虽然是生成物，但被人工保留为叙事/版本对照样例；它被 `.gitignore` 忽略。
交接时可以选择：

- **handoff 包**：不包含 `runs/`，只保留源码、golden、地图和文档。
- **workspace 快照**：包含 `runs/` 和打包时存在的 `output/`、`build/` 等生成物，
  用于临时迁移/取证，体积较大。

### 1.3 版本库元数据

`.git/` 约 83MB，包含历史、远程配置和分支引用。**不要把它放进对外交接包**：
它体积大，且可能包含内部远程 URL/凭据配置。需要历史时使用内部 Git 仓库或
单独的安全备份，不要在公开包中携带 `.git/`。

## 2. 本次整理动作

- 保留源码、测试、数据、golden、mods、docs 和 `runs/` 历史样例。
- 将当前临时输出 `Civilization/output/` 和构建产物 `Civilization/build/` 视为可重建；
  交接包默认排除。
- 地图作为“可重建但运行必需”的资产，handoff 包中携带，避免接收方首次运行还要生成。
- 新增 `docs/handoff/` 作为当前事实入口。
- 新增 `Civilization/tools/package_handoff.sh`，用 `handoff` / `workspace` 两种模式
  生成包，避免手工 tar 时把 `.git` 或临时输出带进去。
- 新增/更新 handoff 文档后，工作区应保持 `git status` 干净（生成物除外）。

## 3. 打包脚本

脚本：

```text
Civilization/tools/package_handoff.sh
```

用法：

```bash
# 推荐：干净交接包（源码 + golden + 地图 + 文档，不含 .git/build/output/runs）
Civilization/tools/package_handoff.sh handoff

# 临时全工作区快照（不含 .git，包含 build/output/runs）
Civilization/tools/package_handoff.sh workspace

# 指定输出目录
Civilization/tools/package_handoff.sh handoff /path/to/dist
```

默认输出目录：仓库上级的 `dist/`（`../dist`）。

### 3.1 handoff 包内容

```text
planetes-civilzation-engine-3.4.0.0-handoff-YYYYMMDD/
├── Civilization/
│   ├── *.cpp / *.h / tests / data / contracts / war / tools
│   ├── tools/baseline/golden/          # 50 文件
│   ├── worldmap.bin                    # 生成物，但为运行便利携带
│   └── worldmap_rivers.bin
├── docs/                               # 含 docs/handoff
├── mods/
├── README.md / README.txt / ARCHITECTURE.md / CHANGELOG.md / VERSION
├── GIT_INFO.txt                        # 分支、提交、版本、打包时间
├── PACKAGE_MANIFEST.txt                # 每个文件的 SHA-256
└── SHA256SUMS                          # 包内校验清单
```

不包含：

```text
.git/
Civilization/build/
Civilization/output/
runs/
dist/
```

### 3.2 workspace 包内容

包含工作区中除 `.git/`、`dist/` 和临时 tar 外的全部内容，适合：

- 迁移到另一台机器继续跑；
- 保留当前 `output/` 和 `runs/` 的临时证据；
- 不想重新生成地图。

它不适合作为对外发布包：体积大，且包含本机运行产物。

## 4. 包完整性校验

生成后：

```bash
cd dist
sha256sum -c planetes-civilzation-engine-3.4.0.0-handoff-20261224.tar.gz.sha256
tar -tzf planetes-civilzation-engine-3.4.0.0-handoff-20261224.tar.gz | head
```

包内：

```bash
sha256sum -c SHA256SUMS
```

`PACKAGE_MANIFEST.txt` 用于逐文件审计；`SHA256SUMS` 用于快速校验。
两者都应排除自身，避免递归校验。

## 5. 恢复与重建

### 5.1 从 handoff 包恢复

```bash
tar -xzf planetes-civilzation-engine-3.4.0.0-handoff-20261224.tar.gz
cd planetes-civilzation-engine-3.4.0.0-handoff-20261224
make -C Civilization -j4 app
make -C Civilization -j4 test
Civilization/tools/baseline.sh check
```

### 5.2 地图缺失或校验失败

```bash
sha256sum Civilization/worldmap.bin
# 期望：3ad248ddfa0b328ab423a6b7aad85731b96c63a759f1802faedd45e999672fe5

# 如果缺失/不匹配：
rm -f Civilization/worldmap.bin Civilization/worldmap_rivers.bin
Civilization/tools/gen_worldmap.sh Civilization/worldmap.bin
```

生成器源码：`Civilization/tools/worldgen/Weather-Terrain.cpp`。

### 5.3 从旧输出恢复历史

- `Civilization/tools/baseline/golden/` 是回归事实源，不要用 `output/` 覆盖它。
- `runs/` 是历史样例，不是权威 golden；它可以帮助对照叙事变化。
- `docs/reports/` 是小型人工报告，适合长期保留；大体积 `output/` 不应提交。

## 6. 当前工作区体积参考

整理前约 340MB（含 `.git`、build、output、runs、地图、golden）。其中：

- `.git/` 约 83MB
- `Civilization/` 约 206MB（含 67MB golden、86MB 地图、42MB output、9MB build）
- `runs/` 约 51MB
- `mods/` 约 0.3MB
- `docs/` 约 0.4MB

本次整理已删除可重建的 `Civilization/build/` 和 `Civilization/output/`，工作区
约 290MB（仍包含 `.git`、地图、golden 和 `runs/`）。

因此**不要把整个目录直接压缩后当作发布包**；用本文的 handoff 模式得到可交接的
干净版本，用 workspace 模式得到临时全量快照。

## 7. 归档报告索引

`docs/reports/` 现有主要报告：

| 文件 | 内容 |
|---|---|
| `fr3e_validation.txt` | FR-3E 500/1000/2000 回合验证 |
| `fr5a2_diagnosis.txt`、`fr5a2_preliminary_diagnosis.txt` | FR-5A2 诊断 |
| `fr5a2a_post_fix_state.txt` | FR-5A2a 修复后状态与消融 |
| `fr5a2a_validation.txt` | FR-5A2a 六次验收 |
| `fr5a3_seed1_conversion_fix.txt`、`fr5a3_validation.txt` | FR-5A3 conversion 修复 |
| `fr6a0_a3_relief_attribution.txt` | A3 RELIEF 副作用归因 |
| `fr6a0_a5_common_defense.txt` | A5 共同防御验收 |
| `fr6a0_a6_rpg_output.txt` | A6 RPG 输出验收 |
| `mem_profile_1000*.txt` | 1000 回合内存分析 |

新增报告应继续放在 `docs/reports/`，不要在根目录堆积临时日志。

## 8. 本次交接产物（2026-12-24）

输出目录：`/workspace/project/dist/`

| 包 | 大小 | 校验 |
|---|---:|---|
| `planetes-civilzation-engine-3.4.0.0-handoff-20261224.tar.gz` | 34MB | 见同名 `.sha256` |
| `planetes-civilzation-engine-3.4.0.0-workspace-20261224.tar.gz` | 53MB | 见同名 `.sha256` |

对应 `.sha256` 文件与包并列存放；包内容更新后哈希会变化，以外部 `.sha256` 为准。

验证记录：

- handoff 包解包后 `sha256sum -c SHA256SUMS`：通过。
- handoff 包解包后 `make -C Civilization -j4 app test`：`15316 / 0 / 0`。
- handoff 包解包后 `Civilization/tools/baseline.sh check`：50 文件全部 SAME，
  `hash=c2b6a9e3721f49da`。
- 两个包的 `.tar.gz.sha256` 均通过 `sha256sum -c`。
- handoff 包不包含 `.git/`、`build/`、`output/`、`runs/`、`dist/`。
- workspace 包不包含 `.git/`、`dist/`，包含 `runs/`、地图以及打包时存在的
  `build/`、`output/` 等生成物。

handoff 包是推荐的交接/发布版本；workspace 包是临时全量快照，便于迁移当前机器
状态，不建议对外分发。
