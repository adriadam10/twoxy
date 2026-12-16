#!/usr/bin/env python3
"""A Super Mario Galaxy 2 save at a chosen point of the game, from a small preset, written to the run NAND.

Why: a test of a later part of the game should not replay the prologue. Presets are a few edits in text
(tools/save/presets/*.json: event flags, galaxy states and stars, the world) applied to the GameData.bin the game
itself wrote, so the repo holds no save data. The conversion is galaxy2_save_data_json from
ThatNintendoNerd/galaxy_save_data (MIT), release v0.2.0, fetched once to build/tools/ and checked by its SHA-256.
Usage: tools/save/save.py PRESET [--nand DIR] [--apply]
  PRESET: a name in tools/save/presets/ (mundo1) or a path. Without --apply, prints the edits and writes nothing.
  The NAND must hold a GameData.bin with the preset's file created: a boot that picks file 1 and takes OK and an
  icon writes one (tools/runner/README.md). The previous file is kept as GameData.bin.before-PRESET.
"""

import argparse
import hashlib
import json
import shutil
import stat
import subprocess
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NAND = ROOT / "build/smg2/native/UserData/NAND"
SAVE = "title/00010000/53423445/data/GameData.bin"   # SB4E01's title id (disc_title.h) and its save
TOOL_URL = ("https://github.com/ThatNintendoNerd/galaxy_save_data/releases/download/v0.2.0/"
            "galaxy_save_data-linux-x86_64.zip")
TOOL_SHA256 = "6cfb39957a2c6099febadedbbd841382fce91b8bedf64a6332df0e01d4fa8194"
TOOL_DIR = ROOT / "build/tools/galaxy_save_data"
TOOL = TOOL_DIR / "galaxy2_save_data_json/galaxy2_save_data_json"
STATES = ("Closed", "New", "Opened")


def tool():
    """The converter, fetched and checked on first use."""
    if TOOL.exists():
        return TOOL
    TOOL_DIR.mkdir(parents=True, exist_ok=True)
    archive = TOOL_DIR / "release.zip"
    with urllib.request.urlopen(TOOL_URL) as r:
        archive.write_bytes(r.read())
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != TOOL_SHA256:
        archive.unlink()
        sys.exit(f"save: {TOOL_URL} has SHA-256 {digest}, expected {TOOL_SHA256}")
    with zipfile.ZipFile(archive) as z:
        z.extractall(TOOL_DIR)
    TOOL.chmod(TOOL.stat().st_mode | stat.S_IXUSR)
    return TOOL


def convert(src, dst):
    # The labels file sits next to the binary and is found from its directory.
    subprocess.run([str(tool()), str(src), str(dst)], check=True, cwd=TOOL.parent, capture_output=True)


def chunk(blocks, name):
    return next(b[name] for b in blocks if name in b)


def apply_preset(save, preset):
    """Edits `save` (the converter's JSON) in place; returns one line per change."""
    files = {f["name"]: f["user_file"] for f in save["user_file_info"]}
    name = f"user{preset.get('file', 1)}"
    if name not in files or not files[name]:
        sys.exit(f"save: the save has no {name}; create that file in the game first")
    game = files[name]["GameData"]
    changes = []
    flags = {e["key"]: e for e in chunk(game, "EventFlag")["event_flag"]}
    for key, value in preset.get("event_flags", {}).items():
        if key not in flags:
            sys.exit(f"save: no event flag {key}")
        if flags[key]["value"] != value:
            changes.append(f"{name} flag {key}: {flags[key]['value']} -> {value}")
            flags[key]["value"] = value
    galaxies = {g["galaxy_name"]: g for g in chunk(game, "Galaxy")["galaxy"]}
    for galaxy, edit in preset.get("galaxies", {}).items():
        if galaxy not in galaxies:
            sys.exit(f"save: no galaxy {galaxy}")
        g = galaxies[galaxy]
        state = edit.get("state", g["galaxy_state"])
        if state not in STATES:
            sys.exit(f"save: {galaxy} state {state} is not one of {STATES}")
        if g["galaxy_state"] != state:
            changes.append(f"{name} {galaxy}: {g['galaxy_state']} -> {state}")
            g["galaxy_state"] = state
        for star in edit.get("stars", []):
            if not 1 <= star <= len(g["scenario"]):
                sys.exit(f"save: {galaxy} has scenarios 1..{len(g['scenario'])}, not {star}")
            flag = g["scenario"][star - 1]["flag"]
            if not flag["power_star"]:
                changes.append(f"{name} {galaxy} star {star}")
                flag["power_star"] = flag["already_visited"] = True
    if "world_no" in preset:
        world = chunk(game, "WorldMap")
        if world["world_no"] != preset["world_no"]:
            changes.append(f"{name} world {world['world_no']} -> {preset['world_no']}")
            world["world_no"] = preset["world_no"]
    return changes


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("preset")
    ap.add_argument("--nand", type=Path, default=NAND)
    ap.add_argument("--apply", action="store_true", help="write the save (default: print the edits only)")
    a = ap.parse_args()
    path = Path(a.preset)
    if not path.exists():
        path = Path(__file__).parent / "presets" / f"{a.preset}.json"
    preset = json.loads(path.read_text(encoding="utf-8"))
    target = a.nand / SAVE
    if not target.exists():
        sys.exit(f"save: no {target}; a boot that creates file {preset.get('file', 1)} writes it")
    with tempfile.TemporaryDirectory() as tmp:
        js, out = Path(tmp) / "save.json", Path(tmp) / "GameData.bin"
        convert(target, js)
        save = json.loads(js.read_text(encoding="utf-8"))
        changes = apply_preset(save, preset)
        print(f"save: {path.stem}: {preset.get('description', '')}")
        print("\n".join(f"  {c}" for c in changes) or "  nothing to change")
        if not a.apply or not changes:
            if changes:
                print("save: dry run, --apply writes it")
            return
        js.write_text(json.dumps(save, ensure_ascii=False), encoding="utf-8")
        convert(js, out)
        shutil.copy2(target, target.with_name(f"GameData.bin.before-{path.stem}"))
        shutil.copy2(out, target)
        print(f"save: wrote {target}")


if __name__ == "__main__":
    main()
