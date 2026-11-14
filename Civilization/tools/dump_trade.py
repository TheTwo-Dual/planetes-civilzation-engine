#!/usr/bin/env python3
"""Print a TRADE v1 snapshot summary (S/R/E schema check)."""
import argparse
import collections
import sys

STATUS = {0: "Active", 1: "Interrupted", 2: "Closed"}
REASON = {0: "None", 1: "War", 2: "Diplomacy", 3: "RoadBroken", 4: "SettlementFallen"}
EVENT = {0: "Established", 1: "Interrupted", 2: "Resumed", 3: "Closed"}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("path", nargs="?", default="tools/baseline/golden/trade.bin")
    args = parser.parse_args()
    with open(args.path, "r", encoding="latin-1") as f:
        lines = [ln.rstrip("\n") for ln in f]
    if not lines or lines[0] != "TRADE v1":
        print("bad header:", lines[:1], file=sys.stderr)
        return 1
    counts = collections.Counter(ln[:1] for ln in lines[1:] if ln)
    print("header:", lines[0])
    print("rows: S=%d R=%d E=%d M=%d other=%d" % (
        counts["S"], counts["R"], counts["E"], counts["M"],
        sum(v for k, v in counts.items() if k not in "SREM")))
    routes = [ln.split() for ln in lines if ln.startswith("R ")]
    status = collections.Counter(STATUS.get(int(r[9]), r[9]) for r in routes if len(r) >= 13)
    print("route status:", dict(status))
    events = [ln.split() for ln in lines if ln.startswith("E ")]
    etypes = collections.Counter(EVENT.get(int(e[3]), e[3]) for e in events if len(e) >= 4)
    print("event types:", dict(etypes))
    print("--- sample M ---")
    for ln in lines:
        if ln.startswith("M "):
            print(ln)
            break
    print("--- sample S ---")
    for ln in lines:
        if ln.startswith("S "):
            print(ln)
            break
    print("--- sample R ---")
    for ln in lines:
        if ln.startswith("R "):
            print(ln)
            break
    print("--- sample E ---")
    for ln in lines:
        if ln.startswith("E "):
            print(ln)
            break
    return 0


if __name__ == "__main__":
    sys.exit(main())
