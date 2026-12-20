// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — analysis behind the live microphone bar.
//
// Fed 30 or 60 times a second (UI thread, see setFrameRate) with the newest samples from the
// engine's ScopeTap (see meters.h). Produces what the bar draws:
//   * level / peak of the samples that arrived since the last frame (dBFS)
//   * an envelope history (one value per frame) for the scrolling voice view
//   * kBands spectrum bands (1024-point FFT, Hann window, log-spaced bands)
// Everything is real signal: silence gives zeros, never a made-up motion.
// Plain C++ (no Qt, no PipeWire), so it is unit-tested with exact signals.
#pragma once

#include <array>
#include <complex>
#include <vector>

namespace bm {

class MicScope {
 public:
  static constexpr int kFft = 1024;
  static constexpr int kBands = 48;
  static constexpr int kHistory = 512;   // 8.5 s at 60 frames a second
  static constexpr float kFloorDb = -60.0f;  // bottom of the level meter
  // Envelope/level below this counts as "no sound" (typical quiet-room noise
  // floor of a USB mic is -65..-55 dBFS RMS), so the bar comes to rest.
  static constexpr float kCalmDb = -56.0f;
  static constexpr float kVoiceDb = -48.0f;  // "sound detected" indicator

  MicScope();
  void setSampleRate(float fs);
  float sampleRate() const { return fs_; }
  /// How often update() is called. Fall-off, hold times and smoothing are
  /// set per second, so the bar moves at the same speed at any rate.
  void setFrameRate(int hz);
  int frameRate() const { return hz_; }
  /// History frames that cover the same 8.5 s at any frame rate.
  int historyFrames() const { return histFrames_; }

  /// `x` holds `count` newest samples (oldest first); the last `fresh` of
  /// them arrived since the previous call (fresh may exceed count after a
  /// stall; then only `count` are used for the level).
  void update(const float* x, int count, int fresh);
  void reset();

  // Below kCalmDb (RMS) the display rests at the floor, so a quiet room's
  // noise does not keep the meter flickering (display only; audio untouched).
  bool quiet() const { return levelDb_ <= kCalmDb; }
  float levelDb() const { return quiet() ? kFloorDb : levelDb_; }  // RMS, with fall-off
  float peakDb() const { return quiet() ? kFloorDb : peakDb_; }    // sample peak, held 1 s
  float level() const { return norm(levelDb()); }                  // 0..1 on kFloorDb..0 dBFS
  float peak() const { return norm(peakDb()); }
  bool active() const { return activeHold_ > 0; }
  const std::array<float, kBands>& bands() const { return bands_; }  // 0..1
  float bandHz(int b) const { return centerHz_[b]; }
  /// Envelope value `age` frames ago (0 = newest), 0..1.
  float history(int age) const { return hist_[(head_ - age + kHistory) % kHistory]; }
  /// True once nothing the bar draws can still move (all at rest). The UI
  /// then stops repainting until sound arrives.
  bool calm() const { return quietFrames_ > histFrames_ && quiet(); }

  static float norm(float db) {
    const float v = (db - kFloorDb) / (0.0f - kFloorDb);
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
  }

 private:
  void fft();

  float fs_ = 48000.0f;
  std::array<float, kFft> window_{};
  std::vector<std::complex<float>> buf_, twiddle_;
  std::vector<int> bitrev_;
  std::array<float, kBands> bands_{}, centerHz_{};
  std::array<float, kBands + 1> edgeK_{};  // band edges in FFT bins (fractional)
  std::array<float, kHistory> hist_{};
  int head_ = 0;
  int quietFrames_ = kHistory + 1;
  float levelDb_ = kFloorDb, peakDb_ = kFloorDb;
  int peakAge_ = 0;
  int activeHold_ = 0;
  int hz_ = 30, histFrames_ = 256, peakHoldFrames_ = 30, activeHoldFrames_ = 10;
  float fallDb_ = 1.2f, attack_ = 0.65f, release_ = 0.22f, decay_ = 0.78f;
};

}  // namespace bm
