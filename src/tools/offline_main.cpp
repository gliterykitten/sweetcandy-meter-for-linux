// SPDX-License-Identifier: GPL-3.0-or-later
// bunnymix-offline — run a WAV file through a SweetCandy voice chain.
//
// Uses exactly the same DSP code as the live engine. Handy for auditioning
// settings on a recording and for the automated quality tests.
//
//   bunnymix-offline in.wav out.wav                       default mic chain
//   bunnymix-offline in.wav out.wav --profile "Stream"    chain of strip 1 in a profile
//   bunnymix-offline in.wav out.wav --denoise-only 30     RNNoise only, 30 dB reduction
//   bunnymix-offline in.wav out.wav --preset noisy        a voice preset, as the app applies it
//   bunnymix-offline in.wav out.wav --compensate          remove the chain latency
#include <cstdio>
#include <cstdlib>
#include <string>

#include "core/session.h"
#include "dsp/voice_chain.h"
#include "dsp/voice_presets.h"
#include "wav.h"

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr,
                 "usage: bunnymix-offline IN.wav OUT.wav [--profile NAME [--strip N]] [--config FILE]\n"
                 "                        [--preset NAME] [--denoise-only DB] [--compensate]\n");
    return 2;
  }
  const std::string in = argv[1], out = argv[2];
  std::string profile, config, preset;
  int strip = 0;
  float denoiseOnly = -1.0f;
  bool compensate = false;
  for (int i = 3; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
    if (a == "--profile") profile = next();
    else if (a == "--config") config = next();
    else if (a == "--preset") preset = next();
    else if (a == "--strip") strip = std::atoi(next().c_str()) - 1;
    else if (a == "--denoise-only") denoiseOnly = static_cast<float>(std::atof(next().c_str()));
    else if (a == "--compensate") compensate = true;
  }

  bm::wav::Audio audio;
  std::string err;
  if (!bm::wav::read(in, audio, &err)) {
    std::fprintf(stderr, "%s: %s\n", in.c_str(), err.c_str());
    return 1;
  }
  if (audio.sampleRate != 48000) std::fprintf(stderr, "warning: %d Hz — AI denoise needs 48000 Hz and will be bypassed\n", audio.sampleRate);
  if (audio.channels > 2) {
    std::fprintf(stderr, "only mono or stereo files are supported\n");
    return 1;
  }

  bm::dsp::ChainParams chain;
  if (!preset.empty()) {
    if (!bm::dsp::voicePreset(preset, chain)) {
      std::fprintf(stderr, "unknown preset '%s' (natural, broadcast, noisy, bypass)\n", preset.c_str());
      return 2;
    }
  } else if (denoiseOnly >= 0.0f) {
    chain.denoise.on = true;
    chain.denoise.reductionDb = denoiseOnly;
  } else {
    bm::Session s = bm::defaultSession();
    if (!profile.empty() && !bm::loadProfile(profile, s, &err)) std::fprintf(stderr, "profile: %s\n", err.c_str());
    if (!config.empty() && !bm::loadSessionFile(config, s, &err)) std::fprintf(stderr, "config: %s\n", err.c_str());
    strip = std::max(0, std::min(strip, s.layout.strips() - 1));
    chain = s.params.strip[strip].chain;
  }

  bm::dsp::VoiceChain vc;
  vc.prepare(static_cast<float>(audio.sampleRate));
  vc.setParams(chain);
  const int lat = vc.latencySamples();

  const size_t frames = audio.frames();
  const size_t total = frames + (compensate ? lat : 0);
  std::vector<float> l(total, 0.0f), r(total, 0.0f);
  for (size_t i = 0; i < frames; ++i) {
    l[i] = audio.samples[i * audio.channels];
    r[i] = audio.channels == 2 ? audio.samples[i * 2 + 1] : l[i];
  }
  const bool mono = audio.channels == 1;
  for (size_t i = 0; i < total; i += 256) {
    const int n = static_cast<int>(std::min<size_t>(256, total - i));
    vc.process(l.data() + i, mono ? nullptr : r.data() + i, n);
  }
  const size_t off = compensate ? static_cast<size_t>(lat) : 0;
  for (size_t i = 0; i < frames; ++i) {
    audio.samples[i * audio.channels] = l[i + off];
    if (!mono) audio.samples[i * 2 + 1] = r[i + off];
  }
  if (!bm::wav::write(out, audio, &err)) {
    std::fprintf(stderr, "%s: %s\n", out.c_str(), err.c_str());
    return 1;
  }
  std::fprintf(stderr, "processed %.2f s, chain latency %d samples (%.1f ms)%s\n", double(frames) / audio.sampleRate,
               lat, 1000.0 * lat / audio.sampleRate, compensate ? ", compensated" : "");
  return 0;
}
