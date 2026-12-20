#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Sliders, end to end: real mouse and keyboard input on the real GUI (Xvfb +
xdotool), checked against the real audio coming out of SweetCandy.

A steady 440 Hz tone (-23.0 dBFS RMS) plays into a PipeWire microphone. The
microphone channel's voice chain is switched off in the saved settings, so
the only thing between the tone and SweetCandy Stream Mic (bus B1) is the
channel's volume and balance. The test records Stream Mic continuously
(timestamped, one PipeWire quantum at a time) and checks:

  1. a click on the volume track: the level changes by exactly the gain the
     slider shows, and how long it takes from the click to the audio
  2. a drag: every mouse move is applied (one edit per move), the thumb ends
     under the pointer, the audio follows to the shown gain
  3. Shift-drag moves 5x finer; the wheel and arrow keys step by 1 %
  4. double-click resets to 0 dB (back to -23.0 dBFS)
  5. balance (on the Audio Mixer page): a click at a quarter of the track
     sets about -0.50 ("L 50"), which lowers the right channel by about 6 dB
     and leaves the left alone; double-click centres it
  6. how long the app takes to handle one slider edit (BM_UI_TRACE)

Usage: run_e2e_sliders.py BUILD_DIR WORK_DIR   (inside pwenv.sh start --wireplumber)
"""
import json
import os
import re
import shutil
import struct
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
TONE_DB = -23.03   # RMS of a sine with 0.1 peak
check = h.check


class Recorder:
    """Records a PipeWire node through a pipe (AU format streams), keeping
    (arrival time, rms L, rms R) per block."""

    def __init__(self, node, work):
        self.fifo = work / "rec.au"
        if self.fifo.exists():
            self.fifo.unlink()
        os.mkfifo(self.fifo)
        self.blocks = []
        self.p = subprocess.Popen(["pw-cat", "--record", "--target", node, "--format", "f32", "--rate", str(FS),
                                   "--channels", "2", "--latency", "256", str(self.fifo)],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.t = threading.Thread(target=self._read, daemon=True)
        self.t.start()

    def _read(self):
        with open(self.fifo, "rb", buffering=0) as f:
            hdr = f.read(24)
            end = "<" if hdr[:4] == b"dns." else ">"    # libsndfile writes little-endian AU here
            off, _, enc = struct.unpack(end + "3I", hdr[4:16])
            assert enc == 6, f"expected 32-bit float AU, got encoding {enc}"
            f.read(off - 24)
            pend = b""
            while True:
                b = f.read(65536)
                if not b:
                    return
                now = time.monotonic()
                pend += b
                n = len(pend) // 8 * 8
                x = np.frombuffer(pend[:n], dtype=end + "f4").astype(np.float64).reshape(-1, 2)
                pend = pend[n:]
                if len(x):
                    r = np.sqrt(np.mean(x ** 2, axis=0) + 1e-20)
                    self.blocks.append((now, 20 * np.log10(r[0]), 20 * np.log10(r[1])))

    def level(self, t0, t1, ch=0):
        v = [b[1 + ch] for b in self.blocks if t0 <= b[0] <= t1]
        return float(np.median(v)) if v else -200.0

    def first_cross(self, t0, mid, rising, ch=0):
        for b in self.blocks:
            if b[0] >= t0 and ((b[1 + ch] > mid) if rising else (b[1 + ch] < mid)):
                return b[0]
        return None

    def stop(self):
        self.p.terminate()
        self.p.wait(timeout=5)


class Gui:
    def __init__(self, build, work, display):
        cfg = work / "config" / "bunnymix"
        cfg.mkdir(parents=True, exist_ok=True)
        off = {m: {"on": False} for m in ["highpass", "denoise", "gate", "expander", "agc", "eq", "deesser",
                                         "compressor", "reverb", "limiter"]}
        (cfg / "state.json").write_text(json.dumps({"ui": {"welcomeSeen": True},
                                                    "strips": [{"mono": False, "chain": off}]}))
        env = dict(os.environ, DISPLAY=display, QT_QPA_PLATFORM="xcb", XDG_CONFIG_HOME=str(work / "config"),
                   BM_UI_TRACE="1", QT_LOGGING_RULES="bunnymix.nav.info=true;bunnymix.ui.info=true")
        self.sliders, self.items, self.released, self.edits, self.shown, self.other = {}, {}, [], [], [], []
        self.p = subprocess.Popen([str(build / "bunnymix"), "--page", "microphone"], stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True, env=env)
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.p.stdout:
            now = time.monotonic()
            if m := re.search(r"slider\|([^|]+)\|(-?\d+)\|(-?\d+)\|(-?\d+)", line):
                self.sliders[m.group(1)] = tuple(int(m.group(i)) for i in (2, 3, 4))
            elif m := re.search(r"released\|([^|]+)\|([-\d.]+)\|(-?\d+)\|(.*)$", line):
                self.released.append((m.group(1), float(m.group(2)), int(m.group(3)), m.group(4).strip()))
            elif m := re.search(r"ui edit (\d+) us", line):
                self.edits.append((now, int(m.group(1))))
            elif m := re.search(r"\bs?item ([\w-]+) (-?\d+) (-?\d+)", line):
                self.items[m.group(1)] = (int(m.group(2)), int(m.group(3)))
            elif m := re.search(r"\bshown ([\w-]+)", line):
                self.shown.append(m.group(1))
            elif re.search(r"\b(settings-\w+|sgroup|slink|scontrol)\b", line):
                pass   # the sidebar's other layout lines (its groups, links, page controls)
            elif line.strip():
                self.other.append(line.strip())

    def stop(self):
        self.p.terminate()
        try:
            self.p.wait(timeout=8)
        except subprocess.TimeoutExpired:
            self.p.kill()


def gain_of(text):
    t = text.replace("−", "-").replace("dB", "").strip()
    return -200.0 if "∞" in t else float(t)


def main():
    build, work = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    if not (build / "bunnymix").exists() or not shutil.which("Xvfb") or not shutil.which("xdotool"):
        print("GUI not built, or Xvfb / xdotool missing: skipped")
        return 0
    display = ":%d" % (80 + os.getpid() % 9)
    denv = dict(os.environ, DISPLAY=display)

    def xdo(*a):
        return subprocess.run(["xdotool", *[str(x) for x in a]], capture_output=True, text=True, env=denv).stdout

    t = np.arange(int(240 * FS)) / FS
    x = 0.1 * np.sin(2 * np.pi * 440 * t)
    wavfile.write(work / "tone.wav", FS, np.stack([x, x], 1).astype(np.float32))

    print("== devices and audio")
    h.make_device("usb_mic", "Audio/Source/Virtual", 2109)
    h.make_device("usb_headset", "Audio/Sink", 1109)
    h.wait_for(lambda: h.defaults(h.dump()).get("default.audio.source") == "usb_mic", timeout=5)
    xvfb = subprocess.Popen(["Xvfb", display, "-screen", "0", "1700x1000x24", "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1)
    gui = Gui(build, work, display)
    player = rec = None
    try:
        ok = h.wait_for(lambda: any(b.startswith("bunnymix.vmic1:") for a, b in h.links(h.dump())), timeout=15)
        check(bool(ok), "GUI started, SweetCandy Stream Mic exists")
        player = subprocess.Popen(["pw-cat", "--playback", str(work / "tone.wav"), "-P",
                                   "{ node.name = tone_src node.autoconnect = false }"],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        h.wait_for(lambda: h.node(h.dump(), "tone_src"), timeout=3)
        time.sleep(0.3)
        for ch in ("FL", "FR"):
            subprocess.run(["pw-link", f"tone_src:output_{ch}", f"usb_mic:input_{ch}"], capture_output=True)
        rec = Recorder("bunnymix.vmic1", work)
        name = "Microphone page volume"
        h.wait_for(lambda: name in gui.sliders, timeout=8)
        win = (xdo("search", "--onlyvisible", "--name", "^SweetCandy$").split() or [""])[0]
        time.sleep(2)
        check(name in gui.sliders, f"the Microphone page volume slider is on screen {gui.sliders.get(name)}")
        x0, x1, y = gui.sliders[name]

        def click_at(px, py, n=1):
            t0 = time.monotonic()
            xdo("mousemove", "--window", win, px, py, "click", "--repeat", n, "--delay", 60, 1)
            return t0

        def settle(t0, wait=0.7):
            time.sleep(wait)
            return rec.level(t0 + wait - 0.35, t0 + wait)

        base = settle(time.monotonic(), 1.0)
        check(abs(base - TONE_DB) < 0.3, f"start: 0 dB volume, Stream Mic at {base:.2f} dBFS (tone {TONE_DB:.2f})")

        print("== click on the track")
        lat = []
        prev = base
        for frac in (0.5, 0.62, 0.3, 0.7):
            n0 = len(gui.released)
            t0 = click_at(round(x0 + frac * (x1 - x0)), y)
            lv = settle(t0)
            r = gui.released[-1] if h.wait_for(lambda: len(gui.released) > n0, timeout=2) else None
            g = gain_of(r[3]) if r else 0
            check(bool(r) and abs(lv - (TONE_DB + g)) < 0.3,
                  f"click at {frac:.0%}: slider shows {r[3] if r else '?'}, audio {lv:.2f} dBFS (expected {TONE_DB + g:.2f})")
            tc = rec.first_cross(t0, (prev + lv) / 2, lv > prev)
            if tc:
                lat.append((tc - t0) * 1000)
            prev = lv
        if lat:
            print(f"        click -> audio change at Stream Mic, as a recording app receives it: "
                  f"{', '.join(f'{v:.0f}' for v in lat)} ms")
        check(bool(lat) and max(lat) < 120, f"the audio follows a click within 120 ms (max {max(lat) if lat else 0:.0f} ms)")

        print("== drag")
        thumb = round(x0 + 0.7 * (x1 - x0))
        e0 = len(gui.edits)
        xdo("mousemove", "--window", win, thumb, y)
        xdo("mousedown", 1)
        steps, dx = 30, -6
        for i in range(1, steps + 1):
            xdo("mousemove", "--window", win, thumb + i * dx, y)
            time.sleep(0.015)
        n0 = len(gui.released)
        xdo("mouseup", 1)
        h.wait_for(lambda: len(gui.released) > n0, timeout=2)
        edits = len(gui.edits) - e0
        r = gui.released[-1]
        check(edits >= steps - 2, f"drag: {steps} mouse moves -> {edits} edits sent to the engine")
        end_x = thumb + steps * dx
        # the window may not sit at the screen origin; compare relative to the track
        check(abs(r[2] - (end_x)) <= 2, f"drag: the thumb ends under the pointer (thumb {r[2]}, pointer {end_x})")
        lv = settle(time.monotonic())
        g = gain_of(r[3])
        check(abs(lv - (TONE_DB + g)) < 0.3, f"drag: slider shows {r[3]}, audio {lv:.2f} dBFS (expected {TONE_DB + g:.2f})")

        print("== fine drag, wheel, keys")
        v_before = r[1]
        thumb = r[2]
        xdo("mousemove", "--window", win, thumb, y)
        xdo("keydown", "shift")
        xdo("mousedown", 1)
        for i in range(1, 11):
            xdo("mousemove", "--window", win, thumb + i * 5, y)
            time.sleep(0.015)
        n0 = len(gui.released)
        xdo("mouseup", 1)
        xdo("keyup", "shift")
        h.wait_for(lambda: len(gui.released) > n0, timeout=2)
        fine = gui.released[-1][1] - v_before
        expect = 0.2 * 50 / (x1 - x0)
        check(abs(fine - expect) < 0.004, f"Shift-drag 50 px moves {fine:.4f} (5x finer: {expect:.4f})")
        e0 = len(gui.edits)
        xdo("click", 4)                                    # wheel up
        time.sleep(0.3)
        xdo("key", "Right", "Right", "Right")
        time.sleep(0.4)
        check(len(gui.edits) - e0 == 4, f"one wheel step + three arrow keys -> {len(gui.edits) - e0} edits")
        fine_db = gain_of(gui.released[-1][3])
        t0 = time.monotonic()
        lv = settle(t0, 1.3)   # also lets the settings auto-save
        step_db = json.loads((work / "config" / "bunnymix" / "state.json").read_text())["strips"][0]["gainDb"]
        check(step_db > fine_db + 0.5 and abs(lv - (TONE_DB + step_db)) < 0.3,
              f"wheel and keys raise the volume {fine_db:+.1f} -> {step_db:+.2f} dB, audio {lv:.2f} dBFS")

        print("== double-click resets")
        t0 = click_at(round(x0 + 0.2 * (x1 - x0)), y, 2)
        lv = settle(t0, 1.0)
        state_db = None
        time.sleep(1.2)
        state_db = json.loads((work / "config" / "bunnymix" / "state.json").read_text())["strips"][0]["gainDb"]
        check(abs(state_db) < 1e-6 and abs(lv - TONE_DB) < 0.3,
              f"double-click: volume {state_db:+.2f} dB, audio {lv:.2f} dBFS")

        print("== balance (Audio Mixer page)")
        n = len(gui.shown)
        if "mixer" in gui.items:
            xdo("mousemove", "--window", win, *gui.items["mixer"], "click", 1)
        h.wait_for(lambda: len(gui.shown) > n and gui.shown[-1] == "mixer", timeout=4)
        bal = "Microphone balance"
        h.wait_for(lambda: bal in gui.sliders, timeout=4)
        check(bal in gui.sliders, f"the Microphone balance slider is on screen {gui.sliders.get(bal)}")
        if bal in gui.sliders:
            b0, b1, by = gui.sliders[bal]
            lb, rb = rec.level(time.monotonic() - 0.4, time.monotonic(), 0), rec.level(time.monotonic() - 0.4, time.monotonic(), 1)
            n0 = len(gui.released)
            t0 = click_at(round(b0 + 0.25 * (b1 - b0)), by)
            time.sleep(0.8)
            r = gui.released[-1] if len(gui.released) > n0 else None
            la, ra = rec.level(t0 + 0.45, t0 + 0.8, 0), rec.level(t0 + 0.45, t0 + 0.8, 1)
            check(bool(r) and abs(r[1] + 0.5) < 0.01, f"click at 25 %: balance {r[1] if r else '?'} ({r[3] if r else ''})")
            check(abs(la - lb) < 0.2 and abs((rb - ra) - 6.02) < 0.3,
                  f"balance L 50: left {lb:.2f} -> {la:.2f} dBFS, right {rb:.2f} -> {ra:.2f} dBFS (about 6 dB lower)")
            t0 = click_at(round(b0 + 0.6 * (b1 - b0)), by, 2)
            time.sleep(0.9)
            la, ra = rec.level(t0 + 0.5, t0 + 0.9, 0), rec.level(t0 + 0.5, t0 + 0.9, 1)
            check(abs(la - ra) < 0.1, f"double-click centres it: left {la:.2f}, right {ra:.2f} dBFS")

        us = [u for _, u in gui.edits]
        if us:
            print(f"        handling one edit (publish to the engine + update every bound control): "
                  f"median {np.median(us):.0f} us, 95th percentile {np.percentile(us, 95):.0f} us, max {max(us)} us "
                  f"over {len(us)} edits")
        check(bool(us) and np.percentile(us, 95) < 8000, "95 % of edits are handled in under 8 ms (half a 60 Hz frame)")
        check(gui.p.poll() is None, "GUI still running")
    finally:
        if rec:
            rec.stop()
        if player:
            player.kill()
        gui.stop()
        xvfb.terminate()
    bad = [line for line in gui.other if "renderer" not in line.lower()]
    check(not bad, f"no QML warnings ({bad[:3]})")
    print(f"\n{len(h.FAILS)} failure(s)")
    return 1 if h.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
