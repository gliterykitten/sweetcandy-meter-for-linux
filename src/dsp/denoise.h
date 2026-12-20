// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — AI noise suppression (RNNoise 0.2, Xiph.Org, BSD-3-Clause).
//
// RNNoise runs a recurrent neural network on fixed 480-sample frames at
// 48 kHz. PipeWire quanta are arbitrary (64..8192), so this wrapper re-frames
// with a constant latency:
//
//   * 480 samples of framing (a frame is processed once it is complete and
//     played back during the next one), plus
//   * 960 samples of internal model delay (measured for RNNoise 0.2: its output
//     correlates with its input at a lag of exactly 960 samples).
//
// Total: 1440 samples = 30 ms at 48 kHz. That delay is inherent to RNNoise.
//
// Why "reduction" instead of just on/off: fully suppressing noise is what
// makes denoised voices sound metallic. We blend a small, time-aligned amount
// of the original back in (out = wet + a * (dry - wet), a = 10^(-dB/20)), so a
// 24–30 dB reduction keeps the voice natural while still burying fans and
// keyboards. The VAD gate uses RNNoise's own voice-activity probability (with
// look-ahead, since the model output lags its VAD) to duck non-speech further.
#pragma once

#include <array>

#include "common.h"

struct DenoiseState;  // from <rnnoise.h>

namespace bm::dsp {

struct DenoiseParams {
  bool on = false;
  float reductionDb = 30.0f;  // 6..80: how far noise may be pushed down
  float vadThreshold = 0.0f;  // 0 = off; 0..0.95 voice probability needed to pass
  bool operator==(const DenoiseParams&) const = default;
};

class Denoiser {
 public:
  static constexpr int kFrame = 480;
  static constexpr int kModelDelay = 960;
  static constexpr int kLatency = kFrame + kModelDelay;

  Denoiser() = default;
  ~Denoiser();
  Denoiser(const Denoiser&) = delete;
  Denoiser& operator=(const Denoiser&) = delete;

  /// Non-RT. RNNoise only works at 48 kHz; at other rates it stays bypassed
  /// and available() reports false so the UI can say so.
  void prepare(float fs);
  bool available() const { return available_; }
  void setParams(const DenoiseParams& p);
  int latencySamples() const { return (available_ && cur_.on) ? kLatency : 0; }
  /// Most recent voice-activity probability (0..1).
  float vad() const { return vad_; }

  /// In place. r == nullptr processes mono (one network instead of two).
  void process(float* l, float* r, int n);

 private:
  void reset();
  void runFrame(bool stereo);
  float runChannel(int ch);                 // one network over one channel's frame; returns VAD
  void finishFrame(bool stereo, float v);   // VAD history and gate over out_

  bool available_ = false;
  DenoiseParams cur_;
  bool dirty_ = true;
  DenoiseState* st_[2] = {nullptr, nullptr};
  float in_[2][kFrame] = {};
  float out_[2][kFrame] = {};
  // Previous two input frames: the dry signal aligned with the model output.
  float hist_[2][2][kFrame] = {};
  int pos_ = 0;
  float mixBack_ = 0.03f;
  float vadHist_[3] = {};
  float vad_ = 0.0f;
  float vadGain_ = 1.0f;
  float vadFloor_ = 0.03f;
  float vadAtt_ = 0.0f, vadRel_ = 0.0f;
  float scratch_[kFrame] = {};
  bool twinState_ = true;   // st_[1] would equal st_[0] (channels identical since reset)
  float vadLast_ = 0.0f;    // VAD of channel 0's latest frame
};

}  // namespace bm::dsp
