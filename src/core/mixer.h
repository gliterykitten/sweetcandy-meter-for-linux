// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — the real-time mixing core.
//
// Deliberately independent of PipeWire: it consumes plain float buffers, so
// the whole signal path (chains, faders, solo/mute, routing, bus processing)
// is unit-tested offline with exact numbers. The PipeWire engine only hands it
// port buffers.
//
// Signal flow per cycle:
//   strip input -> [mono sum] -> voice chain -> fader+balance (ramped)
//              -> sends to every routed bus (ramped on/off, no clicks)
//   bus sum -> [mono] -> EQ -> fader (ramped) -> limiter -> output
#pragma once

#include <memory>
#include <vector>

#include "dsp/voice_chain.h"
#include "meters.h"
#include "params.h"

namespace bm {

class Mixer {
 public:
  static constexpr int kMaxBlock = 1024;  // longer cycles are split into chunks

  /// Non-RT: allocates everything.
  Mixer(const Layout& layout, float sampleRate);

  const Layout& layout() const { return layout_; }
  float sampleRate() const { return fs_; }

  /// RT-safe. `in` holds 2 pointers per strip (L, R), `out` 2 per bus; any
  /// pointer may be null (unlinked port = silence / discarded).
  void process(const MixerParams& p, bool paramsChanged, const float* const* in, float* const* out, int n,
               EngineMeters* meters);

  /// Worst-case processing latency across strips (samples), for display.
  int maxStripLatency() const;

 private:
  void applyParams(const MixerParams& p);
  void processChunk(const MixerParams& p, const float* const* in, float* const* out, int offset, int n,
                    EngineMeters* meters);

  Layout layout_;
  float fs_;
  bool needParams_ = true;
  std::vector<std::unique_ptr<dsp::VoiceChain>> chains_;
  std::vector<dsp::Equalizer> busEq_;
  std::vector<std::unique_ptr<dsp::Limiter>> busLim_;
  std::vector<float> sl_, sr_;               // strip scratch
  std::vector<std::vector<float>> acc_;      // bus accumulators, 2 per bus
  float stripGain_[kMaxStrips][2] = {};      // current (ramped) gains
  float send_[kMaxStrips][kMaxBuses] = {};   // current (ramped) send levels 0..1
  float busGain_[kMaxBuses] = {};
};

}  // namespace bm
