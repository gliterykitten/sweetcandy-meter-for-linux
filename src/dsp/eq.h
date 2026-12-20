// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — biquad filters, high-pass and 5-band parametric EQ.
//
// Coefficients follow Robert Bristow-Johnson's "Audio EQ Cookbook". Filter state
// and coefficients are double precision: a float high-pass at 80 Hz / 48 kHz is
// audibly noisy, and doubles cost nothing at these sizes.
#pragma once

#include <array>
#include <complex>

#include "common.h"

namespace bm::dsp {

struct BiquadCoefs {
  double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
};

enum class FilterType { LowPass, HighPass, BandPass, Peaking, LowShelf, HighShelf };

inline BiquadCoefs designBiquad(FilterType type, double fs, double f0, double q, double gainDb) {
  f0 = std::clamp(f0, 5.0, fs * 0.49);
  q = std::max(q, 0.05);
  const double w0 = 2.0 * kPi * f0 / fs;
  const double cw = std::cos(w0), sw = std::sin(w0);
  const double alpha = sw / (2.0 * q);
  const double A = std::pow(10.0, gainDb / 40.0);
  double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
  switch (type) {
    case FilterType::LowPass:
      b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2;
      a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
      break;
    case FilterType::HighPass:
      b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2;
      a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
      break;
    case FilterType::BandPass:  // constant 0 dB peak gain
      b0 = alpha; b1 = 0; b2 = -alpha;
      a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
      break;
    case FilterType::Peaking:
      b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
      a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
      break;
    case FilterType::LowShelf: {
      const double s = 2.0 * std::sqrt(A) * alpha;
      b0 = A * ((A + 1) - (A - 1) * cw + s);
      b1 = 2 * A * ((A - 1) - (A + 1) * cw);
      b2 = A * ((A + 1) - (A - 1) * cw - s);
      a0 = (A + 1) + (A - 1) * cw + s;
      a1 = -2 * ((A - 1) + (A + 1) * cw);
      a2 = (A + 1) + (A - 1) * cw - s;
      break;
    }
    case FilterType::HighShelf: {
      const double s = 2.0 * std::sqrt(A) * alpha;
      b0 = A * ((A + 1) + (A - 1) * cw + s);
      b1 = -2 * A * ((A - 1) + (A + 1) * cw);
      b2 = A * ((A + 1) + (A - 1) * cw - s);
      a0 = (A + 1) - (A - 1) * cw + s;
      a1 = 2 * ((A - 1) - (A + 1) * cw);
      a2 = (A + 1) - (A - 1) * cw - s;
      break;
    }
  }
  return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
}

/// |H(f)| in dB for a biquad — used by tests and by the GUI's EQ curve.
inline double biquadMagnitudeDb(const BiquadCoefs& c, double fs, double f) {
  const double w = 2.0 * kPi * f / fs;
  const std::complex<double> z1 = std::polar(1.0, -w), z2 = std::polar(1.0, -2.0 * w);
  const std::complex<double> num = c.b0 + c.b1 * z1 + c.b2 * z2;
  const std::complex<double> den = 1.0 + c.a1 * z1 + c.a2 * z2;
  return 20.0 * std::log10(std::abs(num / den) + 1e-30);
}

/// Direct form II transposed.
class Biquad {
 public:
  void setCoefs(const BiquadCoefs& c) { c_ = c; }
  void reset() { z1_ = z2_ = 0.0; }
  float process(float x) {
    const double in = x;
    const double out = c_.b0 * in + z1_;
    z1_ = c_.b1 * in - c_.a1 * out + z2_;
    z2_ = c_.b2 * in - c_.a2 * out;
    return static_cast<float>(out);
  }
  void processBlock(float* x, int n) {
    for (int i = 0; i < n; ++i) x[i] = process(x[i]);
  }

 private:
  BiquadCoefs c_;
  double z1_ = 0.0, z2_ = 0.0;
};

// ---------------------------------------------------------------------------
// High-pass (rumble / plosive filter), 12 dB/oct Butterworth.
// ---------------------------------------------------------------------------
struct HighPassParams {
  bool on = false;
  float freq = 80.0f;
  bool operator==(const HighPassParams&) const = default;
};

class HighPass {
 public:
  void prepare(float fs) { fs_ = fs; cur_ = {}; dirty_ = true; reset(); }
  void setParams(const HighPassParams& p) {
    if (p == cur_ && !dirty_) return;
    if (p.on && !cur_.on) reset();
    cur_ = p;
    dirty_ = false;
    const auto c = designBiquad(FilterType::HighPass, fs_, p.freq, 0.70710678, 0.0);
    f_[0].setCoefs(c);
    f_[1].setCoefs(c);
  }
  void reset() { f_[0].reset(); f_[1].reset(); }
  void process(float* l, float* r, int n) {
    if (!cur_.on) return;
    f_[0].processBlock(l, n);
    if (r) f_[1].processBlock(r, n);
  }

 private:
  float fs_ = 48000.0f;
  HighPassParams cur_;
  bool dirty_ = true;
  Biquad f_[2];
};

// ---------------------------------------------------------------------------
// 5-band parametric EQ: low shelf, three peaking bands, high shelf.
// ---------------------------------------------------------------------------
constexpr int kEqBands = 5;

struct EqBand {
  float freq = 1000.0f;
  float gainDb = 0.0f;
  float q = 1.0f;
  bool operator==(const EqBand&) const = default;
};

struct EqParams {
  bool on = false;
  std::array<EqBand, kEqBands> band{{{120.0f, 0.0f, 0.7f},
                                     {300.0f, 0.0f, 1.0f},
                                     {1500.0f, 0.0f, 1.0f},
                                     {3500.0f, 0.0f, 1.0f},
                                     {9000.0f, 0.0f, 0.7f}}};
  bool operator==(const EqParams&) const = default;
};

inline FilterType eqBandType(int i) {
  return i == 0 ? FilterType::LowShelf : (i == kEqBands - 1 ? FilterType::HighShelf : FilterType::Peaking);
}

class Equalizer {
 public:
  void prepare(float fs) { fs_ = fs; cur_ = {}; dirty_ = true; reset(); }

  void setParams(const EqParams& p) {
    if (p == cur_ && !dirty_) return;
    if (p.on && !cur_.on) reset();
    cur_ = p;
    dirty_ = false;
    for (int b = 0; b < kEqBands; ++b) {
      active_[b] = std::fabs(p.band[b].gainDb) > 0.01f;
      const auto c = designBiquad(eqBandType(b), fs_, p.band[b].freq, p.band[b].q, p.band[b].gainDb);
      f_[0][b].setCoefs(c);
      f_[1][b].setCoefs(c);
    }
  }

  void reset() {
    for (auto& ch : f_) for (auto& f : ch) f.reset();
  }

  void process(float* l, float* r, int n) {
    if (!cur_.on) return;
    for (int b = 0; b < kEqBands; ++b) {
      if (!active_[b]) continue;
      f_[0][b].processBlock(l, n);
      if (r) f_[1][b].processBlock(r, n);
    }
  }

  /// Magnitude response in dB at the given frequencies. Pure function: the GUI
  /// draws the curve from the same maths the audio thread uses.
  static void response(const EqParams& p, double fs, const double* freqs, double* outDb, int count) {
    for (int i = 0; i < count; ++i) {
      double db = 0.0;
      for (int b = 0; b < kEqBands; ++b) {
        if (std::fabs(p.band[b].gainDb) <= 0.01f) continue;
        db += biquadMagnitudeDb(designBiquad(eqBandType(b), fs, p.band[b].freq, p.band[b].q, p.band[b].gainDb),
                                fs, freqs[i]);
      }
      outDb[i] = db;
    }
  }

 private:
  float fs_ = 48000.0f;
  EqParams cur_;
  bool dirty_ = true;
  bool active_[kEqBands] = {};
  Biquad f_[2][kEqBands];
};

}  // namespace bm::dsp
