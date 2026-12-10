#!/usr/bin/env python3
"""Civsim data observation tool.

Reads ``timeline.csv`` and ``history.bin`` and renders three PNG charts:

1. Macro population and polity count over time.
2. Pressure phase transitions: network resonance, crown loss and civil war.
3. Death causes and political-violence counts.

The simulator writes one timeline row per kingdom per sample turn, so when
``total_population`` / ``alive_kingdoms`` are absent they are derived from
``pop`` and the number of distinct ``kingdom_id`` values.
"""
from __future__ import annotations

import argparse
import collections
import csv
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

PRESSURE_GROUPS = (
    ("Network chain reaction", ("串联起事", "网络共振", "共振")),
    ("Crown lost", ("王冠易主", "王冠丢失")),
    ("Civil war", ("内战",)),
)

DEATH_GROUPS = (
    ("Political violence", ("极度残暴", "暴虐无道", "精神失常", "政治清洗")),
    ("Artifact destroyed", ("彻底焚毁", "熔铸为金币")),
    ("Famine", ("饥荒",)),
    ("Battle death", ("战死", "阵亡", "战殁")),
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
        from matplotlib import pyplot as plt
    except ImportError:
        print(
            "错误: 未安装 matplotlib。请先运行:\n"
            "  python3 -m pip install matplotlib",
            file=sys.stderr,
        )
        return None
    return matplotlib, plt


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
    print(
        "[info] output/ 不存在或不完整，使用 golden baseline: %s" % FALLBACK_INPUT_DIR
    )
    return FALLBACK_INPUT_DIR


def load_timeline(path: Path):
    rows = []
    with path.open("r", encoding="utf-8-sig", newline="") as handle:
        reader = csv.DictReader(handle)
        if not reader.fieldnames:
            raise SystemExit("timeline.csv 缺少表头: %s" % path)
        rows = list(reader)

    if not rows:
        raise SystemExit("timeline.csv 没有数据: %s" % path)

    has_total_population = "total_population" in (rows[0].keys() or ())
    has_alive_kingdoms = "alive_kingdoms" in (rows[0].keys() or ())

    per_turn: dict[int, dict] = {}
    for row in rows:
        try:
            turn = int(float(row.get("turn", "")))
        except (TypeError, ValueError):
            continue
        entry = per_turn.setdefault(
            turn, {"population": 0.0, "kingdom_ids": set(), "alive": None}
        )
        try:
            population = float(row.get("pop") or 0.0)
        except ValueError:
            population = 0.0

        if has_total_population:
            try:
                entry["population"] = float(row.get("total_population") or 0.0)
            except ValueError:
                entry["population"] = 0.0
        else:
            entry["population"] += population

        if has_alive_kingdoms:
            try:
                entry["alive"] = int(float(row.get("alive_kingdoms") or 0))
            except ValueError:
                entry["alive"] = 0
        else:
            entry["kingdom_ids"].add(row.get("kingdom_id", ""))

    turns = sorted(per_turn)
    populations = [per_turn[turn]["population"] for turn in turns]
    alive_kingdoms = [
        per_turn[turn]["alive"]
        if per_turn[turn]["alive"] is not None
        else len(per_turn[turn]["kingdom_ids"])
        for turn in turns
    ]
    return turns, populations, alive_kingdoms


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


def collect_groups(events, groups):
    counts = collections.Counter()
    turns_by_group: dict[str, list[int]] = collections.defaultdict(list)
    for event in events:
        text = event["description"]
        for label, keywords in groups:
            if any(keyword in text for keyword in keywords):
                counts[label] += 1
                turns_by_group[label].append(event["turn"])
    return counts, turns_by_group


def plot_population_and_kingdoms(plt, turns, populations, alive_kingdoms, output_path):
    fig, population_axis = plt.subplots(figsize=(12, 6))
    population_axis.plot(
        turns,
        populations,
        color="#1f77b4",
        marker="o",
        markersize=3,
        linewidth=2.0,
        label="Total population",
    )
    population_axis.set_xlabel("Turn")
    population_axis.set_ylabel("Total population", color="#1f77b4")
    population_axis.tick_params(axis="y", labelcolor="#1f77b4")
    population_axis.grid(True, alpha=0.25)

    kingdom_axis = population_axis.twinx()
    kingdom_axis.plot(
        turns,
        alive_kingdoms,
        color="#d62728",
        marker="s",
        markersize=3,
        linewidth=1.8,
        label="Alive kingdoms",
    )
    kingdom_axis.set_ylabel("Alive kingdoms", color="#d62728")
    kingdom_axis.tick_params(axis="y", labelcolor="#d62728")

    handles = population_axis.get_legend_handles_labels()[0] + kingdom_axis.get_legend_handles_labels()[0]
    labels = population_axis.get_legend_handles_labels()[1] + kingdom_axis.get_legend_handles_labels()[1]
    population_axis.legend(handles, labels, loc="upper left")
    population_axis.set_title("Macro population and polity trends")
    fig.tight_layout()
    fig.savefig(output_path, dpi=150, bbox_inches="tight")
    plt.close(fig)


def plot_pressure_transitions(plt, turns_by_group, output_path):
    bin_size = 10
    all_bins = sorted(
        {
            (turn // bin_size) * bin_size
            for turns in turns_by_group.values()
            for turn in turns
        }
    )
    if not all_bins:
        all_bins = [0]

    fig, axis = plt.subplots(figsize=(12, 6))
    width = 2.4
    colors = ("#2ca02c", "#ff7f0e", "#9467bd")
    for index, (label, _) in enumerate(PRESSURE_GROUPS):
        counts = collections.Counter(
            (turn // bin_size) * bin_size for turn in turns_by_group.get(label, [])
        )
        values = [counts.get(bucket, 0) for bucket in all_bins]
        offsets = [bucket + (index - 1) * width for bucket in all_bins]
        axis.bar(
            offsets,
            values,
            width=width,
            color=colors[index % len(colors)],
            label=label,
        )

    axis.set_xlabel("Turn (10-turn bins)")
    axis.set_ylabel("Event count")
    axis.set_title("Micro pressure and network resonance phase transitions")
    axis.set_xticks(all_bins)
    axis.tick_params(axis="x", rotation=45)
    axis.grid(True, axis="y", alpha=0.25)
    axis.legend()
    fig.tight_layout()
    fig.savefig(output_path, dpi=150, bbox_inches="tight")
    plt.close(fig)


def plot_death_causes(plt, counts, output_path):
    labels = [label for label, _ in DEATH_GROUPS]
    values = [counts.get(label, 0) for label in labels]
    nonzero = [(label, value) for label, value in zip(labels, values) if value > 0]
    zero_labels = [label for label, value in zip(labels, values) if value == 0]

    fig, axis = plt.subplots(figsize=(9, 7))
    if not nonzero:
        axis.text(
            0.5,
            0.5,
            "No matching death or political-violence events",
            ha="center",
            va="center",
            fontsize=14,
        )
        axis.set_axis_off()
    else:
        pie_labels = ["%s (%d)" % (label, value) for label, value in nonzero]
        pie_values = [value for _, value in nonzero]
        axis.pie(
            pie_values,
            labels=pie_labels,
            autopct="%1.1f%%",
            startangle=90,
            colors=("#d62728", "#8c564b", "#bcbd22", "#17becf"),
            textprops={"fontsize": 10},
        )
        axis.axis("equal")
    title = "Death causes and political violence"
    if zero_labels:
        title += "\nzero-count categories: " + ", ".join(zero_labels)
    axis.set_title(title)
    fig.tight_layout()
    fig.savefig(output_path, dpi=150, bbox_inches="tight")
    plt.close(fig)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="Analyze civsim timeline and history outputs."
    )
    parser.add_argument(
        "--input-dir",
        help="directory containing timeline.csv and history.bin (default: output/)",
    )
    parser.add_argument(
        "--output-dir",
        help="directory for PNG charts (default: output/analysis/)",
    )
    args = parser.parse_args(argv)

    imported = import_matplotlib()
    if imported is None:
        return 2
    _, plt = imported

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

    turns, populations, alive_kingdoms = load_timeline(timeline_path)
    events = load_history(history_path)
    pressure_counts, pressure_turns = collect_groups(events, PRESSURE_GROUPS)
    death_counts, _ = collect_groups(events, DEATH_GROUPS)

    chart_paths = [
        output_dir / "01_macro_population_kingdoms.png",
        output_dir / "02_pressure_network_resonance.png",
        output_dir / "03_death_causes_political.png",
    ]
    plot_population_and_kingdoms(plt, turns, populations, alive_kingdoms, chart_paths[0])
    plot_pressure_transitions(plt, pressure_turns, chart_paths[1])
    plot_death_causes(plt, death_counts, chart_paths[2])

    print("数据目录: %s" % input_dir)
    print("时间点: %d，历史事件: %d" % (len(turns), len(events)))
    print("压力事件: " + ", ".join(
        "%s=%d" % (label, pressure_counts.get(label, 0))
        for label, _ in PRESSURE_GROUPS
    ))
    print("死因/政治暴力: " + ", ".join(
        "%s=%d" % (label, death_counts.get(label, 0))
        for label, _ in DEATH_GROUPS
    ))
    for path in chart_paths:
        print("已生成: %s" % path)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
