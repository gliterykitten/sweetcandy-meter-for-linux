// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — mixer parameter model (plain data, copyable, RT-readable).
//
// Layout (how many strips/buses exist) is fixed while the engine runs: it
// decides the PipeWire ports and virtual devices. Everything else can change
// at any time and is handed to the audio thread through a triple buffer.
#pragma once

#include <array>
#include <cstdint>

#include "dsp/voice_chain.h"

namespace bm {

constexpr int kMaxHwInputs = 5;
constexpr int kMaxVirtualInputs = 3;
constexpr int kMaxStrips = kMaxHwInputs + kMaxVirtualInputs;  // 8
constexpr int kMaxABuses = 5;
constexpr int kMaxBBuses = 3;
constexpr int kMaxBuses = kMaxABuses + kMaxBBuses;  // 8 -> fits one uint8 route mask

struct Layout {
  int hwInputs = 3;
  int virtualInputs = 3;
  int aBuses = 3;
  int bBuses = 3;
  int strips() const { return hwInputs + virtualInputs; }
  int buses() const { return aBuses + bBuses; }
  void clamp();
  bool operator==(const Layout&) const = default;
};

/// Route bits: bit k = bus k in "global bus index" order (A1..An, then B1..Bm).
using RouteMask = uint8_t;

struct StripParams {
  float gainDb = 0.0f;     // -60 .. +12 (fader)
  float balance = 0.0f;    // -1 .. +1
  bool mute = false;
  bool solo = false;
  bool mono = false;       // process as mono (halves CPU for mics, sums stereo sources)
  RouteMask route = 0;
  dsp::ChainParams chain;
  bool operator==(const StripParams&) const = default;
};

struct BusParams {
  float gainDb = 0.0f;
  bool mute = false;
  bool mono = false;
  dsp::EqParams eq;
  dsp::LimiterParams limiter;
  bool operator==(const BusParams&) const = default;
};

struct MixerParams {
  std::array<StripParams, kMaxStrips> strip{};
  std::array<BusParams, kMaxBuses> bus{};
  bool operator==(const MixerParams&) const = default;
};

/// Index helpers (global bus index for A/B buses).
inline int aBusIndex(const Layout&, int a) { return a; }
inline int bBusIndex(const Layout& l, int b) { return l.aBuses + b; }
inline bool isHwStrip(const Layout& l, int s) { return s < l.hwInputs; }

/// A sensible first-run setup: mic on HW1 (mono, cleaned up, to the stream
/// mic B1 and chat mic B2), desktop/music/chat virtual inputs to the
/// headphones A1 and the stream mix.
MixerParams defaultParams(const Layout& l);

}  // namespace bm
