#!/usr/bin/env python3
"""Validate the bundled data-only mods from the repository root."""
from __future__ import annotations

import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MODS = ROOT / "mods"
LEGEND = MODS / "legend_of_the_unnamed"
CUSTOM = MODS / "custom_culture"
CORE = ROOT / "Civilization" / "data"

errors: list[str] = []


def fail(message: str) -> None:
    errors.append(message)


def check(condition: bool, message: str) -> None:
    if not condition:
        fail(message)


def read_utf8(path: Path) -> str:
    data = path.read_bytes()
    check(not data.startswith(b"\xef\xbb\xbf"), f"{path}: UTF-8 BOM is not allowed")
    check(b"\r\n" not in data, f"{path}: CRLF is not allowed")
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError as exc:
        fail(f"{path}: not valid UTF-8: {exc}")
        return data.decode("utf-8", errors="replace")


def block_lines(path: Path) -> list[list[str]]:
    blocks: list[list[str]] = []
    current: list[str] = []
    in_block = False
    for line in read_utf8(path).splitlines():
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            if in_block:
                blocks.append(current)
            current = []
            in_block = True
            continue
        if in_block and stripped and not stripped.startswith(("#", ";")):
            current.append(stripped)
    if in_block:
        blocks.append(current)
    return blocks


def block_field(path: Path, field: str) -> set[str]:
    values: set[str] = set()
    for block in block_lines(path):
        for line in block:
            if "=" not in line:
                continue
            key, value = line.split("=", 1)
            if key.strip().lower() == field:
                values.add(value.strip())
    return values


def section_entries(path: Path) -> dict[str, set[str]]:
    entries: dict[str, set[str]] = {}
    current: str | None = None
    for line in read_utf8(path).splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith(("#", ";")):
            continue
        if stripped.startswith("[") and stripped.endswith("]"):
            current = stripped[1:-1].strip()
            entries.setdefault(current, set())
            continue
        if current is not None:
            entries[current].add(stripped)
    return entries


def narrative_keys(path: Path) -> set[str]:
    keys: set[str] = set()
    for line in read_utf8(path).splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith(("#", ";")) or "=" not in stripped:
            continue
        keys.add(stripped.split("=", 1)[0].strip())
    return keys


def parse_cultures(path: Path) -> dict[str, dict[str, str]]:
    cultures: dict[str, dict[str, str]] = {}
    current: dict[str, str] | None = None
    for line in read_utf8(path).splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith(("#", ";")):
            continue
        if stripped.startswith("[culture:") and stripped.endswith("]"):
            if current is not None and "id" in current:
                cultures[current["id"]] = current
            current = {"id": stripped[len("[culture:"):-1].strip()}
            continue
        if current is not None and "=" in stripped:
            key, value = stripped.split("=", 1)
            current[key.strip().lower()] = value.strip()
    if current is not None and "id" in current:
        cultures[current["id"]] = current
    return cultures


def main() -> int:
    required_legend = [
        LEGEND / "mod.json",
        LEGEND / "README.md",
        LEGEND / "activate.sh",
        LEGEND / "races.txt",
        LEGEND / "data" / "events.txt",
        LEGEND / "data" / "event_templates.txt",
        LEGEND / "data" / "names.txt",
        LEGEND / "data" / "toponymy.txt",
        LEGEND / "data" / "narrative.txt",
        LEGEND / "tools" / "race_calc.py",
    ]
    for path in required_legend:
        check(path.is_file(), f"missing legend file: {path}")

    check((CUSTOM / "activate.sh").is_file(), "missing custom_culture/activate.sh")
    check((CUSTOM / "data" / "cultures.txt").is_file(), "missing custom_culture/data/cultures.txt")

    if errors:
        for message in errors:
            print(f"ERROR: {message}")
        return 1

    manifest = json.loads(read_utf8(LEGEND / "mod.json"))
    check(manifest.get("id") == "legend_of_the_unnamed", "unexpected legend mod id")
    check(manifest.get("target_engine") == "3.4.0.0", "legend target_engine must be 3.4.0.0")
    check(manifest.get("type") == "content-pack", "legend type must be content-pack")
    overrides = set(manifest.get("data_overrides", []))
    expected_overrides = {
        "data/names.txt",
        "data/toponymy.txt",
        "data/events.txt",
        "data/event_templates.txt",
        "data/narrative.txt",
    }
    check(overrides == expected_overrides, "legend data_overrides does not match the bundled files")

    core_templates = block_field(CORE / "event_templates.txt", "id")
    mod_templates = block_field(LEGEND / "data" / "event_templates.txt", "id")
    check(len(mod_templates) == 42, f"legend event_templates: expected 42, got {len(mod_templates)}")
    check(core_templates <= mod_templates, "legend event_templates is missing core IDs")
    check({"9001", "9002", "9003", "9004", "9005"} <= mod_templates,
          "legend event_templates is missing 9001-9005")

    core_events = block_field(CORE / "events.txt", "id")
    mod_events = block_field(LEGEND / "data" / "events.txt", "id")
    check(len(mod_events) == 7, f"legend events: expected 7, got {len(mod_events)}")
    check(core_events <= mod_events, "legend events is missing core IDs")

    core_narrative = narrative_keys(CORE / "narrative.txt")
    mod_narrative = narrative_keys(LEGEND / "data" / "narrative.txt")
    missing_narrative = sorted(core_narrative - mod_narrative)
    check(not missing_narrative, f"legend narrative is missing {len(missing_narrative)} core keys")
    check({"grammar.conj.cause", "grammar.conj.contrast", "grammar.conj.parallel",
           "grammar.conj.progress", "grammar.conj.result"} <= mod_narrative,
          "legend narrative is missing grammar.conj.* keys")

    core_names = section_entries(CORE / "names.txt")
    legend_names = section_entries(LEGEND / "data" / "names.txt")
    for section, values in core_names.items():
        missing = sorted(values - legend_names.get(section, set()))
        check(not missing,
              f"legend names.txt [{section}] is missing {len(missing)} core entries")
    core_toponymy = section_entries(CORE / "toponymy.txt")
    legend_toponymy = section_entries(LEGEND / "data" / "toponymy.txt")
    for section, values in core_toponymy.items():
        missing = sorted(values - legend_toponymy.get(section, set()))
        check(not missing,
              f"legend toponymy.txt [{section}] is missing {len(missing)} core entries")

    required_races = {"human", "mountain_dwarf", "grey_elf", "northern_orc", "halfling"}
    race_ids = block_field(LEGEND / "races.txt", "id")
    check(required_races <= race_ids, f"legend races.txt missing: {sorted(required_races - race_ids)}")

    cultures = parse_cultures(CUSTOM / "data" / "cultures.txt")
    check(len(cultures) == 4, f"custom_culture: expected 4 cultures, got {len(cultures)}")
    for culture_id, culture in sorted(cultures.items()):
        check(bool(culture.get("name")), f"custom_culture/{culture_id}: missing name")
        values = [part.strip() for part in culture.get("values", "").split(",") if part.strip()]
        check(len(values) == 4, f"custom_culture/{culture_id}: values must have 4 numbers")
        for raw in values:
            try:
                number = float(raw)
            except ValueError:
                fail(f"custom_culture/{culture_id}: non-numeric value {raw!r}")
                continue
            check(0.0 <= number <= 1.0, f"custom_culture/{culture_id}: value out of range: {number}")

    for script in [LEGEND / "activate.sh", CUSTOM / "activate.sh", LEGEND / "tools" / "race_calc.py"]:
        mode = script.stat().st_mode
        check(os.access(script, os.X_OK), f"{script}: not executable")
        check((mode & 0o444) == 0o444, f"{script}: not readable by all users")

    hook_dir = CORE / "scripts" / "hooks"
    hook_examples = hook_dir / "examples"
    check(hook_dir.is_dir(), "missing Civilization/data/scripts/hooks")
    check(hook_examples.is_dir(), "missing Civilization/data/scripts/hooks/examples")
    check(not list(hook_dir.glob("*.txt")),
          "example hooks must not be in the auto-loaded hook directory")
    check(len(list(hook_examples.glob("*.txt"))) >= 7,
          "expected at least 7 example hook files")

    activation = read_utf8(LEGEND / "activate.sh")
    for variable in [
        "CIV_EVENTS_PATH", "CIV_EVENT_TEMPLATES_PATH", "CIV_NAMES_PATH",
        "CIV_TOPONYMY_PATH", "CIV_NARRATIVE_PATH", "CIV_DEDUP_COURT_REPORTS",
        "CIV_EPIC_WAR_RECORDS", "CIV_EPIC_WORLD_RECORDS",
        "CIV_AGGREGATE_WAR_DECLARATIONS", "CIV_WAR_TYPES",
    ]:
        check(variable in activation, f"legend activate.sh missing {variable}")

    result = subprocess.run(
        [sys.executable, str(LEGEND / "tools" / "race_calc.py"), "--validate"],
        cwd=ROOT,
        text=True,
        capture_output=True,
    )
    check(result.returncode == 0, f"race_calc.py --validate failed: {result.stderr.strip() or result.stdout.strip()}")

    if errors:
        for message in errors:
            print(f"ERROR: {message}")
        return 1

    print(f"OK: legend event_templates={len(mod_templates)}, events={len(mod_events)}, "
          f"narrative_core_keys={len(core_narrative)}, races={len(race_ids)}")
    print(f"OK: custom_culture cultures={len(cultures)}")
    print("OK: mod validation passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
