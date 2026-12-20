# SweetCandy roadmap

These are the things I'd like to add next. There are no dates; they get done when they're done.

## Coming up

- **The window and the background engine working together.** Right now it's one or the other. The plan is for the engine to always run and the window to just connect to it.
- **Lining up timing between channels.** The noise remover delays your voice by 30 ms. An option to delay desktop audio by the same amount on the stream mic would keep everything in sync.
- **Layout editor.** Add and remove inputs, virtual inputs and outputs from the window, not just the config file.
- **EQ on the outputs.** The engine already has it; it needs controls in the window.

## Later

- **A second noise remover.** DeepFilterNet as an option next to RNNoise, tested with the same sound-quality benchmark. RNNoise stays the default.
- **Microphones at other sample rates.** Resampling around the noise remover so it works when PipeWire isn't at 48 kHz.
- **VST3 plugins.** Load your own plugins into the voice chain, with simple controls first and the plugin's own window later.
- **Arch packaging.** An AUR package and automatic test runs on Arch.

## Ideas and bugs

Have an idea or found something broken? Open an issue on GitHub. Please include your distro, `pipewire --version`, your mic, and what you expected to happen.
