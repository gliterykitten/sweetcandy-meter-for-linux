# Sound quality and latency: how they were measured

Everything here was measured with the tools in this repository, not
guessed. You can rerun them on your own machine. The numbers come from a
test container, so a real desktop will differ a little.

## Tools

| Tool | What it does |
|---|---|
| `tests/perf/measure.sh BUILD [OUT.jsonl]` | Starts a private PipeWire + WirePlumber and fake devices (a headset and a mic), then runs the engine and the GUI. It samples CPU and memory from `/proc` (`tests/perf/procstat.py`) while nothing plays, while audio plays, and with the window hidden, so you can check it on your own machine. Never touches your real audio session. |
| `bunnymix-latency` | Measures real end-to-end delay through the PipeWire graph. It plays a voice-like test signal into one node, records another, and cross-correlates the two. Both sides are timestamped with the graph clock, so the result is exact to the sample. It also checks itself: 6 one-second windows must agree, and the recording must have no gaps. |

```bash
bunnymix-latency --direct                                   # player linked straight to recorder: must be 0
bunnymix-latency --to bunnymix.vin1 --from bunnymix.vmic3    # desktop input -> virtual mic B3
bunnymix-latency --to <your mic node> --from bunnymix.vmic1  # mic -> virtual mic B1, full voice chain
```

## Test machine

Ubuntu 24.04 container, PipeWire 1.0.5, WirePlumber 0.4.17, Qt 6.4, 48 kHz,
quantum 256, no sound card and no GPU.

## Latency

| Path | Delay | Comes from |
|---|---|---|
| Player linked directly to recorder (tool self-check) | 0 samples | — |
| Into a sink, out of its monitor, **no SweetCandy** (control) | 256 samples = 5.33 ms | one PipeWire quantum at the sink boundary |
| Desktop input → engine → A1 → headset monitor | 256 samples = 5.33 ms | the same quantum: **SweetCandy adds 0 samples** |
| Desktop input → engine → virtual mic B3 | 72 samples = 1.50 ms | bus limiter look-ahead |
| Mic → full default voice chain → virtual mic B1 | 1582 samples = 32.96 ms | AI Denoise 1440 samples (10 ms RNNoise framing + 20 ms model delay), plus gate/limiter look-ahead |

All results: 6/6 windows agree, 0 gaps. The RNNoise model delay was also checked offline: a lag of 960 samples
gives a correlation of 0.992 with the input.

SweetCandy does not add buffering of its own. The only delay is the algorithmic
look-ahead the processors need. A device boundary costs one quantum, as it
does for any PipeWire app, so a lower quantum (`pw-metadata -n settings 0 clock.force-quantum 128`)
lowers it. Zero latency is not possible. To lower the mic path, turn off AI Denoise
on that strip (−30 ms).

The engine's real-time callback was reviewed: it makes no allocations and
takes no locks. Parameters reach it through a triple
buffer, and meters leave it through atomics.

## Voice presets

`tests/quality/preset_eval.py` runs each preset through `bunnymix-offline
--preset NAME --compensate`, which uses the preset definitions the app uses
(`src/dsp/voice_presets.h`). The input is espeak-ng speech with fan hum,
keyboard clatter and hiss at 10 dB and 0 dB SNR, plus a separate take with
steady fan and hiss only, used for the musical-noise score.

- **Noise floor**: pause level minus talk level. This is what a listener
  hears, and make-up gain or AGC don't change it.
- **SI-SDR**: fidelity to the clean speech.
- **LSD**: log-spectral distance from the clean speech while talking, after
  level matching (100 Hz to 8 kHz).
- **Musical noise**: spectral kurtosis in pauses at least 200 ms from speech.
  Steady noise is about 9; chirpy artifacts raise it.
- **Clean LSD**: the LSD when the input has no noise at all.

### Denoise amount alone (steady fan and hiss, 10 dB SNR)

| Reduction | Musical noise | Noise floor |
|---|---|---|
| (input) | 8.7 | −11.0 dB |
| 12 dB | 8.7 | −21.5 dB |
| 18 dB | 8.7 | −26.9 dB |
| 24 dB | 9.2 | −31.5 dB |
| 30 dB | 19.2 | −34.3 dB |
| 36 dB | 130.8 | −35.6 dB |
| 45 dB | 314.6 | −36.1 dB |

The blend-back of the original masks RNNoise's own artifacts up to about
30 dB. Beyond that the pauses turn chirpy ("metallic") for less than 2 dB of
extra quiet.

### Choosing the Noisy room preset (10 dB SNR room noise)

All variants use high-pass 100 Hz, compressor −22 dB +4 dB and the limiter;
only the noise stage changes. These are the variants that were tried before settling on the preset.

| Variant | Noise floor | SI-SDR | Musical noise |
|---|---|---|---|
| 45 dB + voice duck + gate | −32.2 dB | 4.3 dB | 82.2 |
| 30 dB + voice duck + gate | −31.7 dB | 4.3 dB | 80.1 |
| 30 dB + voice duck | −31.6 dB | 4.3 dB | 130.5 |
| 30 dB + voice duck + expander | −32.3 dB | 4.3 dB | 105.2 |
| 30 dB + expander | −31.6 dB | 4.3 dB | 171.3 |
| 45 dB + voice duck + expander | −32.8 dB | 4.3 dB | 133.0 |
| 27 dB + gate | −29.9 dB | 4.3 dB | 48.7 |
| 24 dB + voice duck + gate | −30.8 dB | 4.4 dB | 77.6 |
| **30 dB + gate (the preset)** | **−30.7 dB** | **4.3 dB** | **48.6** |

The voice-activity duck opens on false triggers in pauses and lets short
bursts through, so it adds chirps instead of removing them. The noise gate
(range −80 dB, hold 150 ms) silences the pauses without that effect.

### All presets

| Preset | Floor 10 dB | Floor 0 dB | SI-SDR 10 dB | LSD 10 dB | Musical | Clean LSD | Peak |
|---|---|---|---|---|---|---|---|
| (input) | −11.0 dB | −3.5 dB | 7.5 dB | 6.3 dB | 8.7 | — | — |
| Natural | −30.2 dB | −20.2 dB | 6.1 dB | 5.4 dB | 10.3 | 1.5 dB | −9.1 dBFS |
| Broadcast | −28.2 dB | −18.8 dB | 4.2 dB | 6.0 dB | 14.3 | 3.4 dB | −6.7 dBFS |
| Noisy room | −30.7 dB | −21.7 dB | 4.3 dB | 5.5 dB | 48.6 | 1.9 dB | −9.5 dBFS |

SI-SDR is lower for the full presets than for the denoiser alone because
compression and EQ change the waveform on purpose. Broadcast's clean LSD is
its intended EQ. The test fails if any preset's floor is less than 12 dB
below bypass, a peak passes −0.9 dBFS, the musical-noise score passes 60, or
clean speech is coloured by more than 4 dB LSD.

Every preset uses the same modules, so the live mic chain is 32.96 ms with any of them (30 ms of it RNNoise).

## Limits of these numbers

- The container has no real-time scheduling and no sound card. Glitch-free
  audio was checked through DSP overruns (0 in every run) and gap-free latency
  recordings, not by listening on real hardware.
- To check on your own machine: `bunnymix-latency` with your own mic and
  headset, and `tests/perf/measure.sh build` (needs `xdotool`, plus `Xvfb`
  if run without a desktop).
