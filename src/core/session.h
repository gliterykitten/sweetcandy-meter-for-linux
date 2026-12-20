// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — persistent session state and profiles (JSON).
//
// Files (XDG):
//   $XDG_CONFIG_HOME/bunnymix/state.json            last session, auto-saved
//   $XDG_CONFIG_HOME/bunnymix/profiles/<name>.json  user profiles
//
// Loading is forgiving: unknown keys are ignored and missing keys keep their
// defaults, so old files keep working as the format grows.
#pragma once

#include <array>
#include <map>
#include <string>
#include <vector>

#include "params.h"

#include <nlohmann/json_fwd.hpp>

namespace bm {

/// Where a strip takes its audio from / where an A bus sends it.
/// "" = nothing, "@default" = the system default device, else a PipeWire node.name.
struct StripMeta {
  std::string label;
  std::string target;
};

struct BusMeta {
  std::string label;
  std::string target;  // A buses only
};

struct Session {
  int version = 1;
  Layout layout;
  MixerParams params;
  std::array<StripMeta, kMaxStrips> strips;
  std::array<BusMeta, kMaxBuses> buses;
  // Engine settings
  int quantum = 256;           // requested node.latency (samples at 48 kHz)
  // Last real (non-SweetCandy) default devices, so "System default" stays on
  // the headphones after the user makes SweetCandy Desktop the default.
  std::string lastRealDefaultSink, lastRealDefaultSource;
  // UI settings
  bool welcomeSeen = false;    // first-run welcome card dismissed
  std::string micView = "wave";  // live mic bar: "wave" or "spectrum"
  bool micProcessed = false;   // live mic bar shows the signal after the voice chain
  int selectedStrip = 0;
  // App preferences from the settings window (theme, sliders, notifications,
  // ...), as strings. The app validates them (prefSpecs() in controller.cpp); unknown
  // keys from newer versions are kept as they are.
  std::map<std::string, std::string> prefs;
};

Session defaultSession();
Session defaultSessionFor(const Layout& layout);

std::string sessionToJson(const Session& s);
/// Returns false (and leaves `out` = defaults) on unreadable JSON.
bool sessionFromJson(const std::string& json, Session& out, std::string* error = nullptr);

std::string configDir();
/// Before the rename, settings lived in $XDG_CONFIG_HOME/dummymix. If the
/// SweetCandy directory does not exist yet and the old one does, copy it over
/// (the old directory is left untouched). Returns true if it copied.
bool migrateLegacyConfigDir(std::string* from = nullptr);
std::string statePath();
std::string profilesDir();

bool saveSessionFile(const Session& s, const std::string& path, std::string* error = nullptr);
bool loadSessionFile(const std::string& path, Session& out, std::string* error = nullptr);

/// Profile names are restricted to letters, digits, space, '-' and '_'.
std::string sanitizeProfileName(const std::string& name);
std::vector<std::string> listProfiles();
bool saveProfile(const Session& s, const std::string& name, std::string* error = nullptr);
bool loadProfile(const std::string& name, Session& out, std::string* error = nullptr);
bool deleteProfile(const std::string& name);

/// JSON for one chain / one EQ (same format as the session file). The UI
/// edits module parameters through these, so UI and files can never disagree.
nlohmann::json chainToJson(const dsp::ChainParams& c);
void chainFromJson(const nlohmann::json& j, dsp::ChainParams& c);

/// Virtual device node names (stable, used for linking and by other apps).
std::string virtualInputNodeName(int v);   // bunnymix.vin1 ...
std::string virtualMicNodeName(int b);     // bunnymix.vmic1 ...

}  // namespace bm
