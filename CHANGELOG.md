# Changelog

New versions of SweetCandy are listed here. Versions follow [Semantic Versioning](https://semver.org/).

## [1.4.1] - 2026-12-26

- Rounded corners are clean at every interface size: no thin lines or notches in see-through boxes.

## [1.4.0] - 2026-12-26

- **Six more themes.** Strawberry Milk, Cotton Candy, Sakura and Ballet Ribbon, and two dark ones, Midnight Berry and Cherry Cola.
- **Frames.** A page in Customize for the edge of your cards: double, stitched, pearls, lace, ribbon or glow, with its own colour and thickness, on every card, only the main ones, or around the whole window.
- **Patterns.** Hearts, dots, gingham, stripes or candies behind everything, as soft or strong as you like.
- **Every colour from one.** Pick a colour on the Colors page and the whole palette follows.
- **Only icons.** Customize → Layout can shrink the sidebar to icons.
- **Smoother.** Pages, buttons and the sidebar move together, and Effects has a speed for the animations. The glow in the corner of the window is one soft light.
- Selected pages and pills are easier to read in dark themes.
- The word "Search" no longer shows up over the sidebar after changing text or sidebar sizes.
- Knob names on the voice pages no longer run into each other with big text.

## [1.3.0] - 2026-12-20

- **SweetCandy.** A new name and a new look: soft pastel pink, white cards and soft black text and icons, a striped candy for the app icon, and candies, lollipops and sprinkles for decoration.
- **New themes.** Candy Pink, Vanilla Cream, Bubblegum and Licorice, a soft black dark theme.
- Your settings, profiles, saved themes and pictures stay as they are. A look that used the old built-in colours moves to the new ones; colours you picked yourself are kept.
- The app menu entry and Start with System switch to the new name on their own. The command and the window app id are now `sweetcandy`, so Hyprland window rules use `class:^(sweetcandy)$`.

## [1.2.1] - 2026-12-19

- **60 frames a second.** Meters, the mic bar and its wave now move at 60 frames a second. Each meter redraws only when its own level changes, so a quiet channel costs nothing. Performance still offers 30 and 15 a second for slower computers.
- **Your pictures.** Backgrounds shows the pictures in your Pictures, Downloads and Desktop folders as thumbnails: one click and it's your background. You can also drop a picture from your file manager onto the page.
- WebP pictures work in the AppImage.
- The file window opens when your desktop has one, and the path box shows when it doesn't.
- Saved themes show their gradient or picture in their preview.
- Pictures you stopped using are cleaned up.

## [1.2.0] - 2026-12-19

- **Customize.** A new group in the sidebar for everything about how SweetCandy looks. Changes show up live, the bar at the bottom has Undo, Redo, Reset and Restore defaults, and nothing is kept until you click Apply.
- **Typography.** Pick a font, size and weight for body text, headings, buttons and labels, from your system or from a font file you add.
- **Colors.** Every colour in the window, including slider fills, meters, focus rings and the faded look of switched-off settings. A readability check warns when text gets hard to read.
- **Themes.** Candy Pink, Vanilla Cream, Bubblegum and Licorice, plus your own. Save, rename, duplicate, delete, switch between light and dark, and share a theme as one file.
- **Backgrounds.** A solid colour, a gradient or your own picture, with fit, position, opacity, blur and a layer that keeps text readable.
- **UI Appearance, Layout and Effects.** Corner roundness, borders, shadows, spacing, control sizes, button and slider styles, sidebar and card widths, transparency and animations.
- **Presets** for a quick start: Compact, Roomy, Large text, Sharp, Soft, Minimal and Calm.
- The profile menu's background shows properly again, and the mic bar's buttons no longer run past its edge.

## [1.1.0] - 2026-12-19

- **SweetCandy Microphone is your default input.** SweetCandy makes its processed mic the system's default input, so Discord, OBS, browsers and games use your clean voice without picking a device. WirePlumber keeps the choice across reboots, and apps go back to your real mic while SweetCandy isn't running. SweetCandy's own Microphone channel keeps listening to your real mic, so it never records itself. Turn it off under Audio → Audio Devices.
- **Tray icon.** A candy in your system tray with Show SweetCandy, Hide SweetCandy, Start with System and Quit SweetCandy. Clicking it brings the window back.
- **Closing hides.** Closing the window (or Super+Q on Hyprland) hides SweetCandy and the audio keeps running. Opening SweetCandy again from the app menu shows the same window. Quit from the tray or with Ctrl+Q.
- **Comes back on its own.** If PipeWire or WirePlumber restarts, SweetCandy reconnects and its devices come back, with no need to restart it.
- **Start with System** starts SweetCandy hidden in the tray.
- B1 is now SweetCandy Microphone and B2 is Stream Mic.

## [1.0.3] - 2026-12-13

The first release of SweetCandy. Here's what's in it:

- **A mixer for PipeWire.** Volume, balance, mute, solo and mono on every channel, level meters, and A/B buttons to send each channel wherever you want.
- **Virtual devices.** Inputs your apps can play into (SweetCandy Desktop, Music, Voice Chat) and microphones OBS and Discord can record from (Stream Mic, Chat Mic, Stream Desktop).
- **A clean voice.** AI noise removal (RNNoise), high-pass, noise gate, expander, auto gain, a 5-band EQ, de-esser, compressor, reverb and limiter, in any order, on any channel. Three presets to start with: Natural, Broadcast and Noisy room.
- **App routing.** Move any app's sound to any SweetCandy channel.
- **Profiles**, so you can switch between setups like "Streaming" and "Calls" in one click.
- **Plug and unplug freely.** Devices reconnect on their own when you plug them back in.
- **A live mic bar** that shows your voice as a wave or a spectrum, before or after the voice chain.
- **One window** with a searchable sidebar (Ctrl+F), smooth scrolling and a soft pink look. The text size goes from 100 to 175 %.
- **A background engine** that runs without the window, as a systemd user service.
- **AppImage** for any distro, plus a package script for Arch and CachyOS.
