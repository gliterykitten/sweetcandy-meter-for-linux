#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Device unplug / replug test, next to WirePlumber (like a desktop).

A USB mic and a USB headset are "unplugged" (their nodes destroyed) and
"plugged back in" (recreated with the same node name), the way PipeWire sees
a real USB device come and go. Checks:

  1. the engine survives every unplug, and never links a bus into one of its
     own devices while the real device is missing (no feedback loop)
  2. after replugging, the mic (an explicitly chosen device) and the headset
     ("System default") are linked again within a few seconds, and audio
     flows again: the mic's tone reaches the virtual mic B1
  3. 20 fast unplug/replug cycles leave exactly one link per channel, no
     overruns, and no memory growth in the engine

Usage: run_e2e_reconnect.py BUILD_DIR WORK_DIR   (inside pwenv.sh start --wireplumber)
"""
import json
import re
import signal as sig
import subprocess
import sys
import time
from pathlib import Path

import numpy as np
from scipy.io import wavfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import run_e2e_wp as h  # noqa: E402  (shared helpers: dump, links, wait_for, ...)

FS = 48000


def destroy(name):
    n = h.node(h.dump(), name)
    if n:
        subprocess.run(["pw-cli", "destroy", str(n["id"])], capture_output=True)
    return h.wait_for(lambda: h.node(h.dump(), name) is None, timeout=3)


def rss_kb(pid):
    with open(f"/proc/{pid}/status") as f:
        for line in f:
            if line.startswith("VmRSS:"):
                return int(line.split()[1])
    return 0


def last_status(log):
    """Parse the engine's most recent --status block."""
    text = Path(log).read_text()
    blocks = text.split("\n[")
    if len(blocks) < 3:
        return {}
    b = blocks[-2]  # the last block may still be half-written
    res = {"overruns": int(re.search(r"overruns=(\d+)", b).group(1)) if "overruns=" in b else -1}
    for m in re.finditer(r"strip (\d+) .*?in=([\d.]+)", b):
        res[f"strip{m.group(1)}_in"] = float(m.group(2))
    for m in re.finditer(r"bus (\d+) .*?out=([\d.]+)/([\d.]+)", b):
        res[f"bus{m.group(1)}"] = max(float(m.group(2)), float(m.group(3)))
    return res


class Tone:
    """A looping tone played straight into a device's input ports."""

    def __init__(self, work, target):
        self.work, self.target, self.p = work, target, None

    def start(self):
        f = self.work / "tone60.wav"
        if not f.exists():
            t = np.arange(int(60 * FS)) / FS
            x = 0.25 * np.sin(2 * np.pi * 440 * t)
            wavfile.write(f, FS, np.stack([x, x], 1).astype(np.float32))
        self.stop()
        self.p = subprocess.Popen(["pw-cat", "--playback", str(f), "-P",
                                   "{ node.name = tone_src node.autoconnect = false media.role = Test }"],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        h.wait_for(lambda: any(a.startswith("tone_src:") for a, _ in h.links(h.dump())) or
                   h.node(h.dump(), "tone_src"), timeout=3)
        time.sleep(0.3)
        for ch in ("FL", "FR"):
            subprocess.run(["pw-link", f"tone_src:output_{ch}", f"{self.target}:input_{ch}"], capture_output=True)

    def stop(self):
        if self.p:
            self.p.kill()
            self.p.wait()
            self.p = None


def main():
    build, work = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    check = h.check

    d = h.dump()
    if not any(o["info"]["props"].get("application.name") == "WirePlumber" for o in h.objs(d, "Client")):
        print("needs WirePlumber: source tests/e2e/pwenv.sh start --wireplumber")
        return 1

    print("== fake USB devices")
    h.make_device("usb_headset", "Audio/Sink", 1109)
    h.make_device("usb_mic", "Audio/Source/Virtual", 2109)
    h.wait_for(lambda: h.defaults(h.dump()).get("default.audio.sink") == "usb_headset", timeout=4)

    session = {
        "layout": {"hwInputs": 1, "virtualInputs": 1, "aBuses": 1, "bBuses": 1},
        "strips": [{"label": "Mic", "target": "usb_mic", "mono": True, "route": "B1"},
                   {"label": "Desktop", "route": "A1"}],
        "buses": [{"label": "Headphones", "target": "@default"}, {"label": "Stream Mic", "limiter": {"on": False}}],
    }
    cfg = work / "session.json"
    cfg.write_text(json.dumps(session))
    log = work / "engine.log"
    eng = subprocess.Popen([str(build / "bunnymix-engine"), "--config", str(cfg), "--status", "1"],
                           stdout=open(log, "w"), stderr=subprocess.STDOUT)
    tone = Tone(work, "usb_mic")
    mic_link = ("usb_mic:capture_FL", "bunnymix.engine:in_hw1_FL")
    a1_link = ("bunnymix.engine:out_A1_FL", "usb_headset:playback_FL")
    try:
        check(bool(h.wait_for(lambda: mic_link in h.links(h.dump()) and a1_link in h.links(h.dump()), timeout=8)),
              "engine linked the USB mic (HW1) and the USB headset (A1)")
        tone.start()
        time.sleep(2.5)
        st = last_status(log)
        check(st.get("bus2", 0) > 0.1, f"mic tone reaches the virtual mic B1 (peak {st.get('bus2', 0):.3f})")

        print("== unplug the mic")
        tone.stop()
        destroy("usb_mic")
        time.sleep(1.5)
        check(eng.poll() is None, "engine still running")
        check(not any(b.startswith("bunnymix.engine:in_hw1") for a, b in h.links(h.dump())),
              "nothing feeds HW1 while the mic is gone")
        check(a1_link in h.links(h.dump()), "A1 still on the headset")

        print("== plug the mic back in")
        h.make_device("usb_mic", "Audio/Source/Virtual", 2109)
        check(bool(h.wait_for(lambda: mic_link in h.links(h.dump()), timeout=6)), "HW1 re-linked to the mic")
        tone.start()
        time.sleep(2.5)
        st = last_status(log)
        check(st.get("bus2", 0) > 0.1, f"after replug the tone reaches B1 again (peak {st.get('bus2', 0):.3f})")
        tone.stop()

        print("== unplug the headset (A1 = System default)")
        destroy("usb_headset")
        time.sleep(1.5)
        check(eng.poll() is None, "engine still running")
        a1 = sorted({b.split(":")[0] for a, b in h.links(h.dump()) if a.startswith("bunnymix.engine:out_A1")})
        check(not any(t.startswith("bunnymix.") for t in a1), f"A1 does not fall back to a SweetCandy device ({a1})")

        print("== plug the headset back in")
        h.make_device("usb_headset", "Audio/Sink", 1109)
        check(bool(h.wait_for(lambda: a1_link in h.links(h.dump()), timeout=6)), "A1 re-linked to the headset")

        print("== 20 fast replug cycles")
        time.sleep(2)
        rss0, over0 = rss_kb(eng.pid), last_status(log).get("overruns", -1)
        for _ in range(20):
            destroy("usb_headset")
            time.sleep(0.15)
            h.make_device("usb_headset", "Audio/Sink", 1109)
            time.sleep(0.25)
        check(bool(h.wait_for(lambda: a1_link in h.links(h.dump()), timeout=6)), "A1 on the headset after the cycles")
        time.sleep(3)
        L = h.links(h.dump())
        a1fl = [x for x in L if x[0] == "bunnymix.engine:out_A1_FL"]
        check(len(a1fl) == 1, f"exactly one A1 left-channel link ({len(a1fl)})")
        ins = [b for a, b in L if b.startswith("bunnymix.engine:in_")]
        check(len(ins) == len(set(ins)), "every engine input has at most one link")
        rss1, over1 = rss_kb(eng.pid), last_status(log).get("overruns", -1)
        check(eng.poll() is None, "engine still running")
        check(rss1 - rss0 < 2048, f"engine memory after 20 cycles: {rss0 / 1024:.1f} -> {rss1 / 1024:.1f} MB")
        check(over1 == over0, f"no DSP overruns during the cycles ({over0} -> {over1})")
    finally:
        tone.stop()
        eng.send_signal(sig.SIGINT)
        try:
            eng.wait(timeout=5)
        except subprocess.TimeoutExpired:
            eng.kill()
            check(False, "engine exits cleanly on Ctrl+C")
    check(eng.returncode == 0, f"engine exit code {eng.returncode}")
    print(f"\n{len(h.FAILS)} failure(s)")
    return 1 if h.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
