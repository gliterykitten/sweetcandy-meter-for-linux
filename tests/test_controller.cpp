// SPDX-License-Identifier: GPL-3.0-or-later
// UI controller logic without a window or engine: every QML action maps to a
// real parameter change, profiles round-trip, presets apply.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "app/controller.h"
#include "test_util.h"

static Controller* C = nullptr;

BM_TEST(module_params_through_json) {
  C->setModuleParam(0, "compressor", "ratio", 6.0);
  BM_CHECK(C->module(0, "compressor")["ratio"].toDouble() == 6.0, "ratio not applied");
  C->setModuleParam(0, "gate", "on", true);
  BM_CHECK(C->module(0, "gate")["on"].toBool(), "gate not on");
  C->setModuleParam(0, "gate", "bogusKey", 3.0);   // ignored, no crash
  C->setModuleParam(0, "nope", "on", true);
  BM_CHECK(!C->module(0, "gate").contains("bogusKey"), "unknown key stored");
}

BM_TEST(reorder_keeps_permutation) {
  const auto before = C->chainOrder(0);
  C->moveModule(0, 0, 3);
  const auto after = C->chainOrder(0);
  BM_CHECK(after.size() == before.size() && after[3] == before[0] && after[0] == before[1], "move 0->3");
  QStringList a = after, b = before;
  a.sort();
  b.sort();
  BM_CHECK(a == b, "not a permutation");
  C->moveModule(0, 3, 0);
  BM_CHECK(C->chainOrder(0) == before, "move back");
}

BM_TEST(routing_and_strip_fields) {
  C->setRoute(4, 0, true);
  BM_CHECK(C->strip(4)["route"].toList()[0].toBool(), "route A1");
  C->setRoute(4, 0, false);
  BM_CHECK(!C->strip(4)["route"].toList()[0].toBool(), "route off");
  C->setStrip(4, "fader", 0.75);
  BM_CHECK(std::fabs(C->strip(4)["gainDb"].toDouble()) < 1e-6, "0.75 == 0 dB");
  for (double db : {-48.0, -20.0, -3.0, 0.0, 6.0, 12.0})
    BM_CHECK(std::fabs(C->faderToDb(C->dbToFader(db)) - db) < 1e-6, "taper roundtrip %f", db);
  C->setStrip(4, "mute", true);
  BM_CHECK(C->strip(4)["mute"].toBool(), "mute");
}

BM_TEST(eq_band_and_response) {
  C->setModuleParam(1, "eq", "on", true);
  C->setEqBand(1, 2, 1000.0, 6.0, 1.0);
  const auto r = C->eqResponse(1, 121);  // 20 Hz .. 20 kHz, log; index 60 == 632 Hz, 80 == ~2 kHz
  BM_CHECK(r.size() == 121, "points");
  double mx = -99;
  for (const auto& v : r) mx = std::max(mx, v.toDouble());
  BM_CHECK(std::fabs(mx - 6.0) < 0.2, "peak %.2f", mx);
  C->setEqBand(1, 2, 99999.0, 99.0, 0.0);
  const auto b = C->module(1, "eq")["bands"].toList()[2].toMap();
  BM_CHECK(b["freq"].toDouble() == 20000.0 && b["gainDb"].toDouble() == 18.0 && std::fabs(b["q"].toDouble() - 0.2) < 1e-6, "clamped");
}

BM_TEST(presets) {
  C->applyVoicePreset(0, "broadcast");
  BM_CHECK(C->module(0, "eq")["on"].toBool() && C->module(0, "agc")["on"].toBool(), "broadcast enables EQ+AGC");
  C->applyVoicePreset(0, "bypass");
  BM_CHECK(C->strip(0)["activeModules"].toInt() == 0, "bypass all");
}

BM_TEST(profiles_roundtrip) {
  C->setStrip(2, "gainDb", -9.0);
  C->saveProfile("Test Stream");
  BM_CHECK(C->profiles().contains("Test Stream"), "listed");
  C->setStrip(2, "gainDb", 3.0);
  C->loadProfile("Test Stream");
  BM_CHECK(std::fabs(C->strip(2)["gainDb"].toDouble() + 9.0) < 1e-6, "restored %.2f", C->strip(2)["gainDb"].toDouble());
  C->deleteProfile("Test Stream");
  BM_CHECK(!C->profiles().contains("Test Stream"), "deleted");
}

BM_TEST(local_settings_survive_profiles_and_reset) {
  // A profile is a mixer setup; app settings belong to this computer.
  C->setWelcomeSeen(false);
  C->setPref("theme", "blush");
  C->saveProfile("Old Setup");
  C->setWelcomeSeen(true);
  C->setPref("theme", "sakura");
  C->setPref("notifyApps", false);
  C->loadProfile("Old Setup");
  BM_CHECK(C->welcomeSeen() && C->pref("theme").toString() == "sakura", "profile load reset UI preferences");
  C->resetToDefaults();
  BM_CHECK(C->welcomeSeen() && C->pref("theme").toString() == "sakura" && !C->pref("notifyApps").toBool(),
           "reset to defaults reset UI preferences");
  C->deleteProfile("Old Setup");
  C->resetPrefs();
}

BM_TEST(prefs_validate_and_default) {
  C->resetPrefs();
  const auto p = C->prefs();
  BM_CHECK(p.value("theme").toString() == "blush" && p.value("motion").toString() == "full", "defaults");
  BM_CHECK(p.value("fineFactor").toInt() == 5 && p.value("sliderBubble").toBool(), "typed defaults");
  BM_CHECK(!C->setPref("theme", "purple"), "unknown theme rejected");
  BM_CHECK(!C->setPref("nope", "x"), "unknown key rejected");
  BM_CHECK(!C->setPref("decorations", "maybe"), "bad bool rejected");
  BM_CHECK(!C->setPref("fineFactor", 7), "bad number rejected");
  BM_CHECK(!C->setPref("settingsPage", "../etc"), "bad word rejected");
  BM_CHECK(C->setPref("fineFactor", 10) && C->pref("fineFactor").toInt() == 10, "fineFactor 10");
  BM_CHECK(C->setPref("settingsPage", "theme") && C->pref("settingsPage").toString() == "theme", "word");
  BM_CHECK(C->setPref("decorations", false) && !C->pref("decorations").toBool(), "bool");
  BM_CHECK(C->setPref("startPage", "mixer"), "start page");
  BM_CHECK(!C->setPref("startPage", "settings"), "settings is not a start page");
  C->resetPrefs();
  BM_CHECK(C->pref("fineFactor").toInt() == 5 && C->pref("decorations").toBool(), "reset");
}

BM_TEST(ui_settings_persist_across_restart) {
  {
    Controller a(true);
    a.setWelcomeSeen(true);
    a.setPref("theme", "rose");
    a.setPref("wheelStep", "coarse");
    a.setPref("notifyDevices", false);
    a.setSelectedStrip(2);
  }  // saves on destruction, like quitting the app
  Controller b(true);
  BM_CHECK(b.welcomeSeen(), "welcomeSeen restored");
  BM_CHECK(b.pref("theme").toString() == "rose" && b.pref("wheelStep").toString() == "coarse", "prefs restored");
  BM_CHECK(!b.pref("notifyDevices").toBool(), "notification switch restored");
  BM_CHECK(b.selectedStrip() == 2, "selected strip restored (%d)", b.selectedStrip());
  b.resetPrefs();
  b.setSelectedStrip(0);
}

BM_TEST(notification_switches_filter_toasts) {
  Controller k(true);
  k.setPref("notifyProfiles", false);
  k.saveProfile("Quiet");
  BM_CHECK(k.toast().isEmpty(), "profile toast hidden: %s", qPrintable(k.toast()));
  k.setPref("notifyProfiles", true);
  k.deleteProfile("Quiet");
  BM_CHECK(k.toast().contains("Quiet"), "profile toast shown: %s", qPrintable(k.toast()));
  k.resetPrefs();
}

BM_TEST(autostart_entry) {
  C->setAutostart(false);
  BM_CHECK(!C->autostart(), "off");
  C->setAutostart(true);
  BM_CHECK(C->autostart(), "on");
  QFile f(Controller::autostartPath());
  BM_CHECK(f.open(QIODevice::ReadOnly), "file at %s", qPrintable(f.fileName()));
  const QByteArray body = f.readAll();
  BM_CHECK(body.contains("[Desktop Entry]") && body.contains("--minimized"), "desktop entry");
  BM_CHECK(f.fileName().startsWith(qEnvironmentVariable("XDG_CONFIG_HOME")), "under XDG_CONFIG_HOME");
  C->setAutostart(false);
  BM_CHECK(!QFile::exists(Controller::autostartPath()), "removed");
}

BM_TEST(buffer_size) {
  const int q0 = C->requestedQuantum();
  BM_CHECK(!C->setQuantum(300) && !C->setQuantum(16) && !C->setQuantum(4096), "invalid sizes rejected");
  BM_CHECK(C->setQuantum(512) && C->requestedQuantum() == 512, "512");
  C->setQuantum(q0);
}

BM_TEST(settings_window_keeps_meters_running) {
  Controller k(true);
  k.setUiActive(false);
  BM_CHECK(!k.uiActive(), "main hidden, no settings: idle");
  k.setSettingsActive(true);
  BM_CHECK(k.uiActive(), "settings window visible: active");
  k.setSettingsActive(false);
  BM_CHECK(!k.uiActive(), "both hidden: idle");
  k.setUiActive(true);
  BM_CHECK(k.uiActive(), "main visible: active");
}

BM_TEST(meter_ticks_stop_when_nothing_changes) {
  // Without audio nothing visible changes: after the settle period the
  // controller stops asking QML to repaint.
  Controller k(true);
  // the settle period is 6 s, whatever the update rate (60 a second by default)
  BM_CHECK(k.tickHz() == 60, "60 updates a second by default: %d", k.tickHz());
  const int ticks = 14 * k.tickHz(), settle = 6 * k.tickHz();
  for (int i = 0; i < ticks; ++i) QMetaObject::invokeMethod(&k, "onTick", Qt::DirectConnection);
  const int quiet = k.emittedTicks();
  BM_CHECK(quiet > settle - 30 && quiet < settle + 20, "emitted %d of %d ticks (want ~%d)", quiet, ticks, settle + 1);
  for (int i = 0; i < 100; ++i) QMetaObject::invokeMethod(&k, "onTick", Qt::DirectConnection);
  BM_CHECK(k.emittedTicks() == quiet, "still quiet: %d", k.emittedTicks());
  k.setSelectedStrip(1);   // a visible change wakes it up
  QMetaObject::invokeMethod(&k, "onTick", Qt::DirectConnection);
  BM_CHECK(k.emittedTicks() == quiet + 1, "woke up after a change");
  k.setUiActive(false);
  BM_CHECK(!k.uiActive(), "hidden");
  k.setUiActive(true);
  k.setSelectedStrip(0);
}

BM_TEST(meter_rate_choices) {
  Controller k(true);
  BM_CHECK(k.tickHz() == 60, "Smooth: 60 a second");
  k.setPref("meterRate", "balanced");
  BM_CHECK(k.tickHz() == 30, "Balanced: 30 a second, got %d", k.tickHz());
  k.setPref("meterRate", "light");
  BM_CHECK(k.tickHz() == 30, "Light: analysis 30 a second, got %d", k.tickHz());
  k.setPref("meterRate", "fluid");
  BM_CHECK(k.tickHz() == 60, "Fluid: 60 a second, got %d", k.tickHz());
  k.setPref("meterRate", "smooth");
  BM_CHECK(k.tickHz() == 60, "back to Smooth");
}

BM_TEST(meter_points_are_shared_and_checked) {
  Controller k(true);
  QObject* a = k.meterPoint(false, 0, 2);
  BM_CHECK(a && a == k.meterPoint(false, 0, 2), "the same meter comes back each time");
  BM_CHECK(a != k.meterPoint(false, 0, 1) && a != k.meterPoint(true, 0, 0), "different meters are different objects");
  BM_CHECK(a->parent() == &k, "owned by the controller, not by QML");
  BM_CHECK(!k.meterPoint(false, -1, 0) && !k.meterPoint(false, 0, 3) && !k.meterPoint(true, 0, 2) &&
               !k.meterPoint(true, bm::kMaxBuses, 0) && !k.meterPoint(false, bm::kMaxStrips, 0),
           "out of range gives nothing");
  BM_CHECK(a->property("value").toDouble() == 0 && a->property("peak").toDouble() == 0, "silent meter reads 0");
  BM_CHECK(k.micReadout() == -60, "mic number starts quiet, got %d", k.micReadout());
}

BM_TEST(launchers_from_before_the_rename) {
  QTemporaryDir data;
  qputenv("XDG_DATA_HOME", data.path().toUtf8());
  auto write = [](const QString& path, const QByteArray& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(text);
  };
  const QString oldEntry = data.path() + "/applications/cherry.desktop";
  const QString oldIcon = data.path() + "/icons/hicolor/scalable/apps/cherry.svg";
  // a menu entry someone wrote by hand is left alone
  write(oldEntry, "[Desktop Entry]\nName=Cherry\nExec=cherry\n");
  Controller::migrateMenuEntry();
  BM_CHECK(QFile::exists(oldEntry), "a hand-made entry stays");
  // the old app's own entry and icon go; the AppImage writes its new entry
  write(oldEntry, "[Desktop Entry]\nName=Cherry\nX-Cherry-Generated=true\n");
  write(oldIcon, "<svg/>");
  write(data.path() + "/SweetCandy.AppImage", "x");
  qputenv("APPIMAGE", (data.path() + "/SweetCandy.AppImage").toUtf8());
  Controller::migrateMenuEntry();
  qunsetenv("APPIMAGE");
  BM_CHECK(!QFile::exists(oldEntry) && !QFile::exists(oldIcon), "old entry and icon removed");
  QFile e(Controller::menuEntryPath());
  BM_CHECK(Controller::menuEntryPath().endsWith("/applications/sweetcandy.desktop") && e.open(QIODevice::ReadOnly), "new entry");
  const QByteArray entry = e.readAll();
  BM_CHECK(entry.contains("Name=SweetCandy\n") && entry.contains("Icon=sweetcandy\n") && entry.contains("X-SweetCandy-Generated=true") &&
               entry.contains("SweetCandy.AppImage"),
           "entry: %s", entry.constData());
  // launch at login written under the old name is written again
  write(Controller::autostartPath(), "[Desktop Entry]\nType=Application\nName=Cherry\nExec=/old/Cherry.AppImage --minimized\nIcon=cherry\n");
  Controller k(true);
  k.migrateAutostart();
  QFile a(Controller::autostartPath());
  BM_CHECK(a.open(QIODevice::ReadOnly), "autostart still on");
  const QByteArray at = a.readAll();
  BM_CHECK(at.contains("Name=SweetCandy\n") && at.contains("Icon=sweetcandy\n") && at.contains("--minimized") && !at.contains("Cherry"),
           "autostart: %s", at.constData());
  k.setAutostart(false);
  qunsetenv("XDG_DATA_HOME");
}

int main(int argc, char** argv) {
  QTemporaryDir dir;
  qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
  QCoreApplication app(argc, argv);
  Controller c(/*anotherInstance=*/true);  // no engine: pure logic
  C = &c;
  return bmtest::runAll();
}
