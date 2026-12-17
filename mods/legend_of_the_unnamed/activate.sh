#!/usr/bin/env bash
# 启动《无名者传说》内容包。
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

SEED="${1:-12345}"
TURNS="${2:-500}"

cd "$ROOT/Civilization"
mkdir -p output
if [ ! -f worldmap.bin ]; then
    echo "未找到 worldmap.bin，正在生成世界地图..." >&2
    "$ROOT/Civilization/tools/gen_worldmap.sh" "$ROOT/Civilization/worldmap.bin" >/dev/null
fi

export CIV_EVENTS_PATH="$MOD_DIR/data/events.txt"
export CIV_EVENT_TEMPLATES_PATH="$MOD_DIR/data/event_templates.txt"
export CIV_NAMES_PATH="$MOD_DIR/data/names.txt"
export CIV_TOPONYMY_PATH="$MOD_DIR/data/toponymy.txt"
export CIV_NARRATIVE_PATH="$MOD_DIR/data/narrative.txt"

exec "$APP" "$SEED" "$TURNS"
