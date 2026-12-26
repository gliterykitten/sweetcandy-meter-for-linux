<p align="center"><img src="assets/icons/sweetcandy.svg" width="112" alt="SweetCandy icon: a striped pink wrapped candy on a soft pink tile"></p>

<h1 align="center">SweetCandy</h1>

<p align="center"><b>A mixer and voice studio for PipeWire on Linux</b><br>
Virtual devices, routing and a clean, natural-sounding microphone for streaming and voice chat.</p>

<p align="center">
<a href="https://github.com/gliterykitten/cherry-mix/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/gliterykitten/cherry-mix?color=e58fb0&label=release"></a>
<img alt="License: GPL-3.0-or-later" src="https://img.shields.io/badge/license-GPL--3.0-d98aa6">
<img alt="Platform: Linux, PipeWire" src="https://img.shields.io/badge/Linux-PipeWire-c97b98">
<img alt="Qt 6" src="https://img.shields.io/badge/Qt-6-f2a0c0">
</p>

<p align="center">
<a href="#install">Install</a> ·
<a href="#tutorial-set-up-your-studio-in-5-minutes">Tutorial</a> ·
<a href="#features">Features</a> ·
<a href="#sound-quality-and-latency">Sound quality</a> ·
<a href="#building-from-source">Build</a> ·
<a href="CHANGELOG.md">Changelog</a>
</p>

![SweetCandy opens on General → Welcome](docs/screenshots/welcome.png)

## What is SweetCandy?

SweetCandy is a little audio studio for your Linux desktop. It sits on top of PipeWire and gives you a mixer, virtual devices and a clean-sounding microphone, all in one window.

If you stream, record or hang out in voice chat, you probably know the problem: OBS hears everything, Discord picks up your fan, and your music is either too loud or not there at all. SweetCandy fixes that by letting you decide where every sound goes:

- your stream gets your voice and your desktop audio on separate tracks,
- your friends on Discord hear only your voice, nice and clean,
- and you still hear everything in your headphones.

Your mic runs through a proper voice chain: AI noise removal (RNNoise) for fans, keyboards and hum, plus a high-pass filter, noise gate, EQ, compressor, de-esser and limiter. You don't have to touch any of it, though. Pick a preset (Natural, Broadcast or Noisy room) and you're done. If you like tweaking, every knob is there.

SweetCandy doesn't add any buffering of its own, so your desktop audio reaches your headphones just as fast as it would without it.

```
 Microphone ─┐                          ┌─ A1 Headphones    (what you hear)
 Line in ────┤   voice chain per strip  │  A2 / A3           (more outputs)
             ├──► fader · mute · solo ──┤
 Desktop ────┤   route to any bus       │  B1 Microphone     ─► every app (default)
 Music ──────┤                          │  B2 Stream Mic     ─► OBS
 Voice Chat ─┘                          └─ B3 Stream Desktop ─► OBS desktop audio
 (virtual inputs:                           (virtual microphones)
  apps play into these)
```

| Microphone | Audio Routing |
|---|---|
| ![Microphone page](docs/screenshots/microphone.png) | ![Audio Routing page](docs/screenshots/routing.png) |
| **Audio Mixer** | **Noise Reduction** |
| ![Audio Mixer page](docs/screenshots/mixer.png) | ![Noise Reduction page](docs/screenshots/noise-spectrum.png) |
| **Overview** | **Equalizer** |
| ![Overview page](docs/screenshots/overview.png) | ![Equalizer page](docs/screenshots/equalizer.png) |
| **Customize → Colors** | **Licorice** |
| ![Colors page](docs/screenshots/customize-colors.png) | ![Audio Mixer in Licorice](docs/screenshots/mixer-dark.png) |
| **Customize → Themes** | **Customize → Frames** (Sakura) |
| ![Themes page](docs/screenshots/customize-themes.png) | ![Frames page in Sakura](docs/screenshots/customize-frames.png) |

## Install

All you need is a Linux desktop with **PipeWire**. If you're on Arch, CachyOS, Fedora, Ubuntu 22.10 or newer, or pretty much any recent distro, you already have it.

### The easy way: AppImage (works on any distro)

**1. Download** [`SweetCandy-1.4.1-x86_64.AppImage`](https://github.com/gliterykitten/cherry-mix/raw/download/SweetCandy-1.4.1-x86_64.AppImage) (also on the [Releases](https://github.com/gliterykitten/cherry-mix/releases) page), or in a terminal:

```bash
curl -LO https://github.com/gliterykitten/cherry-mix/raw/download/SweetCandy-1.4.1-x86_64.AppImage
```

**2. Make it executable:**

```bash
chmod +x SweetCandy-1.4.1-x86_64.AppImage
```

**3. Add it to your app menu and start it:**

```bash
./SweetCandy-1.4.1-x86_64.AppImage --install-menu-entry
```

That's it. SweetCandy is now in your app launcher like any other app. You can add or remove the menu entry later from inside SweetCandy too (**General → General → App menu**). If you ever move the AppImage somewhere else, just open it once from its new spot and the menu entry will follow.

The AppImage carries everything it needs except PipeWire, which it takes from your system. If it complains about `fusermount`, install `fuse3` (on Arch: `sudo pacman -S fuse3`).

### On Arch or CachyOS: build a package

Prefer a real pacman package? This builds SweetCandy from source against your system's Qt.

```bash
sudo pacman -S --needed git base-devel
```
```bash
git clone https://github.com/gliterykitten/cherry-mix.git
```
```bash
cd cherry-mix
```
```bash
./packaging/arch/build-package.sh
```

The script grabs the dependencies, builds SweetCandy, runs the tests and installs it. It'll ask for your password and a `Y` to confirm. After that, open **SweetCandy** from your app menu or type `sweetcandy` in a terminal.

### Getting new versions

- **AppImage:** download the new file and run it once with `--install-menu-entry`.
- **Arch package:** in the `cherry-mix` folder, run `git pull`, then `./packaging/arch/build-package.sh` again.

Your mix, profiles and settings stay put. They live in `~/.config/bunnymix/` (that's just SweetCandy's internal name).

### Removing SweetCandy

- **AppImage:** in SweetCandy, click **General → General → App menu → Remove**, then delete the file.
- **Arch package:** `sudo pacman -R bunnymix`.

Want your settings gone too? Delete `~/.config/bunnymix/`.

## Tutorial: set up your studio in 5 minutes

When you open SweetCandy it starts on **General → Welcome**, which walks you through these same steps with a button for each one. Here they are:

**1. Choose your headphones.**
Go to **Audio → Audio Devices** and pick your headphones or speakers for **A1**. That's what you'll hear.

**2. Check your microphone.**
Go to **Audio → Microphone**. SweetCandy uses your default mic, but you can pick a different one here. Say something and watch the bar at the bottom move with your voice.

**3. Clean up your voice.**
Go to **Audio → Audio Processing** and click a preset:

| Preset | Use it for |
|---|---|
| **Natural** | A quiet room. Light noise removal and gentle levelling. Start here. |
| **Broadcast** | Streaming and podcasts. A fuller, warmer "radio" voice. |
| **Noisy room** | Loud fans, PC hum, a clacky keyboard. Stronger noise removal, and silence between your sentences. |
| **Bypass** | Your mic, untouched. |

Flip the mic bar to **Clean** to see your voice the way Discord and OBS get it.

**4. Send your desktop audio through SweetCandy.**
In your system sound settings, set the output to **SweetCandy Desktop**. Or move just the apps you want on **Mixer → Audio Routing**. Send your music player to **SweetCandy Music** so you can turn it up or down on its own.

**5. Connect OBS.**
Add two *Audio Input Capture* sources: **SweetCandy Stream Mic** (your voice) and **SweetCandy Stream Desktop** (everything else). They show up as separate tracks.

**6. Connect Discord.**
SweetCandy makes **SweetCandy Microphone** your system's default input, so Discord, browsers and games already hear your clean voice, with nothing to pick. In Discord's *Voice & Video*, leave Input on Default (or pick **SweetCandy Microphone**) and set Output to **SweetCandy Voice Chat**. Then turn off Discord's own noise suppression and echo cancellation. SweetCandy already cleans up your voice, and cleaning it twice makes it sound worse.

**7. Balance the mix.**
On **Mixer → Audio Mixer**, set the volume of each channel and use the A/B buttons to choose where it goes. For example, keep game sound off SweetCandy Microphone so your friends don't hear it twice.

**8. Save it.**
Under **General → General → Profiles**, save your setup as a profile ("Streaming", "Gaming", "Calls") and switch between them with one click.

### Tips

- Text too small or too big? **Customize → Typography** changes it right away. **Customize → Layout → Interface size** (100–175 %) scales the whole window after a restart.
- Double-click a slider to reset it. Click anywhere on it to jump there, and hold Shift for fine control.
- On the Equalizer, drag a dot left and right for frequency, up and down for gain, and use the mouse wheel for width.
- Keyboard: Ctrl+1 to Ctrl+5 pick a group, Ctrl+F searches every setting, Ctrl+Q quits.
- `sweetcandy --page mixer` opens a page directly.

### Make SweetCandy yours

Everything about the look lives under **Customize**. Changes show up as you make them, so you can try things freely: the bar at the bottom has Undo, Redo and Reset, and nothing is kept until you click **Apply**. **Restore defaults** brings back SweetCandy's own look at any time.

- **Typography**: a font, size and weight for body text, headings, buttons and labels. Use any font on your system, or add a `.ttf` or `.otf` file under **Your fonts**.
- **Colors**: every colour of the window, from the accent to slider fills, meters and focus rings. Leave a colour on *Automatic* and it follows the ones it belongs with. A readability check tells you when text gets hard to read. **Every colour from one** builds a whole palette from a single colour you like.
- **Themes**: Candy Pink, Vanilla Cream, Bubblegum, Strawberry Milk, Cotton Candy, Sakura and Ballet Ribbon, three dark ones (Licorice, Midnight Berry and Cherry Cola), plus your own. Save, rename, duplicate and delete them, switch between light and dark, and share a theme as a single file (a background picture goes inside it).
- **Backgrounds**: a solid colour, a gradient, a pattern (hearts, dots, gingham, stripes or candies) or your own picture, with fit, position, opacity, blur and a readability layer that keeps text clear. Pictures from your Pictures, Downloads and Desktop folders show up as thumbnails to click, or drop one from your file manager onto the page.
- **Frames**: a double line, stitches, pearls, lace, a ribbon with a bow or a glow around your cards, or around the whole window.
- **UI Appearance**, **Layout** and **Effects**: corner roundness, borders, shadows, spacing, control sizes, button and slider styles, sidebar and card widths, a sidebar with only icons, window and panel transparency, and animations at the speed you like.
- **Presets**: one click for Compact, Roomy, Large text, Sharp, Soft, Minimal or Calm.

Your themes are kept in `~/.config/bunnymix/themes`, added fonts in `~/.local/share/bunnymix/fonts`, and the look you applied in `~/.config/bunnymix/look.json`.

### Hyprland

SweetCandy's app id is `sweetcandy`, so window rules look like this:

```ini
# ~/.config/hypr/hyprland.conf
windowrulev2 = float, class:^(sweetcandy)$             # optional: open floating
windowrulev2 = opacity 0.98 0.96, class:^(sweetcandy)$ # optional: with blur behind it
```

### Tray and closing the window

Closing SweetCandy's window (the close button, or Super+Q on Hyprland) only hides it: your mic processing and virtual devices keep running. To bring it back, click the candy in your tray, or just open SweetCandy again from the app menu. To really quit, use **Quit SweetCandy** in the tray menu or press **Ctrl+Q** in the window.

The tray icon shows up in any bar with a system tray: waybar's `tray` module, KDE Plasma, or GNOME with the AppIndicator extension. **Start with System** (in the tray menu, or **General → General → Launch at login**) starts SweetCandy hidden in the tray when you log in. It uses the standard autostart folder (`~/.config/autostart`), which KDE, GNOME and Hyprland with uwsm read. If SweetCandy doesn't start at login on Hyprland, add it to your Hyprland config's startup commands (`exec-once`), with `--minimized` after the program, for example `sweetcandy --minimized` or `~/SweetCandy-1.4.1-x86_64.AppImage --minimized`.

### Run it without the window

```bash
systemctl --user enable --now bunnymix-engine
```

The background engine uses whatever you set up in the window. Only one of them can run at a time, and the window will tell you if the background service is already running.

### Troubleshooting

| Problem | Fix |
|---|---|
| "SweetCandy couldn't reach PipeWire" | Start PipeWire: `systemctl --user enable --now pipewire pipewire-pulse wireplumber` |
| No sound in your headphones | **Audio → Audio Devices** → choose your headphones for **A1** |
| No tray icon | Your bar needs a system tray (on waybar, add the `tray` module). Without one, open SweetCandy from the app menu to bring its window back |
| OBS or Discord doesn't list the SweetCandy mics | SweetCandy (or its background service) has to be running. The virtual devices only exist while it is |
| Moving apps between devices doesn't work | Install `wireplumber` |
| *fusermount not found* when starting the AppImage | Install `fuse3` |
| SweetCandy isn't in the app menu after `--install-menu-entry` | Some launchers only look for new apps at login. Log out and back in |
| Text is too small or too big | **Customize → Typography**, or **Customize → Layout → Interface size** and **Restart SweetCandy** |
| The window is blank or white | Start it with `--renderer software` and set **Application → Performance → Renderer** to Automatic or Software |
| SweetCandy uses a lot of memory | Check **Application → Performance → Renderer** and set it to Automatic. GPU mode loads your graphics driver, which takes a lot more memory |

## Features

- **One window**: a sidebar with five groups (General, Customize, Audio, Mixer, Application) and 26 pages, searchable with Ctrl+F.
- **Virtual inputs** (`SweetCandy Desktop`, `Music`, `Voice Chat`) and **virtual microphones** (`Microphone`, `Stream Mic`, `Stream Desktop`).
- **SweetCandy Microphone is your default input**: every app uses your processed voice without picking a device. The choice is kept across reboots, and apps go back to your real mic while SweetCandy isn't running. Turn it off under **Audio → Audio Devices**.
- **Lives in the tray**: closing the window hides it and the audio keeps running. The tray menu has Show, Hide, Start with System and Quit.
- **Mixer**: per-channel volume, balance, mute, solo, mono, and routing to any output; meters with peak hold that move at 60 frames a second.
- **Voice chain**: AI noise suppression (RNNoise), high-pass, noise gate, expander, AGC, 5-band parametric EQ, de-esser, compressor, reverb, limiter. Any order, on any channel, with presets.
- **App routing**: move any app's playback or recording to any SweetCandy channel.
- **Profiles** for different setups.
- **Hot-plug**: devices are re-linked automatically when you unplug them and plug them back in.
- **Live mic bar**: waveform or spectrum of your real mic signal, raw or after processing.
- **Make it yours**: fonts, colours, themes, frames, backgrounds, corners, spacing and sizes under **Customize**, with a live preview, undo and redo. Nothing changes for good until you click Apply.
- **Readable at any size**: Customize → Layout → Interface size scales the whole window to 100, 125 (default), 150 or 175 %.
- **Desktop integration**: a normal resizable window that remembers its size, native on Wayland and X11, with an app-menu entry.
- **Headless engine** with a systemd user service.

## Sound quality and latency

I didn't want to just say "it sounds good", so the repo has tests that measure it. Everything below comes from `tests/run_all.sh`, using the exact same audio code the app runs.

### Voice presets

`tests/quality/preset_eval.py` takes synthetic speech, mixes in fan hum, keyboard clatter and hiss, and runs it through each preset exactly the way the app does. Lower background is better; for the artifact score, around 9 means no artifacts at all.

| Preset | Background, normal room | Background, loud room | Metallic artifacts¹ | Change to clean speech² |
|---|---|---|---|---|
| (no processing) | −11.0 dB | −3.5 dB | 8.7 | — |
| Natural | −30.2 dB | −20.2 dB | 10.3 | 1.5 dB |
| Broadcast | −28.2 dB | −18.8 dB | 14.3 | 3.4 dB (that's its EQ, on purpose) |
| Noisy room | −30.7 dB | −21.7 dB | 48.6 | 1.9 dB |

¹ How "chirpy" the pauses sound (spectral kurtosis). Plain steady noise scores about 9.
² How much a preset changes a voice recorded with no noise at all (log-spectral distance).

The Noisy room preset stops at 30 dB of noise removal on purpose. Pushing RNNoise harder only makes the room about 2 dB quieter, but the pauses start to sound metallic. More numbers in [docs/PERFORMANCE.md](docs/PERFORMANCE.md).

### Latency

Measured end to end through PipeWire with `bunnymix-latency`, at a quantum of 256 samples:

| Path | Delay |
|---|---|
| Desktop audio → SweetCandy → headphones (A1) | 5.33 ms, exactly the same as without SweetCandy (that's PipeWire's own quantum). **SweetCandy adds 0 ms** |
| Desktop audio → virtual mic B3 | 1.50 ms (the limiter looking ahead) |
| Microphone → full voice chain → virtual mic | 32.96 ms, 30 ms of which is the AI noise removal |

No audio path can be truly zero. If you need the mic faster, turn off AI noise removal on that channel to save its 30 ms, or lower PipeWire's quantum. The header at the top of the window always shows the live figure.

## Building from source

Requirements: CMake 3.21+, a C++20 compiler, PipeWire 0.3 development files, Qt 6.4+ (Base, Declarative, Svg), RNNoise and nlohmann-json.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
```
```bash
cmake --build build
```
```bash
./build/bunnymix
```

To build the AppImage (it also needs `qt6-wayland`):

```bash
packaging/appimage/build-appimage.sh
```

### Command-line tools

```bash
bunnymix-engine --list-devices                       # what PipeWire sees
bunnymix-offline in.wav out.wav --preset natural     # run a recording through a voice preset
bunnymix-offline in.wav out.wav --profile "Stream"   # ...or through a saved profile's mic chain
bunnymix-latency --to <mic node> --from bunnymix.vmic1   # measure real mic → virtual mic delay
```

### Tests

```bash
tests/run_all.sh build
```

This runs the unit tests, the sound-quality benchmarks and end-to-end tests. The end-to-end tests start their own **private** PipeWire, so your real audio is never touched. They check routing, WirePlumber, plugging devices in and out, the mic bar, and click through every page and slider with a real mouse and keyboard.

Test dependencies on Arch:

```bash
sudo pacman -S --needed python-numpy python-scipy espeak-ng wireplumber xorg-server-xvfb xdotool sway python-dbus-next
```

## Things it can't do yet

- The window and the background engine can't run at the same time. It's one or the other for now.
- The output buses have an EQ inside the engine, but no controls for it in the window yet. Adding or removing channels and outputs is only possible in the config file for now.
- On Wayland your compositor decides where the window opens. SweetCandy remembers its size and whether it was maximised (and on X11, its position too).
- The AppImage bundles Qt 6.4 and needs glibc 2.39 or newer (Ubuntu 24.04, Fedora 40, current Arch and CachyOS). The Arch package uses your system's Qt.

What I'd like to add next is in the [roadmap](docs/ROADMAP.md): the window and background engine working together, lining up the timing between channels, a layout editor, DeepFilterNet as a second noise remover, and VST3 plugins.

## Documentation

- [Architecture](docs/ARCHITECTURE.md): how the engine, DSP and interface fit together
- [Sound and latency measurements](docs/PERFORMANCE.md): how they were measured, and the full numbers
- [Roadmap](docs/ROADMAP.md)
- [Changelog](CHANGELOG.md)

## Contributing

Found a bug or something sounds off? Please open an issue! It helps a lot if you include your distro, your PipeWire version (`pipewire --version`) and, if you can, a short recording run through `bunnymix-offline`. Pull requests are welcome too; just run `tests/run_all.sh build` first.

## License

SweetCandy is made by gliterykitten and is free software under the [GNU General Public License v3.0 or later](LICENSE).

- [RNNoise](https://gitlab.xiph.org/xiph/rnnoise) by Xiph.Org and Jean-Marc Valin: BSD-3-Clause.
- [Rubik](https://github.com/googlefonts/rubik) typeface by Hubert and Fischer: SIL Open Font License 1.1 (`assets/fonts/Rubik-OFL.txt`).
- The candy icon and artwork were drawn just for SweetCandy (`tools/art/draw_art.py`).
