// SPDX-License-Identifier: GPL-3.0-or-later
// Desktop-integration logic that does not need a running PipeWire:
// which device "System default" uses, settings migration, durable saves.
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "core/default_device.h"
#include "core/session.h"
#include "test_util.h"

using namespace bm;
namespace fs = std::filesystem;

namespace {
// A typical laptop with a USB headset, as WirePlumber ranks it.
std::vector<DefaultCandidate> laptop() {
  return {
      {30, "alsa_output.pci-0000_00_1f.3.hdmi-stereo", "Audio/Sink", 696},
      {31, "alsa_output.pci-0000_00_1f.3.analog-stereo", "Audio/Sink", 1009},
      {32, "alsa_output.usb-headset.analog-stereo", "Audio/Sink", 1109},
      {40, "alsa_input.pci-0000_00_1f.3.analog-stereo", "Audio/Source", 2009},
      {41, "alsa_input.usb-headset.mono-fallback", "Audio/Source", 2109},
      {50, "obs_virtual_source", "Audio/Source/Virtual", 3000},
      {60, "bunnymix.vin1", "Audio/Sink", 200},
      {61, "bunnymix.vmic1", "Audio/Source/Virtual", 200},
      {70, "Firefox", "Stream/Output/Audio", 0},
  };
}
const char* kHeadset = "alsa_output.usb-headset.analog-stereo";
const char* kSpeakers = "alsa_output.pci-0000_00_1f.3.analog-stereo";
const char* kHeadsetMic = "alsa_input.usb-headset.mono-fallback";

fs::path freshConfigHome(const char* name) {
  const auto dir = fs::temp_directory_path() / name;
  fs::remove_all(dir);
  fs::create_directories(dir);
  setenv("XDG_CONFIG_HOME", dir.c_str(), 1);
  return dir;
}
}  // namespace

BM_TEST(default_follows_a_real_session_default) {
  const auto n = laptop();
  BM_CHECK(pickDefaultDevice(n, kSpeakers, kHeadset, false) == kSpeakers, "real session default wins");
  BM_CHECK(pickDefaultDevice(n, kHeadsetMic, "", true) == kHeadsetMic, "real default source wins");
}

BM_TEST(default_never_resolves_to_bunnymix) {
  const auto n = laptop();
  BM_CHECK(pickDefaultDevice(n, "bunnymix.vin1", "", false) != "bunnymix.vin1", "sink");
  BM_CHECK(pickDefaultDevice(n, "bunnymix.vmic1", "", true) != "bunnymix.vmic1", "source");
  BM_CHECK(pickDefaultDevice(n, "bunnymix.vin1", "bunnymix.vin2", false) != "bunnymix.vin2",
           "a remembered SweetCandy name is never used either");
  BM_CHECK(isBunnyMixNodeName("bunnymix.engine") && !isBunnyMixNodeName("alsa_output.bunnymix"), "name test");
}

// The bug from the audit: user sets "BunnyMix Desktop" as system default;
// A1 on "System default" must stay on the headset they were using, not jump
// to the first sink PipeWire happened to list (HDMI, id 30).
BM_TEST(default_keeps_last_real_device_when_bunnymix_is_default) {
  const auto n = laptop();
  BM_CHECK(pickDefaultDevice(n, "bunnymix.vin1", kHeadset, false) == kHeadset, "got %s",
           pickDefaultDevice(n, "bunnymix.vin1", kHeadset, false).c_str());
  BM_CHECK(pickDefaultDevice(n, "bunnymix.vmic1", kHeadsetMic, true) == kHeadsetMic, "source too");
}

BM_TEST(default_falls_back_by_priority_not_listing_order) {
  const auto n = laptop();
  // Nothing remembered (first run, or the remembered device was unplugged).
  BM_CHECK(pickDefaultDevice(n, "bunnymix.vin1", "", false) == kHeadset, "highest priority sink, got %s",
           pickDefaultDevice(n, "bunnymix.vin1", "", false).c_str());
  BM_CHECK(pickDefaultDevice(n, "bunnymix.vin1", "alsa_output.unplugged", false) == kHeadset,
           "a remembered device that is gone is skipped");
  // Sources: hardware beats another app's virtual source with a higher priority.
  BM_CHECK(pickDefaultDevice(n, "", "", true) == kHeadsetMic, "hardware mic first, got %s",
           pickDefaultDevice(n, "", "", true).c_str());
  // Equal priority: lowest id, so the choice is stable.
  std::vector<DefaultCandidate> tie = {{9, "b", "Audio/Sink", 100}, {3, "a", "Audio/Sink", 100}};
  BM_CHECK(pickDefaultDevice(tie, "", "", false) == "a", "tie -> lowest id");
}

BM_TEST(default_handles_wrong_kind_and_empty_graph) {
  const auto n = laptop();
  BM_CHECK(pickDefaultDevice(n, kHeadsetMic, "", false) == kHeadset, "a source is not a sink default");
  BM_CHECK(pickDefaultDevice(n, "Firefox", "", false) == kHeadset, "an app stream is not a device");
  BM_CHECK(pickDefaultDevice({}, kHeadset, kHeadset, false).empty(), "no devices -> nothing");
  std::vector<DefaultCandidate> onlyOurs = {{60, "bunnymix.vin1", "Audio/Sink", 200}};
  BM_CHECK(pickDefaultDevice(onlyOurs, "bunnymix.vin1", "", false).empty(), "only SweetCandy devices -> nothing");
}

BM_TEST(session_remembers_last_real_defaults) {
  Session s = defaultSession();
  s.lastRealDefaultSink = kHeadset;
  s.lastRealDefaultSource = kHeadsetMic;
  Session t;
  BM_CHECK(sessionFromJson(sessionToJson(s), t), "parse");
  BM_CHECK(t.lastRealDefaultSink == kHeadset && t.lastRealDefaultSource == kHeadsetMic, "round trip");
  Session u;
  BM_CHECK(sessionFromJson(R"({"engine": {"quantum": 512}})", u) && u.lastRealDefaultSink.empty() &&
               u.quantum == 512,
           "older files without the keys still load");
}

BM_TEST(legacy_dummymix_config_is_copied_once) {
  const auto home = freshConfigHome("bm_test_migrate");
  fs::create_directories(home / "dummymix" / "profiles");
  Session s = defaultSession();
  s.params.strip[0].gainDb = -7.0f;
  BM_CHECK(saveSessionFile(s, (home / "dummymix" / "state.json").string()), "write legacy state");
  BM_CHECK(saveSessionFile(s, (home / "dummymix" / "profiles" / "Stream.json").string()), "write legacy profile");

  std::string from;
  BM_CHECK(migrateLegacyConfigDir(&from), "migrates");
  BM_CHECK(from == (home / "dummymix").string(), "reports source %s", from.c_str());
  Session t;
  BM_CHECK(loadSessionFile(statePath(), t) && t.params.strip[0].gainDb == -7.0f, "state carried over");
  BM_CHECK(listProfiles().size() == 1 && listProfiles()[0] == "Stream", "profiles carried over");
  BM_CHECK(fs::exists(home / "dummymix" / "state.json"), "old directory left in place");

  // Second start: SweetCandy settings exist now, nothing is copied again.
  t.params.strip[0].gainDb = 3.0f;
  BM_CHECK(saveSessionFile(t, statePath()), "save new state");
  BM_CHECK(!migrateLegacyConfigDir(), "no second migration");
  Session u;
  BM_CHECK(loadSessionFile(statePath(), u) && u.params.strip[0].gainDb == 3.0f, "new settings not overwritten");
  fs::remove_all(home);
}

BM_TEST(no_migration_without_legacy_dir) {
  const auto home = freshConfigHome("bm_test_nomigrate");
  BM_CHECK(!migrateLegacyConfigDir(), "nothing to migrate");
  BM_CHECK(!fs::exists(home / "bunnymix"), "does not create an empty directory");
  fs::remove_all(home);
}

BM_TEST(save_is_atomic_and_leaves_no_temp_file) {
  const auto home = freshConfigHome("bm_test_save");
  Session s = defaultSession();
  const std::string path = statePath();
  for (int i = 0; i < 3; ++i) {
    s.params.strip[0].gainDb = float(i);
    BM_CHECK(saveSessionFile(s, path), "save %d", i);
  }
  Session t;
  BM_CHECK(loadSessionFile(path, t) && t.params.strip[0].gainDb == 2.0f, "last save wins");
  BM_CHECK(!fs::exists(path + ".tmp"), "temp file renamed away");
  // Unwritable target directory: reports an error instead of crashing.
  std::string err;
  BM_CHECK(!saveSessionFile(s, "/proc/bunnymix-test/state.json", &err) && !err.empty(), "error: %s", err.c_str());
  fs::remove_all(home);
}

int main() { return bmtest::runAll(); }
