#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Interface size: every General > Appearance > Interface size scales the whole window.

Renders the window offscreen (no PipeWire needed) with each saved uiSize and
checks the picture's size in device pixels: 1280x820 logical pixels must come
out at 100 / 125 / 150 / 175 %. With no saved setting the default is 125 %.
A QT_SCALE_FACTOR set by the user must win over the setting.

Usage: run_e2e_uisize.py BUILD_DIR WORK_DIR
"""
import json
import os
import struct
import subprocess
import sys
from pathlib import Path

CASES = [(None, 1.25), ("normal", 1.0), ("large", 1.25), ("larger", 1.5), ("largest", 1.75)]


def png_size(path: Path):
    return struct.unpack(">II", path.read_bytes()[16:24])


def shot(build: Path, work: Path, name: str, size, extra_env=None):
    cfg = work / name / "config"
    (cfg / "bunnymix").mkdir(parents=True, exist_ok=True)
    if size:
        (cfg / "bunnymix" / "state.json").write_text(json.dumps({"ui": {"prefs": {"uiSize": size}}}))
    env = {k: v for k, v in os.environ.items() if k not in ("QT_SCALE_FACTOR", "BM_UI_SCALE")}
    env.update(XDG_CONFIG_HOME=str(cfg), QT_QPA_PLATFORM="offscreen", **(extra_env or {}))
    out = work / name / "shot.png"
    subprocess.run([str(build / "bunnymix"), "--screenshot", str(out), "--size", "1280x820", "--delay", "1500"],
                   env=env, capture_output=True, timeout=60)
    return png_size(out) if out.exists() else None


def main() -> int:
    build, work = Path(sys.argv[1]), Path(sys.argv[2])
    work.mkdir(parents=True, exist_ok=True)
    fails = 0

    def check(ok, what):
        nonlocal fails
        print(("  ok    " if ok else "  FAIL  ") + what)
        fails += 0 if ok else 1

    for size, factor in CASES:
        got = shot(build, work, size or "default", size)
        want = (round(1280 * factor), round(820 * factor))
        check(got == want, f"interface size {size or '(not set)'}: {want[0]}x{want[1]} device pixels (got {got})")
    got = shot(build, work, "user-env", "largest", {"QT_SCALE_FACTOR": "1"})
    check(got == (1280, 820), f"a QT_SCALE_FACTOR from the user wins over the setting (got {got})")
    got = shot(build, work, "restart", "normal", {"QT_SCALE_FACTOR": "1.25", "BM_UI_SCALE": "1"})
    check(got == (1280, 820), f"after \"Restart SweetCandy\" the new setting applies, not the inherited factor (got {got})")
    print(f"\n{fails} failure(s)")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
