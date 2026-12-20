#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""End-to-end test of SweetCandy running in the background, on a Wayland desktop
(sway, headless) with PipeWire + WirePlumber and a system tray:

  1. SweetCandy Microphone (bunnymix.vmic1) exists and becomes the system's
     default input; WirePlumber saves that choice
  2. no feedback: SweetCandy's own Microphone channel still records the real mic,
     never a SweetCandy device
  3. the tray icon registers with the StatusNotifierWatcher and its menu
     reads Show / Hide / Start with System / Quit
  4. closing the window the way Hyprland's killactive does (a close request,
     here `swaymsg kill`) hides it: the process, the devices and the default
     stay; the tray icon and starting SweetCandy again bring the window back
  5. "Start with System" writes and removes the autostart entry
  6. a restarted WirePlumber and a restarted PipeWire are recovered without
     touching SweetCandy (removing a linked device with pw-cli destroy is not
     tested: PipeWire 1.0.5's daemon aborts on it)
  7. Quit from the tray ends SweetCandy; apps fall back to the real mic, and the
     saved default brings SweetCandy Microphone back on the next start

Needs: a private PipeWire with WirePlumber (tests/e2e/pwenv.sh start
--wireplumber), sway, gdbus and the Python package dbus-next (for a stand-in
tray host). Usage: run_e2e_background.py BUILD_DIR WORK_DIR
"""
import asyncio
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

FAILS = []
MIC = "bunnymix.vmic1"


def check(cond, msg):
    print(("  ok    " if cond else "  FAIL  ") + msg)
    if not cond:
        FAILS.append(msg)
    return cond


def wait_for(fn, timeout=8.0, step=0.1):
    t0 = time.time()
    while time.time() - t0 < timeout:
        v = fn()
        if v:
            return v
        time.sleep(step)
    return fn()


def dump():
    for _ in range(5):
        out = subprocess.run(["pw-dump"], capture_output=True, text=True).stdout
        try:
            return json.loads(out) if out.strip() else []
        except json.JSONDecodeError:
            time.sleep(0.05)
    return []


def objs(d, kind):
    return [o for o in d if o.get("type", "").endswith(kind) and o.get("info")]


def node(d, name):
    for o in objs(d, "Node"):
        if o["info"]["props"].get("node.name") == name:
            return o
    return None


def defaults(d):
    res = {}
    for o in d:
        if o.get("type", "").endswith("Metadata") and o.get("props", {}).get("metadata.name") == "default":
            for e in o.get("metadata", []):
                v = e.get("value")
                res[e.get("key")] = v.get("name") if isinstance(v, dict) else v
    return res


def links(d):
    names = {o["id"]: o["info"]["props"].get("node.name", "?") for o in objs(d, "Node")}
    ports = {o["id"]: o["info"]["props"].get("port.name", "?") for o in objs(d, "Port")}
    return {(f"{names.get(o['info']['output-node-id'], '?')}:{ports.get(o['info']['output-port-id'], '?')}",
             f"{names.get(o['info']['input-node-id'], '?')}:{ports.get(o['info']['input-port-id'], '?')}")
            for o in objs(d, "Link")}


def default_source():
    return defaults(dump()).get("default.audio.source")


def make_device(name, media_class, priority):
    subprocess.run(["pw-cli", "create-node", "adapter",
                    f"{{ factory.name=support.null-audio-sink node.name={name} node.description={name} "
                    f"media.class={media_class} audio.position=[FL,FR] object.linger=true "
                    f"priority.session={priority} priority.driver={priority} }}"], capture_output=True)


def fake_hardware():
    make_device("fake_headset", "Audio/Sink", 1109)
    make_device("fake_mic", "Audio/Source/Virtual", 2109)


# ---------------------------------------------------------------- tray host
class Watcher:
    """A stand-in for waybar's tray: owns org.kde.StatusNotifierWatcher."""

    def __init__(self):
        self.items = []
        self.ready = threading.Event()
        threading.Thread(target=self._run, daemon=True).start()
        self.ready.wait(5)

    def _run(self):
        from dbus_next.aio import MessageBus
        from dbus_next.service import ServiceInterface, method, dbus_property, PropertyAccess

        outer = self

        class Iface(ServiceInterface):
            def __init__(self):
                super().__init__("org.kde.StatusNotifierWatcher")

            @method()
            def RegisterStatusNotifierItem(self, service: "s"):
                outer.items.append(service)

            @method()
            def RegisterStatusNotifierHost(self, service: "s"):
                pass

            @dbus_property(access=PropertyAccess.READ)
            def RegisteredStatusNotifierItems(self) -> "as":
                return outer.items

            @dbus_property(access=PropertyAccess.READ)
            def IsStatusNotifierHostRegistered(self) -> "b":
                return True

            @dbus_property(access=PropertyAccess.READ)
            def ProtocolVersion(self) -> "i":
                return 0

        async def main():
            bus = await MessageBus().connect()
            bus.export("/StatusNotifierWatcher", Iface())
            await bus.request_name("org.kde.StatusNotifierWatcher")
            self.ready.set()
            await asyncio.Future()

        asyncio.run(main())


def gdbus(dest, path, method, *args):
    r = subprocess.run(["gdbus", "call", "--session", "-d", dest, "-o", path, "-m", method, "--", *args],
                       capture_output=True, text=True, timeout=10)
    return r.stdout if r.returncode == 0 else ""


# ---------------------------------------------------------------- sway
def sway_tree():
    r = subprocess.run(["swaymsg", "-t", "get_tree"], capture_output=True, text=True)
    try:
        return json.loads(r.stdout)
    except json.JSONDecodeError:
        return {}


def sweetcandy_window():
    def walk(n):
        if n.get("app_id") == "sweetcandy":
            return n
        for c in n.get("nodes", []) + n.get("floating_nodes", []):
            w = walk(c)
            if w:
                return w
        return None
    return walk(sway_tree())


def restart_daemons(pwenv, which):
    """Stop our private pipewire and/or wireplumber and start them again."""
    pids = Path(pwenv, "pids")
    for line in pids.read_text().split():
        try:
            comm = Path(f"/proc/{line}/comm").read_text().strip()
        except OSError:
            continue
        if comm in which:
            subprocess.run(["kill", line])
    time.sleep(1.0)
    with pids.open("a") as f:
        if "pipewire" in which:
            p = subprocess.Popen(["pipewire"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            f.write(f"{p.pid}\n")
            wait_for(lambda: Path(os.environ["XDG_RUNTIME_DIR"], "pipewire-0").exists(), 5)
            time.sleep(0.5)
        if "wireplumber" in which:
            p = subprocess.Popen(["wireplumber"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            f.write(f"{p.pid}\n")
            Path(pwenv, "wireplumber.pid").write_text(f"{p.pid}\n")


def cpu_seconds(pid):
    f = Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()
    return (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK")


def rss_mb(pid):
    for line in Path(f"/proc/{pid}/status").read_text().splitlines():
        if line.startswith("VmRSS:"):
            return int(line.split()[1]) / 1024
    return 0


def main():
    build, work = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    try:
        import dbus_next  # noqa: F401
    except ImportError:
        print("skipped: the Python package dbus-next is not installed")
        return 0
    if not shutil.which("sway"):
        print("skipped: sway is not installed")
        return 0
    pwenv = os.environ.get("BM_PWENV_DIR", "/tmp/bunnymix-pwenv")
    runtime = os.environ["XDG_RUNTIME_DIR"]

    env = dict(os.environ)
    for k in ("DISPLAY", "QT_QPA_PLATFORM", "WAYLAND_DISPLAY"):
        env.pop(k, None)
    env.update(XDG_CONFIG_HOME=str(work / "config"), XDG_DATA_HOME=str(work / "data"),
               XDG_STATE_HOME=str(work / "state"), XDG_SESSION_TYPE="wayland", QT_SCALE_FACTOR="1")
    shutil.rmtree(work / "config", ignore_errors=True)
    shutil.rmtree(work / "data", ignore_errors=True)
    (work / "config/bunnymix").mkdir(parents=True)
    (work / "config/bunnymix/state.json").write_text('{"ui":{"welcomeSeen":true}}')

    print("== real hardware")
    fake_hardware()
    check(wait_for(lambda: default_source() == "fake_mic"), "WirePlumber picks the real mic as the default input")

    watcher = Watcher()
    swaycfg = work / "sway.conf"
    swaycfg.write_text("output HEADLESS-1 resolution 1600x1000\n")
    before = set(os.listdir(runtime))
    sway = subprocess.Popen(["sway", "-c", str(swaycfg)], stdout=open(work / "sway.log", "w"), stderr=subprocess.STDOUT,
                            env=dict(env, WLR_BACKENDS="headless", WLR_LIBINPUT_NO_DEVICES="1", WLR_RENDERER="pixman"))
    sock = wait_for(lambda: [s for s in set(os.listdir(runtime)) - before if re.fullmatch(r"wayland-\d+", s)], 8)
    if not check(bool(sock), "sway started"):
        sway.kill()
        return 1
    env["WAYLAND_DISPLAY"] = sock[0]
    os.environ["WAYLAND_DISPLAY"] = sock[0]
    os.environ["SWAYSOCK"] = wait_for(lambda: next((str(Path(runtime, s)) for s in os.listdir(runtime)
                                                    if s.startswith("sway-ipc")), None), 5) or ""
    env["SWAYSOCK"] = os.environ["SWAYSOCK"]

    log = open(work / "sweetcandy.log", "w")
    app = subprocess.Popen([str(build / "bunnymix")], env=env, stdout=log, stderr=subprocess.STDOUT)
    try:
        print("== SweetCandy Microphone")
        mic = wait_for(lambda: node(dump(), MIC), 10)
        check(bool(mic) and mic["info"]["props"].get("node.description") == "SweetCandy Microphone",
              f"{MIC} exists as \"SweetCandy Microphone\"")
        check(wait_for(lambda: default_source() == MIC), "it is the system's default input")
        check(defaults(dump()).get("default.configured.audio.source") == MIC,
              "the choice is saved as the configured default (what WirePlumber keeps across reboots)")
        into_mic = lambda: sorted(a.split(":")[0] for a, b in links(dump()) if b.startswith("bunnymix.engine:in_hw1"))
        got = wait_for(lambda: into_mic() == ["fake_mic", "fake_mic"], 5)
        check(bool(got), f"SweetCandy's Microphone channel records the real mic, not itself: {into_mic()}")
        loops = [(a, b) for a, b in links(dump()) if a.startswith("bunnymix.vmic") and b.startswith("bunnymix.engine")]
        check(not loops, "no SweetCandy mic is fed back into SweetCandy")

        print("== tray")
        check(bool(wait_for(lambda: watcher.items, 5)), f"the icon registered with the tray: {watcher.items}")
        svc = watcher.items[0] if watcher.items else ""
        title = gdbus(svc, "/StatusNotifierItem", "org.freedesktop.DBus.Properties.Get", "org.kde.StatusNotifierItem", "Title")
        check("SweetCandy" in title, "title is SweetCandy")
        pix = gdbus(svc, "/StatusNotifierItem", "org.freedesktop.DBus.Properties.Get", "org.kde.StatusNotifierItem", "IconPixmap")
        check(pix.count("(") >= 6, "the candy icon is sent as pixels (6 sizes)")
        layout = gdbus(svc, "/MenuBar", "com.canonical.dbusmenu.GetLayout", "0", "-1", "[]")
        labels = re.findall(r"'label': <'([^']*)'>", layout)
        check(labels == ["Show SweetCandy", "Hide SweetCandy", "Start with System", "Quit SweetCandy"], f"menu: {labels}")
        check(layout.count("'type': <'separator'>") == 2, "with two separators")

        print("== closing hides (Hyprland's Super+Q sends the same close request)")
        check(bool(wait_for(sweetcandy_window, 5)), "the window is on screen")
        subprocess.run(["swaymsg", "[app_id=sweetcandy]", "kill"], capture_output=True)
        check(wait_for(lambda: sweetcandy_window() is None, 5) is None or sweetcandy_window() is None, "the window is gone")
        time.sleep(1.0)
        check(app.poll() is None, "SweetCandy is still running")
        check(node(dump(), MIC) is not None and default_source() == MIC, "SweetCandy Microphone stays, still the default")

        t0, c0 = time.time(), cpu_seconds(app.pid)
        time.sleep(10)
        cpu = (cpu_seconds(app.pid) - c0) / (time.time() - t0) * 100
        print(f"  info  hidden for 10 s: {cpu:.1f} % of one core, {rss_mb(app.pid):.0f} MB")

        gdbus(svc, "/StatusNotifierItem", "org.kde.StatusNotifierItem.Activate", "0", "0")
        check(bool(wait_for(sweetcandy_window, 5)), "a click on the tray icon brings the window back")
        gdbus(svc, "/MenuBar", "com.canonical.dbusmenu.Event", "2", "clicked", "<0>", "0")
        check(wait_for(lambda: sweetcandy_window() is None, 5) is None or sweetcandy_window() is None, "Hide SweetCandy hides it")
        second = subprocess.run([str(build / "bunnymix")], env=env, capture_output=True, timeout=20)
        check(second.returncode == 0, "starting SweetCandy again exits at once")
        check(bool(wait_for(sweetcandy_window, 5)), "... and shows the running SweetCandy's window")
        check(app.poll() is None, "the first SweetCandy keeps running")

        print("== Start with System")
        auto = work / "config/autostart/bunnymix.desktop"
        gdbus(svc, "/MenuBar", "com.canonical.dbusmenu.Event", "4", "clicked", "<0>", "0")
        check(wait_for(auto.exists, 3) and "--minimized" in auto.read_text(), "turning it on writes the autostart entry")
        layout = gdbus(svc, "/MenuBar", "com.canonical.dbusmenu.GetLayout", "0", "-1", "[]")
        check("'toggle-state': <1>" in layout, "the menu shows it checked")
        gdbus(svc, "/MenuBar", "com.canonical.dbusmenu.Event", "4", "clicked", "<0>", "0")
        check(wait_for(lambda: not auto.exists(), 3), "turning it off removes it")

        print("== recovery")
        restart_daemons(pwenv, {"wireplumber"})
        check(bool(wait_for(lambda: default_source() == MIC, 10)), "after WirePlumber restarts, SweetCandy Microphone is the default again")
        restart_daemons(pwenv, {"pipewire", "wireplumber"})
        fake_hardware()
        check(bool(wait_for(lambda: node(dump(), MIC), 20)), "after PipeWire restarts, SweetCandy reconnects and SweetCandy Microphone is back")
        check(bool(wait_for(lambda: default_source() == MIC, 10)), "... as the default input")
        check(bool(wait_for(lambda: into_mic() == ["fake_mic", "fake_mic"], 10)), "... and the Microphone channel records the real mic again")
        check(app.poll() is None, "SweetCandy kept running through all of it")

        print("== Quit")
        gdbus(svc, "/MenuBar", "com.canonical.dbusmenu.Event", "6", "clicked", "<0>", "0")
        try:
            app.wait(10)
        except subprocess.TimeoutExpired:
            pass
        check(app.poll() == 0, "Quit SweetCandy ends it cleanly")
        check(wait_for(lambda: node(dump(), MIC) is None, 5) is None or node(dump(), MIC) is None, "its devices are gone")
        check(bool(wait_for(lambda: default_source() == "fake_mic", 5)), "apps fall back to the real mic")
        check(defaults(dump()).get("default.configured.audio.source") == MIC, "the saved choice stays SweetCandy Microphone")
        app = subprocess.Popen([str(build / "bunnymix"), "--minimized"], env=env, stdout=log, stderr=subprocess.STDOUT)
        check(bool(wait_for(lambda: default_source() == MIC, 10)), "started again (--minimized), SweetCandy Microphone is the default again")
        time.sleep(1)
        check(sweetcandy_window() is None, "--minimized starts in the tray, with no window")
    finally:
        if app.poll() is None:
            app.terminate()
            try:
                app.wait(10)
            except subprocess.TimeoutExpired:
                app.kill()
        sway.terminate()
        sway.wait(5)

    print("\nALL BACKGROUND TESTS PASSED" if not FAILS else f"\n{len(FAILS)} FAILED")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
