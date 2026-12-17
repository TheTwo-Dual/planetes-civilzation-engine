#!/usr/bin/env python3
"""《无名者传说》种族规则读取与角色属性计算。

只使用 Python 标准库；不依赖 civsim 的 C++ 属性系统。
用法：
  python3 tools/race_calc.py --validate
  python3 tools/race_calc.py --list
  python3 tools/race_calc.py --race mountain_dwarf
  python3 tools/race_calc.py --race grey_elf --base str=8,dex=12,con=8,int=15,per=13,cha=10
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

ATTRIBUTES = [
    "strength",
    "dexterity",
    "constitution",
    "intelligence",
    "perception",
    "charisma",
]
ATTR_ZH = {
    "strength": "力量",
    "dexterity": "敏捷",
    "constitution": "体质",
    "intelligence": "智力",
    "perception": "感知",
    "charisma": "魅力",
}
ATTR_ALIASES = {
    "str": "strength",
    "dex": "dexterity",
    "con": "constitution",
    "int": "intelligence",
    "per": "perception",
    "cha": "charisma",
}
REQUIRED_RACES = {
    "human",
    "mountain_dwarf",
    "grey_elf",
    "northern_orc",
    "halfling",
}
DEFAULT_PATH = Path(__file__).resolve().parent.parent / "races.txt"


def parse_races(path: Path) -> list[dict[str, str]]:
    text = path.read_text(encoding="utf-8")
    races: list[dict[str, str]] = []
    current: dict[str, str] | None = None
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or line.startswith(";"):
            continue
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1].strip().lower()
            current = {} if section == "race" else None
            if current is not None:
                races.append(current)
            continue
        if current is None or "=" not in line:
            continue
        key, value = line.split("=", 1)
        current[key.strip().lower()] = value.strip()
    return races


def parse_base(text: str | None) -> dict[str, int]:
    base = {attr: 10 for attr in ATTRIBUTES}
    if not text:
        return base
    for token in text.split(","):
        token = token.strip()
        if not token:
            continue
        if "=" not in token:
            raise ValueError(f"base 属性片段缺少 '='：{token}")
        key, value = token.split("=", 1)
        key = key.strip().lower()
        key = ATTR_ALIASES.get(key, key)
        if key not in base:
            raise ValueError(f"未知属性：{key}")
        base[key] = int(value.strip())
    return base


def race_attributes(race: dict[str, str]) -> dict[str, int]:
    return {attr: int(race.get(f"attribute_{attr}", "0")) for attr in ATTRIBUTES}


def validate(races: list[dict[str, str]], path: Path) -> list[str]:
    errors: list[str] = []
    raw = path.read_bytes()
    if raw.startswith(b"\xef\xbb\xbf"):
        errors.append("races.txt 带 UTF-8 BOM")
    if b"\r\n" in raw:
        errors.append("races.txt 使用 CRLF")
    seen: set[str] = set()
    for index, race in enumerate(races, start=1):
        rid = race.get("id", "")
        name = race.get("name", "")
        if not rid:
            errors.append(f"第 {index} 个 [race] 缺少 id")
        elif rid in seen:
            errors.append(f"重复种族 id：{rid}")
        else:
            seen.add(rid)
        if not name:
            errors.append(f"{rid or index} 缺少 name")
        if not race.get("trait_id") or not race.get("trait_name"):
            errors.append(f"{rid or index} 缺少 trait_id / trait_name")
        for attr in ATTRIBUTES:
            key = f"attribute_{attr}"
            if key not in race:
                errors.append(f"{rid or index} 缺少 {key}")
            else:
                try:
                    int(race[key])
                except ValueError:
                    errors.append(f"{rid or index} 的 {key} 不是整数：{race[key]}")
        try:
            if int(race.get("free_attribute_points", "0")) < 0:
                errors.append(f"{rid or index} 的 free_attribute_points 不能为负")
        except ValueError:
            errors.append(f"{rid or index} 的 free_attribute_points 不是整数")
    missing = REQUIRED_RACES - seen
    extra = seen - REQUIRED_RACES
    if missing:
        errors.append("缺少种族：" + ", ".join(sorted(missing)))
    if extra:
        errors.append("未预期的种族：" + ", ".join(sorted(extra)))
    return errors


def print_list(races: list[dict[str, str]]) -> None:
    print(f"{'id':<16} {'名称':<8} {'天赋':<10} 说明")
    for race in races:
        print(
            f"{race.get('id',''):<16} {race.get('name',''):<8} "
            f"{race.get('trait_name',''):<10} {race.get('trait_summary','')}"
        )


def print_table(races: list[dict[str, str]]) -> None:
    header = f"{'种族':<8}" + "".join(f"{ATTR_ZH[a]:>6}" for a in ATTRIBUTES)
    print(header + f"{'自由点':>8}")
    for race in races:
        mods = race_attributes(race)
        row = f"{race.get('name',''):<8}" + "".join(
            f"{mods[a]:>+6d}" for a in ATTRIBUTES
        )
        print(row + f"{int(race.get('free_attribute_points','0')):>8}")


def print_sheet(race: dict[str, str], base: dict[str, int]) -> None:
    mods = race_attributes(race)
    print(f"{race.get('name', race.get('id',''))}（{race.get('id','')}）")
    print(f"天赋：{race.get('trait_name','')} — {race.get('trait_summary','')}")
    print(f"寿命：{race.get('lifespan_years','?')} 年；成年：{race.get('adulthood_years','?')} 岁")
    print(f"出生点：{race.get('homeland','?')}")
    print(f"初始好感：{race.get('initial_affinity','?')}")
    print()
    print(f"{'属性':<6}{'基础':>6}{'种族':>6}{'最终':>6}")
    for attr in ATTRIBUTES:
        print(f"{ATTR_ZH[attr]:<6}{base[attr]:>6}{mods[attr]:>+6d}{base[attr] + mods[attr]:>6}")
    print(f"\n自由属性点：{race.get('free_attribute_points','0')}")
    print("\n天赋细项：")
    for key in sorted(race):
        if key.startswith("trait_") and key not in {"trait_id", "trait_name", "trait_summary"}:
            print(f"  {key} = {race[key]}")


def main() -> int:
    parser = argparse.ArgumentParser(description="《无名者传说》种族规则计算器")
    parser.add_argument("--file", type=Path, default=DEFAULT_PATH, help="races.txt 路径")
    parser.add_argument("--validate", action="store_true", help="校验数据文件")
    parser.add_argument("--list", action="store_true", help="列出种族与天赋")
    parser.add_argument("--table", action="store_true", help="输出属性修正表")
    parser.add_argument("--race", help="种族 id")
    parser.add_argument("--base", help="基础属性，如 str=10,dex=10,con=10,int=10,per=10,cha=10")
    parser.add_argument("--json", action="store_true", help="以 JSON 输出")
    parser.add_argument("--check-encoding", action="store_true", help="检查 UTF-8 无 BOM + LF")
    args = parser.parse_args()

    if not args.file.exists():
        print(f"找不到 races.txt：{args.file}", file=sys.stderr)
        return 2
    races = parse_races(args.file)
    if not races:
        print("races.txt 中没有 [race] 分节", file=sys.stderr)
        return 2

    if args.check_encoding or args.validate:
        errors = validate(races, args.file)
        if errors:
            for error in errors:
                print(f"[ERROR] {error}", file=sys.stderr)
            return 2
        print(f"OK: {args.file} 编码/字段/种族集合均通过校验")

    if args.list:
        print_list(races)
    if args.table:
        print_table(races)

    if args.race:
        race = next((item for item in races if item.get("id") == args.race), None)
        if race is None:
            print(f"未知种族：{args.race}", file=sys.stderr)
            return 2
        try:
            base = parse_base(args.base)
        except ValueError as exc:
            print(f"基础属性错误：{exc}", file=sys.stderr)
            return 2
        if args.json:
            payload = {
                "race": race,
                "base": base,
                "modifiers": race_attributes(race),
                "final": {attr: base[attr] + race_attributes(race)[attr] for attr in ATTRIBUTES},
            }
            print(json.dumps(payload, ensure_ascii=False, indent=2))
        else:
            print_sheet(race, base)

    if not any([args.validate, args.list, args.table, args.race, args.check_encoding]):
        parser.print_help()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
