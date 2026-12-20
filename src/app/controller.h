// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — bridge between the QML UI and the engine.
//
// The controller owns the authoritative Session (what you see is what is
// saved). Every UI edit updates the Session, publishes the parameters to the
// audio thread (lock-free) and schedules an auto-save. Meters are sampled at
// 60 (or 30) times a second with ballistics (fall-off + peak hold) done here, not in QML.
//
// To keep the UI cheap, ticked() (which makes QML re-read meters and repaint)
// is only emitted while something visible changes, plus a short settle period
// so history graphs scroll out; a silent mixer stops repainting. While the
// window is hidden the meter timer stops entirely.
#pragma once

#include <QDir>
#include <QObject>
#include <map>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <atomic>
#include <cmath>
#include <functional>
#include <vector>
#include <memory>

#include "core/mic_scope.h"
#include "core/pw_engine.h"
#include "core/session.h"

/// One level meter's value and held peak (0..1). Its signal fires only when
/// the bar would move by a visible amount, so a silent channel costs nothing
/// per frame and QML runs no script for it.
class MeterPoint : public QObject {
  Q_OBJECT
  Q_PROPERTY(double value READ value NOTIFY changed)
  Q_PROPERTY(double peak READ peak NOTIFY changed)
 public:
  using QObject::QObject;
  double value() const { return v_; }
  double peak() const { return p_; }
  void set(double v, double p) {
    constexpr double kStep = 0.002;   // about a tenth of a dB: less than a pixel on any meter
    if (std::abs(v - v_) < kStep && std::abs(p - p_) < kStep && (v > 0 || v_ == 0) && (p > 0 || p_ == 0)) return;
    v_ = v;
    p_ = p;
    emit changed();
  }
 signals:
  void changed();
 private:
  double v_ = 0, p_ = 0;
};

class Controller : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString engineState READ engineState NOTIFY statusChanged)
  Q_PROPERTY(QString engineError READ engineError NOTIFY statusChanged)
  Q_PROPERTY(int sampleRate READ sampleRate NOTIFY statusChanged)
  Q_PROPERTY(int quantum READ quantum NOTIFY statusChanged)
  Q_PROPERTY(double dspLoad READ dspLoad NOTIFY statusChanged)
  Q_PROPERTY(double latencyMs READ latencyMs NOTIFY statusChanged)
  Q_PROPERTY(int linkCount READ linkCount NOTIFY statusChanged)
  Q_PROPERTY(bool anotherInstance READ anotherInstance CONSTANT)

  Q_PROPERTY(int hwCount READ hwCount NOTIFY layoutChanged)
  Q_PROPERTY(int virtualCount READ virtualCount NOTIFY layoutChanged)
  Q_PROPERTY(int aCount READ aCount NOTIFY layoutChanged)
  Q_PROPERTY(int bCount READ bCount NOTIFY layoutChanged)
  Q_PROPERTY(int stripCount READ stripCount NOTIFY layoutChanged)
  Q_PROPERTY(int busCount READ busCount NOTIFY layoutChanged)

  Q_PROPERTY(int selectedStrip READ selectedStrip WRITE setSelectedStrip NOTIFY selectedStripChanged)
  Q_PROPERTY(int revision READ revision NOTIFY paramsChanged)
  Q_PROPERTY(int tick READ tick NOTIFY ticked)
  Q_PROPERTY(int tickHz READ tickHz NOTIFY tickHzChanged)
  Q_PROPERTY(bool needsRestart READ needsRestart NOTIFY paramsChanged)

  Q_PROPERTY(QStringList profiles READ profiles NOTIFY profilesChanged)
  Q_PROPERTY(QString currentProfile READ currentProfile NOTIFY profilesChanged)
  Q_PROPERTY(QVariantList inputDevices READ inputDevices NOTIFY devicesChanged)
  Q_PROPERTY(QVariantList outputDevices READ outputDevices NOTIFY devicesChanged)
  Q_PROPERTY(QVariantList playbackApps READ playbackApps NOTIFY devicesChanged)
  Q_PROPERTY(QVariantList recordingApps READ recordingApps NOTIFY devicesChanged)
  Q_PROPERTY(QVariantList playbackTargets READ playbackTargets NOTIFY devicesChanged)
  Q_PROPERTY(QVariantList recordingTargets READ recordingTargets NOTIFY devicesChanged)
  // SweetCandy Microphone (the virtual mic that becomes the system's default
  // input): its device description, and "off" | "starting" | "ready" (exists,
  // another input is the default) | "default".
  Q_PROPERTY(QString defaultMicName READ defaultMicName NOTIFY devicesChanged)
  Q_PROPERTY(QString defaultMicState READ defaultMicState NOTIFY devicesChanged)

  Q_PROPERTY(bool welcomeSeen READ welcomeSeen WRITE setWelcomeSeen NOTIFY uiChanged)
  // False while no SweetCandy window can be seen (main window hidden or
  // minimised and the settings window closed or minimised): meters stop
  // updating and decorative animations pause, so a background SweetCandy costs
  // only the DSP.
  Q_PROPERTY(bool uiActive READ uiActive WRITE setUiActive NOTIFY uiActiveChanged)
  // The settings window reports whether it can be seen (see uiActive).
  Q_PROPERTY(bool settingsActive READ settingsActive WRITE setSettingsActive NOTIFY uiActiveChanged)

  // ---- app preferences (the settings window). Every key has a default and
  // a set of allowed values (prefSpecs() in controller.cpp); setPref() rejects
  // anything else. Booleans and numbers come back typed.
  Q_PROPERTY(QVariantMap prefs READ prefs NOTIFY prefsChanged)
  Q_PROPERTY(QString homeDir READ homeDir CONSTANT)   // for "~/" in typed paths
  // Launch at login: a desktop entry in ~/.config/autostart (XDG autostart).
  Q_PROPERTY(bool autostart READ autostart WRITE setAutostart NOTIFY autostartChanged)
  // Running from an AppImage ($APPIMAGE), and whether SweetCandy has put itself
  // in the app menu (~/.local/share/applications/sweetcandy.desktop).
  Q_PROPERTY(bool appImage READ appImage CONSTANT)
  Q_PROPERTY(bool menuEntry READ menuEntry NOTIFY menuEntryChanged)
  // The renderer this run uses ("gpu" | "software" | "environment").
  Q_PROPERTY(QString renderer READ renderer CONSTANT)
  // The Performance > Renderer setting as it was when SweetCandy started (a
  // change needs a restart).
  Q_PROPERTY(QString rendererChoiceAtStart READ rendererChoiceAtStart CONSTANT)
  Q_PROPERTY(QString uiSizeAtStart READ uiSizeAtStart CONSTANT)
  // The buffer size the engine asks PipeWire for (samples), see setQuantum().
  Q_PROPERTY(int requestedQuantum READ requestedQuantum NOTIFY paramsChanged)
  // Telemetry of the selected strip, sampled once per meter tick (one map
  // shared by every voice-chain card instead of one per card per frame).
  Q_PROPERTY(QVariantMap selectedTelemetry READ selectedTelemetry NOTIFY ticked)
  Q_PROPERTY(QString version READ version CONSTANT)
  Q_PROPERTY(QStringList moduleIds READ moduleIds CONSTANT)
  Q_PROPERTY(QString toast READ toast NOTIFY toastChanged)

  // ---- live microphone bar (real samples from the engine, see mic_scope.h)
  // The watched input follows the selected hardware strip.
  Q_PROPERTY(int micStrip READ micStrip NOTIFY micStripChanged)
  // false: the signal as it arrives from the mic; true: after the voice chain.
  Q_PROPERTY(bool micProcessed READ micProcessed WRITE setMicProcessed NOTIFY micStripChanged)
  Q_PROPERTY(QString micView READ micView WRITE setMicView NOTIFY uiChanged)   // "wave" | "spectrum"
  Q_PROPERTY(bool micAvailable READ micAvailable NOTIFY statusChanged)
  Q_PROPERTY(double micLevel READ micLevel NOTIFY scopeChanged)   // 0..1, -60..0 dBFS RMS
  Q_PROPERTY(double micPeak READ micPeak NOTIFY scopeChanged)     // 0..1, held peak
  Q_PROPERTY(double micDb READ micDb NOTIFY scopeChanged)         // RMS dBFS (-60 = quiet)
  Q_PROPERTY(int micReadout READ micReadout NOTIFY micReadoutChanged)   // whole dB for the number, 8 times a second
  Q_PROPERTY(bool micActive READ micActive NOTIFY scopeChanged)   // sound above -48 dBFS

 public:
  explicit Controller(bool anotherInstance, QObject* parent = nullptr);
  ~Controller() override;

  // status
  QString engineState() const;
  QString engineError() const;
  int sampleRate() const;
  int quantum() const;
  double dspLoad() const { return dspLoad_; }
  double latencyMs() const;
  int linkCount() const { return linkCount_; }
  bool anotherInstance() const { return anotherInstance_; }

  // layout
  int hwCount() const { return s_.layout.hwInputs; }
  int virtualCount() const { return s_.layout.virtualInputs; }
  int aCount() const { return s_.layout.aBuses; }
  int bCount() const { return s_.layout.bBuses; }
  int stripCount() const { return s_.layout.strips(); }
  int busCount() const { return s_.layout.buses(); }

  int selectedStrip() const { return s_.selectedStrip; }
  void setSelectedStrip(int i);
  int revision() const { return revision_; }
  int tick() const { return tick_; }
  int tickHz() const { return tickHz_; }   // meter and mic bar updates a second
  bool needsRestart() const { return needsRestart_; }

  QStringList profiles() const { return profiles_; }
  QString currentProfile() const { return currentProfile_; }
  QVariantList inputDevices() const { return inputDevices_; }
  QVariantList outputDevices() const { return outputDevices_; }
  QVariantList playbackApps() const { return playbackApps_; }
  QVariantList recordingApps() const { return recordingApps_; }
  QVariantList playbackTargets() const { return playbackTargets_; }
  QVariantList recordingTargets() const { return recordingTargets_; }

  bool welcomeSeen() const { return s_.welcomeSeen; }
  void setWelcomeSeen(bool v);
  bool uiActive() const { return mainActive_ || settingsActive_; }
  void setUiActive(bool v);   // the main window's exposure
  bool settingsActive() const { return settingsActive_; }
  void setSettingsActive(bool v);

  QVariantMap prefs() const;
  static QString homeDir() { return QDir::homePath(); }
  /// Typed value of one preference (its default when unset).
  QVariant pref(const QString& key) const;
  Q_INVOKABLE bool setPref(const QString& key, const QVariant& value);
  /// Every app preference back to its default (the mixer setup is untouched).
  Q_INVOKABLE void resetPrefs();
  bool autostart() const;
  void setAutostart(bool on);
  /// Where the autostart entry lives ($XDG_CONFIG_HOME/autostart/bunnymix.desktop).
  static QString autostartPath();
  static bool appImage();
  bool menuEntry() const;
  /// Writes the app menu entry and the icon for the running AppImage (or
  /// binary); false and *error on failure. Static: `--install-menu-entry` uses it.
  static bool writeMenuEntry(QString* error = nullptr);
  static QString menuEntryPath();
  Q_INVOKABLE void setMenuEntry(bool on);
  QString renderer() const { return renderer_; }
  void setRenderer(const QString& r, const QString& choice) {
    renderer_ = r;
    rendererChoice_ = choice;
  }
  QString rendererChoiceAtStart() const { return rendererChoice_; }
  /// Interface size this process started with (QT_SCALE_FACTOR is read once).
  void setUiSizeAtStart(const QString& s) { uiSizeAtStart_ = s; }
  QString uiSizeAtStart() const { return uiSizeAtStart_; }
  /// Memory housekeeping (set by main.cpp): runs 2 s after the last page switch,
  /// so pages that are no longer shown do not stay in memory.
  void setTrimHook(std::function<void()> hook);
  /// Menu entry and launch-at-login files from before the app was renamed.
  static void migrateMenuEntry();
  void migrateAutostart();
  /// Called by the UI each time a page has been built.
  Q_INVOKABLE void pageShown() { trimTimer_.start(); }
  int requestedQuantum() const { return s_.quantum; }
  /// Buffer size (64..2048 samples, power of two); restarts the engine.
  Q_INVOKABLE bool setQuantum(int samples);
  /// Starts a new SweetCandy and quits this one (after a renderer change).
  Q_INVOKABLE void restartApp();
  /// This process's resident memory in MB (Linux /proc), for the settings.
  Q_INVOKABLE double memoryMb() const;
  /// CPU used by SweetCandy (all threads) since the previous call, in % of one core.
  Q_INVOKABLE double cpuPercent();
  /// Shows a sample notification, as the notification settings would.
  Q_INVOKABLE void testNotification();
  QVariantMap selectedTelemetry() const { return selTel_; }
  QString version() const;
  /// Ticks that emitted ticked() (UI repaint work) vs. all ticks, for tests.
  int emittedTicks() const { return emittedTicks_; }
  QStringList moduleIds() const;
  QString toast() const { return toast_; }

  int micStrip() const { return micStrip_; }
  bool micProcessed() const { return s_.micProcessed; }
  QString micView() const { return QString::fromStdString(s_.micView); }
  void setMicView(const QString& v);
  void setMicProcessed(bool v);
  bool micAvailable() const;
  double micLevel() const { return scope_.level(); }
  double micPeak() const { return scope_.peak(); }
  double micDb() const { return scope_.levelDb(); }
  int micReadout() const { return micReadout_; }
  bool micActive() const { return scope_.active(); }
  const bm::MicScope& scope() const { return scope_; }
  /// Frames that emitted scopeChanged (bar repaints), for tests.
  int scopeFrames() const { return scopeFrames_; }

  // ---- strips / buses ----
  Q_INVOKABLE QVariantMap strip(int i) const;
  Q_INVOKABLE void setStrip(int i, const QString& key, const QVariant& value);
  Q_INVOKABLE void setRoute(int strip, int bus, bool on);
  Q_INVOKABLE void setStripTarget(int i, const QString& nodeName);
  Q_INVOKABLE void setStripLabel(int i, const QString& label);
  Q_INVOKABLE QVariantMap bus(int b) const;
  Q_INVOKABLE void setBus(int b, const QString& key, const QVariant& value);
  Q_INVOKABLE void setBusTarget(int b, const QString& nodeName);
  Q_INVOKABLE void setBusLabel(int b, const QString& label);
  Q_INVOKABLE QString busName(int b) const;

  // ---- voice chain ----
  Q_INVOKABLE QStringList chainOrder(int strip) const;
  Q_INVOKABLE void moveModule(int strip, int from, int to);
  Q_INVOKABLE QString moduleName(const QString& id) const;
  Q_INVOKABLE QVariantMap module(int strip, const QString& id) const;
  Q_INVOKABLE void setModuleParam(int strip, const QString& id, const QString& key, const QVariant& value);
  Q_INVOKABLE void setEqBand(int strip, int band, double freq, double gainDb, double q);
  Q_INVOKABLE QVariantList eqResponse(int strip, int points) const;
  Q_INVOKABLE QVariantMap telemetry(int strip) const;
  Q_INVOKABLE void applyVoicePreset(int strip, const QString& preset);

  // ---- meters (normalised 0..1 on a -60..+6 dB scale) ----
  Q_INVOKABLE double stripMeter(int i, int ch) const;   // ch 0/1 post-fader, 2 = input
  Q_INVOKABLE double stripPeak(int i, int ch) const;
  Q_INVOKABLE double busMeter(int b, int ch) const;
  Q_INVOKABLE double busPeak(int b, int ch) const;
  Q_INVOKABLE double busLimiterGr(int b) const;
  /// A meter QML binds to (value, peak): `bus` false = strip (ch 0/1 out, 2 in), true = bus (ch 0/1).
  Q_INVOKABLE QObject* meterPoint(bool bus, int index, int ch);
  Q_INVOKABLE double faderToDb(double pos) const;       // fader taper helpers
  Q_INVOKABLE double dbToFader(double db) const;

  // ---- apps ----
  Q_INVOKABLE void moveApp(int streamId, const QString& targetNodeName);

  // ---- profiles / engine ----
  Q_INVOKABLE void saveProfile(const QString& name);
  Q_INVOKABLE void loadProfile(const QString& name);
  Q_INVOKABLE void deleteProfile(const QString& name);
  Q_INVOKABLE void resetToDefaults();
  Q_INVOKABLE void restartEngine();
  Q_INVOKABLE void say(const QString& t) { showToast(t); }   // a message from QML (Customize)

 signals:
  void statusChanged();
  void layoutChanged();
  void selectedStripChanged();
  void paramsChanged();
  void ticked();
  void micReadoutChanged();
  void tickHzChanged();
  void profilesChanged();
  void devicesChanged();
  void uiChanged();
  void toastChanged();
  void uiActiveChanged();
  void prefsChanged();
  void autostartChanged();
  void menuEntryChanged();
  void micStripChanged();
  void scopeChanged();

 public:
  QString defaultMicName() const { return defaultMicName_; }
  QString defaultMicState() const { return defaultMicState_; }
  /// node.name of the virtual mic to make the default input, "" when the
  /// setting is off.
  std::string defaultMicNode() const;

 private slots:
  void onTick();
  void refreshDevices();
  void autosave();

 private:
  void startEngine();
  /// After PipeWire went away or a SweetCandy device was removed: start the
  /// engine again, waiting 1 s, then up to 30 s between tries.
  void recoverEngine();
  void changed(bool publish = true);
  /// In-app notification. `kind` names the settings switch that allows it
  /// ("profiles", "presets", "apps", "engine", "devices"); "always" (errors,
  /// tests) is shown whatever the settings say.
  void showToast(const QString& t, const char* kind = "always");
  void applyActive(bool wasActive);
  void rebuildPrefs();
  void keepLocalSettings(bm::Session& incoming) const;
  void applyScopeTap();
  void updateScope();
  bm::dsp::ChainParams* chainOf(int strip);
  const bm::dsp::ChainParams* chainOf(int strip) const;

  bm::Session s_;
  std::unique_ptr<bm::PwEngine> engine_;
  bool anotherInstance_ = false;
  bool needsRestart_ = false;
  int revision_ = 0;
  int tick_ = 0;
  double dspLoad_ = 0.0;
  int linkCount_ = 0;
  bool mainActive_ = true;
  bool settingsActive_ = false;
  QVariantMap prefsCache_;
  QString renderer_ = QStringLiteral("gpu");
  QString rendererChoice_ = QStringLiteral("auto");
  QString uiSizeAtStart_ = QStringLiteral("large");
  double lastCpuS_ = -1, lastWallS_ = 0;
  bool lightMeters_ = false;   // pref meterRate == "light": redraw 15 times a second
  int tickHz_ = 60;
  int micReadout_ = -60;
  std::map<int, MeterPoint*> meterPoints_;   // children of this controller
  void updateMeterPoints();            // 60 (Smooth, Fluid) or 30 (Balanced, Light)
  bool micBarOn_ = true;       // pref micBar
  std::map<std::string, std::string> knownDevices_;   // hardware name -> description
  qint64 engineStartedMs_ = 0;
  int idleTicks_ = 0;        // consecutive ticks with nothing visible changing
  int emittedTicks_ = 0;
  std::vector<int16_t> lastSig_, lastStatusSig_;
  QVariantMap selTel_;
  bm::MicScope scope_;
  int micStrip_ = 0;
  uint32_t scopeRead_ = 0;
  int scopeRate_ = 0;
  bool scopeCalmSent_ = false;
  bool uiTrace_ = false;      // BM_UI_TRACE=1: print how long each edit takes to publish and show (tests)
  bool scopeTrace_ = false;   // BM_SCOPE_TRACE=1: print the bar's state once a second (tests)
  int scopeFrames_ = 0;
  std::vector<float> scopeBuf_ = std::vector<float>(4096, 0.0f);
  QString toast_;
  QStringList profiles_;
  QString currentProfile_;
  QVariantList inputDevices_, outputDevices_, playbackApps_, recordingApps_, playbackTargets_, recordingTargets_;
  QTimer tickTimer_, saveTimer_, toastTimer_, trimTimer_, recoverTimer_;
  int recoverDelayMs_ = 1000;
  QString defaultMicName_, defaultMicState_ = QStringLiteral("off");
  std::function<void()> trimHook_;
  bool trimConnected_ = false;
  std::atomic<bool> devicesPending_{false};
  // meter ballistics, dB
  float stripDisp_[bm::kMaxStrips][3] = {};
  float stripHold_[bm::kMaxStrips][3] = {};
  int stripHoldAge_[bm::kMaxStrips][3] = {};
  float busDisp_[bm::kMaxBuses][2] = {};
  float busHold_[bm::kMaxBuses][2] = {};
  int busHoldAge_[bm::kMaxBuses][2] = {};
};
