#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Navigation, end to end: the real SweetCandy window in a virtual X display (Xvfb),
driven with real mouse clicks and key presses (xdotool).

SweetCandy is one window. Its sidebar lists five groups (General, Customize,
Audio, Mixer, Application), each open with its pages under it, and it opens on General ->
Welcome. Each group is clicked: it must be marked and the right side must show
one of its pages; then every page is clicked and checked. Then: a group
reopening on the page last used in it, folding and unfolding a group (the
others stay open), the About row, the buttons on Welcome and About that move
to another page, keyboard switching, search, real clicks on controls changing
the stored settings, Escape not closing the window, and Ctrl+, opening
General. Then the window size and position are changed and SweetCandy is started
again: it must come back the same size, in the same place; with "Open on: the
page used last" it must open on that page. Last, the window is started at its
minimum size (900x600) and it is all clicked again. The app reports the layout
and each page it shows through the "bunnymix.nav" log category, which is off
unless QT_LOGGING_RULES enables it.

Usage: run_e2e_nav.py BUILD_DIR WORK_DIR   (needs Xvfb, xdotool)
"""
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
# page -> what it shows
CATEGORIES = {"welcome": "WelcomeSettings", "overview": "HomePage", "general": "GeneralSettings",
              "typography": "TypographyPage", "colors": "ColorsPage", "themes": "ThemesPage",
              "backgrounds": "BackgroundsPage", "frames": "FramesPage", "appearance": "AppearancePage", "layout": "LayoutPage",
              "visual-effects": "EffectsPage", "presets": "PresetsPage", "devices": "DevicesPage",
              "microphone": "MicrophoneSettings", "processing": "ProcessingSettings", "noise": "NoisePage",
              "equalizer": "EqPage", "effects": "EffectsPage", "mixer": "MixerPage", "channels": "ChannelsSettings",
              "outputs": "OutputsSettings", "routing": "RoutingPage", "sliders": "SliderSettings",
              "performance": "PerformanceSettings", "notifications": "NotificationSettings", "about": "AboutSettings"}
GROUPS = {"general": ["welcome", "overview", "general"],
          "customize": ["typography", "colors", "themes", "backgrounds", "frames", "appearance", "layout",
                        "visual-effects", "presets"],
          "audio": ["devices", "microphone", "processing", "noise", "equalizer", "effects"],
          "mixer": ["mixer", "channels", "outputs", "routing", "sliders"],
          "application": ["performance", "notifications", "about"]}
GROUP_OF = {c: g for g, cs in GROUPS.items() for c in cs}
WINDOW = "^SweetCandy$"


def check(cond, msg):
    print(("  ok    " if cond else "  FAIL  ") + msg, flush=True)
    if not cond:
        FAILS.append(msg)


def wait_for(fn, timeout=5.0):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        v = fn()
        if v:
            return v
        time.sleep(0.05)
    return None


class App:
    def __init__(self, build, work, display, args=(), fresh_config=True):
        cfg = work / "config" / "bunnymix"
        cfg.mkdir(parents=True, exist_ok=True)
        if fresh_config:
            (cfg / "state.json").write_text(json.dumps({"ui": {"welcomeSeen": True}}))
        env = dict(os.environ, DISPLAY=display, QT_QPA_PLATFORM="xcb", XDG_CONFIG_HOME=str(work / "config"),
                   QT_LOGGING_RULES="bunnymix.nav.info=true")
        self.items, self.shown, self.other = {}, [], []
        self.ngroups, self.nexpanded, self.navn, self._nav = {}, None, 0, None   # the main sidebar as last reported
        self.sshown = []      # (page, file, group, ms from click to page built)
        self.sframes = []     # ms from click to the first frame showing it
        self.snap, self.snapn, self._cur = {}, 0, None   # the settings window as last reported
        self.work = work
        self.p = subprocess.Popen([str(build / "bunnymix"), *args], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  text=True, env=env)
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.p.stdout:
            m = re.search(r"\bsettings-shown ([\w-]+) (\w*) (\w*) (\d+)ms", line)
            if m:
                self.sshown.append((m.group(1), m.group(2), m.group(3), int(m.group(4))))
                continue
            m = re.search(r"\bsettings-window (-?\d+) (-?\d+) (\d+) (\d+)", line)
            if m:
                self._cur = {"window": tuple(int(g) for g in m.groups()), "groups": {}, "tabs": {}, "items": {},
                             "controls": {}, "links": {}, "group": None, "shown": None, "list": None, "view": None,
                             "expanded": None}
                continue
            m = re.search(r"\bsettings-frame ([\w-]+) (\d+)ms", line)
            if m:
                self.sframes.append(int(m.group(2)))
                continue
            if self._cur is not None:
                m = re.search(r"\bsettings-end\b", line)
                if m:
                    self.snap, self._cur = self._cur, None
                    self.snapn += 1
                    continue
                m = re.search(r"\bsettings-group (\w+) ([\w-]*)", line)
                if m:
                    self._cur["group"], self._cur["shown"] = m.group(1), m.group(2)
                    continue
                m = re.search(r"\bsettings-expanded ([\w,-]+)", line)
                if m:
                    self._cur["expanded"] = m.group(1)
                    continue
                m = re.search(r"\bsettings-(list|view) (-?\d+) (-?\d+)", line)
                if m:
                    self._cur[m.group(1)] = (int(m.group(2)), int(m.group(3)))
                    continue
                m = re.search(r"\b(sgroup|slink|sitem|scontrol) ([\w-]+) (-?\d+) (-?\d+)", line)
                if m:
                    key = {"sgroup": "groups", "slink": "links", "sitem": "items", "scontrol": "controls"}[m.group(1)]
                    self._cur[key][m.group(2)] = (int(m.group(3)), int(m.group(4)))
                    continue
            if re.search(r"\bnav-begin\b", line):
                self._nav = ({}, {})
                continue
            m = re.search(r"\bitem ([\w-]+) (-?\d+) (-?\d+)", line)
            if m:
                (self._nav[0] if self._nav else self.items)[m.group(1)] = (int(m.group(2)), int(m.group(3)))
                continue
            m = re.search(r"\bngroup (\w+) (-?\d+) (-?\d+) (\w+)", line)
            if m and self._nav:
                self._nav[1][m.group(1)] = (int(m.group(2)), int(m.group(3)), m.group(4) == "marked")
                continue
            m = re.search(r"\bnav-expanded ([\w,-]+)", line)
            if m and self._nav:
                self.items, self.ngroups = self._nav
                self.nexpanded, self._nav = m.group(1), None
                self.navn += 1
                continue
            m = re.search(r"\bshown ([\w-]+) (\w*)", line)
            if m:
                self.shown.append((m.group(1), m.group(2)))
                continue
            if line.strip():
                self.other.append(line.strip())

    def stop(self):
        self.p.terminate()
        try:
            self.p.wait(timeout=8)
        except subprocess.TimeoutExpired:
            self.p.kill()


def xdo(*args, display):
    return subprocess.run(["xdotool", *args], capture_output=True, text=True, env=dict(os.environ, DISPLAY=display)).stdout


def find_window(display, timeout=10):
    w = wait_for(lambda: xdo("search", "--onlyvisible", "--name", WINDOW, display=display).split(), timeout)
    return w[0] if w else ""


def ui_prefs(app):
    try:
        return json.loads((app.work / "config" / "bunnymix" / "state.json").read_text()).get("ui", {}).get("prefs", {})
    except (OSError, ValueError):
        return {}


def click(sw, display, xy):
    xdo("mousemove", "--window", sw, str(xy[0]), str(xy[1]), "click", "1", display=display)


def fresh(app, n, cond=lambda s: True, timeout=4):
    """The first settings report after report number n that meets cond."""
    return wait_for(lambda: app.snapn > n and cond(app.snap) and app.snap, timeout)


def scroll_to(app, sw, display, kind, ident):
    """Scroll the sidebar (groups, items) or the page (controls) with the mouse wheel, the way a
    person does, until the target is inside it; returns its position."""
    area = "view" if kind == "controls" else "list"
    for _ in range(30):
        where = app.snap.get(kind, {}).get(ident)
        span = app.snap.get(area)
        if not where or not span or span[0] + 12 <= where[1] <= span[1] - 12:
            return where
        x = where[0] if kind == "controls" else app.snap["links"].get("about", (100, 0))[0]
        r = app.snapn
        xdo("mousemove", "--window", sw, str(x), str((span[0] + span[1]) // 2),
            "click", "5" if where[1] > span[1] - 12 else "4", display=display)
        fresh(app, r, timeout=2)
    return app.snap.get(kind, {}).get(ident)


def show(app, sw, display, kind, ident, label):
    """Click a sidebar group ('groups') or a page in the tree or the search results ('items');
    return the page then shown and the next settings report."""
    where = scroll_to(app, sw, display, kind, ident) if kind != "links" else app.snap.get(kind, {}).get(ident)
    if not where:
        check(False, f"{label}: '{ident}' is on screen ({sorted(app.snap.get(kind, {}))}; "
                     f"shown {app.snap.get('shown')} in {app.snap.get('group')})")
        return None, None
    n, r = len(app.sshown), app.snapn
    click(sw, display, where)
    got = wait_for(lambda: len(app.sshown) > n and app.sshown[-1], 4)
    snap = fresh(app, r, lambda s: got is not None and s.get("shown") == app.sshown[-1][0])
    return got, snap


def only_group(snap, group, label, folded=()):
    """Every group is listed with its pages under it (unless folded); the selected one is marked
    and the right side shows one of its pages."""
    leaves = sorted((snap or {}).get("items", {}), key=lambda t: snap["items"][t][1])
    want = [c for g in GROUPS if g not in folded for c in GROUPS[g]]
    opened = [g for g in GROUPS if g not in folded]
    check(leaves == want and snap["expanded"] == ",".join(opened),
          f"{label}: the sidebar lists the pages of {', '.join(opened)} in order ({snap['expanded']}: {len(leaves)} pages)")
    check(snap["group"] == group and GROUP_OF.get(snap["shown"]) == group,
          f"{label}: the sidebar marks {group} and a {group} page is shown ({snap['group']}, {snap['shown']})")
    gy = {g: xy[1] for g, xy in snap["groups"].items()}
    order = sorted(gy, key=gy.get)
    check(order == list(GROUPS), f"{label}: the sidebar lists the groups in order ({order})")
    for g in opened:
        nxt = order.index(g) + 1
        below = gy[order[nxt]] if nxt < len(order) else 10 ** 6
        check(all(gy[g] < snap["items"][c][1] < below for c in GROUPS[g]),
              f"{label}: {g}'s pages sit under {g.upper()}, above the next group")


def open_category(app, sw, display, cat):
    """Select a page the way a person does: its group, then its tab."""
    if app.snap.get("group") != GROUP_OF[cat]:
        show(app, sw, display, "groups", GROUP_OF[cat], "open")
    if app.snap.get("shown") != cat:
        show(app, sw, display, "items", cat, "open")
    wait_for(lambda: app.snap.get("shown") == cat and app.snap.get("controls"), 4)
    return app.snap.get("controls", {})


def click_control(app, sw, display, cid, key, want):
    controls = app.snap.get("controls", {})
    if cid not in controls:
        check(False, f"control '{cid}' is on screen ({sorted(controls)})")
        return
    click(sw, display, scroll_to(app, sw, display, "controls", cid))
    # saved by the session autosave (0.8 s after the last change); defaults are not written
    got = wait_for(lambda: ui_prefs(app).get(key, "<default>") == want, 4)
    check(bool(got), f"clicking '{cid}' stores {key} = {want} (state.json: {ui_prefs(app).get(key, '<default>')})")


def look(app):
    try:
        return json.loads((app.work / "config" / "bunnymix" / "look.json").read_text())
    except (OSError, ValueError):
        return {}


def studio_click(app, sw, display, cid):
    controls = app.snap.get("controls", {})
    if cid not in controls:
        check(False, f"control '{cid}' is on screen ({sorted(controls)})")
        return
    # the Studio bar sits under the page and never scrolls
    click(sw, display, controls[cid] if cid.startswith("studio-") else scroll_to(app, sw, display, "controls", cid))
    time.sleep(0.4)
    fresh(app, app.snapn, timeout=2)


def controls_work(app, sw, display):
    """Real clicks on settings controls change the stored app settings."""
    # Customize > Themes: a picked theme is only a preview until Apply
    open_category(app, sw, display, "themes")
    studio_click(app, sw, display, "theme-licorice")
    check(look(app).get("theme", "candy-pink") == "candy-pink", "picking Licorice writes nothing before Apply")
    studio_click(app, sw, display, "studio-apply")
    check(bool(wait_for(lambda: look(app).get("theme") == "licorice", 4)),
          f"Apply stores the theme (look.json: {look(app).get('theme')})")
    studio_click(app, sw, display, "theme-bubblegum")
    studio_click(app, sw, display, "studio-reset")
    studio_click(app, sw, display, "studio-defaults")
    studio_click(app, sw, display, "studio-apply")
    check(bool(wait_for(lambda: look(app).get("theme") == "candy-pink", 4)),
          f"Restore defaults + Apply goes back to Candy Pink (look.json: {look(app).get('theme')})")
    open_category(app, sw, display, "notifications")
    click_control(app, sw, display, "notifyApps", "notifyApps", "false")
    click_control(app, sw, display, "notifyApps", "notifyApps", "<default>")
    # Devices > "Use SweetCandy Microphone as the default microphone": the choice
    # WirePlumber keeps follows the switch.
    open_category(app, sw, display, "devices")
    click_control(app, sw, display, "defaultMic", "defaultMic", "false")
    check(bool(wait_for(lambda: configured_source() != "bunnymix.vmic1", 4)),
          f"switched off, SweetCandy Microphone is no longer the configured default input ({configured_source()})")
    click_control(app, sw, display, "defaultMic", "defaultMic", "<default>")
    check(bool(wait_for(lambda: configured_source() == "bunnymix.vmic1", 4)),
          f"switched on, it is the configured default input again ({configured_source()})")


def configured_source():
    out = subprocess.run(["pw-metadata", "-n", "default", "0", "default.configured.audio.source"],
                         capture_output=True, text=True).stdout
    m = re.search(r'"name"\s*:\s*"([^"]*)"', out)
    return m.group(1) if m else ""


def keys(app, sw, display, label):
    """Ctrl+PgDown: the next page of the group; Alt+Down/Up: the next/previous group; Ctrl+1: General."""
    xdo("windowfocus", "--sync", sw, display=display)
    g = app.snap["group"]
    pages = GROUPS[g]
    want = pages[(pages.index(app.snap["shown"]) + 1) % len(pages)]
    r = app.snapn
    xdo("key", "ctrl+Next", display=display)
    snap = fresh(app, r, lambda s: s["shown"] == want)
    check(bool(snap), f"{label}: Ctrl+PgDown goes to the next {g} page, {want} ({app.snap.get('shown')})")
    order = list(GROUPS)
    last = order.index(g) == len(order) - 1          # on the last group, step up instead
    nxt = order[order.index(g) - 1] if last else order[order.index(g) + 1]
    key = "alt+Up" if last else "alt+Down"
    r = app.snapn
    xdo("key", key, display=display)
    snap = fresh(app, r, lambda s: s["group"] == nxt)
    check(bool(snap), f"{label}: {key} goes to the {'previous' if last else 'next'} group, {nxt} ({app.snap.get('group')})")
    if snap:
        only_group(snap, nxt, f"{label} {key}")
    r = app.snapn
    xdo("key", "ctrl+1", display=display)
    snap = fresh(app, r, lambda s: s["group"] == "general")
    check(bool(snap), f"{label}: Ctrl+1 goes to General ({app.snap.get('group')})")


def fold(app, sw, display, label):
    """A click on the selected group folds it (the page stays, the group is marked, the others
    stay open); another click unfolds it."""
    g, page = app.snap["group"], app.snap["shown"]
    r = app.snapn
    click(sw, display, app.snap["groups"][g])
    snap = fresh(app, r, lambda s: g not in s["expanded"].split(","))
    check(bool(snap) and not any(c in snap["items"] for c in GROUPS[g]) and snap["shown"] == page and snap["group"] == g,
          f"{label}: clicking the open {g} folds it and keeps {page} on the right "
          f"({snap and (snap['expanded'], snap['shown'])})")
    if snap:
        only_group(snap, g, f"{label} {g} folded", folded=(g,))
    r = app.snapn
    click(sw, display, app.snap["groups"][g])
    snap = fresh(app, r, lambda s: g in s["expanded"].split(","))
    check(bool(snap) and snap["shown"] == page, f"{label}: clicking it again unfolds it")
    if snap:
        only_group(snap, g, f"{label} unfolded")


def search(app, sw, display, label):
    """Ctrl+F, type: matching pages replace the tree; click one; Escape brings the tree back."""
    xdo("windowfocus", "--sync", sw, display=display)
    r = app.snapn
    xdo("key", "ctrl+f", display=display)
    xdo("type", "--delay", "40", "limiter", display=display)
    snap = fresh(app, r, lambda s: set(s["items"]) == {"outputs", "effects"} and not s["groups"])
    check(bool(snap), f"{label}: searching 'limiter' lists Outputs and Voice Effects instead of the groups "
                      f"({sorted(app.snap.get('items', {}))}, groups {sorted(app.snap.get('groups', {}))})")
    if snap:
        got, snap = show(app, sw, display, "items", "outputs", label)
        check(bool(snap) and snap["shown"] == "outputs" and snap["group"] == "mixer",
              f"{label}: the result opens Outputs in Mixer ({snap and (snap['shown'], snap['group'])})")
    r = app.snapn
    xdo("key", "Escape", display=display)       # ends the search, keeps the window open
    snap = fresh(app, r, lambda s: len(s["groups"]) == len(GROUPS))
    check(bool(snap) and snap["shown"] == "outputs", f"{label}: Escape ends the search, back to the tree on Outputs")
    if snap:
        only_group(snap, "mixer", f"{label} after search")


def page_buttons(app, sw, display, label):
    """The buttons on Welcome and About move to another page of the same window."""
    open_category(app, sw, display, "welcome")
    for cid, want in (("go-microphone", "microphone"), ("go-routing", "routing"), ("go-general", "general")):
        open_category(app, sw, display, "welcome")
        got, snap = show(app, sw, display, "controls", cid, label)
        check(bool(got) and got[0] == want and got[2] == GROUP_OF[want],
              f"{label}: Welcome's '{cid}' button opens {want} in {GROUP_OF[want]} ({got and got[:3]})")
    open_category(app, sw, display, "about")
    got, snap = show(app, sw, display, "controls", "go-welcome", label)
    check(bool(got) and got[0] == "welcome", f"{label}: About's 'Back to Welcome' opens Welcome ({got and got[:3]})")


def tree_through(app, sw, display, label, controls=False):
    """Click every group and every page, then the rest."""
    first = wait_for(lambda: app.sshown and app.sshown[0], 6)
    check(bool(first) and first[:3] == ("welcome", "WelcomeSettings", "general"),
          f"{label}: SweetCandy opens on General -> Welcome ({first and first[:3]})")
    snap = wait_for(lambda: len(app.snap.get("groups", {})) == len(GROUPS) and app.snap, 6)
    check(bool(snap), f"{label}: the sidebar lists every group ({sorted(app.snap.get('groups', {}))})")
    if not snap:
        return
    only_group(snap, "general", f"{label} on open")
    check(snap["shown"] == "welcome" and "welcome" in snap["items"], f"{label}: Welcome is selected in the sidebar")
    loads, f0 = [], len(app.sframes)
    order = [g for g in GROUPS if g != "general"] + ["general"]
    for g in order:
        got, snap = show(app, sw, display, "groups", g, label)
        check(bool(got) and got[2] == g and GROUP_OF.get(got[0]) == g,
              f"{label}: clicking {g.upper()} shows a {g} page ({got and got[:2]})")
        if not snap:
            check(False, f"{label}: a report after clicking {g}")
            continue
        loads.append(got[3])
        only_group(snap, g, f"{label} {g}")
        shot = app.work / f"nav-{label}-{g}.png"
        subprocess.run(["import", "-display", display, "-window", sw, str(shot)], capture_output=True)
        pages = [p for p in GROUPS[g] if p != snap["shown"]] + [snap["shown"]]
        for cat in pages:
            got, snap = show(app, sw, display, "items", cat, label)
            check(bool(got) and got[0] == cat and got[1] == CATEGORIES[cat] and bool(snap) and snap["group"] == g,
                  f"{label}: {g} page '{cat}' shows {got[1] if got else 'nothing'}"
                  f"{'' if not got else f' in {got[3]} ms'}")
            if got:
                loads.append(got[3])
            if snap and cat == pages[-1]:
                only_group(snap, g, f"{label} {g}/{cat}")
    frames = app.sframes[f0:]
    print(f"  info  {label}: click -> page built (ms): {sorted(loads)}", flush=True)
    print(f"  info  {label}: click -> first frame showing it (ms): {sorted(frames)}", flush=True)
    check(bool(frames) and max(frames) < 250, f"{label}: every switch is on screen within 250 ms (worst {max(frames or [0])})")
    # a group reopens on the page last used in it
    show(app, sw, display, "groups", "audio", label)
    show(app, sw, display, "items", "noise", label)
    show(app, sw, display, "groups", "mixer", label)
    got, snap = show(app, sw, display, "groups", "audio", label)
    check(bool(got) and got[0] == "noise", f"{label}: Audio reopens on the page last used in it, noise ({got and got[0]})")
    fold(app, sw, display, label)
    # About is also pinned at the bottom of the sidebar
    got, snap = show(app, sw, display, "links", "about", label)
    check(bool(got) and got[0] == "about" and bool(snap) and snap["group"] == "application",
          f"{label}: the About row at the bottom opens About, under Application ({got and got[:3]})")
    page_buttons(app, sw, display, label)
    keys(app, sw, display, label)
    search(app, sw, display, label)
    if controls:
        controls_work(app, sw, display)
    # Escape outside a search does nothing to the window; Ctrl+, opens General
    xdo("windowfocus", "--sync", sw, display=display)
    xdo("key", "Escape", display=display)
    time.sleep(0.5)
    check(bool(xdo("search", "--onlyvisible", "--name", WINDOW, display=display).strip()),
          f"{label}: Escape does not close the window")
    n = len(app.sshown)
    xdo("key", "ctrl+comma", display=display)
    got = wait_for(lambda: len(app.sshown) > n and app.sshown[-1], 4)
    check(bool(got) and got[0] == "general", f"{label}: Ctrl+, opens General ({got and got[:3]})")


def geometry(win, display):
    out = xdo("getwindowgeometry", win, display=display)
    pos = re.search(r"Position: (-?\d+),(-?\d+)", out)
    size = re.search(r"Geometry: (\d+)x(\d+)", out)
    return (int(pos.group(1)), int(pos.group(2)), int(size.group(1)), int(size.group(2))) if pos and size else None


def restart_checks(build, work, display, app, win):
    """Size and place survive a restart; 'Open on: the page used last' reopens it."""
    xdo("windowsize", "--sync", win, "1100", "700", display=display)
    xdo("windowmove", "--sync", win, "60", "40", display=display)
    got = wait_for(lambda: ui_prefs(app).get("window", "").startswith("60,40,1100,700"), 5)
    check(bool(got), f"the new size and place are stored ({ui_prefs(app).get('window')})")
    open_category(app, win, display, "equalizer")
    wait_for(lambda: ui_prefs(app).get("settingsPage") == "equalizer", 4)
    app.stop()

    app = App(build, work, display, fresh_config=False)
    win = find_window(display)
    first = wait_for(lambda: app.sshown and app.sshown[0], 6)
    geo = wait_for(lambda: geometry(win, display) if (geometry(win, display) or (0,))[2:] == (1100, 700) else None, 4)
    check(bool(geo) and geo[:2] == (60, 40), f"after a restart the window is 1100x700 at 60,40 ({geometry(win, display)})")
    check(bool(first) and first[0] == "welcome", f"by default it opens on Welcome again ({first and first[:2]})")
    app.stop()

    state = work / "config" / "bunnymix" / "state.json"
    st = json.loads(state.read_text())
    st.setdefault("ui", {}).setdefault("prefs", {})["startPage"] = "last"
    state.write_text(json.dumps(st))
    app = App(build, work, display, fresh_config=False)
    win = find_window(display)
    first = wait_for(lambda: app.sshown and app.sshown[0], 6)
    check(bool(first) and first[:3] == ("equalizer", "EqPage", "audio"),
          f"with 'Open on: the page used last' it opens on Equalizer ({first and first[:3]})")
    app.stop()


def main():
    build, work = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    if not (build / "bunnymix").exists() or not shutil.which("Xvfb") or not shutil.which("xdotool"):
        print("GUI not built, or Xvfb / xdotool missing: skipped")
        return 0
    display = ":%d" % (90 + os.getpid() % 9)
    xvfb = subprocess.Popen(["Xvfb", display, "-screen", "0", "1700x1000x24", "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1)
    others = []
    app = App(build, work, display)
    try:
        win = find_window(display)
        check(bool(win), "the SweetCandy window opens")
        geo = wait_for(lambda: geometry(win, display), 4)
        check(bool(geo) and geo[2:] == (1280, 820), f"first start: the window is 1280x820 ({geo})")
        check(xdo("getwindowname", win, display=display).strip() == "SweetCandy", "the window title is SweetCandy")
        check(len(xdo("search", "--onlyvisible", "--name", ".", display=display).split()) == 1,
              "SweetCandy shows one window, nothing else")
        subprocess.run(["import", "-display", display, "-window", "root", str(work / "nav-start.png")], capture_output=True)
        tree_through(app, win, display, "1280x820", controls=True)
        check(app.p.poll() is None, "GUI still running")
        others += app.other
        restart_checks(build, work, display, app, win)

        # the smallest window allowed
        app = App(build, work, display, ["--size", "900x600"])
        win = find_window(display)
        geo = wait_for(lambda: geometry(win, display), 4)
        check(bool(geo) and geo[2:] == (900, 600), f"window at the 900x600 minimum ({geo})")
        subprocess.run(["import", "-display", display, "-window", "root", "-crop", "900x600+0+0",
                        str(work / "nav-min.png")], capture_output=True)
        tree_through(app, win, display, "900x600")
        check(app.p.poll() is None, "GUI still running")
    finally:
        app.stop()
        xvfb.terminate()
    bad = [l for l in others + app.other if "renderer" not in l.lower() and not l.startswith("bunnymix.nav:")
           and "XDG_RUNTIME_DIR" not in l]
    check(not bad, f"no QML warnings ({bad[:3]})")
    print(f"\n{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
