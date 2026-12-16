"""Add twoxy to Steam as a non-Steam game, for Big Picture and the Steam Deck: an entry in every Steam user's
config/shortcuts.vdf (Steam's binary key-value format), the one Steam's own "Add a Non-Steam Game" writes. An entry with
the same executable is replaced, not doubled. Steam reads the file when it starts, so a running Steam shows the game
after a restart. The launcher's Advanced tab runs it (launcher/src/launcher_steam.cpp). Ported from mkw-recomp's
tools/prepare/steam.py (MIT, same author): the same file format and rules, the images drawn by the launcher only.

The format, from Steam's files themselves: a map is 0x00 <name> NUL <entries> 0x08, a string 0x01 <name> NUL <value>
NUL, a 32-bit integer 0x02 <name> NUL <4 bytes LE>, a 64-bit one 0x07 <name> NUL <8 bytes LE>. The appid Steam derives
for a shortcut is crc32(exe + name) with the top bit set.

Steam's Gaming Mode (a Steam Deck, Bazzite) shows a non-Steam game by its library images, a grey tile without them, and
its icon from the "icon" field, which Steam cannot take from a Linux executable (the AppImage). So each user's
config/grid/ gets the port's own images, which the launcher draws into --art (launcher_steam.cpp: twoxy's logo on its
night sky, no art of the game): the portrait capsule <appid>p.png (600x900), the wide one <appid>.png (920x430), the
hero <appid>_hero.png (1920x620), the logo <appid>_logo.png and the icon <appid>_icon.png, which "icon" names. An image
already there is kept unless it is the one this script wrote last (<appid>_twoxy.txt): the player's own
(SteamGridDB's) stays.

Prints one line for the start screen: "done <updated> <running 0|1> [<skipped>]", or "error <code> <detail>" (nosteam,
io) if no shortcut was added. The skipped count is present when some profiles could not be updated.

Usage: python tools/steam/steam.py add --name "Super Mario Galaxy 2 (twoxy)" --exe <program> --dir <its folder>
           --art DIR
"""

import argparse
import hashlib
import os
import struct
import sys
import zlib
from pathlib import Path

MARK = "_twoxy.txt"  # after the appid: the images this script wrote last (write_art)


def steam_dir() -> Path | None:
    if os.name == "nt":
        import winreg

        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as k:
                return Path(winreg.QueryValueEx(k, "SteamPath")[0])
        except OSError:
            return None
    home = Path.home()
    for d in (
        home / ".steam/steam",
        home / ".local/share/Steam",
        home / ".var/app/com.valvesoftware.Steam/.local/share/Steam",
    ):
        if (d / "userdata").is_dir():
            return d
    return None


def steam_running(steam: Path) -> bool:
    if os.name == "nt":
        import winreg

        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam\ActiveProcess") as k:
                return bool(winreg.QueryValueEx(k, "pid")[0])
        except OSError:
            return False
    pid = steam.parent / "steam.pid" if steam.name == "steam" else Path.home() / ".steam/steam.pid"
    try:
        os.kill(int(pid.read_text().strip()), 0)
        return True
    except (OSError, ValueError):
        return False


def read_map(b: bytes, i: int) -> tuple[dict, int]:
    out: dict = {}
    while b[i] != 0x08:
        t, i = b[i], i + 1
        end = b.index(0, i)
        key, i = b[i:end].decode("utf-8"), end + 1
        if t == 0x00:
            out[key], i = read_map(b, i)
        elif t == 0x01:
            end = b.index(0, i)
            out[key], i = b[i:end].decode("utf-8"), end + 1
        elif t == 0x02:
            out[key], i = struct.unpack_from("<i", b, i)[0], i + 4
        elif t == 0x07:
            out[key], i = ("u64", struct.unpack_from("<Q", b, i)[0]), i + 8
        else:
            raise ValueError(f"unknown type {t} at {i}")
    return out, i + 1


def write_map(m: dict) -> bytes:
    out = bytearray()
    for k, v in m.items():
        name = k.encode() + b"\0"
        if isinstance(v, dict):
            out += b"\x00" + name + write_map(v)
        elif isinstance(v, tuple):
            out += b"\x07" + name + struct.pack("<Q", v[1])
        elif isinstance(v, int):
            out += b"\x02" + name + struct.pack("<i", v)
        else:
            out += b"\x01" + name + str(v).encode() + b"\0"
    return bytes(out + b"\x08")


# Steam's name of each image after the appid -> the launcher's file for it (--art: launcher_steam.cpp)
ART = {"p.png": "portrait.png", ".png": "wide.png", "_hero.png": "hero.png", "_logo.png": "logo.png",
       "_icon.png": "icon.png"}  # fmt: skip


def write_art(grid: Path, appid: int, art: Path) -> Path:
    """The library images and the icon in grid/ for a shortcut's appid, from art/ (the launcher's drawing); the icon's
    path. An image is written when absent, or when it is still the one this script wrote last (its sha256 in
    <appid>_twoxy.txt): a newer drawing replaces ours, never the player's own (SteamGridDB's, or one set in Steam).
    One missing from art/ is left out."""
    grid.mkdir(parents=True, exist_ok=True)
    mark = grid / f"{appid}{MARK}"
    ours = (
        dict(line.split(" ", 1)[::-1] for line in mark.read_text().splitlines() if " " in line)
        if mark.is_file()
        else {}
    )
    for suffix, src in ART.items():
        target = grid / f"{appid}{suffix}"
        if target.exists() and hashlib.sha256(target.read_bytes()).hexdigest() != ours.get(target.name):
            continue  # the player's own
        if not (art / src).is_file():
            continue
        data = (art / src).read_bytes()
        write_new(target, data)
        ours[target.name] = hashlib.sha256(data).hexdigest()
    mark.write_text("".join(f"{h} {n}\n" for n, h in sorted(ours.items())))
    return grid / f"{appid}_icon.png"


def write_new(path: Path, data: bytes) -> None:
    tmp = path.with_suffix(".part")
    tmp.write_bytes(data)
    tmp.replace(path)


def add(vdf: Path, name: str, exe: str, start_dir: str, icon_path: str = "") -> None:
    try:
        root = read_map(vdf.read_bytes(), 0)[0] if vdf.is_file() and vdf.stat().st_size else {}
    except (IndexError, struct.error, UnicodeDecodeError) as e:
        raise ValueError(f"{vdf.name} contains incomplete or invalid Steam shortcut data") from e
    shortcuts = root.get("shortcuts", {})
    if root.keys() - {"shortcuts"} or not isinstance(shortcuts, dict) or any(
        not isinstance(row, dict) for row in shortcuts.values()
    ):
        raise ValueError(f"{vdf.name} contains incomplete or invalid Steam shortcut data")
    rows = list(shortcuts.values())
    quoted = f'"{exe}"'
    grid = vdf.parent / "grid"

    def ours(r: dict) -> bool:
        """A shortcut this script added before, under another program path (a moved AppImage, the launcher's button
        and a script both used): its name, and the record of its images (write_art) in grid/. Steam writes the name's
        key as "appname"; a shortcut the player made keeps no record and stays."""
        uid = struct.unpack("<I", struct.pack("<i", r.get("appid", 0)))[0] if isinstance(r.get("appid"), int) else 0
        named = r.get("AppName", r.get("appname")) == name
        return named and (grid / f"{uid}{MARK}").is_file()

    rows = [r for r in rows if r.get("Exe", r.get("exe")) != quoted and not ours(r)]  # replaced, not doubled
    appid = zlib.crc32((quoted + name).encode()) | 0x80000000
    rows.append({
        "appid": struct.unpack("<i", struct.pack("<I", appid))[0], "AppName": name, "Exe": quoted,
        "StartDir": f'"{start_dir}"', "icon": icon_path or exe, "ShortcutPath": "", "LaunchOptions": "", "IsHidden": 0,
        "AllowDesktopConfig": 1, "AllowOverlay": 1, "OpenVR": 0, "Devkit": 0, "DevkitGameID": "",
        "DevkitOverrideAppID": 0, "LastPlayTime": 0, "FlatpakAppID": "", "tags": {},
    })  # fmt: skip
    data = b"\x00shortcuts\x00" + write_map({str(i): r for i, r in enumerate(rows)}) + b"\x08"
    tmp = vdf.with_suffix(".vdf.part")
    tmp.write_bytes(data)
    tmp.replace(vdf)  # never a half-written file Steam would drop every shortcut from


def main() -> None:
    sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")  # launcher_tools.cpp reads this pipe as UTF-8
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    a = sub.add_parser("add")
    a.add_argument("--name", required=True)
    a.add_argument("--exe", required=True)
    a.add_argument("--dir", required=True)
    a.add_argument("--art", type=Path, required=True, help="the library images the launcher drew (launcher_steam.cpp)")
    args = ap.parse_args()
    steam = steam_dir()
    try:
        users = []
        if steam is not None:
            try:
                profiles = (steam / "userdata").iterdir()
                users = [u for u in profiles if u.name.isdigit() and u.name != "0" and u.is_dir()]
            except (FileNotFoundError, NotADirectoryError):
                pass
        if not users:
            print("error nosteam", flush=True)
            sys.exit(1)
        appid = zlib.crc32((f'"{args.exe}"' + args.name).encode()) | 0x80000000
        updated = 0
        first_error = None
        for u in users:
            try:
                (u / "config").mkdir(exist_ok=True)
                art = write_art(u / "config/grid", appid, args.art)
                add(u / "config/shortcuts.vdf", args.name, args.exe, args.dir, str(art))
            except (OSError, ValueError) as e:
                if first_error is None:
                    first_error = e
            else:
                updated += 1
        if not updated and first_error is not None:
            raise first_error
    except (OSError, ValueError) as e:
        print("error io", e, flush=True)
        sys.exit(1)
    skipped = len(users) - updated
    running = int(steam_running(steam))
    if skipped:
        print("done", updated, running, skipped, flush=True)
    else:
        print("done", updated, running, flush=True)


if __name__ == "__main__":
    main()
