"""Install a Super Mario Galaxy 2 mod into <UserData>/Mods for the launcher's Mods page.

Why: SMG2 mods ship as Riivolution packs (an SD card's folder with riivolution/*.xml and the files its patches name)
or as Dolphin texture packs (tex1_*.png or .dds), zipped, rarred or 7-zipped, at the root or under a folder or two.
The game reads a Riivolution mod from a folder listed in Config.toml's overlay_roots and a texture pack from one in
texture_roots (runtime_config.h); the launcher lists the folders of Mods (launcher/src/launcher_mods.cpp). This
finds the mod inside what was given, copies it into Mods/<name>/ as it comes and writes the mod.json the page shows.
The unpacking and GameBanana's details are mkw-recomp's (tools/mod/import.py, MIT, Copyright (c) 2026 Adrià); what
counts as a mod and where it goes are this game's.

Usage: import.py --mods DIR (--zip FILE | --folder DIR) [--name NAME] [--variant PATH]
  --mods: the Mods folder (<UserData>/Mods; made if missing)
  --zip: a mod archive, .zip, .rar or .7z (rar and 7z through bsdtar, which is tar.exe on Windows 10 and later)
  --folder: an extracted mod folder
  --name: the folder's name in Mods (default: the mod's own folder, else the archive's name)
  --variant: when the archive holds several mods (options), the one to take, as "error variants" listed it
  An archive downloaded by the GameBanana tab has <archive>.gamebanana.json beside it (gamebanana.py): its name is the
  mod's title, and its details and picture go into the mod's .gamebanana/ folder.
  Prints "done <name> kind=<riivolution|textures> files=N", or "error <code> <detail>"; exit 0 done, 1 failed, 2 bad
  command line. Codes: layout (neither riivolution/*.xml nor textures inside), variants (several; the detail lists
  them, tab-separated), name (nothing usable, or already installed), io (a copy failed), big (over the unpacking
  limits), unpack (a rar or 7z with no tar that reads it).
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import zipfile
from pathlib import Path

# An archive that unpacks to more is refused (a zip bomb, or not a mod): GameBanana's largest SMG2 level packs are a
# few hundred MB
MAX_BYTES, MAX_FILES = 4 << 30, 50_000
TEXTURE_EXT = (".png", ".dds")


def fail(code, detail):
    print(f"error {code} {detail}", flush=True)
    return 1


def tar_tool():
    """bsdtar (libarchive), which reads rar and 7z: Windows ships it as System32/tar.exe, Linux distributions as bsdtar.
    Not the first "tar" on PATH on Windows: Git's or MSYS2's is GNU tar, which reads no rar or 7z."""
    if found := shutil.which("bsdtar"):
        return found
    system = Path(os.environ.get("SystemRoot", r"C:\Windows")) / "System32" / "tar.exe"
    if os.name == "nt" and system.is_file():
        return str(system)
    return shutil.which("tar")


def unpack(archive, dst):
    """The archive into dst, refusing absolute or .. names and anything past MAX_BYTES / MAX_FILES. Returns an error
    (code, detail) or None."""
    if zipfile.is_zipfile(archive):
        with zipfile.ZipFile(archive) as z:
            infos = [i for i in z.infolist() if not i.is_dir()]
            if len(infos) > MAX_FILES or sum(i.file_size for i in infos) > MAX_BYTES:
                return "big", f"{len(infos)} files, {sum(i.file_size for i in infos) >> 20} MiB"
            for i in infos:
                if os.path.isabs(i.filename) or ".." in Path(i.filename).parts:
                    return "layout", f"unsafe name {i.filename}"
            z.extractall(dst)
        return None
    tar = tar_tool()
    if not tar:
        return "unpack", "no tar to read this archive"
    listing = subprocess.run([tar, "-tf", archive], check=False, capture_output=True, text=True, errors="replace")
    if listing.returncode:
        return "unpack", (listing.stderr.strip().splitlines() or ["not an archive tar reads"])[-1]
    names = [n for n in listing.stdout.splitlines() if n and not n.endswith("/")]
    if len(names) > MAX_FILES:
        return "big", f"{len(names)} files"
    if any(os.path.isabs(n) or ".." in Path(n).parts for n in names):
        return "layout", "unsafe names"
    if subprocess.run([tar, "-xf", archive, "-C", dst], check=False, capture_output=True).returncode:
        return "unpack", "tar could not unpack it"
    if any(p.is_symlink() for p in Path(dst).rglob("*")):
        return "layout", "the archive holds links"
    if sum(p.stat().st_size for p in Path(dst).rglob("*") if p.is_file() and not p.is_symlink()) > MAX_BYTES:
        return "big", "over the size limit"
    return None


def skip(name):
    return name.startswith(".") or name == "__MACOSX"


def riivolution_roots(top):
    """The folders under top that hold riivolution/*.xml (any letter case): each is an SD card's root, whose XML
    names its files from there. Shallowest first; one per mod, so an archive with options gives several."""
    roots = []
    for here, dirs, _ in os.walk(top):
        dirs[:] = sorted(d for d in dirs if not skip(d))
        riivo = [d for d in dirs if d.lower() == "riivolution"]
        if riivo and any(f.lower().endswith(".xml") for f in os.listdir(os.path.join(here, riivo[0]))):
            roots.append((here, riivo[0]))
            dirs[:] = []   # the pack's own folders are its files
    return roots


def texture_roots(top):
    """The folders holding a texture pack: the deepest folder that has every tex1_* file under it, per top-level
    folder that has any (an archive with options: one per option)."""
    groups = {}
    for here, dirs, files in os.walk(top):
        dirs[:] = sorted(d for d in dirs if not skip(d))
        if any(f.lower().startswith("tex1_") and f.lower().endswith(TEXTURE_EXT) for f in files):
            rel = os.path.relpath(here, top)
            key = "." if rel == "." else rel.split(os.sep)[0]
            groups.setdefault(key, []).append(here)
    return [os.path.commonpath(groups[key]) for key in sorted(groups)]


def gamebanana_details(archive) -> dict:
    """What gamebanana.py wrote beside a downloaded archive (<archive>.gamebanana.json), or {}."""
    side = archive + ".gamebanana.json"
    try:
        if os.path.getsize(side) > 1 << 20:
            return {}
        with open(side, encoding="utf-8") as f:
            given = json.load(f)
    except (OSError, ValueError):
        return {}
    return given if isinstance(given, dict) and given.get("source") == "gamebanana" else {}


def keep_gamebanana(archive, given, dest):
    """GameBanana's details and first picture into dest/.gamebanana/ (info.json, thumb.<ext>), with the date it was
    installed. A dot folder: the launcher's scan and the game read none of it."""
    text = {"source", "name", "author", "version", "category", "license", "url", "text", "file_name"}
    number = {"id", "file_id", "file_size", "likes", "downloads", "views", "date_added", "date_updated", "downloaded"}
    meta: dict[str, str | int] = {k: v[:4000] for k, v in given.items() if k in text and isinstance(v, str)}
    meta |= {k: v for k, v in given.items() if k in number and isinstance(v, int) and not isinstance(v, bool)}
    meta["installed"] = int(time.time())
    out = os.path.join(dest, ".gamebanana")
    os.makedirs(out, exist_ok=True)
    thumb = given.get("thumb")
    if isinstance(thumb, str) and os.path.basename(thumb) == thumb and thumb.startswith(os.path.basename(archive)):
        ext = os.path.splitext(thumb)[1].lower()
        pic = os.path.join(os.path.dirname(archive), thumb)
        if ext in (".jpg", ".jpeg", ".png") and os.path.isfile(pic) and os.path.getsize(pic) <= 4 << 20:
            shutil.copyfile(pic, os.path.join(out, "thumb" + ext))
            meta["thumb"] = "thumb" + ext
    with open(os.path.join(out, "info.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(meta, f, ensure_ascii=False, indent=1)
        f.write("\n")


def clean_name(name):
    """A folder name on every system: Windows' forbidden characters and control characters out."""
    name = name.replace(": ", " - ")
    keep = "".join("_" if c in '<>:"/\\|?*' or ord(c) < 32 else c for c in name)
    return " ".join(keep.split()).strip("._ ")[:96]


def count_files(root):
    return sum(len(files) for _, _, files in os.walk(root))


def main():
    # SDL reads these pipes as UTF-8; Windows Python otherwise uses the active code page, even with -I.
    sys.stdout.reconfigure(encoding="utf-8")
    sys.stderr.reconfigure(encoding="utf-8", errors=sys.stderr.errors)
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--mods", required=True)
    ap.add_argument("--zip", dest="zip_path")
    ap.add_argument("--folder")
    ap.add_argument("--name", default="")
    ap.add_argument("--variant", default="", help="the mod to take from an archive with several (as listed)")
    args = ap.parse_args()
    if bool(args.zip_path) == bool(args.folder):
        print("error usage: one of --zip or --folder", flush=True)
        return 2
    os.makedirs(args.mods, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="twoxymod", dir=args.mods) as tmp:
        if args.zip_path:
            try:
                err = unpack(args.zip_path, tmp)
            except (zipfile.BadZipFile, OSError) as e:
                return fail("io", str(e))
            if err:
                return fail(*err)
            top, stem = tmp, os.path.splitext(os.path.basename(args.zip_path))[0]
        else:
            if not os.path.isdir(args.folder):
                return fail("layout", "not a folder")
            top, stem = os.path.normpath(args.folder), os.path.basename(os.path.normpath(args.folder))
        riivo = riivolution_roots(top)
        kind, roots = ("riivolution", [r for r, _ in riivo]) if riivo else ("textures", texture_roots(top))
        rel = {r: os.path.relpath(r, top).replace(os.sep, "/") for r in roots}
        if args.variant:
            roots = [r for r in roots if rel[r] == args.variant]
        if not roots:
            return fail("layout", "neither riivolution/*.xml nor tex1_ textures inside")
        if len(roots) > 1:
            return fail("variants", "\t".join(rel[r] for r in roots))
        src = roots[0]
        given = gamebanana_details(args.zip_path) if args.zip_path else {}
        title = given.get("name", "") if isinstance(given.get("name"), str) else ""
        # the folder: the name asked, GameBanana's, a Riivolution pack's own folder, else the archive's or folder's
        last = rel[src].split("/")[-1]
        own = last if kind == "riivolution" and rel[src] != "." else stem
        name = clean_name(args.name or title or own) or clean_name(stem)
        if not name:
            return fail("name", "empty after cleaning")
        dest = os.path.join(args.mods, name)
        if os.path.lexists(dest) and title and not args.name:
            # another file of the same GameBanana mod (its Xbox and PlayStation versions): the file's name added
            name = clean_name(f"{title} ({stem})")
            dest = os.path.join(args.mods, name)
        if os.path.lexists(dest):
            return fail("name", f"{name} already installed")
        try:
            shutil.copytree(src, dest, symlinks=False)
            if kind == "riivolution":
                xml_dir = next(d for d in os.listdir(dest) if d.lower() == "riivolution")
                if xml_dir != "riivolution":   # the runtime looks for riivolution/ in lower case
                    os.rename(os.path.join(dest, xml_dir), os.path.join(dest, "riivolution"))
            if given:
                keep_gamebanana(args.zip_path, given, dest)
        except OSError as e:
            shutil.rmtree(dest, ignore_errors=True)
            return fail("io", str(e))
        # the launcher reads "title" with a plain search (launcher_mods.cpp): first key, no quotes inside
        meta = {"title": (args.name or title or name).replace('"', "'"), "kind": kind}
        with open(os.path.join(dest, "mod.json"), "w", encoding="utf-8", newline="\n") as m:
            json.dump(meta, m, ensure_ascii=False, indent=2)
            m.write("\n")
        files = count_files(dest)
    try:
        print(f"done {name} kind={kind} files={files}", flush=True)
    except BrokenPipeError:
        os._exit(0)   # the mod is written; the launcher went away mid-print
    return 0


if __name__ == "__main__":
    sys.exit(main())
