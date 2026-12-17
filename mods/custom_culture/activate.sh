#!/usr/bin/env bash
# 启动“自定义文化”示例 mod。
# 用法：./activate.sh [sim_seed] [turns]
set -euo pipefail

MOD_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$MOD_DIR/../.." && pwd)"
APP="$ROOT/Civilization/build/civsim"

if [ ! -x "$APP" ]; then
    echo "找不到可执行文件：$APP" >&2
    echo "请先运行：make -C \"$ROOT/Civilization\" -j4 app" >&2
    exit 1
fi

SEED="${1:-7}"
TURNS="${2:-500}"

cd "$ROOT/Civilization"
mkdir -p output
if [ ! -f worldmap.bin ]; then
    echo "未找到 worldmap.bin，正在生成世界地图..." >&2
    "$ROOT/Civilization/tools/gen_worldmap.sh" "$ROOT/Civilization/worldmap.bin" >/dev/null
fi

export CIV_NAMED_CULTURES=1
export CIV_CULTURES_PATH="$MOD_DIR/data/cultures.txt"

exec "$APP" "$SEED" "$TURNS"
