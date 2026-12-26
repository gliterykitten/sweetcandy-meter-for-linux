# SweetCandy — Architecture

## Layers

```
┌──────────────────────────────── bunnymix (GUI) ────────────────────────────────┐
│ qml/            Qt Quick UI (custom controls, no Qt Quick Controls style)       │
│ src/app/        Controller: owns the Session, meter ballistics, profiles        │
├─────────────────────────────── bm_engine (static lib) ─────────────────────────┤
│ src/core/pw_engine   PipeWire: filter node, virtual devices, registry, links    │
├─────────────────────────────── bm_core (static lib) ───────────────────────────┤
│ src/core/mixer       RT mixing: strips → chains → faders → sends → buses        │
│ src/core/session     JSON state/profiles        src/core/triple_buffer          │
│ src/dsp/*            EQ, dynamics, reverb, RNNoise wrapper, voice chain         │
└──────────────────────────────────────────────────────────────────────────────────┘
  bunnymix-engine (headless) and bunnymix-offline (WAV) reuse the same libraries.
```

`bm_core` knows nothing about PipeWire or Qt, so the entire signal path is unit-tested with plain buffers and exact numbers.

## The PipeWire graph

```
 app ─► [bunnymix.vin1  Audio/Sink] ─monitor─┐
 app ─► [bunnymix.vin2  Audio/Sink] ─monitor─┤
 mic ─► (alsa source) ───────capture────────┤      ┌─► alsa sink (A1)
                                             ▼      │
                              [bunnymix.engine  pw_filter]──► [bunnymix.vmic1 Audio/Source/Virtual] ─► every app
                               in_hw1_FL/FR …      out_A1…    [bunnymix.vmic2 …]                    ─► OBS
                               in_v1_FL/FR …       out_B1…
```

### Decision: one DSP node for everything

All strips and buses are ports on a single `pw_filter`. PipeWire calls its `process()` once per graph cycle with every input buffer, so the whole mix is computed synchronously: no ring buffers between strips and buses, no added latency, no drift between them. The alternative — one stream per strip/bus, like several `module-loopback`s — needs buffering between streams and gets clock-drift problems.

### Decision: virtual devices are null-audio-sink adapter nodes

`support.null-audio-sink` with `media.class = Audio/Sink` is a "speaker" apps can pick; its monitor ports feed the engine. The same factory with `Audio/Source/Virtual` is a "microphone": the engine writes its input ports and apps record from it. These are the same objects `pactl load-module module-null-sink` creates, so every app (PulseAudio, JACK or native PipeWire) sees them as ordinary devices.

### Decision: the session manager configures our devices' ports, SweetCandy links them

An adapter node only grows ports once a `PortConfig` is set, which is the session manager's job. On a desktop that is WirePlumber, and SweetCandy must leave it to WirePlumber:

* If SweetCandy sets the `PortConfig` first, WirePlumber's own (identical) `PortConfig` changes nothing, the change notification it waits for never arrives, and its setup of the device never completes. WirePlumber 0.4 holds back *all* new links while any device is pending, so apps started later got no audio at all. This was found by `tests/e2e/run_e2e_wp.py` and is fixed (v0.1.x).
* So the engine creates its virtual devices without ports, then waits for the first registry round-trip (`pw_core_sync`). If a session manager is present (it publishes the `default` metadata object), WirePlumber configures the ports; SweetCandy only steps in for a device that still has no ports after 3 seconds. Without a session manager (CI, minimal setups) SweetCandy configures every device itself right away: DSP mode, F32, 48 kHz, FL/FR, with monitor ports.

Links are always created by the engine through `link-factory`, driven by registry events:

* devices that disappear and come back (USB, Bluetooth) are re-linked automatically;
* links are owned by the engine (`object.linger = false`) and vanish with it;
* the engine works with or without a session manager (both cases have an end-to-end test).

### Decision: what "System default" means

A strip input or an A bus set to "System default" follows the session manager's `default.audio.source` / `default.audio.sink`, but can never resolve to a SweetCandy device (that would feed the mix back into itself). Users are told to make "SweetCandy Desktop" the system default output, so that case is the normal one, not an edge case. The choice (`src/core/default_device.*`, unit-tested):

1. the session default, if it is a real device that exists;
2. otherwise the last real device that was the default (remembered while running and saved in `state.json` as `lastRealDefaultSink` / `lastRealDefaultSource`), so A1 stays on the headphones the user was just using;
3. otherwise the real device with the highest `priority.session` (WirePlumber's own ranking: USB/analog above HDMI; hardware mics above other apps' virtual sources), ties to the lowest node id.

The UI labels "System default" with the device chosen this way, not with the session manager's default.

Clock drift between different hardware devices is handled by PipeWire's adaptive resampling of follower ALSA nodes, as for any PipeWire graph.

### Decision: SweetCandy Microphone becomes the default input through WirePlumber

SweetCandy Microphone is the B1 virtual mic (`bunnymix.vmic1`), which carries the processed voice. When the engine sees the session manager's "default" metadata, it writes `default.configured.audio.source` once, the same key `wpctl set-default` writes. WirePlumber saves that choice in its state file and picks the device whenever it exists, so the default survives reboots and PipeWire restarts, and apps fall back to a real mic while SweetCandy is not running. SweetCandy does not fight a choice made later in the system's sound settings; it claims the default again when it starts, or when WirePlumber restarts. Turning the setting off hands the default back to the last real mic. The Microphone strip follows "System default" through `pickDefaultDevice()`, which never picks a SweetCandy node, so SweetCandy never records itself.

When PipeWire goes away (the core connection fails with `EPIPE`) or one of SweetCandy's own devices is removed, the engine reports an error and the app starts it again: after 1 s, then up to 30 s between tries. Nothing polls; the engine's graph-changed callback drives it.

### Decision: the window hides to a tray icon written on D-Bus

`src/app/tray.cpp` is a StatusNotifierItem with a dbusmenu menu, written directly on Qt D-Bus (QtWidgets' tray icon would need QApplication and the widgets library, and Qt Quick's labs tray is not installed everywhere). It registers with `org.kde.StatusNotifierWatcher` whenever one appears, so a bar started after SweetCandy still shows the icon. The window's close request (the close button, or a compositor's close such as Hyprland's `killactive`) hides the window; Ctrl+Q and the tray's Quit end the process with `QCoreApplication::exit()`, because Qt's `quit()` asks the windows to close first. A second launch finds the running SweetCandy on the bus (`io.github.gliterykitten.SweetCandy`, method `Activate`) and shows its window, so the window comes back even with no tray at all. A hidden window costs no UI work (see "the UI only redraws when something visible changes").

## Real-time safety

| Rule | How |
|---|---|
| No allocation on the audio thread | everything allocated in `prepare()`; RNNoise states created up front |
| No locks on the audio thread | parameters via a lock-free **triple buffer**; meters via relaxed atomics ("max since last read") |
| No denormal slowdowns | `ScopedNoDenormals` (FTZ/DAZ) around `process()` |
| Arbitrary quantum | the mixer splits long cycles into ≤1024-sample chunks (tested: identical output for 3000-sample and 100-sample cycles) |
| Graph rate changes | the audio thread outputs silence and flags the new rate; a 200 ms timer on the control thread builds a new `Mixer`, swaps an atomic pointer, and frees the old one only after the audio thread has completed two more cycles |
| No clicks | fader, balance, mute/solo and every send are linearly ramped across the cycle |

## The voice chain

Ten modules, user-ordered (the order is part of the parameters, so reordering is RT-safe). Default order follows broadcast practice: **high-pass → AI denoise → gate → expander → AGC → EQ → de-esser → compressor → reverb → limiter**.

### AI noise suppression

RNNoise 0.2 processes 480-sample frames at 48 kHz. The wrapper re-frames PipeWire's arbitrary quanta with a constant latency of 480 + 960 samples (the model's output lags its input by exactly 960 samples — measured, and asserted in `denoise_alignment_is_exact`).

To keep voices natural, the *amount* control does not just switch suppression on; it blends a time-aligned copy of the input back in: `out = wet + 10^(-amount/20) · (dry − wet)`. Full suppression is what produces "metallic" artifacts; a small residual hides them while still removing 20+ dB of noise. An optional voice gate uses RNNoise's own voice-activity probability, with look-ahead (the VAD is two frames ahead of the delayed output), so it opens before the first syllable rather than clipping it.

### Dynamics

Peak envelope follower → static gain curve → attack/release smoothing of the gain. Stereo-linked; mono strips pass `r == nullptr` and run once. The limiter is a true look-ahead brick-wall (sliding minimum + boxcar smoothing over the look-ahead window), so its ceiling is a guarantee, verified on noise with +12 dB spikes.

## UI

Qt Quick with fully custom controls (knob, fader, meter, pill, select…), no Qt Quick Controls style: the look is entirely ours and nothing defaults to a blue platform accent. The Controller owns the authoritative `Session`; every edit updates it, publishes parameters, and schedules an auto-save. Module parameters are edited through the same JSON (de)serializer used for profiles, so UI and files cannot drift apart. Meter ballistics (fall-off, peak hold) are computed in C++ 60 times a second (30 with Balanced or Light), with every rate given per second so meters look the same at either speed. Each meter is a `MeterPoint` object (`bm.meterPoint(bus, index, channel)`) whose `changed` signal fires only when that bar would move, so QML runs nothing for a quiet channel.

The EQ curve and the voice-chain graphs come from the engine: the curve is computed by the exact biquad code the audio thread runs; history graphs plot live telemetry (gain reduction, voice probability, AGC gain).

### Layout: one window, opening on General → Welcome

SweetCandy is one top-level window (`Main.qml`, title "SweetCandy", 1280×820 the first time, at least 900×600). There is no second settings window: every page, audio and app settings alike, lives in the same sidebar tree, and the selected page fills the right side. It opens on **General → Welcome** unless General → Open on says otherwise (a fixed page, or `last`, the page used last, stored as `settingsPage`); `--page PAGE|GROUP` overrides both, and the older `--settings-page` is an alias.

Navigation follows the expandable-list pattern of desktop-shell settings apps. The sidebar (204 px) has a brand row (the candy icon, "SweetCandy", "VOICE STUDIO", a search button), then the five groups, General, Customize, Audio, Mixer and Application, as 28 px rows with an icon and a chevron, separated by hairlines. Every group starts open, listing its pages as 24 px rows; each folds and unfolds on its own, and the selected page's group always stays open. The selected page is a pink pill with a rose accent bar and dark rose SemiBold text, and its group's name turns dark rose. Clicking another group opens it on the page last used in it; clicking the selected group folds it, and the group row itself then carries the pink pill. About is also pinned at the bottom of the sidebar, beside the version. The search button (or Ctrl+F) shows a search field; typing replaces the list with the matching pages from every group, and Enter or Escape brings the list back. Keys: Ctrl+1–5 pick a group, Alt+Up/Down step through the groups, Ctrl+Page Up/Down (or Ctrl+Tab) through the pages of the group, Ctrl+, opens General, Ctrl+Q quits. Escape only ends a search: it never closes the window.

| Group | Pages | File |
|---|---|---|
| General | Welcome · Overview · General | `settings/WelcomeSettings.qml`, `pages/HomePage.qml`, `settings/GeneralSettings` |
| Customize | Typography · Colors · Themes · Backgrounds · Frames · UI Appearance · Layout · Effects · Presets | `customize/TypographyPage`, `ColorsPage`, `ThemesPage`, `BackgroundsPage`, `FramesPage`, `AppearancePage`, `LayoutPage`, `EffectsPage`, `PresetsPage` (built from `studio/`) |
| Audio | Audio Devices · Noise Reduction · Equalizer · Voice Effects | `pages/DevicesPage`, `NoisePage`, `EqPage`, `EffectsPage` |
| Audio | Microphone · Audio Processing | `settings/MicrophoneSettings`, `ProcessingSettings` (uses `VoiceChainCard.qml`) |
| Mixer | Audio Mixer · Audio Routing | `pages/MixerPage`, `pages/RoutingPage` |
| Mixer | Channels · Outputs · Slider Customization | `settings/ChannelsSettings`, `OutputsSettings`, `SliderSettings` |
| Application | Performance · Notifications · About | `settings/PerformanceSettings`, `NotificationSettings`, `AboutSettings` |

The right side shows only the selected page: one compact header line (group › page title, a small candy, the page's description), and on the right of it the engine status chip (sample rate, latency, DSP load) and the profile menu. Below the page, the live microphone bar (`MicBar.qml`) shows on the Audio and Mixer pages and on Overview, where it is useful; Welcome and the app settings stay calm. Pages ask for another page with their `navigate(page)` signal (Welcome's quick-start buttons, Overview's shortcuts, About's "Back to Welcome"), so a page never needs to know where it sits in the tree.

Only the visible page exists: a `Loader` builds it, so hidden pages cost no memory and no updates. A switch happens on the click: the new page replaces the old one in the same frame (no fade-out to wait for), and only then fades in from 25 % while it rises 6 px (200 ms at normal speed; Customize → Effects → Animations can shorten or remove it). Measured under Xvfb with the software renderer, a click is on screen 11–56 ms later and the page is built in 3–40 ms; `run_e2e_nav.py` prints both and fails above 250 ms.

Rows use `controls/SettingRow.qml`: a title and a one-line explanation on the left, the control on the right. Every control changes something real: audio settings go through the controller's mixer calls, and app settings through `bm.setPref`.

A start screen (`Welcome.qml`) covers the window only if the engine takes more than 400 ms to come up, or cannot (PipeWire unreachable, or another SweetCandy owns the devices); a normal start goes straight to the page, with no splash in between.

### Decision: a normal desktop window that remembers itself

The window has ordinary decorations and flags: the compositor or window manager can move, resize, minimise, maximise and close it, and SweetCandy never goes fullscreen by itself. Its geometry is an app setting, `window` = `x,y,w,h,maximised`, saved 600 ms after the last change and on close. The size kept is the normal one, so a maximised window un-maximises to the size it had. Minimised and fullscreen states are not stored. On X11 the position is restored too. Wayland does not let clients place their windows, so there only the size and the maximised state come back. The value is validated like every setting, and screenshots or `--size` never overwrite it.

The desktop identity is `sweetcandy` everywhere: `QGuiApplication::setDesktopFileName("sweetcandy")` is the Wayland app id, and the X11 `WM_CLASS` is `sweetcandy`/`SweetCandy` (set through `RESOURCE_NAME` before Qt starts, so it is the same for the `bunnymix` binary, the `sweetcandy` link and the AppImage's `AppRun`). Both match `sweetcandy.desktop`'s `StartupWMClass`, so launchers and taskbars group the window under the SweetCandy icon.

### Decision: the product is SweetCandy, the internal name is bunnymix

Everything a person sees says SweetCandy: the window title, launcher entry, icon, About, the virtual devices' descriptions ("SweetCandy Stream Mic"), messages and the AppImage. Under the hood the identifiers use the internal name `bunnymix`: the binaries (`bunnymix`, `bunnymix-engine`, plus a `sweetcandy` link), the config folder `~/.config/bunnymix`, PipeWire node names (`bunnymix.vmic1` …, which OBS and Discord remember), the pacman package name, the systemd user service and the `BunnyMix` QML module.

### Decision: one typeface, a small type scale, compact controls

Everything is set in **Rubik** (bundled, SIL OFL), the typeface of the settings
app the layout takes after: slightly rounded, with a large x-height, so it stays
readable at small sizes. Labels are in sentence case, without
letter-spaced capitals. The scale lives in `Theme.qml` and pages use only these
tokens, never raw pixel sizes. The sizes below
are logical pixels: the whole interface is drawn at 125 % by
default (Customize → Layout → Interface size: 100 / 125 / 150 / 175 %, via
Qt's scale factor), so body text is about 16 px on screen at the default:

| Token | px | Used for | Weight |
|---|---|---|---|
| `fsHero` | 21 | the greeting, the welcome screen | SemiBold |
| `fsPage` | 18 | page titles, big numbers | SemiBold |
| `fsTitle` | 15 | section titles, the wordmark | SemiBold |
| `fsCard` | 14 | card titles | SemiBold |
| `fs` | 13 | body text, row titles, buttons | Regular / Medium |
| `fsSmall` | 12 | descriptions | Regular |
| `fsTiny` | 12 | captions, small controls | Medium |
| `fsMicro` | 11 | the smallest labels | SemiBold |

Nothing is heavier than Bold, and Bold is kept for tiny capitals and figures;
selected items step up one weight instead of turning bold. Sizes: 12 px card
padding, 10 px between cards, 24 px card icons, rows at least 34 px, 28 px
buttons, 22 px segmented choices, a 40 px page header and a 68 px microphone
bar; corners are 12 px. Volume bars are a flat pink pill for the value, a 3 px
gap, then the rest of the track as a paler pill: 16 px thick by default (Slim
12, Bold 20), growing 2 px under the pointer and 3 px while dragged.

### Decision: app settings are separate from the mix

A profile is a mixer setup that can move between computers, but theme, slider feel or notifications belong to the person at this computer. So app settings are a string map, `Session::prefs`, saved in `state.json` under `ui.prefs` next to the other local UI state. They are not stored in profiles, and loading a profile or resetting the mix keeps them (`keepLocalSettings`). The controller validates every key against one schema (`prefSpecs()` in `controller.cpp`: booleans, fixed choices, one short word). Defaults are not written, unknown keys from a newer version are kept, and invalid values fall back to the default. QML reads a typed copy (`bm.prefs`). `Main.qml` binds the slider feel into `Theme`, so the window changes at once, and nothing has to be restarted, except the renderer. The look itself (colours, fonts, sizes, background) is not an app setting: it has its own store, described below.

| Setting | Effect |
|---|---|
| `sliderBubble`, `wheelStep`, `fineFactor`, `doubleClickReset` | read by `HSlider`: the value bubble, 0.5/1/2 % per wheel notch or arrow key, Shift 5× or 10× finer, double-click reset |
| `uiSize` | the interface scale, applied at the next start |
| `startPage`, `settingsPage` | the page SweetCandy opens on (`welcome` by default, any page, or `last`); the page used last |
| `window` | the window's size, place and maximised state (see above) |
| `meterRate` fluid · smooth · balanced · light | smooth updates 60 times a second, balanced 30; fluid is 60 plus a glide between updates for faster screens; light analyses at 30 and repaints at 15, so peaks are not missed |
| `micBar` | hides the live bar and stops its analysis (`updateScope` returns at once) |
| `renderer` auto · gpu · software | read by `main.cpp` before the first window; "Restart SweetCandy" starts a new process (the AppImage file itself when run from one, `$APPIMAGE`) that waits for the old one's instance lock (`BM_WAIT_FOR_LOCK`) and quits the old one |
| `notify*`, `toastDuration` | `showToast(text, kind)` drops a message whose kind is switched off. Errors have no kind and always show. Duration 1.6 / 2.6 / 5 s |

Launch at login writes `$XDG_CONFIG_HOME/autostart/bunnymix.desktop` (`Name=SweetCandy`, `Icon=sweetcandy`, `Exec=… --minimized`) and removes it again. From an AppImage, General → App menu (or `--install-menu-entry`) writes `~/.local/share/applications/sweetcandy.desktop` with `Exec=` the AppImage file and copies the icon to `~/.local/share/icons/hicolor/scalable/apps/sweetcandy.svg`; if the AppImage has moved, the next start rewrites the entry. The file is the setting, so it is right even if someone deletes it by hand. The buffer size is part of the mix (`Session::quantum`): changing it restarts the engine with the new `node.latency`. Device connect and disconnect messages compare the hardware list across registry updates, and stay quiet for the first 3 s after the engine starts, while PipeWire is still announcing what is already there.

### Decision: the look is a set of live tokens with a draft, an applied copy and a history

Everything Customize changes is a **token**: about 90 named values (colours, font families, sizes and weights, corner radius, spacing, control sizes, styles, widths, transparency, motion, and the background). `ThemeStore` (`src/app/theme_store.*`) owns them and QML reads them as the singleton `Studio`. Its `tokens` object is a `QQmlPropertyMap` with one property per token, and a value is written only when it changes, so moving one slider re-evaluates only the bindings that use that token. `Theme.qml` maps the tokens onto the names every control already used (`Theme.hot`, `Theme.fs`, `Theme.r(n)`, `Theme.sp(n)`, `Theme.ctl(n)`), so the pages did not need a second styling system.

Each token has a spec in one table (`kSpecs`): its group, kind (colour, font, number range, choice, switch, picture), default and limits. Every value from the UI or from a file goes through it: colours must parse, numbers are clamped, choices must be listed, and a picture name must be a hash SweetCandy made. A colour or font can be left empty to mean *automatic*: it then follows a linked token (focus follows the accent, headings follow body text, meter colours follow the palette), so a theme of only a few colours still looks finished. A font that is not installed falls back to Rubik and is listed as an issue.

There are three copies of the look: the **draft** on screen, the **applied** look, and the history. `set` changes the draft live; `commit` (on release, or 400 ms after a slider stops) records one undo step, capped at 100. `reset` goes back to the applied look, `restoreDefaults` loads Candy Pink, and only `apply` writes `~/.config/bunnymix/look.json` (format `sweetcandy-look`, version 1, written with `QSaveFile`). The audio engine never sees any of it.

Themes are files in `~/.config/bunnymix/themes/<id>.json` (format `sweetcandy-theme`, version 1, grouped as colors, frame, type, ui, layout, effects and background); SweetCandy's ten are built in and cannot be overwritten. Exporting embeds the background picture as base64 when it is under 8 MB, and importing validates every value and stores the picture under its SHA-1 name. Added fonts are copied to `~/.local/share/bunnymix/fonts` and loaded with `QFontDatabase`.

A background picture is decoded once at screen size. A blurred one is made off the UI thread (a three-pass box blur on a copy at most 1280 px wide), 120 ms after the blur slider stops, and cached as a JPEG in `~/.cache/bunnymix/backgrounds`, so the window only ever draws a plain image. SweetCandy copies each chosen picture to `~/.local/share/bunnymix/backgrounds/<sha1>.<ext>`; at start-up it removes copies and cached blurs that neither the applied look, the draft nor a saved theme uses. **Your pictures** (`findPictures`) lists the newest pictures in the Pictures, Downloads and Desktop folders and one folder below them, only in formats this Qt can read (WebP needs the Qt image-formats plugin, which the AppImage carries). Choose picture… uses the desktop portal's file window when `org.freedesktop.portal.FileChooser` answers on the session bus, and a path box otherwise. The readability check measures WCAG contrast between text and cards over the background, using the picture's average colour, and warns below 4.5:1.

Card frames are `FrameItem`s: the ornament is drawn once into four strips along the edges, in whole screen pixels, and cards with the same size and look share them. The middle of a card costs nothing, and page switches draw each frame once. Background patterns are one small tile per colour pair from `image://pattern`.

Line icons are recoloured by an image provider (`image://icon/<name>/<colour>`), so dark themes get light icons without a second set of files. Without `look.json`, the first start builds the look from the older app settings, so nothing changes for someone updating.

### Decision: the live mic bar reads the real signal through a lock-free tap

The bar must show the microphone's actual audio, with no effect on the audio path. The engine's mixer (`processChunk`) copies one strip's samples, either as they arrive or after the voice chain ("Clean"), into a ring of 8192 atomic floats (`ScopeTap` in `meters.h`): relaxed stores plus one release store of the write position per block. That is about 256 stores per quantum, with no locks, allocation or system calls, and nothing for the audio thread to wait on. Nothing in the audio path is buffered or delayed for it.

The GUI reads the newest 4096 samples on each tick (60 a second by default), and `MicScope` (`src/core/mic_scope.*`, plain C++ with unit tests) turns them into:

* the level (RMS) and peak in dBFS, with meter ballistics;
* an envelope history of about 8.5 s (256 frames at 30 a second, 512 at 60), which scrolls at the same speed at either rate (the waveform view);
* 48 log-spaced bands from a Hann-windowed 1024-point FFT (the spectrum view).

`MicVisualizer` (a `QQuickPaintedItem`, so it works the same with the software renderer) repaints only when a new frame arrives. Below −56 dBFS RMS the display rests. Once the history has scrolled empty, `scopeChanged` is no longer emitted, so a silent mic costs no repaints. The tap follows the selected hardware channel, the microphone by default.

### Visual identity

Soft pastel pink with white and soft black. The window is a light pastel pink, cards are white, and text and line icons are a warm soft black (`#231a20`, never pure black). Pinks mark what you hear and what is active, a deeper berry pink marks virtual mics, and rose marks warnings. All colours are tokens in `qml/Theme.qml`. Some token names (`plum`, `lavender`, `lilac`) are just names: `plum` is the heading colour, the others are pinks. Text contrast is measured: body text is 14:1 on the background and 17:1 on cards, secondary text 5.7:1 and 6.8:1, white on rose 4.7:1. There is no blue, and no second accent hue. Licorice is the dark theme: soft black surfaces with the same pinks. Depth comes from cheap soft shadows (`controls/SoftShadow.qml`: two translucent rounded rectangles, no shader effects or offscreen layers).

The artwork is original and made for SweetCandy: pastel pink and white sweets with soft black ink outlines and white highlights. The **app icon** (`assets/icons/sweetcandy.svg`, with PNG renders in `packaging/icons/`) is a round wrapped candy with pink and white stripes and pleated pink wrapper ends, tilted on a soft pink rounded tile with a black and a white twinkle: bold shapes and thick lines so it still reads as a candy at 16 px. `assets/icons/candy-line.svg` is the same motif as a line icon (the Welcome page and About). The decorations are sweets: a banner of treats (a swirl lollipop with a black ribbon bow, wrapped candies, a heart candy, sprinkles and twinkles) for the Welcome and Overview banners and the start screen, a lollipop with a candy (a card corner), and a wrapped candy with a heart candy beside page titles and in empty lists (`assets/deco/`). There are no characters. Customize → Effects → SweetCandy decorations turns the decorations off. The art is compiled into the binary as Qt resources, so it never needs the network. Images that are not visible are given an empty source, so they are not decoded. The start screen's banner is loaded off the UI thread with `cache: false`, so its pixels are freed when the screen goes away.

### Decision: ink drawings as plain SVG, drawn by a script

Qt SVG renders SVG Tiny 1.2: no filters, masks or clip paths on Qt 6.4, so brush texture cannot come from effects. Bitmaps would look right but cost far more space and blur on HiDPI. Instead `tools/art/draw_art.py` (with `brush.py` and `pencil.py`, needs Shapely) describes each picture as shapes and turns them into ordinary fills:

* **ink lines are filled shapes, not strokes**: each one swells from a fine tip to full weight and thins out again, with a little pen-pressure noise and hand tremor, and it is heavier on the shadow side of a shape;
* closed outlines are drawn in **one or two overlapping strokes**, the way an illustrator lifts the pen;
* candy stripes and lollipop swirls are bands (buffered lines) clipped to the shape of the candy;
* shadows are **crescents** (the shape minus itself shifted towards the light), so a round candy gets its shaded side in a deeper pink.

The output is deterministic (fixed seeds), so `python3 tools/art/draw_art.py` regenerates the same files. Fills render faster in Qt SVG than dashed hatching. Glows are radial gradients.

The colours stay in the palette: pastel pink (`#f59bbd`) and a deeper pink for shading, warm white, and soft black ink (`#231a20`) for outlines, the bow and some sprinkles.

### Decision: thumbless bar sliders that follow the pointer

`controls/HSlider.qml` is a control the app owns, wired to real parameters through the controller (`bm.setStrip`, `bm.setBus`). It is a wide rounded bar (12 px) with no thumb and no dots. The pink fill *is* the value, and its leading edge is where you grab it:

* **While dragging**, the fill's edge is bound to the pointer, and every move is sent to the engine at once, with no smoothing between the hand and the audio. The engine applies it within one PipeWire cycle, ramped to avoid clicks. Pressing within 8 px of the edge (or with Shift) grabs it without a jump; pressing elsewhere jumps there and keeps dragging.
* **Anything else** (a click on the bar, double-click reset, wheel, arrow keys, a profile load) applies the value immediately and only *eases the picture* there in 160 ms.
* **Precision:** Shift-drag is 5× finer; the wheel and arrow keys step 1 % (0.2 % with Shift); Page Up/Down step 10 %; Home resets to the default. Settings → Slider Customization changes the step (0.5/1/2 %), the Shift factor (5× or 10×) and whether double-click resets.
* **Feedback:** on hover the bar grows by 3 px and a soft white line marks the edge. Pressing grows it by 4 px and shows the value in a bubble (which can be turned off). The rest height is 12 px, or 9 or 15 px in the Slim and Bold sizes. All of these are short eased animations. The value is always shown in a chip on the right. Balance fills from the centre (empty means centred, and the chip says "Center").
* **Cost:** nothing animates while idle. An edit takes under 1 ms to publish and to update every bound control (median).

The live mic bar follows the same look: a smooth mirrored waveform ribbon or wide rounded spectrum bars on a single hairline, with nothing drawn for silent parts (no resting dots).

### Decision: the UI only redraws when something visible changes

A mixer window is often left open all day, so an idle SweetCandy must not keep drawing frames. The rules:

* **No animation loops forever.** Transitions are one-shot. A single endless animation anywhere would keep the renderer at 60 frames per second.
* **Meters update only while they change.** The controller samples meters on each tick but emits `ticked()` (which makes QML re-read meters and repaint) only while the quantised picture (0.25 dB steps, a pixel or less) changes, plus 6 s so history graphs scroll to rest. A silent mixer stops repainting. A history graph that is one flat line stops repainting too.
* **Hidden windows ⇒ no UI work.** `main.cpp` watches the main window's exposure (hidden, minimised, or on Wayland no longer receiving frame callbacks), When it cannot be seen, the controller stops the meter timer altogether. Audio is unaffected: the engine runs on its own thread.
* **One telemetry snapshot per tick** (`selectedTelemetry`), shared by every voice-chain card, instead of each card building its own map every frame. The status chip is sampled once a second and only re-rendered if its text changes.
* **Knobs draw their arc with a small `Canvas`** that repaints when the value changes, instead of a `Shape` with an 8× multisampled offscreen layer per knob. Tooltips are created on hover, not kept alive per button.

### Decision: Qt's software renderer when there is no GPU

Qt Quick renders with OpenGL/Vulkan by default. Without a GPU (VMs, some containers, broken drivers), Mesa emulates the GPU on the CPU (llvmpipe) and every frame repaints the whole window. Qt's own software renderer repaints only the changed parts and needs no GPU driver, and SweetCandy stops Qt's Wayland and X11 plugins from loading the driver at startup when it uses it. So `--renderer auto` (the default, also Settings → Performance → Renderer) always picks the software renderer, on machines with a GPU too: on a real desktop (Hyprland) Qt's OpenGL path showed only a white window, while the software renderer worked, and the software renderer is what every test runs. `--renderer gpu|software`, `BM_RENDERER`, or Qt's own `QT_QUICK_BACKEND` override it. The UI uses nothing the software renderer lacks (no shader effects, no `Shape`, no layers), and both produce the same picture.

## Why not JUCE?

JUCE was listed as optional. It isn't used for the engine because PipeWire already is the audio device layer (JUCE would add a second one), its licensing (GPLv3 or commercial) adds friction, and plain C++ DSP keeps the RT path small and fully testable. It remains a candidate for the VST3 host and plugin-editor embedding later; with the VST3 SDK now MIT-licensed, a direct host on the SDK's hosting helpers is the lighter option.

## Files

| Path | What |
|---|---|
| `src/dsp/` | `eq.h` biquads/EQ/HPF · `dynamics.h` gate/expander/compressor/limiter/de-esser/AGC · `reverb.h` · `denoise.*` RNNoise wrapper · `voice_chain.*` |
| `src/core/` | `params.*` model · `mixer.*` RT mix · `mic_scope.*` mic bar analysis · `session.*` JSON · `pw_engine.*` PipeWire · `default_device.*` "System default" choice · `triple_buffer.h` · `meters.h` · `instance_lock.h` |
| `src/app/` | `main.cpp` · `controller.*` QML bridge · `theme_store.*` the look, themes, fonts and backgrounds (`Studio`) · `icon_provider.h` recoloured icons · `pattern_provider.h` background patterns · `frame_item.*` card frames · `mic_visualizer.*` the mic bar's waveform/spectrum item |
| `src/tools/` | `headless_main.cpp` · `offline_main.cpp` · `latency_main.cpp` (`bunnymix-latency`, measures a path's real delay) · `wav.*` |
| `qml/` | `Main.qml` (the window, sidebar tree and page loader), `MicBar`, `pages/`, `settings/` and `customize/` (the 26 pages), `studio/` (colour, font and file pickers, token sliders, the preview and the Studio bar), `Background`, `VoiceChainCard`, `ChannelCard`, `OutputCard`, `ChannelPicker`, `ModuleGrid`, `ModuleCard`, `EqEditor`, `AppRouting`, `ProfileMenu`, `Welcome`, `Toast`, `Theme`, `controls/` (incl. `Card`, `Page`, `SettingRow`, `SoftShadow`) |
| `assets/` | `deco/` candy decorations · `icons/` line icons and the app icon · `fonts/` Rubik |
| `tools/art/` | `draw_art.py` + `brush.py` (ink and watercolour) + `pencil.py` (shapes, SVG output): draws the app icon and decorations into `assets/` |
| `tests/` | `test_dsp`, `test_mixer`, `test_desktop`, `test_controller`, `test_theme`, `test_ui` (the whole window offscreen: every page, size and option of the look), `quality/denoise_eval.py`, `e2e/run_e2e.py` (no session manager), `e2e/run_e2e_wp.py` (with WirePlumber), `e2e/run_e2e_reconnect.py` (unplug/replug), `e2e/pwenv.sh`, `perf/measure.sh` + `perf/procstat.py` (RAM, CPU, latency), `run_all.sh` |
| `packaging/` | `arch/PKGBUILD`, `arch/build-package.sh`, `appimage/build-appimage.sh`, `sweetcandy.desktop`, `icons/` (PNG renders of the app icon), systemd user unit |
