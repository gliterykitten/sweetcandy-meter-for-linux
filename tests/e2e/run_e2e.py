#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""End-to-end test of the SweetCandy engine against a real PipeWire daemon.

Needs a running PipeWire (tests/e2e/pwenv.sh starts a private one). Creates
fake "hardware" (a speaker sink and a USB-mic source), starts
bunnymix-engine with a known session, plays real audio into the virtual
devices with pw-cat, records the virtual microphones / speakers, and checks:

  1. virtual devices exist and are linked automatically
  2. Desktop (virtual input 1) -> A1 speakers + B3 stream mix, at the right level
  3. routing isolation: desktop audio never reaches the mic buses B1/B2
  4. mic (hardware input 1) -> processed voice on B1 and B2, denoised
  5. "@default" output falls back to a real sink, never a SweetCandy node
  6. DSP load / overruns reported by the engine

Usage: run_e2e.py BUILD_DIR WORK_DIR
"""
import json
import os
import signal as sig
import subprocess
import sys
import time
from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

FS = 48000
FAILS = []


def check(cond, msg):
    print(("  ok    " if cond else "  FAIL  ") + msg)
    if not cond:
        FAILS.append(msg)


def sh(*args, **kw):
    return subprocess.run(list(args), check=True, capture_output=True, text=True, **kw).stdout


def node_id(name):
    for o in json.loads(sh("pw-dump")):
        if o.get("type") == "PipeWire:Interface:Node" and \
                o.get("info", {}).get("props", {}).get("node.name") == name:
            return o["id"]
    return None


PORT_CONFIG = ("{{ direction: {d}, mode: dsp, monitor: {m}, format: {{ mediaType: audio, mediaSubtype: raw, "
               "format: F32P, rate: 48000, channels: 2, position: [ FL, FR ] }} }}")


def configure_ports(name, direction, monitor=False, timeout=5.0):
    """What a session manager (WirePlumber) would do: give the node DSP ports."""
    t0 = time.time()
    nid = node_id(name)
    while nid is None and time.time() - t0 < timeout:
        time.sleep(0.1)
        nid = node_id(name)
    sh("pw-cli", "set-param", str(nid), "PortConfig",
       PORT_CONFIG.format(d=direction, m="true" if monitor else "false"))
    return nid


def make_fake(name, media_class):
    if node_id(name) is None:
        sh("pw-cli", "create-node", "adapter",
           f"{{ factory.name=support.null-audio-sink node.name={name} node.description={name} "
           f"media.class={media_class} audio.position=[FL,FR] object.linger=true }}")
        time.sleep(0.3)
    return configure_ports(name, "Input", monitor=True)


def links():
    out = sh("pw-link", "-l")
    pairs, src = set(), None
    for line in out.splitlines():
        if not line.startswith(" "):
            src = line.strip()
        elif "|->" in line:
            pairs.add((src, line.split("|->")[1].strip()))
    return pairs


def link(a, b):
    subprocess.run(["pw-link", a, b], capture_output=True)


def wait_ports(prefix, timeout=5.0):
    t0 = time.time()
    while time.time() - t0 < timeout:
        if prefix in sh("pw-link", "-io"):
            return True
        time.sleep(0.1)
    return False


def play(path, name):
    p = subprocess.Popen(["pw-cat", "--playback", str(path), "-P", f"{{ node.name = {name} }}"],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    configure_ports(name, "Output")
    wait_ports(f"{name}:output_")
    return p


def record(path, name):
    p = subprocess.Popen(["pw-cat", "--record", str(path), "--rate", "48000", "--channels", "2",
                          "--format", "f32", "-P", f"{{ node.name = {name} }}"],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    configure_ports(name, "Input")
    wait_ports(f"{name}:input_")
    return p


def stop(p):
    p.send_signal(sig.SIGINT)
    try:
        p.wait(timeout=3)
    except subprocess.TimeoutExpired:
        p.kill()


def load(path):
    sr, x = wavfile.read(path)
    x = x.astype(np.float64)
    return x if x.ndim == 2 else x[:, None]


def _find_exact(x, lo, hi, seg):
    """Start positions p in [lo, hi] where x[p:p+len(seg)] equals seg."""
    lo, hi = max(lo, 0), min(hi, len(x) - len(seg))
    if hi < lo:
        return []
    k = int(np.argmax(np.abs(seg)))           # anchor on the loudest sample: few candidates
    win = x[lo + k:hi + k + 1]
    cand = np.nonzero(np.abs(win - seg[k]) < 1e-6)[0] + lo
    return [int(p) for p in cand if np.max(np.abs(x[p:p + len(seg)] - seg)) < 1e-6]


def compare_across_dropouts(a, b, max_shift=4096, probe=2048, max_glitch=1024):
    """Max |a-b| over two recordings of the same signal, tolerating recorder
    dropouts: without real-time scheduling a pw-cat recorder occasionally
    misses a graph cycle, so one file loses a quantum and everything after it
    is shifted. At each mismatch, find where the next `probe` samples of `a`
    appear in `b` (within +-max_shift) and continue from there.

    Returns (max diff over the compared samples, dropout times, glitch times),
    times in seconds. A dropout is a pure shift. A glitch is a short stretch
    (at most `max_glitch` samples) that matches nowhere before the two match
    again, possibly shifted: what the recorders get when the engine itself
    misses a cycle (an overrun). The caller must only accept glitches if the
    engine reported overruns."""
    i = j = 0
    drops, glitches = [], []
    worst = 0.0
    while i < len(a) and j < len(b):
        m = min(len(a) - i, len(b) - j)
        d = np.abs(a[i:i + m] - b[j:j + m])
        bad = np.nonzero(d > 1e-6)[0]
        if len(bad) == 0:
            worst = max(worst, float(d.max()) if m else 0.0)
            break
        k = int(bad[0])
        worst = max(worst, float(d[:k].max()) if k else 0.0)
        i, j = i + k, j + k
        if len(drops) + len(glitches) >= 10:
            return float(np.max(d)), drops, glitches
        found = None
        for g in range(0, max_glitch + 1, 32):
            sa, sb = a[i + g:i + g + probe], b[j + g:j + g + probe]
            if min(len(sa), len(sb)) < probe // 2:
                break
            # where a continues in b (a has extra / b lost samples), and the reverse
            hb = [p for p in _find_exact(b, j + g - max_shift, j + g + max_shift, sa) if p != j + g]
            ha = [p for p in _find_exact(a, i + g - max_shift, i + g + max_shift, sb) if p != i + g]
            if g > 0 and np.max(np.abs(sa[:len(sb)] - sb[:len(sa)])) < 1e-6:
                found = (g, i + g, j + g)                      # pure substitution
            elif hb or ha:
                pb = min(hb, key=lambda p: abs(p - (j + g))) if hb else None
                pa = min(ha, key=lambda p: abs(p - (i + g))) if ha else None
                if pa is None or (pb is not None and abs(pb - j - g) <= abs(pa - i - g)):
                    found = (g, i + g, pb)
                else:
                    found = (g, pa, j + g)
            if found:
                break
        if found is None:
            return float(np.max(d)), drops, glitches  # a real difference, not a dropout
        (glitches if found[0] else drops).append(i / FS)
        _, i, j = found
    return worst, drops, glitches


def tone_level_db(x, f):
    """Level of a pure tone at frequency f (Goertzel-style projection), dBFS peak."""
    n = np.arange(len(x))
    c = np.dot(x, np.cos(2 * np.pi * f * n / FS)) * 2 / len(x)
    s = np.dot(x, np.sin(2 * np.pi * f * n / FS)) * 2 / len(x)
    return 20 * np.log10(np.hypot(c, s) + 1e-12)


def rms_db(x):
    return 20 * np.log10(np.sqrt(np.mean(np.square(x))) + 1e-12)


def main():
    build, work = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    mic_glitches, mic_identical, diff = None, False, 0.0  # set by the microphone chain checks
    print("== fake hardware")
    make_fake("fake_speakers", "Audio/Sink")
    make_fake("fake_usb_mic", "Audio/Source/Virtual")

    # Session: mic on HW1 = fake_usb_mic (full default chain), A1 = "@default".
    session = {
        "layout": {"hwInputs": 2, "virtualInputs": 3, "aBuses": 2, "bBuses": 3},
        "strips": [
            {"label": "Mic", "target": "fake_usb_mic", "mono": True, "route": "B1,B2"},
            {"label": "Line", "target": ""},
            {"label": "Desktop", "route": "A1,B3"},
            {"label": "Music", "route": "A1,B3", "gainDb": -6.0},
            {"label": "Chat", "route": "A1"},
        ],
        "buses": [{"label": "Speakers", "target": "@default"}, {"label": "Out 2", "target": ""}],
    }
    cfg = work / "session.json"
    cfg.write_text(json.dumps(session))
    # Strips not listed keep layout defaults; the mic strip keeps the default voice chain.
    eng_log = open(work / "engine.log", "w")
    eng = subprocess.Popen([str(build / "bunnymix-engine"), "--config", str(cfg), "--status", "1"],
                           stdout=eng_log, stderr=subprocess.STDOUT)
    time.sleep(1.5)
    try:
        print("== virtual devices and links")
        ports = sh("pw-link", "-io")
        for p in ("bunnymix.vin1:playback_FL", "bunnymix.vin3:playback_FR",
                  "bunnymix.vmic1:capture_FL", "bunnymix.vmic3:capture_FR"):
            check(p in ports, f"port {p} exists")
        L = links()
        check(("bunnymix.vin1:monitor_FL", "bunnymix.engine:in_v1_FL") in L, "Desktop sink -> engine")
        check(("fake_usb_mic:capture_FL", "bunnymix.engine:in_hw1_FL") in L, "USB mic -> engine HW1")
        check(("bunnymix.engine:out_A1_FL", "fake_speakers:playback_FL") in L,
              "A1 '@default' fell back to a real sink (fake_speakers)")
        check(("bunnymix.engine:out_B1_FR", "bunnymix.vmic1:input_FR") in L, "B1 -> Stream Mic")
        check(not any(b.startswith("bunnymix.v") and a.startswith("bunnymix.engine:out_A") for a, b in L),
              "no A-bus is linked into a SweetCandy device (no feedback loop)")

        # Test material.
        t = np.arange(int(3.0 * FS)) / FS
        tone = 0.25 * np.sin(2 * np.pi * 997 * t)                       # -12 dBFS
        wavfile.write(work / "tone.wav", FS, np.stack([tone, tone], 1).astype(np.float32))
        qual = work / "qual"
        subprocess.run([sys.executable, str(Path(__file__).parent.parent / "quality" / "denoise_eval.py"),
                        str(build), str(qual)], check=True, capture_output=True)
        _, noisy = wavfile.read(qual / "noisy.wav")
        wavfile.write(work / "noisy_st.wav", FS, np.stack([noisy, noisy], 1).astype(np.float32))

        print("== desktop audio routing")
        recs = {}
        for name, src in (("rec_a1", "fake_speakers:monitor"), ("rec_b1", "bunnymix.vmic1:capture"),
                          ("rec_b3", "bunnymix.vmic3:capture")):
            recs[name] = record(work / f"{name}.wav", name)
            link(f"{src}_FL", f"{name}:input_FL")
            link(f"{src}_FR", f"{name}:input_FR")
        pl = play(work / "tone.wav", "play_desktop")
        link("play_desktop:output_FL", "bunnymix.vin1:playback_FL")
        link("play_desktop:output_FR", "bunnymix.vin1:playback_FR")
        time.sleep(3.6)
        stop(pl)
        for p in recs.values():
            stop(p)
        a1, b1, b3 = (load(work / f"{n}.wav") for n in ("rec_a1", "rec_b1", "rec_b3"))
        seg = lambda x: x[int(0.8 * FS):int(2.2 * FS), 0]  # steady part
        check(abs(tone_level_db(seg(a1), 997) + 12.04) < 0.3, f"A1 speakers: tone at {tone_level_db(seg(a1), 997):.2f} dBFS (want -12.04)")
        check(abs(tone_level_db(seg(b3), 997) + 12.04) < 0.3, f"B3 stream mix: tone at {tone_level_db(seg(b3), 997):.2f} dBFS")
        check(rms_db(b1[:, 0]) < -90, f"B1 mic bus stays silent ({rms_db(b1[:, 0]):.0f} dBFS) — desktop isolated from mic")

        print("== microphone chain")
        recs = {}
        for name, src in (("rec_mic_b1", "bunnymix.vmic1:capture"), ("rec_mic_b2", "bunnymix.vmic2:capture"),
                          ("rec_mic_a1", "fake_speakers:monitor")):
            recs[name] = record(work / f"{name}.wav", name)
            link(f"{src}_FL", f"{name}:input_FL")
            link(f"{src}_FR", f"{name}:input_FR")
        pm = play(work / "noisy_st.wav", "play_mic")
        link("play_mic:output_FL", "fake_usb_mic:input_FL")
        link("play_mic:output_FR", "fake_usb_mic:input_FR")
        dur = len(noisy) / FS
        time.sleep(dur + 0.8)
        stop(pm)
        for p in recs.values():
            stop(p)
        mb1, mb2, ma1 = (load(work / f"{n}.wav") for n in ("rec_mic_b1", "rec_mic_b2", "rec_mic_a1"))
        check(rms_db(mb1[:, 0]) > -40, f"B1 carries the voice ({rms_db(mb1[:, 0]):.1f} dBFS RMS)")
        # The two recorders started at different moments: align, then compare.
        a, b = mb1[:, 0], mb2[:, 0]
        n = min(len(a), len(b))
        xc = signal.fftconvolve(a[:n], b[:n][::-1], mode="full")
        lag = int(np.argmax(xc)) - (n - 1)
        a2, b2 = (a[lag:], b) if lag >= 0 else (a, b[-lag:])
        diff, drops, mic_glitches = compare_across_dropouts(a2, b2)
        if drops:
            print(f"  info  {len(drops)} recorder dropout(s) at {', '.join(f'{t:.2f}s' for t in drops)} "
                  "(test recorder missed a cycle; re-aligned after each)")
        if mic_glitches:
            print(f"  info  {len(mic_glitches)} one-cycle glitch(es) at {', '.join(f'{t:.2f}s' for t in mic_glitches)}"
                  " (accepted below only if the engine reported as many overruns)")
        mic_identical = diff < 1e-6 and len(drops) <= 3
        if not mic_glitches:
            check(mic_identical, f"B1 and B2 carry the identical processed mic (max diff {diff:.1e})")
        check(rms_db(ma1[:, 0]) < -90, "mic not monitored on A1 (not routed there)")
        check(np.max(np.abs(mb1)) <= 10 ** (-1 / 20) + 1e-4, f"bus limiter holds -1 dBFS (peak {20*np.log10(np.max(np.abs(mb1))):.2f})")
        # Noise in speech pauses, live engine vs. the input: align the recording
        # to the source, then use the clean-speech pause mask.
        _, clean = wavfile.read(qual / "clean.wav")
        clean = clean.astype(np.float64)
        rec = mb1[:, 0]
        xc = signal.fftconvolve(rec, noisy[::-1].astype(np.float64), mode="full")
        lag = int(np.argmax(np.abs(xc))) - (len(noisy) - 1)
        if lag < 0 or lag + len(noisy) > len(rec):
            check(False, f"could not align the B1 recording (lag {lag})")
        else:
            out = rec[lag:lag + len(noisy)]
            fr = 960
            nfr = len(clean) // fr
            e = np.array([rms_db(clean[i * fr:(i + 1) * fr]) for i in range(nfr)])
            pause = np.repeat(e < -60, fr)
            talk = np.repeat(e > -35, fr)
            red = rms_db(out[:nfr * fr][pause]) - rms_db(noisy[:nfr * fr][pause])
            gain = rms_db(out[:nfr * fr][talk]) - rms_db(clean[:nfr * fr][talk])
            check(red < -15, f"live chain: background in pauses reduced by {-red:.1f} dB "
                             f"(voice level {gain:+.1f} dB incl. compressor make-up), alignment lag {lag}")
    finally:
        eng.send_signal(sig.SIGINT)
        eng.wait(timeout=5)
        eng_log.close()

    log = (work / "engine.log").read_text()
    status = [l for l in log.splitlines() if " dsp=" in l]
    if mic_glitches:
        over_total = int(status[-1].split("overruns=")[1].split()[0]) if status else 0
        check(mic_identical and len(mic_glitches) <= over_total,
              f"B1 and B2 carry the identical processed mic apart from {len(mic_glitches)} glitch(es) "
              f"where the engine missed a cycle ({over_total} overrun(s) reported; max diff elsewhere {diff:.1e})")
    print("== engine status (last):", status[-1].strip() if status else "none")
    if status:
        dsp = float(status[-1].split("dsp=")[1].split("%")[0])
        over = int(status[-1].split("overruns=")[1].split()[0])
        check(dsp < 50.0, f"DSP load {dsp:.1f}% of the cycle")
        peaks = [float(l.split("peak=")[1].split("%")[0]) for l in status]
        print(f"  info  worst single cycle per second: max {max(peaks):.1f}%, median {sorted(peaks)[len(peaks)//2]:.1f}% of budget")
        # Without real-time scheduling (containers/CI) the OS can pre-empt the
        # audio thread now and then; allow a couple of those, not a pattern.
        check(over <= 2, f"{over} cycles over budget in {len(status)} s")
    print(f"\n{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
