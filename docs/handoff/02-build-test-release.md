# 构建、测试、发布与恢复

本文档面向接手环境的人：如何从源码构建、运行、验证 golden、跑验收、打包和恢复。

## 1. 环境

最低要求：

- Linux
- g++，C++14
- make
- python3（baseline/分析脚本）
- bash

无第三方 C++ 依赖。golden 绑定 GCC/libstdc++ 实现，CI 固定 `ubuntu-24.04`。

## 2. 干净构建

```bash
cd planetes-civilzation-engine
make -C Civilization clean
make -C Civilization -j4 app
make -C Civilization -j4 test
```

产物：

```text
Civilization/build/civsim       # 模拟器
Civilization/build/run_tests    # 测试
```

修改 `Kingdom.h` 字段顺序或任何核心头文件后，必须 `make clean` 全量重编译；
否则旧对象文件可能按旧 ABI 读写新结构。

## 3. 运行

运行目录需要：

```text
<run_dir>/
├── worldmap.bin
├── worldmap_rivers.bin   # 当前代码主要读取 worldmap.bin；保留河流图便于复现
└── output/               # 程序会自动创建
```

示例：

```bash
mkdir -p /tmp/planetes-run
cp Civilization/worldmap.bin /tmp/planetes-run/
cp Civilization/worldmap_rivers.bin /tmp/planetes-run/
cd /tmp/planetes-run
/path/to/repo/Civilization/build/civsim 12345 500 --no-log
ls output/
```

参数：

```text
civsim [SIM_SEED] [MAX_TURNS] [--no-log|--log]
```

默认 `SIM_SEED=12345`、`MAX_TURNS=20000`（常量），实际交接和验收使用 500 回合。
一回合 = 3 个月；500 回合 = 125 年。

### 地图生成

```bash
Civilization/tools/gen_worldmap.sh Civilization/worldmap.bin
```

`baseline.sh check` 在 `worldmap.bin` 缺失时会自动调用生成脚本。当前 seed 12345
地图的 SHA-256：

```text
3ad248ddfa0b328ab423a6b7aad85731b96c63a759f1802faedd45e999672fe5
```

## 4. 测试与 golden

### 4.1 单元/回归测试

```bash
make -C Civilization -j4 test
```

当前结果：

```text
checks=15316 failures=0 failed_cases=0
```

### 4.2 ASAN/UBSAN

```bash
make -C Civilization -j4 test-asan
```

当前结果：

```text
checks=15316 failures=0 failed_cases=0
```

无 AddressSanitizer / UndefinedBehaviorSanitizer 报告。

### 4.3 golden baseline

```bash
Civilization/tools/baseline.sh check
```

当前结果：

```text
turns=500 sim_seed=12345 map_seed=12345 files=50 hash=c2b6a9e3721f49da
Baseline OK: all output files match golden
```

只有在**有意改变历史行为**时才 capture：

```bash
Civilization/tools/baseline.sh capture
```

capture 会删除 golden 目录里的旧文件并写入新文件。不要为了“让检查变绿”而 capture；
先判断是代码回归、地图字节变化还是编译器/标准库变化。

### 4.4 性能基准

```bash
make -C Civilization benchmark
# 或
Civilization/tools/benchmark.sh 1000 12345 12345
```

参考量级：1000 回合、`-O2`、当前工具链约 35 秒，峰值 RSS 约数百 MB；
具体数值随机器和编译器变化。

## 5. 验收

### 5.1 当前主基线

```bash
CIV_FACTIONS=1 CIV_FACTION_ECON=1 CIV_FACTION_DIPLO=1 CIV_FACTION_DEFENSE=1 \
CIV_EMERGENT_RELIGIONS=0 \
Civilization/build/civsim 12345 500 --no-log
```

主基线 seed 12345 / religion 0 / factions 1 = **35** 存活，满足 >=30。

### 5.2 8 次 A6 验收（人工/阶段验收）

配置：seed 12345/1/7 × religion 0/1 × factions 0/1，500 回合，A5 防御开启，
`CIV_FACTION_TRACE=1`。当前结果：

| seed | religion | factions | 存活 |
|---:|---:|---:|---:|
| 12345 | 0 | 0 | 39 |
| 12345 | 0 | 1 | 35 |
| 12345 | 1 | 0 | 44 |
| 12345 | 1 | 1 | 40 |
| 1 | 0 | 0 | 17 |
| 1 | 0 | 1 | 17 |
| 7 | 0 | 0 | 3 |
| 7 | 0 | 1 | 3 |

全部 exit 0；A6 存活数与 A5 一致，证明 A6 没有改变模拟行为。完整观察见
`docs/reports/fr6a0_a6_rpg_output.txt`。

### 5.3 A6 输出检查

有阵营的主基线应包含：

```text
【阵营格局】                      # 每个 20 回合纪元段
【阵营兴亡】                      # 最终摘要
=== 阵营: <name> ===              # legends.txt
阵营: <faction>（<role>）         # 仅阵营成员人物
faction_trace.csv                 # 14 列，仅 trace 开启时
```

当前主基线统计：

- `阵营格局` 15 段
- `阵营兴亡` 1 段
- 阵营纪事 2 个
- 人物阵营行 607 条
- `faction_trace.csv` 8 行（含 header）、14 列

`CIV_FACTIONS=0` 时不应出现任何阵营段、阵营纪事、人物阵营行或 trace 文件；
50 个 golden 文件必须逐字节匹配。

## 6. CI

`.github/workflows/ci.yml` 固定 `ubuntu-24.04`：

1. `make clean && make -j4 test`
2. `./tools/baseline.sh check`
3. `make -j4 test-asan`

CI 不覆盖 8 次 A6 验收和输出文本断言；这是当前的人工验收缺口。

## 7. 编码与文件格式

当前事实：

- `Civilization/*.h`、`*.cpp` 实测为 **UTF-8 无 BOM + LF**。
- golden 文本和当前输出实测为 **UTF-8 无 BOM**，U+FFFD 为 0。
- 仓库历史记忆中的“源码 GBK”已过期；不要按 GBK 批量读写或做字节补丁。
- 如果下游 RPG 需要 GBK，应在导出/导入边界转码，不要改源码和 golden。

历史文件中可能残留少量乱码注释（例如 `Constants.h` 的 `ԭ 30.0`），但不影响编译、
测试或 golden；清理时应做局部注释修复，不要整文件重写。

## 8. 发布/恢复原则

### 恢复一个干净环境

```bash
tar -xzf planetes-civilzation-engine-3.4.0.0-handoff-20261224.tar.gz
cd planetes-civilzation-engine-3.4.0.0-handoff-20261224
make -C Civilization -j4 app
make -C Civilization -j4 test
Civilization/tools/baseline.sh check
```

如果包内包含 `Civilization/worldmap.bin`，无需重新生成；否则：

```bash
Civilization/tools/gen_worldmap.sh Civilization/worldmap.bin
```

### 发现 golden DIFF

按顺序检查：

1. 当前提交是否与交接快照一致；
2. `worldmap.bin` SHA-256 是否为 `3ad248...`；
3. 是否使用相同 GCC/libstdc++/Ubuntu；
4. 是否有未提交的代码/数据改动；
5. 是否只改了文档或输出层；
6. 最后才考虑“这是否是有意的行为变更”，并记录到 `CHANGELOG.md`。

### 发布前最低门槛

```text
make clean && make -j4 test           -> 0 failures
make -j4 test-asan                    -> 0 failures
tools/baseline.sh check               -> 50/50 SAME
8 次 500 回合验收                     -> 全部 exit 0
CIV_FACTIONS=0 golden                 -> 逐字节不变
```

## 9. 交接包

推荐使用 `docs/handoff/04-workspace-and-archive.md` 中的包类型：

- `handoff`：源码 + golden + 地图 + 文档，排除 `.git`、`build`、`output`、`runs`。
- `workspace`：临时全工作区快照，排除 `.git`，包含 `runs`/生成物（体积较大）。

包内应有 `GIT_INFO.txt`、`PACKAGE_MANIFEST.txt`、`SHA256SUMS`。
