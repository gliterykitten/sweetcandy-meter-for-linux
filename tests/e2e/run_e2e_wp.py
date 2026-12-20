#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""End-to-end test of SweetCandy inside a desktop-like session: PipeWire plus
the WirePlumber session manager, as on CachyOS / Arch.

Needs a private PipeWire with WirePlumber (tests/e2e/pwenv.sh start
--wireplumber). Creates fake hardware the way ALSA devices look to
WirePlumber (an HDMI sink listed first with a low priority, a USB headset sink
and mic with higher priorities), starts bunnymix-engine and checks:

  1. WirePlumber picks real defaults; the engine's "System default" A1 and HW1
     follow them, and WirePlumber adds no links of its own to the engine
  2. an application stream is auto-linked by WirePlumber, and moving it with
     the metadata keys PwEngine::moveStream() writes makes WirePlumber re-link
     it into a SweetCandy virtual input
  3. the moved app's audio comes out of A1 (the headset) through the engine,
     at the right level
  4. after the system default output becomes "SweetCandy Desktop", A1 stays on
     the headset (it used to fall back to the first-listed sink, HDMI)
  5. when the engine exits, its devices and links are gone and WirePlumber
     moves the default back to real hardware

Usage: run_e2e_wp.py BUILD_DIR WORK_DIR
"""
import json
import os
import signal as sig
import subprocess
import sys
import time
from pathlib import Path

import numpy as np
from scipy.io import wavfile

FS = 48000
FAILS = []


def check(cond, msg):
    print(("  ok    " if cond else "  FAIL  ") + msg)
    if not cond:
        FAILS.append(msg)


def dump():
    # pw-dump can print a broken document when objects come and go while it
    # runs (seen during fast unplug/replug); just take another snapshot.
    for _ in range(5):
        out = subprocess.run(["pw-dump"], capture_output=True, text=True).stdout
        try:
            return json.loads(out) if out.strip() else []
        except json.JSONDecodeError:
            time.sleep(0.05)
    return json.loads(out)


def objs(d, kind):
    return [o for o in d if o.get("type", "").endswith(kind) and o.get("info")]


def node(d, name):
    for o in objs(d, "Node"):
        if o["info"]["props"].get("node.name") == name:
            return o
    return None


def wait_for(fn, timeout=5.0, step=0.1):
    t0 = time.time()
    while time.time() - t0 < timeout:
        v = fn()
        if v:
            return v
        time.sleep(step)
    return fn()


def links(d):
    """Set of ("node:port", "node:port") pairs."""
    names = {o["id"]: o["info"]["props"].get("node.name", "?") for o in objs(d, "Node")}
    ports = {o["id"]: o["info"]["props"].get("port.name", "?") for o in objs(d, "Port")}
    res = set()
    for o in objs(d, "Link"):
        i = o["info"]
        res.add((f"{names.get(i['output-node-id'], '?')}:{ports.get(i['output-port-id'], '?')}",
                 f"{names.get(i['input-node-id'], '?')}:{ports.get(i['input-port-id'], '?')}"))
    return res


def linked_targets(d, src_node):
    return sorted({b.split(":")[0] for a, b in links(d) if a.startswith(src_node + ":")})


def defaults(d):
    res = {}
    for o in d:
        if o.get("type", "").endswith("Metadata") and o.get("props", {}).get("metadata.name") == "default":
            for e in o.get("metadata", []):
                v = e.get("value")
                res[e.get("key")] = v.get("name") if isinstance(v, dict) else v
    return res


def make_device(name, media_class, priority):
    subprocess.run(["pw-cli", "create-node", "adapter",
                    f"{{ factory.name=support.null-audio-sink node.name={name} node.description={name} "
                    f"media.class={media_class} audio.position=[FL,FR] object.linger=true "
                    f"priority.session={priority} priority.driver={priority} }}"],
                   capture_output=True)


def finish(p, what, timeout=10):
    """Wait for a player; a stream nobody links never finishes, so report it."""
    try:
        p.wait(timeout=timeout)
    except subprocess.TimeoutExpired:
        p.kill()
        check(False, f"{what} finished playing (it stalled: nothing consumed its audio)")


def tone_level_db(x, f):
    n = np.arange(len(x))
    c = np.dot(x, np.cos(2 * np.pi * f * n / FS)) * 2 / len(x)
    s = np.dot(x, np.sin(2 * np.pi * f * n / FS)) * 2 / len(x)
    return 20 * np.log10(np.hypot(c, s) + 1e-12)


def main():
    build, work = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    work.mkdir(parents=True, exist_ok=True)

    print("== session manager")
    d = dump()
    wp = any(o["info"]["props"].get("application.name") == "WirePlumber" for o in objs(d, "Client"))
    check(wp, "WirePlumber is running")
    if not wp:
        print("\n(start the private PipeWire with: source tests/e2e/pwenv.sh start --wireplumber)")
        return 1

    print("== fake hardware (HDMI listed first, headset preferred)")
    make_device("fake_hdmi", "Audio/Sink", 696)
    make_device("fake_headset", "Audio/Sink", 1109)
    make_device("fake_headset_mic", "Audio/Source/Virtual", 2109)
    ready = wait_for(lambda: defaults(dump()).get("default.audio.sink") == "fake_headset"
                     and defaults(dump()).get("default.audio.source") == "fake_headset_mic")
    df = defaults(dump())
    check(bool(ready), f"WirePlumber defaults: sink={df.get('default.audio.sink')} source={df.get('default.audio.source')}")
    hdmi, headset = node(dump(), "fake_hdmi"), node(dump(), "fake_headset")
    check(hdmi and headset and hdmi["id"] < headset["id"], "HDMI has the lower node id (listed first)")

    session = {
        "layout": {"hwInputs": 1, "virtualInputs": 3, "aBuses": 1, "bBuses": 3},
        "strips": [{"label": "Mic", "target": "@default", "mono": True, "route": "B1,B2"},
                   {"label": "Desktop", "route": "A1,B3"},
                   {"label": "Music", "route": "A1,B3", "gainDb": 0.0},
                   {"label": "Chat", "route": "A1"}],
        "buses": [{"label": "Headphones", "target": "@default"}],
    }
    cfg = work / "session.json"
    cfg.write_text(json.dumps(session))
    eng_log = open(work / "engine.log", "w")
    eng = subprocess.Popen([str(build / "bunnymix-engine"), "--config", str(cfg), "--status", "1"],
                           stdout=eng_log, stderr=subprocess.STDOUT)
    players = []
    try:
        print("== engine next to WirePlumber")
        ok = wait_for(lambda: ("bunnymix.engine:out_A1_FL", "fake_headset:playback_FL") in links(dump()), timeout=6)
        check(bool(ok), "A1 'System default' -> the headset WirePlumber chose")
        L = links(dump())
        check(("fake_headset_mic:capture_FL", "bunnymix.engine:in_hw1_FL") in L
              and ("fake_headset_mic:capture_FR", "bunnymix.engine:in_hw1_FR") in L,
              "HW1 'System default' -> the headset mic, both channels")
        for p in ("bunnymix.vin1:playback_FL", "bunnymix.vin2:monitor_FR", "bunnymix.vmic1:capture_FL"):
            check(any(p in a or p in b for a, b in L) or p.split(":")[0] in
                  {o["info"]["props"].get("node.name") for o in objs(dump(), "Node")}, f"{p.split(':')[0]} exists")
        eng_in = [b for a, b in L if b.startswith("bunnymix.engine:in_")]
        check(len(eng_in) == len(set(eng_in)), f"every engine input has exactly one link ({len(eng_in)} links)")
        check(not any(a.startswith("bunnymix.engine:out_A") and b.startswith("bunnymix.") for a, b in L),
              "no A bus feeds a SweetCandy device (no feedback loop)")

        print("== an app, auto-linked by WirePlumber, moved into SweetCandy Music")
        t = np.arange(int(4.0 * FS)) / FS
        tone = 0.25 * np.sin(2 * np.pi * 997 * t)  # -12 dBFS
        wavfile.write(work / "tone.wav", FS, np.stack([tone, tone], 1).astype(np.float32))
        # Silent warm-up so the move happens before the tone starts.
        quiet = np.zeros((int(1.0 * FS), 2), np.float32)
        wavfile.write(work / "quiet.wav", FS, quiet)
        app = subprocess.Popen(["pw-cat", "--playback", str(work / "quiet.wav"), "-P",
                                "{ node.name = fake_browser application.name = FakeBrowser }"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        players.append(app)
        auto = wait_for(lambda: linked_targets(dump(), "fake_browser"), timeout=4)
        check(auto == ["fake_headset"], f"WirePlumber auto-linked the app to {auto}")

        d = dump()
        a, music = node(d, "fake_browser"), node(d, "bunnymix.vin2")
        if a and music:
            # Exactly what PwEngine::moveStream() writes (same as pipewire-pulse's move).
            serial = str(music["info"]["props"]["object.serial"])
            subprocess.run(["pw-metadata", str(a["id"]), "target.object", serial, "Spa:Id"], capture_output=True)
            subprocess.run(["pw-metadata", str(a["id"]), "target.node", str(music["id"]), "Spa:Id"], capture_output=True)
        moved = wait_for(lambda: linked_targets(dump(), "fake_browser") == ["bunnymix.vin2"], timeout=4)
        check(bool(moved), f"after the move the app feeds {linked_targets(dump(), 'fake_browser')}")
        finish(app, "first app")

        print("== the moved app is heard on A1 through the engine")
        rec = subprocess.Popen(["pw-record", "--target", "0", "--rate", "48000", "--channels", "2", "--format", "f32",
                                "-P", "{ node.name = rec_headset }", str(work / "rec_headset.wav")],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        players.append(rec)
        wait_for(lambda: node(dump(), "rec_headset"), timeout=3)
        for ch in ("FL", "FR"):
            subprocess.run(["pw-link", f"fake_headset:monitor_{ch}", f"rec_headset:input_{ch}"], capture_output=True)
        # Same app identity again: WirePlumber remembers the move for it
        # (restore-stream, keyed by media.role, then application.name), the way a
        # browser keeps its device between tabs.
        app2 = subprocess.Popen(["pw-cat", "--playback", str(work / "tone.wav"), "-P",
                                 "{ node.name = fake_browser application.name = FakeBrowser }"],
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        players.append(app2)
        where = wait_for(lambda: linked_targets(dump(), "fake_browser"), timeout=4)
        if where != ["bunnymix.vin2"]:
            # Older WirePlumber without stream restore: move it like the first one.
            d = dump()
            a2 = node(d, "fake_browser")
            if a2 and music:
                subprocess.run(["pw-metadata", str(a2["id"]), "target.object", serial, "Spa:Id"], capture_output=True)
                subprocess.run(["pw-metadata", str(a2["id"]), "target.node", str(music["id"]), "Spa:Id"],
                               capture_output=True)
            where = wait_for(lambda: linked_targets(dump(), "fake_browser") == ["bunnymix.vin2"], timeout=4) and \
                ["bunnymix.vin2"]
        print(f"  info  second app instance plays into {where}")
        finish(app2, "second app")
        time.sleep(0.3)
        rec.send_signal(sig.SIGINT)
        rec.wait(timeout=5)
        _, x = wavfile.read(work / "rec_headset.wav")
        x = x.astype(np.float64)[:, 0]
        loud = np.abs(x) > 0.05
        if loud.sum() > FS:
            i0, i1 = np.argmax(loud), len(loud) - np.argmax(loud[::-1])
            seg = x[i0 + FS // 2:i1 - FS // 2]
            # Median over 200 ms blocks: if WirePlumber moves the stream while it
            # plays, the short gap of the move must not pull the level down.
            blk = FS // 5
            lvls = [tone_level_db(seg[k:k + blk], 997) for k in range(0, len(seg) - blk + 1, blk)]
            lvl = float(np.median(lvls)) if lvls else tone_level_db(seg, 997)
            check(abs(lvl + 12.04) < 0.5, f"tone on the headset at {lvl:.2f} dBFS (want -12.04)")
        else:
            check(False, "tone reached the headset through SweetCandy Music -> A1")

        print("== system default output = SweetCandy Desktop")
        vin1 = node(dump(), "bunnymix.vin1")
        subprocess.run(["wpctl", "set-default", str(vin1["id"]) if vin1 else "0"], capture_output=True)
        wait_for(lambda: defaults(dump()).get("default.audio.sink") == "bunnymix.vin1", timeout=4)
        check(defaults(dump()).get("default.audio.sink") == "bunnymix.vin1", "WirePlumber default sink is SweetCandy Desktop")
        time.sleep(1.0)
        a1 = sorted({b.split(":")[0] for a_, b in links(dump()) if a_.startswith("bunnymix.engine:out_A1")})
        check(a1 == ["fake_headset"], f"A1 'System default' stays on the headset (got {a1})")
        # A different media.role: WirePlumber remembers devices per role first
        # (pw-cat streams are role "Music", which was moved to SweetCandy Music
        # above), so this is an app it has never seen.
        app3 = subprocess.Popen(["pw-cat", "--playback", str(work / "quiet.wav"), "-P",
                                 "{ node.name = fake_player application.name = FakePlayer media.role = Game }"],
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        players.append(app3)
        new_app = wait_for(lambda: linked_targets(dump(), "fake_player"), timeout=4)
        check(new_app == ["bunnymix.vin1"], f"a new app now plays into {new_app}")
        finish(app3, "new app")
    finally:
        for p in players:
            if p.poll() is None:
                p.kill()
        eng.send_signal(sig.SIGINT)
        eng.wait(timeout=5)
        eng_log.close()

    print("== engine stopped")
    time.sleep(1.0)
    d = dump()
    left = [o["info"]["props"].get("node.name") for o in objs(d, "Node")
            if str(o["info"]["props"].get("node.name", "")).startswith("bunnymix.")]
    check(not left, f"no SweetCandy nodes left ({left})")
    check(not any("bunnymix." in a or "bunnymix." in b for a, b in links(d)), "no SweetCandy links left")
    back = wait_for(lambda: defaults(dump()).get("default.audio.sink") == "fake_headset", timeout=4)
    check(bool(back), f"WirePlumber moved the default back to {defaults(dump()).get('default.audio.sink')}")

    log = (work / "engine.log").read_text()
    status = [l for l in log.splitlines() if " dsp=" in l]
    if status:
        over = int(status[-1].split("overruns=")[1].split()[0])
        check(over <= 2, f"{over} cycles over budget")
    print(f"\n{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
