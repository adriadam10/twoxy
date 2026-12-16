"""NAME.json, a boot run's summary: what ran (binary, commit, runtime files not committed, TWOXY_* variables, why),
how it ended (one word of logread.OUTCOMES), the milestones it reached, its last frame and its shots.

Written at launch (outcome "running") and again at the end. From mkw-recomp's tools/runner/report.py (MIT, same
author), without its frame-time and A/B parts.
"""

from __future__ import annotations

import json
import os
import subprocess
import time
from pathlib import Path

import logread
import wavinfo
from paths import ROOT, Run


def git(*args: str) -> str:
    r = subprocess.run(["git", "-C", str(ROOT), *args], check=False, capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ""


def binary(path: Path) -> dict:
    out: dict = {"path": str(path)}
    try:
        out["built"] = time.strftime("%F %T", time.localtime(path.stat().st_mtime))
    except OSError:
        out["built"] = None
    out["commit"] = git("rev-parse", "--short", "HEAD")
    out["uncommitted"] = [ln[3:] for ln in git("status", "--porcelain", "--", "runtime", "third_party/aurora").splitlines()]
    return out


def write(run: Run, meta: dict, *, outcome: str | None = None, rc: int | None = None, signal: int | None = None,
          timed_out: bool = False, ended: float | None = None) -> dict:
    """meta: what launch knew (name, why, binary, env, started, seconds). outcome None: read it from the files."""
    facts = logread.read(run.log)
    if outcome is None:
        outcome = logread.outcome(facts, signal=signal, timed_out=timed_out, stopped=run.stopped.exists())
    doc = {
        **meta,
        "outcome": outcome,
        "outcome_means": logread.OUTCOMES[outcome],
        "end_line": facts.end_line,
        "fatal": facts.fatal,
        "warnings": {"count": facts.warning_count, "first": facts.warnings},
        "rc": rc,
        "ended": time.strftime("%F %T", time.localtime(ended)) if ended else None,
        "wall_s": round(ended - meta["started_unix"], 1) if ended and "started_unix" in meta else None,
        "last_frame": facts.last_frame,
        "milestones": list(facts.milestones),
        "missing_milestones": [n for n, _ in logread.MILESTONES if n not in facts.milestones],
        "shots": sorted(p.name for p in run.shots.glob("*.png")) if run.shots.is_dir() else [],
        "files": {"log": str(run.log), "shots": str(run.shots)},
        "audio": wavinfo.summary(run.wav) if run.wav.exists() and run.wav.stat().st_size > 44 else None,
    }
    tmp = run.json.with_suffix(".json.tmp")
    tmp.write_text(json.dumps(doc, indent=1, ensure_ascii=False) + "\n")
    os.replace(tmp, run.json)
    return doc


def lines(doc: dict) -> list[str]:
    """The few lines a launcher prints at the end: the rest is in the JSON."""
    out = [f"{doc['name']}: {doc['outcome']} ({doc['outcome_means']}); last frame {doc['last_frame']}"
           + (f", wall {doc['wall_s']} s" if doc.get("wall_s") else "")]
    out.append(f"  milestones: {' '.join(doc['milestones']) or 'none'}"
               + (f"; missing: {' '.join(doc['missing_milestones'])}" if doc["missing_milestones"] else ""))
    if doc.get("end_line"):
        out.append(f"  end: {doc['end_line']}")
    for f in doc.get("fatal") or []:
        out.append(f"  fatal: {f}")
    if doc["warnings"]["count"]:
        out.append(f"  warnings: {doc['warnings']['count']}, first: {doc['warnings']['first'][0]}")
    if doc["shots"]:
        out.append(f"  shots: {len(doc['shots'])} in {doc['files']['shots']}")
    if audio := doc.get("audio"):
        out.append(f"  audio: {audio['seconds']} s, {audio['seconds_with_sound']} with sound (first at "
                   f"{audio['first_sound_s']} s), peak {audio['peak']}, clipped {audio['clipped']}")
    out.append(f"  summary: {doc['files']['log'][:-4]}.json")
    return out
