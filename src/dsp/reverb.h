// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — room reverb (Schroeder–Moorer topology, the "Freeverb" family:
// 8 damped parallel combs + 4 series all-passes per channel). Light on CPU and
// plenty good for voice effects. Memory is allocated in prepare() only.
#pragma once

#include <vector>

#include "common.h"

namespace bm::dsp {

struct ReverbParams {
  bool on = false;
  float size = 0.5f;        // 0..1 room size
  float damping = 0.5f;     // 0..1 high-frequency absorption
  float width = 1.0f;       // 0..1 stereo spread of the wet signal
  float mix = 0.15f;        // 0..1 dry/wet
  float predelayMs = 12.0f; // 0..100
  bool operator==(const ReverbParams&) const = default;
};

class Reverb {
 public:
  void prepare(float fs) {
    fs_ = fs;
    cur_ = {};
    dirty_ = true;
    const double scale = fs / 44100.0;
    static const int combTune[kCombs] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
    static const int allpassTune[kAllpass] = {556, 441, 341, 225};
    constexpr int kSpread = 23;
    for (int ch = 0; ch < 2; ++ch) {
      for (int i = 0; i < kCombs; ++i) {
        comb_[ch][i].buf.assign(static_cast<size_t>((combTune[i] + ch * kSpread) * scale) + 1, 0.0f);
        comb_[ch][i].pos = 0;
        comb_[ch][i].store = 0.0f;
      }
      for (int i = 0; i < kAllpass; ++i) {
        ap_[ch][i].buf.assign(static_cast<size_t>((allpassTune[i] + ch * kSpread) * scale) + 1, 0.0f);
        ap_[ch][i].pos = 0;
      }
    }
    pre_[0].assign(static_cast<size_t>(0.1f * fs) + 2, 0.0f);
    pre_[1].assign(pre_[0].size(), 0.0f);
    prePos_ = 0;
  }

  void reset() {
    for (int ch = 0; ch < 2; ++ch) {
      for (auto& c : comb_[ch]) { std::fill(c.buf.begin(), c.buf.end(), 0.0f); c.store = 0.0f; }
      for (auto& a : ap_[ch]) std::fill(a.buf.begin(), a.buf.end(), 0.0f);
      std::fill(pre_[ch].begin(), pre_[ch].end(), 0.0f);
    }
  }

  void setParams(const ReverbParams& p) {
    if (p == cur_ && !dirty_) return;
    if (p.on && !cur_.on) reset();
    cur_ = p;
    dirty_ = false;
    feedback_ = clampf(p.size, 0.0f, 1.0f) * 0.28f + 0.7f;
    damp1_ = clampf(p.damping, 0.0f, 1.0f) * 0.4f;
    damp2_ = 1.0f - damp1_;
    const float w = clampf(p.width, 0.0f, 1.0f);
    wet1_ = 0.5f * w + 0.5f;
    wet2_ = 0.5f * (1.0f - w);
    mix_ = clampf(p.mix, 0.0f, 1.0f);
    preSamples_ = std::clamp(static_cast<int>(p.predelayMs * 0.001f * fs_), 0,
                             static_cast<int>(pre_[0].size()) - 1);
  }

  /// r == nullptr: mono in, mono out (wet is the sum of both tanks).
  void process(float* l, float* r, int n) {
    if (!cur_.on) return;
    const float dryG = 1.0f - mix_;
    const float wetG = mix_ * kWetScale;
    const size_t preLen = pre_[0].size();
    for (int i = 0; i < n; ++i) {
      const float inL = l[i], inR = r ? r[i] : inL;
      pre_[0][prePos_] = inL;
      pre_[1][prePos_] = inR;
      const size_t rp = (prePos_ + preLen - static_cast<size_t>(preSamples_)) % preLen;
      const float dl = pre_[0][rp], dr = pre_[1][rp];
      prePos_ = (prePos_ + 1) % preLen;

      const float input = (dl + dr) * kFixedGain;
      float outL = 0.0f, outR = 0.0f;
      for (int c = 0; c < kCombs; ++c) {
        outL += comb_[0][c].tick(input, feedback_, damp1_, damp2_);
        outR += comb_[1][c].tick(input, feedback_, damp1_, damp2_);
      }
      for (int a = 0; a < kAllpass; ++a) {
        outL = ap_[0][a].tick(outL);
        outR = ap_[1][a].tick(outR);
      }
      if (r) {
        l[i] = inL * dryG + (outL * wet1_ + outR * wet2_) * wetG;
        r[i] = inR * dryG + (outR * wet1_ + outL * wet2_) * wetG;
      } else {
        l[i] = inL * dryG + 0.5f * (outL + outR) * wetG;
      }
    }
  }

 private:
  static constexpr int kCombs = 8, kAllpass = 4;
  static constexpr float kFixedGain = 0.015f;
  static constexpr float kWetScale = 3.0f;

  struct Comb {
    std::vector<float> buf;
    size_t pos = 0;
    float store = 0.0f;
    float tick(float in, float fb, float d1, float d2) {
      const float out = buf[pos];
      store = out * d2 + store * d1;
      buf[pos] = in + store * fb;
      if (++pos >= buf.size()) pos = 0;
      return out;
    }
  };
  struct Allpass {
    std::vector<float> buf;
    size_t pos = 0;
    float tick(float in) {
      const float b = buf[pos];
      const float out = b - in;
      buf[pos] = in + b * 0.5f;
      if (++pos >= buf.size()) pos = 0;
      return out;
    }
  };

  float fs_ = 48000.0f;
  ReverbParams cur_;
  bool dirty_ = true;
  Comb comb_[2][kCombs];
  Allpass ap_[2][kAllpass];
  std::vector<float> pre_[2];
  size_t prePos_ = 0;
  int preSamples_ = 0;
  float feedback_ = 0.84f, damp1_ = 0.2f, damp2_ = 0.8f, wet1_ = 1.0f, wet2_ = 0.0f, mix_ = 0.15f;
};

}  // namespace bm::dsp
