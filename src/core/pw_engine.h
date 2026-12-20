// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — PipeWire audio engine.
//
// Architecture (see docs/ARCHITECTURE.md):
//
//   * ONE pw_filter node ("BunnyMix Engine") does all DSP. Every strip input
//     and bus output is a port on it, so the whole mix is computed in a single
//     graph cycle — no ring buffers, no extra latency between strips and buses.
//   * Virtual inputs are null-audio-sink nodes (media.class Audio/Sink): apps
//     play into them, we read their monitor ports.
//   * Virtual microphones (B buses) are null-audio-sink nodes with media.class
//     Audio/Source/Virtual: we write their input ports, apps record from them.
//   * Hardware inputs/outputs are existing PipeWire nodes. The engine creates
//     and maintains the links itself (via link-factory), driven by registry
//     events, so devices that come and go (USB mics, Bluetooth) re-link
//     automatically. PipeWire's adaptive resampling handles clock drift
//     between different hardware devices.
//
// Threads: the PipeWire thread loop owns all graph objects; the data (RT)
// thread runs the mixer; public methods may be called from any one UI thread.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "meters.h"
#include "params.h"

namespace bm {

struct DeviceInfo {
  uint32_t id = 0;
  uint64_t serial = 0;
  std::string name;         // node.name — what targets refer to
  std::string description;  // human-readable
  std::string mediaClass;   // Audio/Source, Audio/Sink, Stream/Output/Audio, ...
  std::string appName;      // application.name for streams
  std::string mediaName;    // media.name for streams (song / call / page title)
  int outPorts = 0;         // audio ports we could capture from
  int inPorts = 0;          // audio ports we could play into
  uint32_t linkedTo = 0;    // streams: id of the node they currently feed / read from
  bool ours = false;        // created by SweetCandy
};

struct EngineConfig {
  Layout layout;
  MixerParams params;
  std::vector<std::string> stripTargets;   // one per strip (virtual strips ignored)
  std::vector<std::string> busTargets;     // one per bus (B buses ignored)
  std::vector<std::string> virtualInputLabels;
  std::vector<std::string> virtualMicLabels;
  int quantum = 256;
  // Last real default devices from the previous run (see default_device.h).
  std::string lastRealDefaultSink, lastRealDefaultSource;
  // One of our virtual mics to make the system's default input (WirePlumber
  // keeps the choice across reboots). Empty: leave the default alone.
  std::string defaultSourceNode;
};

enum class EngineState { Stopped, Connecting, Running, Error };

class PwEngine {
 public:
  PwEngine();
  ~PwEngine();
  PwEngine(const PwEngine&) = delete;
  PwEngine& operator=(const PwEngine&) = delete;

  bool start(const EngineConfig& cfg, std::string* error = nullptr);
  void stop();
  EngineState state() const;
  std::string lastError() const;

  /// Publish new parameters to the audio thread (lock-free).
  void setParams(const MixerParams& p);
  void setStripTarget(int strip, const std::string& target);
  void setBusTarget(int bus, const std::string& target);

  /// Ask the session manager to move an application stream to `targetNode`
  /// (e.g. Discord's output to "BunnyMix Voice Chat"), like pavucontrol does.
  bool moveStream(uint32_t streamId, const std::string& targetNodeName);

  /// Make one of our virtual mics the system's default input (`node`), or stop
  /// doing so (empty: the default goes back to the last real microphone).
  void setDefaultSourceNode(const std::string& node);

  std::vector<DeviceInfo> devices() const;
  std::string defaultSinkName() const;
  std::string defaultSourceName() const;
  /// The device "System default" really uses right now (never a SweetCandy node).
  std::string effectiveDefaultName(bool source) const;
  /// Last real device that was the session default (to persist across runs).
  std::string lastRealDefaultName(bool source) const;
  int managedLinkCount() const;
  uint32_t engineNodeId() const;
  /// -1 not known yet, 0 no session manager, 1 a session manager (WirePlumber) runs.
  int sessionManagerState() const;
  int latencySamples() const;  // worst strip DSP latency at the current rate

  EngineMeters& meters();
  const Layout& layout() const;

  /// Called on the PipeWire thread whenever devices/links/defaults change.
  /// Keep it cheap and thread-safe (e.g. post a queued Qt event).
  std::function<void()> onGraphChanged;

  struct Impl;

 private:
  std::unique_ptr<Impl> d;
};

}  // namespace bm
