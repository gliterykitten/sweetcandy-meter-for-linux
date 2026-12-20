// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — DSP common helpers.
//
// Everything under src/dsp is real-time safe: no allocation, no locks, no I/O
// inside process(). Memory is allocated in prepare() (non-RT) only.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#if defined(__SSE2__)
#include <xmmintrin.h>
#endif

namespace bm::dsp {

constexpr double kPi = 3.14159265358979323846;

/// dB -> linear amplitude.
inline float dbToLin(float db) { return std::exp(db * 0.11512925464970229f); }

/// Linear amplitude -> dB (floored so silence gives about -180 dB, never -inf).
inline float linToDb(float lin) { return 8.685889638065037f * std::log(std::max(lin, 1e-9f)); }

/// One-pole smoothing coefficient for a time constant in milliseconds.
/// y[n] = target + coef * (y[n-1] - target)  reaches ~63 % after `ms`.
inline float timeCoef(float ms, float sampleRate) {
  if (ms <= 0.0f) return 0.0f;
  return std::exp(-1.0f / (0.001f * ms * sampleRate));
}

inline float clampf(float v, float lo, float hi) { return std::min(std::max(v, lo), hi); }

/// Flush-to-zero / denormals-are-zero for the lifetime of the object.
/// Denormal floats make IIR filters and reverb tails burn CPU on x86; the
/// audio thread wraps its process callback in one of these.
class ScopedNoDenormals {
 public:
  ScopedNoDenormals() {
#if defined(__SSE2__)
    old_ = _mm_getcsr();
    _mm_setcsr(static_cast<unsigned int>(old_) | 0x8040u);  // FTZ (bit 15) | DAZ (bit 6)
#elif defined(__aarch64__)
    uint64_t fpcr;
    asm volatile("mrs %0, fpcr" : "=r"(fpcr));
    old_ = fpcr;
    asm volatile("msr fpcr, %0" ::"r"(fpcr | (1ull << 24)));  // FZ
#endif
  }
  ~ScopedNoDenormals() {
#if defined(__SSE2__)
    _mm_setcsr(static_cast<unsigned int>(old_));
#elif defined(__aarch64__)
    asm volatile("msr fpcr, %0" ::"r"(old_));
#endif
  }
  ScopedNoDenormals(const ScopedNoDenormals&) = delete;
  ScopedNoDenormals& operator=(const ScopedNoDenormals&) = delete;

 private:
  uint64_t old_ = 0;
};

}  // namespace bm::dsp
