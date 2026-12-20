// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — per-strip processing chain.
//
// Ten built-in modules in a user-defined order. The order is part of the
// parameters, so reordering is real-time safe: the audio thread simply walks
// the new order on the next block.
#pragma once

#include <array>
#include <cstdint>

#include "denoise.h"
#include "dynamics.h"
#include "eq.h"
#include "reverb.h"

namespace bm::dsp {

enum class Module : uint8_t {
  HighPass = 0,
  Denoise,
  Gate,
  Expander,
  Agc,
  Eq,
  DeEsser,
  Compressor,
  Reverb,
  Limiter,
  Count
};
constexpr int kModuleCount = static_cast<int>(Module::Count);

const char* moduleId(Module m);    // stable id used in config files ("gate")
const char* moduleName(Module m);  // display name ("Noise Gate")
bool moduleFromId(const char* id, Module& out);

using ChainOrder = std::array<Module, kModuleCount>;

/// Broadcast-style default: clean the signal, then level it, then shape it,
/// then add space, and catch peaks last.
inline ChainOrder defaultChainOrder() {
  return {Module::HighPass, Module::Denoise,    Module::Gate,   Module::Expander, Module::Agc,
          Module::Eq,       Module::DeEsser,    Module::Compressor, Module::Reverb, Module::Limiter};
}

/// Makes any order a valid permutation (unknown/duplicate entries dropped,
/// missing modules appended in default order).
ChainOrder sanitizeOrder(const ChainOrder& o);

struct ChainParams {
  ChainOrder order = defaultChainOrder();
  HighPassParams highPass;
  DenoiseParams denoise;
  GateParams gate;
  ExpanderParams expander;
  AgcParams agc;
  EqParams eq;
  DeEsserParams deEsser;
  CompressorParams compressor;
  ReverbParams reverb;
  LimiterParams limiter;
  bool operator==(const ChainParams&) const = default;
};

/// Live values for meters / the UI.
struct ChainTelemetry {
  float gateGainDb = 0;   // 0 open, negative while closed
  float expanderGrDb = 0;
  float agcGainDb = 0;
  float deEsserGrDb = 0;
  float compressorGrDb = 0;
  float limiterGrDb = 0;
  float vad = 0;
  bool denoiseAvailable = true;
  int latencySamples = 0;
};

class VoiceChain {
 public:
  void prepare(float fs);
  void setParams(const ChainParams& p);
  /// In place; r == nullptr for mono.
  void process(float* l, float* r, int n);
  int latencySamples() const;
  ChainTelemetry telemetry() const;

 private:
  ChainOrder order_ = defaultChainOrder();
  HighPass hp_;
  Denoiser dn_;
  Gate gate_;
  Expander exp_;
  Agc agc_;
  Equalizer eq_;
  DeEsser ds_;
  Compressor comp_;
  Reverb rev_;
  Limiter lim_;
};

}  // namespace bm::dsp
