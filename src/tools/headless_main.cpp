// SPDX-License-Identifier: GPL-3.0-or-later
// bunnymix-engine — run the SweetCandy audio engine without the GUI.
//
// Loads ~/.config/bunnymix/state.json (written by the GUI) or a profile and
// keeps the virtual devices and routing alive. Meant for a systemd user
// service, so your virtual mics exist from login even before you open the UI.
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include "core/instance_lock.h"
#include "core/pw_engine.h"
#include "core/session.h"

namespace {
volatile std::sig_atomic_t gStop = 0;
void onSignal(int) { gStop = 1; }

void usage() {
  std::puts(
      "Usage: bunnymix-engine [options]\n"
      "  --config FILE      load session from FILE (default: ~/.config/bunnymix/state.json)\n"
      "  --profile NAME     load a saved profile\n"
      "  --list-devices     print PipeWire audio nodes and exit\n"
      "  --status SECONDS   print levels/DSP load every N seconds\n"
      "  --run-for SECONDS  exit after N seconds (testing)\n"
      "  -h, --help");
}

const char* stateName(bm::EngineState s) {
  switch (s) {
    case bm::EngineState::Stopped: return "stopped";
    case bm::EngineState::Connecting: return "connecting";
    case bm::EngineState::Running: return "running";
    case bm::EngineState::Error: return "error";
  }
  return "?";
}
}  // namespace

int main(int argc, char** argv) {
  std::string migratedFrom;
  if (bm::migrateLegacyConfigDir(&migratedFrom))
    std::fprintf(stderr, "copied settings from %s to %s\n", migratedFrom.c_str(), bm::configDir().c_str());
  std::string config = bm::statePath(), profile;
  bool listDevices = false;
  double statusEvery = 0, runFor = 0;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
    if (a == "--config") config = next();
    else if (a == "--profile") profile = next();
    else if (a == "--list-devices") listDevices = true;
    else if (a == "--status") statusEvery = std::atof(next().c_str());
    else if (a == "--run-for") runFor = std::atof(next().c_str());
    else if (a == "-h" || a == "--help") { usage(); return 0; }
    else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); usage(); return 2; }
  }

  bm::InstanceLock lock;
  if (!lock.acquire()) {
    std::fprintf(stderr, "SweetCandy is already running (lock %s)\n", lock.path().c_str());
    return 1;
  }

  bm::Session s;
  std::string err;
  if (!profile.empty()) {
    if (!bm::loadProfile(profile, s, &err)) std::fprintf(stderr, "profile: %s — using defaults\n", err.c_str());
  } else if (!bm::loadSessionFile(config, s, &err)) {
    std::fprintf(stderr, "config: %s — using defaults\n", err.c_str());
  }

  bm::EngineConfig cfg;
  cfg.layout = s.layout;
  cfg.params = s.params;
  cfg.quantum = s.quantum;
  cfg.lastRealDefaultSink = s.lastRealDefaultSink;
  cfg.lastRealDefaultSource = s.lastRealDefaultSource;
  // Same as the window's "Use as the default microphone" (on unless turned off).
  if (s.layout.bBuses > 0 && (!s.prefs.count("defaultMic") || s.prefs.at("defaultMic") != "false"))
    cfg.defaultSourceNode = bm::virtualMicNodeName(s.layout.bBuses > 1 ? 1 : 0);
  for (int i = 0; i < s.layout.strips(); ++i) cfg.stripTargets.push_back(s.strips[i].target);
  for (int b = 0; b < s.layout.buses(); ++b) cfg.busTargets.push_back(s.buses[b].target);
  for (int v = 0; v < s.layout.virtualInputs; ++v) cfg.virtualInputLabels.push_back(s.strips[s.layout.hwInputs + v].label);
  for (int b = 0; b < s.layout.bBuses; ++b) cfg.virtualMicLabels.push_back(s.buses[s.layout.aBuses + b].label);

  bm::PwEngine engine;
  if (!engine.start(cfg, &err)) {
    std::fprintf(stderr, "engine: %s\n", err.c_str());
    return 1;
  }

  std::signal(SIGINT, onSignal);
  std::signal(SIGTERM, onSignal);

  if (listDevices) {
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    for (const auto& dv : engine.devices()) {
      std::printf("%-5u %-24s %-60s %s%s\n", dv.id, dv.mediaClass.c_str(), dv.name.c_str(), dv.description.c_str(),
                  dv.ours ? "  [bunnymix]" : "");
    }
    std::printf("default sink: %s\ndefault source: %s\n", engine.defaultSinkName().c_str(),
                engine.defaultSourceName().c_str());
    return 0;
  }

  std::fprintf(stderr, "SweetCandy engine running (%d in / %d buses). Ctrl+C to stop.\n", s.layout.strips(),
               s.layout.buses());
  const auto t0 = std::chrono::steady_clock::now();
  auto lastStatus = t0;
  auto& m = engine.meters();
  while (!gStop) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const auto now = std::chrono::steady_clock::now();
    const double el = std::chrono::duration<double>(now - t0).count();
    if (runFor > 0 && el >= runFor) break;
    if (statusEvery > 0 && std::chrono::duration<double>(now - lastStatus).count() >= statusEvery) {
      lastStatus = now;
      const int sm = engine.sessionManagerState();
      std::printf("[%6.1fs] %s rate=%d quantum=%d dsp=%.1f%% peak=%.1f%% overruns=%u links=%d latency=%d sm=%s\n", el,
                  stateName(engine.state()), m.sampleRate.load(), m.quantum.load(), m.dspLoad.load() * 100.0f, m.peakLoad.take() * 100.0f,
                  m.overruns.load(), engine.managedLinkCount(), engine.latencySamples(),
                  sm < 0 ? "unknown" : sm ? "yes" : "no");
      for (int st = 0; st < s.layout.strips(); ++st)
        std::printf("   strip %d %-12s in=%.4f out=%.4f/%.4f\n", st + 1, s.strips[st].label.c_str(),
                    m.strip[st].in.take(), m.strip[st].out[0].take(), m.strip[st].out[1].take());
      for (int b = 0; b < s.layout.buses(); ++b)
        std::printf("   bus %d %-14s out=%.4f/%.4f\n", b + 1, s.buses[b].label.c_str(), m.bus[b].out[0].take(),
                    m.bus[b].out[1].take());
      std::fflush(stdout);
    }
    if (engine.state() == bm::EngineState::Error) {
      std::fprintf(stderr, "engine error: %s\n", engine.lastError().c_str());
      return 1;
    }
  }
  engine.stop();
  return 0;
}
