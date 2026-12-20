// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — lock-free meter/telemetry block shared by the audio thread
// (writer) and the UI (reader).
//
// Peaks are "max since last read": the audio thread raises them, the UI takes
// and clears them with exchange(0). A race can only make a peak show up one
// frame later; it can never be lost or torn.
#pragma once

#include <atomic>
#include <cstdint>

#include "params.h"

namespace bm {

struct AtomicPeak {
  std::atomic<float> v{0.0f};
  void raise(float p) {
    float cur = v.load(std::memory_order_relaxed);
    while (p > cur && !v.compare_exchange_weak(cur, p, std::memory_order_relaxed)) {
    }
  }
  float take() { return v.exchange(0.0f, std::memory_order_relaxed); }
};

struct StripMeters {
  AtomicPeak in;        // pre-chain input peak (mono max)
  AtomicPeak out[2];    // post-fader L/R
  std::atomic<float> gateGainDb{0}, expanderGrDb{0}, agcGainDb{0}, deEsserGrDb{0};
  std::atomic<float> compressorGrDb{0}, limiterGrDb{0}, vad{0};
  std::atomic<int> latencySamples{0};
  std::atomic<bool> denoiseAvailable{true};
};

struct BusMeters {
  AtomicPeak out[2];
  std::atomic<float> limiterGrDb{0};
};

/// The live microphone view: the audio thread copies the samples of ONE
/// strip into this ring (mono, full rate), the UI reads the newest ones.
/// Writing is a handful of relaxed stores per sample and one release store
/// per block: no locks, no allocation, no extra buffering in the audio path.
/// The UI only reads samples well behind the write position (the ring holds
/// ~170 ms at 48 kHz, the UI reads at most 1024 samples every 33 ms), so a
/// read can never see a half-written block.
struct ScopeTap {
  static constexpr int kSize = 8192;          // power of two
  std::atomic<int> strip{0};                  // which strip to watch (UI writes)
  std::atomic<int> point{0};                  // 0 = input as it arrives, 1 = after the voice chain
  std::atomic<uint32_t> written{0};           // samples written so far (wraps)
  std::atomic<float> ring[kSize];

  /// Audio thread. `r` may be null (mono).
  void push(const float* l, const float* r, int n) {
    uint32_t w = written.load(std::memory_order_relaxed);
    for (int i = 0; i < n; ++i, ++w)
      ring[w & (kSize - 1)].store(r ? 0.5f * (l[i] + r[i]) : l[i], std::memory_order_relaxed);
    written.store(w, std::memory_order_release);
  }
  /// UI thread: copy the `n` newest samples into dst (n <= kSize / 2) and
  /// return the write position they end at.
  uint32_t latest(float* dst, int n) const {
    const uint32_t w = written.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i) dst[i] = ring[(w - n + i) & (kSize - 1)].load(std::memory_order_relaxed);
    return w;
  }
};

struct EngineMeters {
  StripMeters strip[kMaxStrips];
  BusMeters bus[kMaxBuses];
  std::atomic<float> dspLoad{0};        // 0..1 of the cycle budget (smoothed)
  AtomicPeak peakLoad;                  // worst single cycle since last read
  std::atomic<int> sampleRate{0};
  std::atomic<int> quantum{0};
  std::atomic<unsigned long long> cycles{0};
  std::atomic<unsigned> overruns{0};    // cycles that took longer than their budget
  ScopeTap scope;
};

}  // namespace bm
