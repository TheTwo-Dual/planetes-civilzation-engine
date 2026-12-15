# Planetes Civilization Engine — Quick Start

当前版本：v2.28.0.0（2026-12-15，FR-3D 占领语义、建国同步与王国上限守卫）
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

- 测试：7718 checks / 0 failures / 0 failed cases
- 金标准：60 文件（`timeline.csv` / `legends.txt` / 49 个 `kingdom_*.bin` 等），指纹
  `turns=500 sim_seed=12345 map_seed=12345 files=60 hash=5c606a5448996097`
- FR-3D 重新捕获基线：
  - 投降割地时定居点转移给胜者，不再直接清除；占领期 60 回合，含产出折扣、
    抵抗度、暴动事件与创伤/压力。
  - `create_kingdom()` 建立首都后立即同步国王/贵族/指挥官的 `settlement_id`。
  - 王国数量上限按**存活王国数**判断，避免已灭亡王国占满 64 个槽位后阻断新国家。
  - 6.8 新叛乱建国路径（城市直接改旗易帜）因 500 回合存活政权跌到 5 个，
    已回滚到旧路径；分析与三个候选方案见 `docs/rebellion-redesign.md`。
  - 500 回合期末存活 49 个政权。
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

`Hello1.txt`、`PLEASE_README.txt`、`Hello2.txt`、`struct.txt` 已不再作为当前事实源；旧文档已删除或不再引用。
