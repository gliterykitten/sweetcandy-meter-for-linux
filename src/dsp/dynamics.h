// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — dynamics processors.
//
// Gate, downward expander, compressor, look-ahead limiter, de-esser and
// automatic gain control. All stages are stereo-linked (one gain for both
// channels, so the stereo image never wanders) and operate in place on a pair
// of float buffers. Passing r == nullptr processes a mono signal (used by mono
// microphone strips to halve the CPU cost).
//
// Level detection is a peak envelope follower (instant attack, short decay
// between waveform peaks) feeding a static gain curve, then attack/release
// smoothing on the resulting gain — how most "peak" compressors behave, and it
// keeps the static curve exact for tests.
#pragma once

#include <cstdint>
#include <cstring>

#include "common.h"
#include "eq.h"

namespace bm::dsp {

namespace detail {
inline float peak2(const float* l, const float* r, int i) {
  return r ? std::max(std::fabs(l[i]), std::fabs(r[i])) : std::fabs(l[i]);
}
}  // namespace detail

// ===========================================================================
// Noise gate (hysteresis, hold, look-ahead)
// ===========================================================================
struct GateParams {
  bool on = false;
  float thresholdDb = -50.0f;   // opens above this
  float hysteresisDb = 4.0f;    // closes below (threshold - hysteresis)
  float rangeDb = -80.0f;       // attenuation while closed
  float attackMs = 2.0f;        // fade-in time
  float holdMs = 150.0f;        // stays open this long after level drops
  float releaseMs = 250.0f;     // fade-out time
  float lookaheadMs = 3.0f;     // delays audio so the gate opens *before* the word starts
  bool operator==(const GateParams&) const = default;
};

class Gate {
 public:
  static constexpr int kMaxLook = 2048;  // power of two

  void prepare(float fs) { fs_ = fs; cur_ = {}; dirty_ = true; reset(); }
  void reset() {
    std::memset(dl_, 0, sizeof(dl_));
    wp_ = 0;
    env_ = 0.0f;
    open_ = false;
    hold_ = 0;
    gain_ = rangeLin_;
  }

  void setParams(const GateParams& p) {
    if (p == cur_ && !dirty_) return;
    const bool turnOn = p.on && !cur_.on;
    cur_ = p;
    dirty_ = false;
    openLin_ = dbToLin(p.thresholdDb);
    closeLin_ = dbToLin(p.thresholdDb - std::max(0.0f, p.hysteresisDb));
    rangeLin_ = dbToLin(std::min(p.rangeDb, 0.0f));
    aAtt_ = timeCoef(p.attackMs, fs_);
    aRel_ = timeCoef(p.releaseMs, fs_);
    holdSamples_ = static_cast<int>(p.holdMs * 0.001f * fs_);
    envRel_ = timeCoef(8.0f, fs_);
    look_ = std::clamp(static_cast<int>(p.lookaheadMs * 0.001f * fs_), 0, kMaxLook - 1);
    if (turnOn) reset();
  }

  int latencySamples() const { return cur_.on ? look_ : 0; }
  bool isOpen() const { return !cur_.on || open_; }
  float gainDb() const { return cur_.on ? linToDb(gain_) : 0.0f; }

  void process(float* l, float* r, int n) {
    if (!cur_.on) return;
    for (int i = 0; i < n; ++i) {
      const float xl = l[i], xr = r ? r[i] : 0.0f;
      env_ = std::max(detail::peak2(l, r, i), env_ * envRel_);

      if (!open_) {
        if (env_ > openLin_) { open_ = true; hold_ = holdSamples_; }
      } else if (env_ > closeLin_) {
        hold_ = holdSamples_;
      } else if (hold_ > 0) {
        --hold_;
      } else {
        open_ = false;
      }

      const float target = open_ ? 1.0f : rangeLin_;
      const float c = target > gain_ ? aAtt_ : aRel_;
      gain_ = target + c * (gain_ - target);

      float yl = xl, yr = xr;
      if (look_ > 0) {
        dl_[0][wp_] = xl;
        dl_[1][wp_] = xr;
        const int rp = (wp_ - look_) & (kMaxLook - 1);
        yl = dl_[0][rp];
        yr = dl_[1][rp];
      }
      wp_ = (wp_ + 1) & (kMaxLook - 1);
      l[i] = yl * gain_;
      if (r) r[i] = yr * gain_;
    }
  }

 private:
  float fs_ = 48000.0f;
  GateParams cur_;
  bool dirty_ = true;
  float openLin_ = 0, closeLin_ = 0, rangeLin_ = 0, aAtt_ = 0, aRel_ = 0, envRel_ = 0;
  int holdSamples_ = 0, look_ = 0, wp_ = 0, hold_ = 0;
  float env_ = 0, gain_ = 1;
  bool open_ = false;
  float dl_[2][kMaxLook] = {};
};

// ===========================================================================
// Downward expander (gentler than a gate: attenuation grows with ratio)
// ===========================================================================
struct ExpanderParams {
  bool on = false;
  float thresholdDb = -45.0f;
  float ratio = 2.0f;        // 2:1 -> every dB below threshold becomes 2 dB lower
  float kneeDb = 6.0f;
  float rangeDb = -30.0f;    // never attenuate more than this
  float attackMs = 5.0f;
  float releaseMs = 120.0f;
  bool operator==(const ExpanderParams&) const = default;
};

class Expander {
 public:
  void prepare(float fs) { fs_ = fs; cur_ = {}; dirty_ = true; reset(); }
  void reset() { env_ = 0.0f; grDb_ = 0.0f; lastGr_ = 0.0f; }
  void setParams(const ExpanderParams& p) {
    if (p == cur_ && !dirty_) return;
    if (p.on && !cur_.on) reset();
    cur_ = p;
    dirty_ = false;
    aAtt_ = timeCoef(p.attackMs, fs_);
    aRel_ = timeCoef(p.releaseMs, fs_);
    envRel_ = timeCoef(10.0f, fs_);
  }
  float grDb() const { return lastGr_; }

  /// Static curve (dB in -> dB of attenuation, >= 0). Exposed for tests.
  static float attenuationDb(float x, float T, float ratio, float W, float rangeDb) {
    const float R1 = std::max(ratio, 1.0f) - 1.0f;
    const float d = (T + 0.5f * W) - x;  // distance below the top of the knee
    float gr;
    if (d <= 0.0f) gr = 0.0f;
    else if (W > 0.0f && d < W) gr = R1 * d * d / (2.0f * W);
    else gr = R1 * (d - 0.5f * W);
    return std::min(gr, -std::min(rangeDb, 0.0f));
  }

  void process(float* l, float* r, int n) {
    if (!cur_.on) { lastGr_ = 0.0f; return; }
    float maxGr = 0.0f;
    for (int i = 0; i < n; ++i) {
      env_ = std::max(detail::peak2(l, r, i), env_ * envRel_);
      const float gr = attenuationDb(linToDb(env_), cur_.thresholdDb, cur_.ratio, std::max(cur_.kneeDb, 0.0f),
                                     cur_.rangeDb);
      const float c = gr < grDb_ ? aAtt_ : aRel_;  // opening uses attack
      grDb_ = gr + c * (grDb_ - gr);
      const float g = dbToLin(-grDb_);
      l[i] *= g;
      if (r) r[i] *= g;
      maxGr = std::max(maxGr, grDb_);
    }
    lastGr_ = maxGr;
  }

 private:
  float fs_ = 48000.0f;
  ExpanderParams cur_;
  bool dirty_ = true;
  float aAtt_ = 0, aRel_ = 0, envRel_ = 0, env_ = 0, grDb_ = 0, lastGr_ = 0;
};

// ===========================================================================
// Compressor (feed-forward, soft knee, stereo-linked)
// ===========================================================================
struct CompressorParams {
  bool on = false;
  float thresholdDb = -18.0f;
  float ratio = 3.0f;
  float attackMs = 8.0f;
  float releaseMs = 120.0f;
  float kneeDb = 6.0f;
  float makeupDb = 0.0f;
  bool operator==(const CompressorParams&) const = default;
};

class Compressor {
 public:
  void prepare(float fs) { fs_ = fs; cur_ = {}; dirty_ = true; reset(); }
  void reset() { env_ = 0.0f; grDb_ = 0.0f; lastGr_ = 0.0f; }
  void setParams(const CompressorParams& p) {
    if (p == cur_ && !dirty_) return;
    if (p.on && !cur_.on) reset();
    cur_ = p;
    dirty_ = false;
    aAtt_ = timeCoef(p.attackMs, fs_);
    aRel_ = timeCoef(p.releaseMs, fs_);
    envRel_ = timeCoef(10.0f, fs_);
    makeup_ = dbToLin(p.makeupDb);
  }
  float grDb() const { return lastGr_; }

  /// Static curve helper (dB in -> dB of gain reduction). Exposed for tests/GUI.
  static float gainReductionDb(float xDb, float T, float ratio, float W) {
    const float s = 1.0f - 1.0f / std::max(ratio, 1.0f);
    const float d = xDb - T;
    if (W > 0.0f && std::fabs(d) <= 0.5f * W) {
      const float t = d + 0.5f * W;
      return s * t * t / (2.0f * W);
    }
    return d > 0.0f ? s * d : 0.0f;
  }

  void process(float* l, float* r, int n) {
    if (!cur_.on) { lastGr_ = 0.0f; return; }
    float maxGr = 0.0f;
    for (int i = 0; i < n; ++i) {
      env_ = std::max(detail::peak2(l, r, i), env_ * envRel_);
      const float gr = gainReductionDb(linToDb(env_), cur_.thresholdDb, cur_.ratio, cur_.kneeDb);
      const float c = gr > grDb_ ? aAtt_ : aRel_;
      grDb_ = gr + c * (grDb_ - gr);
      const float g = dbToLin(-grDb_) * makeup_;
      l[i] *= g;
      if (r) r[i] *= g;
      maxGr = std::max(maxGr, grDb_);
    }
    lastGr_ = maxGr;
  }

 private:
  float fs_ = 48000.0f;
  CompressorParams cur_;
  bool dirty_ = true;
  float aAtt_ = 0, aRel_ = 0, envRel_ = 0, makeup_ = 1, env_ = 0, grDb_ = 0, lastGr_ = 0;
};

// ===========================================================================
// Look-ahead brick-wall limiter
//
// Guarantee: |output| <= ceiling for every sample. Method: the gain needed by
// each sample is min-filtered over the look-ahead window, then averaged over
// the same window (boxcar), so the gain has finished ramping down exactly when
// the offending sample leaves the delay line. Release is an exponential
// recovery applied *before* the boxcar, which can only lower the gain, so the
// guarantee holds.
// ===========================================================================
struct LimiterParams {
  bool on = false;
  float ceilingDb = -1.0f;
  float releaseMs = 80.0f;
  bool operator==(const LimiterParams&) const = default;
};

class Limiter {
 public:
  static constexpr int kCap = 1024;  // power of two, > max look-ahead + 1

  void prepare(float fs) {
    fs_ = fs;
    cur_ = {};
    dirty_ = true;
    look_ = std::clamp(static_cast<int>(0.0015f * fs + 0.5f), 1, kCap - 2);  // 1.5 ms
    reset();
  }
  void reset() {
    std::memset(dl_, 0, sizeof(dl_));
    for (auto& v : ring_) v = 1.0f;
    boxSum_ = static_cast<double>(look_ + 1);
    ringPos_ = 0;
    qHead_ = qTail_ = 0;
    t_ = 0;
    wp_ = 0;
    ts_ = 1.0f;
    lastGr_ = 0.0f;
  }
  void setParams(const LimiterParams& p) {
    if (p == cur_ && !dirty_) return;
    if (p.on && !cur_.on) reset();
    cur_ = p;
    dirty_ = false;
    ceil_ = dbToLin(std::min(p.ceilingDb, 0.0f));
    rel_ = timeCoef(p.releaseMs, fs_);
  }
  int latencySamples() const { return cur_.on ? look_ : 0; }
  float grDb() const { return lastGr_; }

  void process(float* l, float* r, int n) {
    if (!cur_.on) { lastGr_ = 0.0f; return; }
    const int W = look_ + 1;
    float minG = 1.0f;
    for (int i = 0; i < n; ++i) {
      const float xl = l[i], xr = r ? r[i] : 0.0f;
      const float a = std::max(std::fabs(xl), std::fabs(xr));
      const float gInst = a > ceil_ ? ceil_ / a : 1.0f;

      // Sliding minimum over the last W instantaneous gains (monotonic deque).
      while (qTail_ != qHead_ && qVal_[(qTail_ - 1) & (kCap - 1)] >= gInst) --qTail_;
      qVal_[qTail_ & (kCap - 1)] = gInst;
      qIdx_[qTail_ & (kCap - 1)] = t_;
      ++qTail_;
      while (qIdx_[qHead_ & (kCap - 1)] <= t_ - W) ++qHead_;
      const float target = qVal_[qHead_ & (kCap - 1)];
      ++t_;

      ts_ = target < ts_ ? target : ts_ + (target - ts_) * (1.0f - rel_);

      boxSum_ += static_cast<double>(ts_) - static_cast<double>(ring_[ringPos_]);
      ring_[ringPos_] = ts_;
      ringPos_ = (ringPos_ + 1) % W;
      const float g = static_cast<float>(boxSum_ / W);

      dl_[0][wp_] = xl;
      dl_[1][wp_] = xr;
      const int rp = (wp_ - look_) & (kCap - 1);
      wp_ = (wp_ + 1) & (kCap - 1);
      // The clamp only guards float rounding; the gain already does the job.
      l[i] = std::clamp(dl_[0][rp] * g, -ceil_, ceil_);
      if (r) r[i] = std::clamp(dl_[1][rp] * g, -ceil_, ceil_);
      minG = std::min(minG, g);
    }
    lastGr_ = -linToDb(minG);
  }

 private:
  float fs_ = 48000.0f;
  LimiterParams cur_;
  bool dirty_ = true;
  int look_ = 72;
  float ceil_ = 0.89f, rel_ = 0.0f;
  float dl_[2][kCap] = {};
  float ring_[kCap] = {};
  double boxSum_ = 0.0;
  int ringPos_ = 0, wp_ = 0;
  float qVal_[kCap] = {};
  int64_t qIdx_[kCap] = {};
  int64_t qHead_ = 0, qTail_ = 0, t_ = 0;
  float ts_ = 1.0f, lastGr_ = 0.0f;
};

// ===========================================================================
// De-esser: dynamic band attenuation
//
// A band-pass around the sibilance frequency is the side-chain. When its level
// crosses the threshold, only the *band component* is turned down:
//   out = x - (1 - g) * bandpass(x)
// so the rest of the voice is untouched.
// ===========================================================================
struct DeEsserParams {
  bool on = false;
  float freq = 7000.0f;
  float thresholdDb = -34.0f;  // level of the band-passed signal
  float ratio = 4.0f;
  float maxReductionDb = 10.0f;
  bool operator==(const DeEsserParams&) const = default;
};

class DeEsser {
 public:
  void prepare(float fs) { fs_ = fs; cur_ = {}; dirty_ = true; reset(); }
  void reset() { bp_[0].reset(); bp_[1].reset(); env_ = 0; grDb_ = 0; lastGr_ = 0; }
  void setParams(const DeEsserParams& p) {
    if (p == cur_ && !dirty_) return;
    if (p.on && !cur_.on) reset();
    cur_ = p;
    dirty_ = false;
    const auto c = designBiquad(FilterType::BandPass, fs_, p.freq, 1.2, 0.0);
    bp_[0].setCoefs(c);
    bp_[1].setCoefs(c);
    aAtt_ = timeCoef(0.5f, fs_);
    aRel_ = timeCoef(25.0f, fs_);
    envRel_ = timeCoef(2.0f, fs_);
  }
  float grDb() const { return lastGr_; }

  void process(float* l, float* r, int n) {
    if (!cur_.on) { lastGr_ = 0.0f; return; }
    const float s = 1.0f - 1.0f / std::max(cur_.ratio, 1.0f);
    float maxGr = 0.0f;
    for (int i = 0; i < n; ++i) {
      const float bl = bp_[0].process(l[i]);
      const float br = r ? bp_[1].process(r[i]) : 0.0f;
      env_ = std::max(std::max(std::fabs(bl), std::fabs(br)), env_ * envRel_);
      const float over = linToDb(env_) - cur_.thresholdDb;
      const float gr = over > 0.0f ? std::min(over * s, cur_.maxReductionDb) : 0.0f;
      const float c = gr > grDb_ ? aAtt_ : aRel_;
      grDb_ = gr + c * (grDb_ - gr);
      const float k = 1.0f - dbToLin(-grDb_);
      l[i] -= k * bl;
      if (r) r[i] -= k * br;
      maxGr = std::max(maxGr, grDb_);
    }
    lastGr_ = maxGr;
  }

 private:
  float fs_ = 48000.0f;
  DeEsserParams cur_;
  bool dirty_ = true;
  Biquad bp_[2];
  float aAtt_ = 0, aRel_ = 0, envRel_ = 0, env_ = 0, grDb_ = 0, lastGr_ = 0;
};

// ===========================================================================
// Automatic gain control ("leveler")
//
// Slowly rides gain so speech lands near a target RMS level. It freezes when
// the input is below a floor, so room noise is never pumped up between words.
// ===========================================================================
struct AgcParams {
  bool on = false;
  float targetDb = -20.0f;
  float maxGainDb = 18.0f;
  float minGainDb = -12.0f;
  float freezeBelowDb = -55.0f;
  float attackMs = 200.0f;     // gain decrease speed
  float releaseMs = 1500.0f;   // gain increase speed
  bool operator==(const AgcParams&) const = default;
};

class Agc {
 public:
  void prepare(float fs) { fs_ = fs; cur_ = {}; dirty_ = true; reset(); }
  void reset() { pow_ = 0.0f; gainDb_ = 0.0f; }
  void setParams(const AgcParams& p) {
    if (p == cur_ && !dirty_) return;
    if (p.on && !cur_.on) reset();
    cur_ = p;
    dirty_ = false;
    aDown_ = timeCoef(p.attackMs, fs_);
    aUp_ = timeCoef(p.releaseMs, fs_);
    aPow_ = timeCoef(60.0f, fs_);
  }
  float gainDb() const { return cur_.on ? gainDb_ : 0.0f; }

  void process(float* l, float* r, int n) {
    if (!cur_.on) return;
    for (int i = 0; i < n; ++i) {
      const float p = r ? 0.5f * (l[i] * l[i] + r[i] * r[i]) : l[i] * l[i];
      pow_ = p + aPow_ * (pow_ - p);
      const float levelDb = 10.0f * std::log10(pow_ + 1e-12f);
      if (levelDb > cur_.freezeBelowDb) {
        const float desired = clampf(cur_.targetDb - levelDb, cur_.minGainDb, cur_.maxGainDb);
        const float c = desired < gainDb_ ? aDown_ : aUp_;
        gainDb_ = desired + c * (gainDb_ - desired);
      }
      const float g = dbToLin(gainDb_);
      l[i] *= g;
      if (r) r[i] *= g;
    }
  }

 private:
  float fs_ = 48000.0f;
  AgcParams cur_;
  bool dirty_ = true;
  float aDown_ = 0, aUp_ = 0, aPow_ = 0, pow_ = 0, gainDb_ = 0;
};

}  // namespace bm::dsp
