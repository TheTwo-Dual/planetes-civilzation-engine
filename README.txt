# Planetes Civilization Engine — Quick Start

C++14 程序化文明模拟器，为文字 RPG「Planetes」提供世界史引擎。本文件是快速上手指南；完整项目介绍见 `PLEASE_README.txt`，实现细节见 `Hello1.txt` / `Hello2.txt`。

## 环境要求

- Linux + gcc（C++14）
- make
- python3（基线工具）

## 构建与测试

```bash
# 构建 civsim
make -C Civilization app

# 运行测试（当前 1313 checks / 0 failures）
make -C Civilization test

# 校验黄金基线
Civilization/tools/baseline.sh check
```

## 运行

工作目录必须同时存在 `worldmap.bin` 和 `output/`：

```bash
cd <run_dir>
Civilization/build/civsim 12345 500 --no-log
```

默认种子 `SIMULATION_RANDOM_SEED=12345`；第一个参数是仿真种子，第二个是回合数。

## 当前状态

- 测试：1313 checks / 0 failures
- 金标准：15 文件（含 `timeline.csv`），指纹
  `turns=500 sim_seed=12345 map_seed=12345 files=15 hash=9e9610e5c44baa71`

## 改动前必读（硬约束）

1. `Civilization/` 下绝大多数 `.h` `.cpp` 是 **GBK**。用会转码的编辑器改中文注释/字符串会把基线打成乱码；ASCII 标识符可安全改。
2. 改动 `Kingdom.h` 字段顺序等于改 ABI，必须 `make clean` 后全量重编译。
3. 所有随机数必须走 `GameContext.global_rng`；插入/删除/重排任何 `rand` 调用都会改变 golden。
4. 跨系统只读走 Query Adapter，跨系统写入走 Command，禁止直接翻别的系统内部容器。

## 文档地图

| 文件 | 用途 |
|------|------|
| `PLEASE_README.txt` | 项目介绍（概览、架构、系统、里程碑） |
| `Hello1.txt` | 全源码状况说明书（架构、数据结构、枚举、字段） |
| `Hello2.txt` | 修改工作流与实现指南（API、测试、常见问题） |
| `struct.txt` | 代码结构文档 |

## 状态

- 最后更新：J1 时间序列导出（`timeline.csv`，每王国每 10 回合快照）
- 生成状态：1313 tests / 0 failures
- 黄金指纹：`turns=500 sim_seed=12345 map_seed=12345 files=15 hash=9e9610e5c44baa71`