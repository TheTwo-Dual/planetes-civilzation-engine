#!/usr/bin/env python3
"""A1 religion trace statistics skeleton.

Reads output/religion_trace.csv and writes:
  - per_seed_summary.csv
  - doctrine_summary.csv
  - report.md

A1 only summarizes placeholder data. A2 adds clustering and calibration.
"""

import argparse
import csv
import os
import re
import statistics
import sys

RELIGIONS = ["PAGAN", "POLYTHEIST", "MONOTHEIST", "HUMANIST"]
DIMENSIONS = [
    "transcendence",
    "exclusivity",
    "hierarchy",
    "militancy",
    "asceticism",
    "proselytism",
]
REQUIRED_COLUMNS = [
    "turn",
    "religion_id",
    "name",
    "archetype_id",
    "family",
    "parent_id",
    "born_turn",
    "founder_id",
    "origin_city_id",
    "followers",
    "cities",
    "kingdoms",
] + DIMENSIONS


def infer_seed(trace_path, explicit_seed):
    if explicit_seed:
        return str(explicit_seed)
    name = os.path.basename(trace_path)
    match = re.search(r"seed[_-]?(\d+)", name, re.IGNORECASE)
    if match:
        return match.group(1)
    match = re.search(r"(\d+)", name)
    return match.group(1) if match else "unknown"


def read_trace(path):
    with open(path, "r", encoding="utf-8", newline="") as handle:
        reader = csv.DictReader(handle)
        if reader.fieldnames != REQUIRED_COLUMNS:
            raise ValueError(
                "unexpected trace header\nexpected: {}\nactual:   {}".format(
                    ",".join(REQUIRED_COLUMNS), ",".join(reader.fieldnames or [])
                )
            )
        rows = [{key: (value or "") for key, value in row.items()} for row in reader]
    if not rows:
        raise ValueError("trace contains no data rows: {}".format(path))
    return rows


def as_int(row, key):
    return int(float(row[key]))


def as_float(row, key):
    return float(row[key])


def mean(values):
    return sum(values) / len(values) if values else 0.0


def stddev(values):
    return statistics.pstdev(values) if len(values) > 1 else 0.0


def summarize_seed(seed, rows):
    by_turn = {}
    for row in rows:
        by_turn.setdefault(as_int(row, "turn"), []).append(row)
    last_turn = max(by_turn)
    last_rows = by_turn[last_turn]

    followers = {family: 0 for family in RELIGIONS}
    for row in last_rows:
        family = row["family"]
        if family in followers:
            followers[family] += as_int(row, "followers")

    total_followers = sum(followers.values())
    surviving_kingdoms = sum(as_int(row, "kingdoms") for row in last_rows)
    summary = {
        "seed": seed,
        "last_turn": last_turn,
        "turns_observed": len(by_turn),
        "surviving_kingdoms": surviving_kingdoms,
        "total_followers": total_followers,
    }
    for family in RELIGIONS:
        summary[family + "_followers"] = followers[family]
        summary[family + "_share"] = round(
            followers[family] / total_followers if total_followers else 0.0, 6
        )
    return summary


def summarize_doctrine(rows):
    groups = {}
    for row in rows:
        key = (as_int(row, "religion_id"), row["family"], row["name"])
        groups.setdefault(key, []).append(row)

    summaries = []
    for (religion_id, family, name), group_rows in sorted(groups.items()):
        summary = {
            "religion_id": religion_id,
            "family": family,
            "name": name,
            "samples": len(group_rows),
        }
        for dimension in DIMENSIONS:
            values = [as_float(row, dimension) for row in group_rows]
            summary["mean_" + dimension] = round(mean(values), 6)
            summary["std_" + dimension] = round(stddev(values), 6)
        summaries.append(summary)
    return summaries


def write_csv(path, fieldnames, rows):
    with open(path, "w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=fieldnames)
        writer.writeheader()
        writer.writerows(rows)


def write_report(path, trace_path, seed, seed_summary, doctrine_summary):
    lines = [
        "# Religion Trace Report（A1 骨架）",
        "",
        "- trace: `{}`".format(trace_path),
        "- seed: `{}`".format(seed),
        "- last_turn: {}".format(seed_summary["last_turn"]),
        "- turns_observed: {}".format(seed_summary["turns_observed"]),
        "- surviving_kingdoms: {}".format(seed_summary["surviving_kingdoms"]),
        "- total_followers: {}".format(seed_summary["total_followers"]),
        "",
        "> A1 只输出占位数据；doctrine 是固定占位值，A3 才接入真实教义与漂移。",
        "",
        "## Followers（最后一个采样回合）",
        "",
        "| family | followers | share |",
        "|---|---:|---:|",
    ]
    for family in RELIGIONS:
        lines.append(
            "| {} | {} | {:.4f} |".format(
                family,
                seed_summary[family + "_followers"],
                seed_summary[family + "_share"],
            )
        )

    lines.extend(
        [
            "",
            "## Doctrine mean / std（全采样）",
            "",
            "| religion_id | family | name | samples | "
            + " | ".join(DIMENSIONS)
            + " |",
            "|---:|---|---|---:|"
            + "---:|" * len(DIMENSIONS),
        ]
    )
    for row in doctrine_summary:
        means = " | ".join("{:.3f}".format(row["mean_" + d]) for d in DIMENSIONS)
        lines.append(
            "| {} | {} | {} | {} | {} |".format(
                row["religion_id"], row["family"], row["name"], row["samples"], means
            )
        )

    lines.extend(
        [
            "",
            "## Notes",
            "",
            "- 这是 A1 统计骨架，不做聚类、不校准 `match_radius`。",
            "- `per_seed_summary.csv` 使用最后一个采样回合计算 followers 分布。",
            "- `doctrine_summary.csv` 的 std 为总体标准差（population std）。",
        ]
    )
    with open(path, "w", encoding="utf-8", newline="") as handle:
        handle.write("\n".join(lines) + "\n")


def main():
    parser = argparse.ArgumentParser(description="Summarize A1 religion trace CSV")
    parser.add_argument("--trace", required=True, help="path to religion_trace.csv")
    parser.add_argument("--out", required=True, help="output directory")
    parser.add_argument("--seed", default=None, help="optional seed label")
    args = parser.parse_args()

    try:
        rows = read_trace(args.trace)
    except (OSError, ValueError) as exc:
        print("religion_stats: {}".format(exc), file=sys.stderr)
        return 1

    seed = infer_seed(args.trace, args.seed)
    os.makedirs(args.out, exist_ok=True)

    seed_summary = summarize_seed(seed, rows)
    doctrine_summary = summarize_doctrine(rows)

    seed_fields = ["seed", "last_turn", "turns_observed", "surviving_kingdoms", "total_followers"]
    for family in RELIGIONS:
        seed_fields.extend([family + "_followers", family + "_share"])
    write_csv(os.path.join(args.out, "per_seed_summary.csv"), seed_fields, [seed_summary])

    doctrine_fields = ["religion_id", "family", "name", "samples"]
    for dimension in DIMENSIONS:
        doctrine_fields.extend(["mean_" + dimension, "std_" + dimension])
    write_csv(
        os.path.join(args.out, "doctrine_summary.csv"),
        doctrine_fields,
        doctrine_summary,
    )

    write_report(
        os.path.join(args.out, "report.md"),
        args.trace,
        seed,
        seed_summary,
        doctrine_summary,
    )

    print(
        "wrote {} rows to {} (seed={}, last_turn={}, surviving_kingdoms={})".format(
            len(rows), args.out, seed, seed_summary["last_turn"],
            seed_summary["surviving_kingdoms"],
        )
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
