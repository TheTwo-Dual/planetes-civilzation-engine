#!/usr/bin/env python3
"""Civsim world observatory.

Reads ``timeline.csv``, ``history.bin``, ``world_history.txt`` and
``legends.txt`` and writes four analytics charts plus a self-contained
``dashboard.html`` with the charts embedded as Base64 data URIs.

Charts:
1. Kingdom-count pulse with fission markers.
2. Class / rebellion keyword frequency.
3. Ruler death causes and average lifespan.
4. 50-turn disaster heatmap.
"""
from __future__ import annotations

import argparse
import base64
import collections
import csv
import datetime as _dt
import html
import re
import sys
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
PROJECT_DIR = SCRIPT_DIR.parent
DEFAULT_INPUT_DIR = PROJECT_DIR / "output"
FALLBACK_INPUT_DIR = PROJECT_DIR / "tools" / "baseline" / "golden"
DEFAULT_OUTPUT_DIR = PROJECT_DIR / "output" / "analysis"

HISTORY_HEADER_RE = re.compile(r"^\[(\d+)\]\s+.*?类型:\s*(.+?)\s*$")
HISTORY_DESC_RE = re.compile(r"^\s*描述:\s*(.*?)\s*$")
LEGEND_HEADER_RE = re.compile(r"^===\s*人物:\s*(.*?)\s*\(王国\s*(\d+)\)\s*===\s*$")
LIFESPAN_RE = re.compile(r"^生卒:\s*第\s*(\d+)\s*回合\s*-\s*第\s*(\d+)\s*回合")

# Chinese label, English label, matching fragments. The semantic groups keep
# the dashboard readable even when the prose uses "起兵" instead of "首领".
KEYWORD_GROUPS = (
    ("平民", "Civilians", ("平民",)),
    ("贵族", "Nobles", ("贵族",)),
    ("首领/起兵", "Warlords", ("首领", "头目", "叛乱者", "起兵")),
    ("断供/切断", "Supply cuts", ("断供", "切断", "粮道")),
    ("叛乱", "Rebellion", ("叛乱",)),
    ("政变", "Coups", ("政变",)),
    ("继承危机", "Succession crisis", ("继承危机",)),
    ("分裂", "Fission", ("分裂",)),
)

DEATH_CAUSES = (
    ("战死", "Battle death", ("战死", "阵亡", "战殁")),
    ("处决", "Executed", ("处决", "处死", "被国王杀")),
    ("自然死", "Natural death", ("驾崩", "病逝", "寿终", "老死")),
    ("遇刺/暴毙", "Assassinated", ("遇刺", "被杀", "暴毙")),
    ("灾难", "Disaster", ("瘟疫", "饥荒", "黑死病")),
    ("自杀", "Suicide", ("自杀",)),
    ("其他/未知", "Other / unknown", ()),
)

DISASTER_GROUPS = (
    ("黑死病", "Black Death", ("黑死病",)),
    ("瘟疫", "Epidemic", ("瘟疫",)),
    ("饥荒", "Famine", ("饥荒",)),
    ("内战/政变", "Civil war / coup", ("内战", "政变", "政权更替")),
    ("叛乱", "Rebellion", ("叛乱",)),
)


def read_text(path: Path) -> str:
    for encoding in ("utf-8-sig", "utf-8", "gbk", "latin-1"):
        try:
            return path.read_text(encoding=encoding)
        except UnicodeDecodeError:
            continue
    raise RuntimeError("无法解码文件: %s" % path)


def import_matplotlib():
    try:
        import matplotlib

        matplotlib.use("Agg")
        from matplotlib import font_manager, pyplot as plt
    except ImportError:
        print(
            "错误: 未安装 matplotlib。请先运行:\n"
            "  python3 -m pip install matplotlib",
            file=sys.stderr,
        )
        return None
    return matplotlib, plt, font_manager


def configure_plot_style(matplotlib, font_manager) -> bool:
    """Use a dark observatory style and a CJK font when one is installed."""
    matplotlib.rcParams.update(
        {
            "figure.facecolor": "#0b1020",
            "axes.facecolor": "#0f172a",
            "savefig.facecolor": "#0b1020",
            "text.color": "#e8eefc",
            "axes.labelcolor": "#e8eefc",
            "xtick.color": "#b8c4dc",
            "ytick.color": "#b8c4dc",
            "axes.edgecolor": "#334155",
            "grid.color": "#334155",
            "axes.titlecolor": "#f8fafc",
            "font.size": 10,
        }
    )
    cjk_names = []
    for path in font_manager.findSystemFonts(fontext="ttf"):
        try:
            name = font_manager.FontProperties(fname=path).get_name()
        except Exception:
            continue
        lowered = name.lower()
        if any(
            key in lowered
            for key in ("cjk", "noto sans sc", "source han", "wqy", "simhei", "yahei")
        ):
            cjk_names.append(name)
    if cjk_names:
        matplotlib.rcParams["font.sans-serif"] = cjk_names + ["DejaVu Sans"]
        matplotlib.rcParams["font.family"] = "sans-serif"
    matplotlib.rcParams["axes.unicode_minus"] = False
    return bool(cjk_names)


def resolve_input_dir(explicit: str | None) -> Path:
    if explicit:
        path = Path(explicit).expanduser().resolve()
        if not path.is_dir():
            raise SystemExit("输入目录不存在: %s" % path)
        return path
    if (DEFAULT_INPUT_DIR / "timeline.csv").is_file() and (
        DEFAULT_INPUT_DIR / "history.bin"
    ).is_file():
        return DEFAULT_INPUT_DIR
    print("[info] output/ 不存在或不完整，使用 golden baseline: %s" % FALLBACK_INPUT_DIR)
    return FALLBACK_INPUT_DIR


def load_timeline(path: Path):
    with path.open("r", encoding="utf-8-sig", newline="") as handle:
        reader = csv.DictReader(handle)
        if not reader.fieldnames:
            raise SystemExit("timeline.csv 缺少表头: %s" % path)
        rows = list(reader)
    if not rows:
        raise SystemExit("timeline.csv 没有数据: %s" % path)

    has_total_population = "total_population" in rows[0]
    has_alive_kingdoms = "alive_kingdoms" in rows[0]
    per_turn: dict[int, dict] = {}
    for row in rows:
        try:
            turn = int(float(row.get("turn", "")))
        except (TypeError, ValueError):
            continue
        entry = per_turn.setdefault(
            turn, {"population": 0.0, "kingdom_ids": set(), "alive": None}
        )
        if has_total_population:
            try:
                entry["population"] = float(row.get("total_population") or 0.0)
            except ValueError:
                entry["population"] = 0.0
        else:
            try:
                entry["population"] += float(row.get("pop") or 0.0)
            except ValueError:
                pass
        if has_alive_kingdoms:
            try:
                entry["alive"] = int(float(row.get("alive_kingdoms") or 0))
            except ValueError:
                entry["alive"] = 0
        else:
            entry["kingdom_ids"].add(row.get("kingdom_id", ""))

    turns = sorted(per_turn)
    populations = [per_turn[turn]["population"] for turn in turns]
    alive = [
        per_turn[turn]["alive"]
        if per_turn[turn]["alive"] is not None
        else len(per_turn[turn]["kingdom_ids"])
        for turn in turns
    ]
    return turns, populations, alive


def load_history(path: Path):
    events = []
    current_turn = None
    current_type = ""
    for line in read_text(path).splitlines():
        header = HISTORY_HEADER_RE.match(line)
        if header:
            current_turn = int(header.group(1))
            current_type = header.group(2)
            continue
        description = HISTORY_DESC_RE.match(line)
        if description and current_turn is not None:
            events.append(
                {
                    "turn": current_turn,
                    "type": current_type,
                    "description": description.group(1),
                }
            )
    return events


def load_legends(path: Path):
    """Parse legends.txt blocks into person records."""
    people = []
    current = None

    def finish():
        if current is not None and current.get("birth") is not None:
            people.append(current)

    for line in read_text(path).splitlines():
        header = LEGEND_HEADER_RE.match(line)
        if header:
            finish()
            current = {
                "name": header.group(1).strip(),
                "kingdom_id": int(header.group(2)),
                "birth": None,
                "death": None,
                "events": [],
            }
            continue
        if current is None:
            continue
        lifespan = LIFESPAN_RE.match(line.strip())
        if lifespan:
            current["birth"] = int(lifespan.group(1))
            current["death"] = int(lifespan.group(2))
        elif line.startswith("  - "):
            current["events"].append(line[4:].strip())
    finish()

    for person in people:
        event_text = " ".join(person["events"])
        person["is_ruler"] = any(
            ("继承" in event and "王位" in event)
            or "登基" in event
            or "加冕" in event
            or ("成为" in event and "国王" in event)
            for event in person["events"]
        )
        person["cause"] = classify_death(event_text)
        if person["death"] is not None and person["birth"] is not None:
            person["lifespan"] = max(0, person["death"] - person["birth"])
        else:
            person["lifespan"] = 0
    return people


def classify_death(event_text: str) -> str:
    for zh, _en, keywords in DEATH_CAUSES:
        if any(keyword in event_text for keyword in keywords):
            return zh
    return "其他/未知"


def count_keyword_groups(text: str):
    return [
        (zh, en, sum(text.count(fragment) for fragment in fragments))
        for zh, en, fragments in KEYWORD_GROUPS
    ]


def is_fission_event(event: dict) -> bool:
    description = event["description"]
    if "未越过" in description or "平稳继位" in description:
        return False
    return any(
        marker in description
        for marker in ("王国分裂", "宣布独立", "各据一方", "分裂为")
    )


def label(zh: str, en: str, chinese_font: bool) -> str:
    return zh if chinese_font else en


def plot_kingdom_pulse(plt, turns, alive, fission_events, output_path, chinese_font):
    fig, axis = plt.subplots(figsize=(13, 6.4))
    axis.plot(turns, alive, color="#ffd166", linewidth=2.8, marker="o", markersize=4)
    axis.fill_between(turns, alive, color="#ffd166", alpha=0.13)
    axis.set_xlabel(label("回合", "Turn", chinese_font))
    axis.set_ylabel(label("存活王国数", "Alive kingdoms", chinese_font))
    axis.set_title(
        label(
            "国家数量的生死脉冲 · 大分裂标记",
            "Kingdom-count pulse · fission markers",
            chinese_font,
        ),
        fontsize=15,
        pad=14,
    )
    axis.grid(True, alpha=0.22)

    fission_turns = sorted({event["turn"] for event in fission_events})
    for index, turn in enumerate(fission_turns):
        axis.axvline(turn, color="#ff5d73", linestyle="--", linewidth=1.2, alpha=0.8)
        axis.annotate(
            label("继承危机大分裂", "Succession fission", chinese_font),
            xy=(turn, max(alive) if alive else 1),
            xytext=(6, -16 - (index % 3) * 14),
            textcoords="offset points",
            color="#ff8fa3",
            fontsize=9,
            arrowprops={"arrowstyle": "->", "color": "#ff5d73", "alpha": 0.7},
        )

    jumps = []
    for index in range(1, len(turns)):
        delta = alive[index] - alive[index - 1]
        if delta >= 2:
            jumps.append((turns[index], alive[index], delta))
    for turn, value, delta in jumps[:8]:
        axis.scatter([turn], [value], color="#5eead4", s=55, zorder=5)
        axis.annotate(
            "+%d" % delta,
            (turn, value),
            xytext=(4, 8),
            textcoords="offset points",
            color="#99f6e4",
            fontsize=8,
        )

    axis.set_xlim(min(turns) if turns else 0, max(turns) if turns else 1)
    axis.set_ylim(0, max(alive) + 2 if alive else 2)
    fig.tight_layout()
    fig.savefig(output_path, dpi=160, bbox_inches="tight")
    plt.close(fig)


def plot_keyword_frequency(plt, rows, output_path, chinese_font):
    labels = [label(zh, en, chinese_font) for zh, en, _value in rows]
    values = [value for _zh, _en, value in rows]
    colors = [
        "#f4a261",
        "#e76f51",
        "#e9c46a",
        "#2a9d8f",
        "#8ecae6",
        "#b197fc",
        "#ff8fab",
        "#90be6d",
    ]
    fig, axis = plt.subplots(figsize=(11.5, 6.4))
    bars = axis.barh(range(len(labels)), values, color=colors[: len(labels)], height=0.68)
    axis.set_yticks(range(len(labels)))
    axis.set_yticklabels(labels)
    axis.invert_yaxis()
    axis.set_xlabel(label("出现次数", "Occurrences", chinese_font))
    axis.set_title(
        label("阶级与叛乱词频云", "Class and rebellion keyword frequency", chinese_font),
        fontsize=15,
        pad=14,
    )
    axis.grid(True, axis="x", alpha=0.22)
    for bar, value in zip(bars, values):
        axis.text(
            bar.get_width() + max(1, max(values, default=1) * 0.012),
            bar.get_y() + bar.get_height() / 2,
            str(value),
            va="center",
            color="#e8eefc",
            fontsize=9,
        )
    fig.tight_layout()
    fig.savefig(output_path, dpi=160, bbox_inches="tight")
    plt.close(fig)


def plot_ruler_deaths(plt, people, output_path, chinese_font):
    rulers = [person for person in people if person.get("is_ruler")]
    if not rulers:
        rulers = people
    cause_counts = collections.Counter(person["cause"] for person in rulers)
    ordered = [entry for entry in DEATH_CAUSES if cause_counts.get(entry[0], 0) > 0]
    if not ordered:
        ordered = [("其他/未知", "Other / unknown", ())]

    values = [cause_counts.get(zh, 0) for zh, _en, _keywords in ordered]
    pie_labels = [
        "%s (%d)" % (label(zh, en, chinese_font), value)
        for (zh, en, _keywords), value in zip(ordered, values)
    ]
    average = sum(person["lifespan"] for person in rulers) / len(rulers) if rulers else 0.0
    fig, axis = plt.subplots(figsize=(10, 7.2))
    axis.pie(
        values,
        labels=pie_labels,
        autopct="%1.1f%%",
        startangle=100,
        colors=(
            "#ef476f",
            "#ffd166",
            "#06d6a0",
            "#118ab2",
            "#9b5de5",
            "#f15bb5",
            "#adb5bd",
        ),
        textprops={"color": "#e8eefc", "fontsize": 10},
        wedgeprops={"edgecolor": "#0b1020", "linewidth": 1.4},
    )
    axis.axis("equal")
    axis.set_title(
        label(
            "历代统治者死因 · 平均寿命 %.1f 回合" % average,
            "Ruler death causes · average lifespan %.1f turns" % average,
            chinese_font,
        ),
        fontsize=15,
        pad=16,
    )
    fig.tight_layout()
    fig.savefig(output_path, dpi=160, bbox_inches="tight")
    plt.close(fig)
    return average, len(rulers)


def plot_disaster_heatmap(plt, events, max_turn, output_path, chinese_font):
    bin_size = 50
    max_bin = max(bin_size, ((max(0, max_turn) // bin_size) + 1) * bin_size)
    bins = list(range(0, max_bin + bin_size, bin_size))
    matrix = []
    for _zh, _en, keywords in DISASTER_GROUPS:
        counts = collections.Counter()
        for event in events:
            if any(keyword in event["description"] for keyword in keywords):
                counts[(event["turn"] // bin_size) * bin_size] += 1
        matrix.append([counts.get(start, 0) for start in bins[:-1]])

    fig, axis = plt.subplots(figsize=(12.8, 5.8))
    image = axis.imshow(matrix, aspect="auto", cmap="magma", interpolation="nearest")
    axis.set_xticks(range(len(bins) - 1))
    axis.set_xticklabels(
        ["%d-%d" % (start, start + bin_size - 1) for start in bins[:-1]],
        rotation=35,
        ha="right",
    )
    axis.set_yticks(range(len(DISASTER_GROUPS)))
    axis.set_yticklabels(
        [label(zh, en, chinese_font) for zh, en, _keywords in DISASTER_GROUPS]
    )
    axis.set_xlabel(label("回合区间（每 50 回合）", "Turn bins (50 turns)", chinese_font))
    axis.set_title(
        label("世纪灾难热力图", "Century disaster heatmap", chinese_font),
        fontsize=15,
        pad=14,
    )
    for row_index, row in enumerate(matrix):
        for column_index, value in enumerate(row):
            if value:
                axis.text(
                    column_index,
                    row_index,
                    str(value),
                    ha="center",
                    va="center",
                    color="#fff7e6" if value < 4 else "#1b1024",
                    fontsize=9,
                    fontweight="bold",
                )
    colorbar = fig.colorbar(image, ax=axis, fraction=0.025, pad=0.02)
    colorbar.set_label(label("爆发次数", "Event count", chinese_font))
    fig.tight_layout()
    fig.savefig(output_path, dpi=160, bbox_inches="tight")
    plt.close(fig)
    return matrix


def image_data_uri(path: Path) -> str:
    encoded = base64.b64encode(path.read_bytes()).decode("ascii")
    return "data:image/png;base64,%s" % encoded


def build_dashboard(output_dir: Path, charts, stats):
    chart_cards = "\n".join(
        """
        <article class="chart-card">
          <div class="chart-head"><span class="index">{index:02d}</span><h2>{title}</h2></div>
          <img src="{uri}" alt="{title}">
        </article>
        """.format(index=index, title=html.escape(title), uri=image_data_uri(path))
        for index, (title, path) in enumerate(charts, start=1)
    )
    keyword_cards = "\n".join(
        '<div class="metric"><span>{label}</span><strong>{value}</strong></div>'.format(
            label=html.escape(en), value=value
        )
        for _zh, en, value in stats["keywords"]
    )
    disaster_cards = "\n".join(
        '<div class="metric"><span>{label}</span><strong>{value}</strong></div>'.format(
            label=html.escape(en), value=value
        )
        for _zh, en, value in stats["disasters"]
    )
    generated = _dt.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    document = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>PLANETES · World Observatory</title>
<style>
:root {{
  --bg: #070b14;
  --panel: rgba(15, 23, 42, .86);
  --line: rgba(148, 163, 184, .22);
  --text: #e8eefc;
  --muted: #94a3b8;
  --gold: #ffd166;
  --cyan: #5eead4;
  --rose: #ff8fa3;
}}
* {{ box-sizing: border-box; }}
body {{
  margin: 0;
  min-height: 100vh;
  color: var(--text);
  background:
    radial-gradient(circle at 15% 0%, rgba(56, 189, 248, .12), transparent 34rem),
    radial-gradient(circle at 85% 10%, rgba(244, 114, 182, .10), transparent 30rem),
    linear-gradient(160deg, #070b14 0%, #0b1220 52%, #111827 100%);
  font-family: "Noto Sans SC", "Source Han Sans SC", "Microsoft YaHei", system-ui, sans-serif;
}}
.wrap {{ width: min(1500px, 94vw); margin: 0 auto; padding: 36px 0 54px; }}
header {{ display: flex; justify-content: space-between; gap: 24px; align-items: end; margin-bottom: 26px; }}
.kicker {{ color: var(--cyan); letter-spacing: .26em; font-size: 11px; text-transform: uppercase; }}
h1 {{ margin: 8px 0 6px; font-size: clamp(28px, 4vw, 54px); line-height: 1.04; letter-spacing: .04em; }}
.subtitle {{ color: var(--muted); margin: 0; }}
.stamp {{ color: var(--muted); font-size: 12px; text-align: right; line-height: 1.8; }}
.summary {{
  display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 14px;
  margin: 24px 0 26px;
}}
.stat {{
  background: linear-gradient(145deg, rgba(30, 41, 59, .86), rgba(15, 23, 42, .72));
  border: 1px solid var(--line); border-radius: 16px; padding: 18px 20px;
  box-shadow: 0 18px 40px rgba(0, 0, 0, .18);
}}
.stat span {{ color: var(--muted); font-size: 12px; display: block; margin-bottom: 8px; }}
.stat strong {{ font-size: 30px; color: var(--gold); font-weight: 650; }}
.grid {{ display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 20px; }}
.chart-card {{
  background: var(--panel); border: 1px solid var(--line); border-radius: 18px;
  padding: 18px; box-shadow: 0 24px 60px rgba(0, 0, 0, .24);
}}
.chart-head {{ display: flex; gap: 12px; align-items: center; margin-bottom: 12px; }}
.chart-head h2 {{ margin: 0; font-size: 16px; font-weight: 550; color: #dbeafe; }}
.index {{ color: var(--rose); font-size: 12px; letter-spacing: .18em; }}
img {{ width: 100%; display: block; border-radius: 12px; background: #0b1020; }}
.lower {{ display: grid; grid-template-columns: 1fr 1fr; gap: 20px; margin-top: 20px; }}
.panel {{
  background: var(--panel); border: 1px solid var(--line); border-radius: 18px;
  padding: 20px; box-shadow: 0 24px 60px rgba(0, 0, 0, .18);
}}
.panel h2 {{ margin: 0 0 14px; font-size: 16px; color: #dbeafe; }}
.metrics {{ display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 10px; }}
.metric {{
  display: flex; justify-content: space-between; gap: 12px; padding: 10px 12px;
  border: 1px solid rgba(148, 163, 184, .14); border-radius: 10px;
  background: rgba(2, 6, 23, .28); font-size: 13px;
}}
.metric span {{ color: var(--muted); }}
.metric strong {{ color: var(--cyan); }}
footer {{ color: #64748b; font-size: 12px; margin-top: 28px; text-align: center; }}
@media (max-width: 980px) {{
  .summary, .grid, .lower {{ grid-template-columns: 1fr; }}
  header {{ display: block; }}
  .stamp {{ text-align: left; margin-top: 14px; }}
}}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div>
      <div class="kicker">PLANETES / CIVILIZATION ENGINE</div>
      <h1>World Observatory</h1>
      <p class="subtitle">Z20 · Macro observation deck</p>
    </div>
    <div class="stamp">Generated: {generated}<br>Avg ruler lifespan: {avg_lifespan:.1f} turns<br>Source: {input_dir}</div>
  </header>

  <section class="summary">
    <div class="stat"><span>Living kingdoms</span><strong>{final_kingdoms}</strong></div>
    <div class="stat"><span>Peak kingdoms</span><strong>{max_kingdoms}</strong></div>
    <div class="stat"><span>Recorded events</span><strong>{event_count}</strong></div>
    <div class="stat"><span>Rulers</span><strong>{ruler_count}</strong></div>
  </section>

  <main class="grid">
    {chart_cards}
  </main>

  <section class="lower">
    <div class="panel"><h2>Class &amp; rebellion lexicon</h2><div class="metrics">{keyword_cards}</div></div>
    <div class="panel"><h2>Disaster ledger</h2><div class="metrics">{disaster_cards}</div></div>
  </section>

  <footer>Sources: timeline.csv / history.bin / world_history.txt / legends.txt · Self-contained offline dashboard</footer>
</div>
</body>
</html>
""".format(
        generated=html.escape(generated),
        avg_lifespan=stats["average_lifespan"],
        input_dir=html.escape(str(stats["input_dir"])),
        final_kingdoms=stats["final_kingdoms"],
        max_kingdoms=stats["max_kingdoms"],
        event_count=stats["event_count"],
        ruler_count=stats["ruler_count"],
        chart_cards=chart_cards,
        keyword_cards=keyword_cards,
        disaster_cards=disaster_cards,
    )
    dashboard_path = output_dir / "dashboard.html"
    dashboard_path.write_text(document, encoding="utf-8")
    return dashboard_path


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description="Build the civsim visual dashboard.")
    parser.add_argument(
        "--input-dir",
        help="directory containing timeline.csv, history.bin and related outputs",
    )
    parser.add_argument(
        "--output-dir",
        help="directory for PNG charts and dashboard.html (default: output/analysis/)",
    )
    args = parser.parse_args(argv)

    imported = import_matplotlib()
    if imported is None:
        return 2
    matplotlib, plt, font_manager = imported
    chinese_font = configure_plot_style(matplotlib, font_manager)

    input_dir = resolve_input_dir(args.input_dir)
    output_dir = (
        Path(args.output_dir).expanduser().resolve()
        if args.output_dir
        else DEFAULT_OUTPUT_DIR
    )
    output_dir.mkdir(parents=True, exist_ok=True)

    timeline_path = input_dir / "timeline.csv"
    history_path = input_dir / "history.bin"
    if not timeline_path.is_file():
        print("错误: 找不到 %s" % timeline_path, file=sys.stderr)
        return 2
    if not history_path.is_file():
        print("错误: 找不到 %s" % history_path, file=sys.stderr)
        return 2

    turns, _populations, alive = load_timeline(timeline_path)
    events = load_history(history_path)
    world_path = input_dir / "world_history.txt"
    world_text = read_text(world_path) if world_path.is_file() else "\n".join(
        event["description"] for event in events
    )
    legends_path = input_dir / "legends.txt"
    people = load_legends(legends_path) if legends_path.is_file() else []

    fission_events = [event for event in events if is_fission_event(event)]
    keyword_rows = count_keyword_groups(world_text)

    chart_specs = [
        ("Kingdom-count pulse", output_dir / "01_kingdom_pulse.png"),
        ("Class & rebellion lexicon", output_dir / "02_class_rebellion_wordfreq.png"),
        ("Ruler lifespans & death causes", output_dir / "03_ruler_death_causes.png"),
        ("Century disaster heatmap", output_dir / "04_disaster_heatmap.png"),
    ]
    plot_kingdom_pulse(plt, turns, alive, fission_events, chart_specs[0][1], chinese_font)
    plot_keyword_frequency(plt, keyword_rows, chart_specs[1][1], chinese_font)
    average_lifespan, ruler_count = plot_ruler_deaths(
        plt, people, chart_specs[2][1], chinese_font
    )
    max_turn = max(turns + [event["turn"] for event in events] or [0])
    disaster_matrix = plot_disaster_heatmap(
        plt, events, max_turn, chart_specs[3][1], chinese_font
    )

    disaster_totals = [
        (zh, en, sum(row))
        for (zh, en, _keywords), row in zip(DISASTER_GROUPS, disaster_matrix)
    ]
    stats = {
        "input_dir": input_dir,
        "final_kingdoms": alive[-1] if alive else 0,
        "max_kingdoms": max(alive) if alive else 0,
        "event_count": len(events),
        "ruler_count": ruler_count,
        "average_lifespan": average_lifespan,
        "keywords": keyword_rows,
        "disasters": disaster_totals,
    }
    dashboard_path = build_dashboard(output_dir, chart_specs, stats)

    print("数据目录: %s" % input_dir)
    print("时间点: %d，历史事件: %d，统治者: %d" % (len(turns), len(events), ruler_count))
    print("平均统治寿命: %.1f 回合" % average_lifespan)
    print(
        "阶级/叛乱词频: "
        + ", ".join("%s=%d" % (zh, value) for zh, _en, value in keyword_rows)
    )
    print(
        "灾难统计: "
        + ", ".join("%s=%d" % (zh, value) for zh, _en, value in disaster_totals)
    )
    for title, path in chart_specs:
        print("已生成: %s" % path)
    print("已生成: %s" % dashboard_path)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
