#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Live microphone bar, end to end, next to WirePlumber (like a desktop).

Runs the real GUI (offscreen) with BM_SCOPE_TRACE=1, which prints once a
second what the bar is showing. Known signals are played into a PipeWire
microphone (an Audio/Source node, the way a USB mic appears) and the bar's
numbers are checked against them:

  1. silence: the bar is at rest and does not repaint
  2. a 440 Hz tone at -20 dBFS peak: level -23.0 dB RMS, peak -20 dB, the
     spectrum band near full scale, "sound detected"
  3. speech: sound detected, the waveform moves
  4. silence again: back to rest, repaints stop
  5. steady noise at -30 dBFS, raw vs "clean" (after the voice chain with AI
     Denoise): the clean view must be much quieter, proving the clean tap
     really is after the processing

Usage: run_e2e_micbar.py BUILD_DIR WORK_DIR   (inside pwenv.sh start --wireplumber)
"""
import json
import os
import re
import subprocess
import sys
import threading
import time
from pathlib import Path

import numpy as np
from scipy.io import wavfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import run_e2e_wp as h  # noqa: E402

FS = 48000
TRACE = re.compile(r"scope strip=(\d+) point=(\d) level=(-?[\d.]+) peak=(-?[\d.]+) active=(\d) calm=(\d) "
                   r"env=([\d.]+) band=([\d.]+) repaints=(\d+)")


class Gui:
    """The real SweetCandy GUI (Overview, where the mic bar shows), offscreen, with its bar trace collected live."""

    def __init__(self, build, work, processed):
        cfg = Path(os.environ["XDG_CONFIG_HOME"]) / "bunnymix"
        cfg.mkdir(parents=True, exist_ok=True)
        (cfg / "state.json").write_text(json.dumps({"ui": {"welcomeSeen": True, "micProcessed": processed}}))
        env = dict(os.environ, BM_SCOPE_TRACE="1", QT_QPA_PLATFORM="offscreen")
        self.lines = []   # (time, dict)
        self.other = []
        self.p = subprocess.Popen([str(build / "bunnymix"), "--page", "overview", "--screenshot", str(work / "micbar.png"),
                                   "--delay", "120000"],
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=env)
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.p.stdout:
            m = TRACE.search(line)
            if not m:
                if line.strip():
                    self.other.append(line.strip())
                continue
            k = ["strip", "point", "level", "peak", "active", "calm", "env", "band", "repaints"]
            vals = [float(x) for x in m.groups()]
            self.lines.append((time.monotonic(), dict(zip(k, vals))))

    def since(self, t0, t1=None):
        return [d for t, d in self.lines if t >= t0 and (t1 is None or t <= t1)]

    def stop(self):
        self.p.terminate()
        try:
            self.p.wait(timeout=8)
        except subprocess.TimeoutExpired:
            self.p.kill()


def play(path):
    p = subprocess.Popen(["pw-cat", "--playback", str(path), "-P", "{ node.name = tone_src node.autoconnect = false }"],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    h.wait_for(lambda: any(a.startswith("tone_src:") for a, _ in h.links(h.dump())) or h.node(h.dump(), "tone_src"), timeout=3)
    time.sleep(0.2)
    for ch in ("FL", "FR"):
        subprocess.run(["pw-link", f"tone_src:output_{ch}", f"usb_mic:input_{ch}"], capture_output=True)
    return p


def write(path, x):
    wavfile.write(path, FS, np.stack([x, x], 1).astype(np.float32))


def main():
    build, work = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    check = h.check
    if not (build / "bunnymix").exists():
        print("GUI not built: skipped")
        return 0

    t = np.arange(int(6 * FS)) / FS
    write(work / "tone.wav", 0.1 * np.sin(2 * np.pi * 440 * t))                     # -20 dBFS peak
    rng = np.random.default_rng(5)
    write(work / "noise.wav", rng.normal(0, 10 ** (-30 / 20), int(6 * FS)))          # -30 dBFS RMS
    # speech-like: 4 "syllables" per second of a buzzy 140 Hz voice with formants
    n = np.arange(int(7 * FS))
    buzz = np.sign(np.sin(2 * np.pi * 140 * n / FS)) * 0.15
    env = (np.sin(2 * np.pi * 2 * n / FS) > 0.2).astype(float)
    write(work / "speech.wav", buzz * env)

    print("== devices")
    h.make_device("usb_mic", "Audio/Source/Virtual", 2109)
    h.make_device("usb_headset", "Audio/Sink", 1109)
    check(bool(h.wait_for(lambda: h.defaults(h.dump()).get("default.audio.source") == "usb_mic", timeout=5)),
          "the USB mic is the system default input")

    print("== raw microphone")
    gui = Gui(build, work, processed=False)
    try:
        ok = h.wait_for(lambda: len(gui.lines) >= 2 and any(b.startswith("bunnymix.engine:in_hw1") for a, b in h.links(h.dump())), timeout=15)
        check(bool(ok), "GUI running, engine linked to the mic")
        time.sleep(3)
        quiet = gui.since(time.monotonic() - 2.5)
        check(bool(quiet) and all(d["calm"] == 1 and d["active"] == 0 for d in quiet), f"silence: bar at rest ({quiet[-1:]})")
        r0 = quiet[-1]["repaints"] if quiet else -1
        time.sleep(2.2)
        r1 = gui.since(time.monotonic() - 1.2)[-1]["repaints"]
        check(r1 == r0, f"silence: no repaints ({r0} -> {r1})")

        p = play(work / "tone.wav")
        t0 = time.monotonic()
        time.sleep(4.5)
        tone = gui.since(t0 + 1.5)
        p.kill(); p.wait()
        lv = [d["level"] for d in tone]
        pk = [d["peak"] for d in tone]
        check(bool(tone) and all(abs(v + 23.0) < 0.6 for v in lv), f"tone: level -23.0 dB RMS (bar shows {lv})")
        check(bool(tone) and all(abs(v + 20.0) < 0.6 for v in pk), f"tone: peak -20.0 dB (bar shows {pk})")
        check(bool(tone) and all(d["active"] == 1 and d["band"] > 0.85 and d["env"] > 0.5 for d in tone),
              f"tone: sound detected, spectrum and wave up ({tone[-1:]})")

        time.sleep(0.6)
        p = play(work / "speech.wav")
        t0 = time.monotonic()
        time.sleep(5.5)
        sp = gui.since(t0 + 1.0)
        p.kill(); p.wait()
        check(bool(sp) and sum(d["active"] for d in sp) >= len(sp) - 1, f"speech: sound detected ({[d['active'] for d in sp]})")
        rp = [d["repaints"] for d in sp]
        check(len(rp) >= 3 and rp[-1] - rp[0] >= 25 * (len(rp) - 1), f"speech: the bar redraws live, ~30/s ({rp})")

        t0 = time.monotonic()
        time.sleep(12)
        tail = gui.since(t0 + 10.5)
        check(bool(tail) and tail[-1]["calm"] == 1 and tail[-1]["level"] <= -60, f"silence again: back at rest ({tail[-1:]})")
        a, b = gui.since(t0 + 9.5), gui.since(t0 + 11)
        check(bool(a) and bool(b) and a[0]["repaints"] == b[-1]["repaints"], "silence again: repaints stopped")

        p = play(work / "noise.wav")
        t0 = time.monotonic()
        time.sleep(4)
        raw = gui.since(t0 + 1.5)
        p.kill(); p.wait()
        raw_lv = float(np.median([d["level"] for d in raw])) if raw else 0
        check(abs(raw_lv + 30) < 1.0, f"raw view of -30 dBFS noise: {raw_lv:.1f} dB")
        check(gui.p.poll() is None, "GUI still running")
    finally:
        gui.stop()
    bad = [l for l in gui.other if "renderer" not in l]
    check(not bad, f"GUI printed no warnings ({bad[:3]})")

    print("== clean view (after the voice chain)")
    time.sleep(1)
    gui = Gui(build, work, processed=True)
    try:
        h.wait_for(lambda: len(gui.lines) >= 2 and any(b.startswith("bunnymix.engine:in_hw1") for a, b in h.links(h.dump())), timeout=15)
        time.sleep(2)
        check(bool(gui.lines) and gui.lines[-1][1]["point"] == 1, "the clean setting is restored from the saved settings")
        p = play(work / "noise.wav")
        t0 = time.monotonic()
        time.sleep(5)
        clean = gui.since(t0 + 2.0)
        p.kill(); p.wait()
        clean_lv = float(np.median([d["level"] for d in clean])) if clean else 0
        check(clean_lv < raw_lv - 15, f"clean view: the voice chain removed the noise ({raw_lv:.1f} -> {clean_lv:.1f} dB)")
    finally:
        gui.stop()

    print(f"\n{len(h.FAILS)} failure(s)")
    return 1 if h.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
