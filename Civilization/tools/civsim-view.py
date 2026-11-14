#!/usr/bin/env python3
"""Render TRADE v1 snapshots as RPG route / ruin views."""
from __future__ import print_function

import argparse
import collections
import os
import sys

STATUS = {0: "Active", 1: "Interrupted", 2: "Closed"}
REASON = {0: "None", 1: "War", 2: "Diplomacy", 3: "RoadBroken", 4: "SettlementFallen"}

K_MAX_PROFIT_PER_ROUTE = 2.0
K_MAX_PROFIT_PER_KINGDOM_TURN = 8.0
K_PRICE_SCALE = 0.01

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
DEFAULT_TRADE = os.path.join(SCRIPT_DIR, "baseline", "golden", "trade.bin")

SAMPLE_TRADE = """TRADE v1
M 2.0 4.0 1.5
S 1 0 Alpha 1 1 0 10 -1 0 5 0 0 10
S 2 0 Beta 2 2 0 10 -1 0 0 4 0 10
S 3 1 Gamma 3 3 0 8 8 0 0 0 3 8
R 1 1 2 0 0 5 10 -1 0 0 5 4 0
R 2 1 3 0 1 6 8 8 1 4 5 0 3
R 3 2 3 0 1 7 7 7 1 1 0 4 3
E 1 5 0 0
E 2 8 1 4
E 3 7 1 1
"""


def load_lines(path):
    with open(path, "r", encoding="latin-1") as f:
        return [ln.rstrip("\n") for ln in f]


def route_profit(food, metal, wood, prices):
    raw = (food * prices[0] + metal * prices[1] + wood * prices[2]) * K_PRICE_SCALE
    if raw <= 0.0:
        return 0.0
    if raw > K_MAX_PROFIT_PER_ROUTE:
        return K_MAX_PROFIT_PER_ROUTE
    return raw


def parse_snapshot(lines):
    if not lines or lines[0] != "TRADE v1":
        raise ValueError("bad header: %s" % (lines[:1],))
    settlements = {}
    routes = []
    events = []
    prices = (1.0, 1.0, 1.0)
    counts = collections.Counter()
    for ln in lines[1:]:
        if not ln:
            continue
        kind = ln[:1]
        counts[kind] += 1
        parts = ln.split()
        if kind == "M" and len(parts) >= 4:
            prices = (float(parts[1]), float(parts[2]), float(parts[3]))
        elif kind == "S" and len(parts) >= 14:
            sid = int(parts[1])
            settlements[sid] = {
                "id": sid,
                "kingdom_id": int(parts[2]),
                "name": parts[3],
                "x": int(parts[4]),
                "y": int(parts[5]),
                "founded": int(parts[6]),
                "last_seen": int(parts[7]),
                "fallen": int(parts[8]),
                "is_hub": int(parts[9]),
                "food": float(parts[10]),
                "metal": float(parts[11]),
                "wood": float(parts[12]),
                "last_calc": int(parts[13]),
            }
        elif kind == "R" and len(parts) >= 14:
            food = float(parts[11])
            metal = float(parts[12])
            wood = float(parts[13])
            routes.append({
                "id": int(parts[1]),
                "from_id": int(parts[2]),
                "to_id": int(parts[3]),
                "from_kingdom": int(parts[4]),
                "to_kingdom": int(parts[5]),
                "established": int(parts[6]),
                "last_active": int(parts[7]),
                "interrupted": int(parts[8]),
                "status": int(parts[9]),
                "reason": int(parts[10]),
                "food": food,
                "metal": metal,
                "wood": wood,
                "flow": food + metal + wood,
                "profit": route_profit(food, metal, wood, prices),
            })
        elif kind == "E" and len(parts) >= 5:
            events.append({
                "route_id": int(parts[1]),
                "turn": int(parts[2]),
                "type": int(parts[3]),
                "reason": int(parts[4]),
            })
    return {
        "settlements": settlements,
        "routes": routes,
        "events": events,
        "counts": counts,
        "prices": prices,
    }


def settlement_name(snap, sid):
    rec = snap["settlements"].get(sid)
    if rec is None:
        return "?"
    return rec["name"]


def active_routes(snap):
    routes = [r for r in snap["routes"] if r["status"] == 0]
    routes.sort(key=lambda r: (-r["flow"], r["id"]))
    return routes


def ruin_routes(snap):
    out = []
    for r in snap["routes"]:
        if r["status"] != 1 or r["reason"] != 4:
            continue
        sunk = []
        for sid in (r["from_id"], r["to_id"]):
            rec = snap["settlements"].get(sid)
            if rec is not None and rec["fallen"] >= 0:
                sunk.append(rec)
        out.append((r, sunk))
    return out


def snapshot_profit(snap):
    payout = collections.defaultdict(float)
    uncapped = 0.0
    for r in snap["routes"]:
        if r["status"] != 0:
            continue
        profit = r["profit"]
        uncapped += profit
        payout[r["from_kingdom"]] += profit
        if r["to_kingdom"] != r["from_kingdom"]:
            payout[r["to_kingdom"]] += profit
    capped = 0.0
    for amount in payout.values():
        if amount > K_MAX_PROFIT_PER_KINGDOM_TURN:
            amount = K_MAX_PROFIT_PER_KINGDOM_TURN
        capped += amount
    return uncapped, capped


def cmd_routes(snap):
    for r in active_routes(snap):
        a = settlement_name(snap, r["from_id"])
        b = settlement_name(snap, r["to_id"])
        print("R %d %s -> %s flow=%.0f/%.0f/%.0f profit=%.2f" % (
            r["id"], a, b, r["food"], r["metal"], r["wood"], r["profit"]))


def cmd_ruins(snap):
    for r, sunk in ruin_routes(snap):
        if sunk:
            names = ",".join(s["name"] for s in sunk)
            turns = ",".join(str(s["fallen"]) for s in sunk)
        else:
            names = "-"
            turns = str(r["interrupted"])
        print("ruin route=%d sunk=%s fallen_turn=%s" % (r["id"], names, turns))


def cmd_summary(snap):
    counts = snap["counts"]
    print("S=%d R=%d E=%d" % (counts["S"], counts["R"], counts["E"]))
    pf, pm, pw = snap["prices"]
    print("market food=%.4f metal=%.4f wood=%.4f" % (pf, pm, pw))
    status = collections.Counter(
        STATUS.get(r["status"], str(r["status"])) for r in snap["routes"])
    print("route status: Active=%d Interrupted=%d Closed=%d" % (
        status.get("Active", 0), status.get("Interrupted", 0), status.get("Closed", 0)))
    uncapped, capped = snapshot_profit(snap)
    print("profit_est_uncapped=%.2f" % uncapped)
    print("profit_est_capped=%.2f" % capped)


def _fail(msg):
    print("self-test FAIL:", msg, file=sys.stderr)
    return 1


def cmd_self_test():
    snap = parse_snapshot(SAMPLE_TRADE.splitlines())
    if snap["counts"]["S"] != 3 or snap["counts"]["R"] != 3 or snap["counts"]["E"] != 3:
        return _fail("row counts")
    if set(snap["settlements"]) != {1, 2, 3}:
        return _fail("settlement ids")
    if snap["settlements"][3]["name"] != "Gamma" or snap["settlements"][3]["fallen"] != 8:
        return _fail("fallen settlement")
    act = active_routes(snap)
    if len(act) != 1 or act[0]["id"] != 1:
        return _fail("active routes")
    if abs(act[0]["flow"] - 9.0) > 1e-9:
        return _fail("active flow")
    if abs(act[0]["profit"] - 0.26) > 1e-9:
        return _fail("active profit")
    if abs(snap["prices"][0] - 2.0) > 1e-9 or abs(snap["prices"][1] - 4.0) > 1e-9:
        return _fail("market prices")
    ruins = ruin_routes(snap)
    if len(ruins) != 1 or ruins[0][0]["id"] != 2:
        return _fail("ruin routes")
    if not ruins[0][1] or ruins[0][1][0]["name"] != "Gamma" or ruins[0][1][0]["fallen"] != 8:
        return _fail("ruin city")
    war = [r for r in snap["routes"] if r["id"] == 3]
    if not war or war[0]["status"] != 1 or war[0]["reason"] != 1:
        return _fail("war interrupt kept")
    print("self-test OK")
    return 0


def main(argv):
    parser = argparse.ArgumentParser(description="TRADE v1 RPG view")
    parser.add_argument("--trade", default=DEFAULT_TRADE, help="path to trade.bin")
    parser.add_argument("--self-test", action="store_true", dest="self_test_flag")
    parser.add_argument(
        "command", nargs="?", default="summary",
        choices=["routes", "ruins", "summary", "self-test"])
    args = parser.parse_args(argv)
    if args.self_test_flag or args.command == "self-test":
        return cmd_self_test()
    try:
        snap = parse_snapshot(load_lines(args.trade))
    except (IOError, OSError, ValueError) as exc:
        print(str(exc), file=sys.stderr)
        return 1
    if args.command == "routes":
        cmd_routes(snap)
    elif args.command == "ruins":
        cmd_ruins(snap)
    else:
        cmd_summary(snap)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
