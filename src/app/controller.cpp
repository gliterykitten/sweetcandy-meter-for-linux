// SPDX-License-Identifier: GPL-3.0-or-later
#include "controller.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <cmath>
#include <ctime>
#include <utility>
#include <nlohmann/json.hpp>

#include "dsp/eq.h"
#include "dsp/voice_presets.h"

using bm::dsp::ChainParams;
using bm::dsp::Module;

namespace {
constexpr float kFloorDb = -60.0f;
constexpr float kTopDb = 6.0f;
// Meter ballistics are set per second, so they look the same at 30 or 60 updates a second.
constexpr float kFallDbPerSec = 27.0f;
constexpr float kHoldSec = 1.5f;
constexpr float kSettleSec = 6.0f;

QVariant jsonToVariant(const nlohmann::json& j) {
  return QJsonDocument::fromJson(QByteArray::fromStdString("[" + j.dump() + "]")).array().at(0).toVariant();
}

nlohmann::json variantToJson(const QVariant& v) {
  switch (v.typeId()) {
    case QMetaType::Bool: return v.toBool();
    case QMetaType::Int:
    case QMetaType::LongLong:
    case QMetaType::Double:
    case QMetaType::Float: return v.toDouble();
    default: return v.toString().toStdString();
  }
}

double norm(float db) { return std::clamp((db - kFloorDb) / (kTopDb - kFloorDb), 0.0f, 1.0f); }

QString q(const std::string& s) { return QString::fromStdString(s); }
std::string s(const QString& q) { return q.toStdString(); }
}  // namespace

Controller::Controller(bool anotherInstance, QObject* parent)
    : QObject(parent), anotherInstance_(anotherInstance) {
  std::string err, migratedFrom;
  const bool migrated = bm::migrateLegacyConfigDir(&migratedFrom);
  if (!bm::loadSessionFile(bm::statePath(), s_, &err)) s_ = bm::defaultSession();
  for (auto& row : stripDisp_) for (auto& v : row) v = kFloorDb - 1;
  for (auto& row : stripHold_) for (auto& v : row) v = kFloorDb - 1;
  for (auto& row : busDisp_) for (auto& v : row) v = kFloorDb - 1;
  for (auto& row : busHold_) for (auto& v : row) v = kFloorDb - 1;

  for (const auto& p : bm::listProfiles()) profiles_ << q(p);
  micStrip_ = bm::isHwStrip(s_.layout, s_.selectedStrip) ? s_.selectedStrip : 0;
  scopeTrace_ = qEnvironmentVariableIntValue("BM_SCOPE_TRACE") == 1;
  uiTrace_ = qEnvironmentVariableIntValue("BM_UI_TRACE") == 1;

  rebuildPrefs();
  connect(&tickTimer_, &QTimer::timeout, this, &Controller::onTick);
  scope_.setFrameRate(tickHz_);
  tickTimer_.setTimerType(Qt::PreciseTimer);   // even frame pacing at 60 a second
  tickTimer_.start(1000 / tickHz_);
  saveTimer_.setSingleShot(true);
  saveTimer_.setInterval(800);
  connect(&saveTimer_, &QTimer::timeout, this, &Controller::autosave);
  toastTimer_.setSingleShot(true);
  toastTimer_.setInterval(2600);
  connect(&toastTimer_, &QTimer::timeout, this, [this] {
    toast_.clear();
    emit toastChanged();
  });

  recoverTimer_.setSingleShot(true);
  connect(&recoverTimer_, &QTimer::timeout, this, [this] {
    startEngine();
    recoverEngine();   // still failing (PipeWire not back yet): try again later
  });
  if (!anotherInstance_) {
    startEngine();
    recoverEngine();   // PipeWire may not be up yet at login
  }
  if (migrated) showToast(tr("Settings copied from %1").arg(q(migratedFrom)), "engine");
}

Controller::~Controller() {
  autosave();
  if (engine_) engine_->stop();
}

void Controller::startEngine() {
  if (engine_) engine_->stop();
  engine_ = std::make_unique<bm::PwEngine>();
  engine_->onGraphChanged = [this] {
    // PipeWire thread: coalesce bursts of registry events into one UI refresh.
    if (!devicesPending_.exchange(true))
      QMetaObject::invokeMethod(this, "refreshDevices", Qt::QueuedConnection);
  };
  bm::EngineConfig cfg;
  const auto& l = s_.layout;
  cfg.layout = l;
  cfg.params = s_.params;
  cfg.quantum = s_.quantum;
  cfg.lastRealDefaultSink = s_.lastRealDefaultSink;
  cfg.lastRealDefaultSource = s_.lastRealDefaultSource;
  for (int i = 0; i < l.strips(); ++i) cfg.stripTargets.push_back(s_.strips[i].target);
  for (int b = 0; b < l.buses(); ++b) cfg.busTargets.push_back(s_.buses[b].target);
  for (int v = 0; v < l.virtualInputs; ++v) cfg.virtualInputLabels.push_back(s_.strips[l.hwInputs + v].label);
  for (int b = 0; b < l.bBuses; ++b) cfg.virtualMicLabels.push_back(s_.buses[l.aBuses + b].label);
  cfg.defaultSourceNode = defaultMicNode();
  std::string err;
  engineStartedMs_ = QDateTime::currentMSecsSinceEpoch();
  engine_->start(cfg, &err);
  applyScopeTap();
  needsRestart_ = false;
  emit statusChanged();
  emit paramsChanged();
}

std::string Controller::defaultMicNode() const {
  const int b = s_.layout.bBuses;
  if (b == 0 || !prefsCache_.value(QStringLiteral("defaultMic")).toBool()) return {};
  return bm::virtualMicNodeName(0);   // B1, the clean voice
}

void Controller::recoverEngine() {
  if (anotherInstance_ || !engine_) return;
  if (engine_->state() != bm::EngineState::Error) {
    recoverDelayMs_ = 1000;
    return;
  }
  if (recoverTimer_.isActive()) return;
  recoverTimer_.start(recoverDelayMs_);
  recoverDelayMs_ = std::min(recoverDelayMs_ * 2, 30000);
}

void Controller::restartEngine() {
  if (anotherInstance_) return;
  startEngine();
  showToast(tr("Engine restarted"), "engine");
}

// ---------------------------------------------------------------- status
QString Controller::engineState() const {
  if (anotherInstance_) return QStringLiteral("busy");
  if (!engine_) return QStringLiteral("stopped");
  switch (engine_->state()) {
    case bm::EngineState::Running: return QStringLiteral("running");
    case bm::EngineState::Connecting: return QStringLiteral("connecting");
    case bm::EngineState::Error: return QStringLiteral("error");
    default: return QStringLiteral("stopped");
  }
}
QString Controller::engineError() const { return engine_ ? q(engine_->lastError()) : QString(); }
int Controller::sampleRate() const { return engine_ ? engine_->meters().sampleRate.load() : 0; }
int Controller::quantum() const { return engine_ ? engine_->meters().quantum.load() : 0; }
double Controller::latencyMs() const {
  const int sr = sampleRate();
  if (!engine_ || sr <= 0) return 0.0;
  return 1000.0 * (quantum() + engine_->latencySamples()) / sr;
}

void Controller::setUiActive(bool v) {
  if (v == mainActive_) return;
  const bool was = uiActive();
  mainActive_ = v;
  applyActive(was);
}

void Controller::setSettingsActive(bool v) {
  if (v == settingsActive_) return;
  const bool was = uiActive();
  settingsActive_ = v;
  applyActive(was);
}

void Controller::applyActive(bool was) {
  const bool v = uiActive();
  if (v && !was) {
    // Peaks accumulated while hidden are stale: drop them, then resume.
    if (engine_) {
      auto& m = engine_->meters();
      for (int i = 0; i < s_.layout.strips(); ++i) {
        m.strip[i].out[0].take();
        m.strip[i].out[1].take();
        m.strip[i].in.take();
      }
      for (int b = 0; b < s_.layout.buses(); ++b) {
        m.bus[b].out[0].take();
        m.bus[b].out[1].take();
      }
    }
    idleTicks_ = 0;
    lastSig_.clear();
    tickTimer_.start();
  } else if (!v && was) {
    tickTimer_.stop();
  }
  emit uiActiveChanged();
}

QString Controller::version() const { return QStringLiteral(BM_VERSION); }

// ---------------------------------------------------------------- live mic bar
bool Controller::micAvailable() const { return engine_ && engine_->state() == bm::EngineState::Running; }

void Controller::setMicProcessed(bool v) {
  if (v == s_.micProcessed) return;
  s_.micProcessed = v;
  applyScopeTap();
  emit micStripChanged();
  saveTimer_.start();
}

void Controller::setMicView(const QString& v) {
  if (v != QLatin1String("wave") && v != QLatin1String("spectrum")) return;
  if (v.toStdString() == s_.micView) return;
  s_.micView = v.toStdString();
  emit uiChanged();
  saveTimer_.start();
}

void Controller::applyScopeTap() {
  if (!bm::isHwStrip(s_.layout, micStrip_)) micStrip_ = 0;  // layout shrank
  scope_.reset();
  scopeCalmSent_ = false;
  if (!engine_) return;
  auto& tap = engine_->meters().scope;
  tap.strip.store(micStrip_, std::memory_order_relaxed);
  tap.point.store(s_.micProcessed ? 1 : 0, std::memory_order_relaxed);
  scopeRead_ = tap.written.load(std::memory_order_acquire);
}

void Controller::updateScope() {
  if (!engine_ || !micBarOn_) return;
  auto& m = engine_->meters();
  const int sr = m.sampleRate.load(std::memory_order_relaxed);
  if (sr > 0 && sr != scopeRate_) {
    scopeRate_ = sr;
    scope_.setSampleRate(float(sr));
  }
  const int n = int(scopeBuf_.size());
  const uint32_t w = m.scope.written.load(std::memory_order_acquire);
  const uint32_t fresh = std::min<uint32_t>(w - scopeRead_, uint32_t(n));
  if (fresh > 0) scopeRead_ = m.scope.latest(scopeBuf_.data(), n);
  // No new samples (graph idle): analyse nothing, let the view fall to rest.
  scope_.update(scopeBuf_.data(), fresh > 0 ? n : 0, int(fresh));
  const bool calm = scope_.calm();
  if (scopeTrace_ && tick_ % tickHz_ == 0) {
    float band = 0.0f;
    for (float b : scope_.bands()) band = std::max(band, b);
    qInfo("scope strip=%d point=%d level=%.1f peak=%.1f active=%d calm=%d env=%.2f band=%.2f repaints=%d",
          micStrip_ + 1, s_.micProcessed ? 1 : 0, scope_.levelDb(), scope_.peakDb(), scope_.active() ? 1 : 0,
          calm ? 1 : 0, scope_.history(0), band, scopeFrames_);
  }
  if (calm && scopeCalmSent_) return;  // at rest and already drawn at rest
  // "Light" meters: redraw the bar 15 times a second (the analysis still runs at 30).
  if (lightMeters_ && (tick_ & 1) && !calm) return;
  scopeCalmSent_ = calm;
  ++scopeFrames_;
  emit scopeChanged();
  // the number beside the level: a whole dB, 8 times a second (a figure changing 60 times a second can't be read)
  if (tick_ % std::max(1, tickHz_ / 8) == 0 || calm) {
    const int r = int(std::lround(scope_.levelDb()));
    if (r != micReadout_) {
      micReadout_ = r;
      emit micReadoutChanged();
    }
  }
}

void Controller::onTick() {
  ++tick_;
  if (engine_) {
    auto& m = engine_->meters();
    const float fall = kFallDbPerSec / float(tickHz_);
    const int holdTicks = int(std::lround(kHoldSec * tickHz_));
    auto ballistics = [fall, holdTicks](float lin, float& disp, float& hold, int& age) {
      const float db = bm::dsp::linToDb(lin);
      disp = std::max(db, disp - fall);
      if (db >= hold) {
        hold = db;
        age = 0;
      } else if (++age > holdTicks) {
        hold = std::max(disp, hold - 2 * fall);
      }
    };
    for (int i = 0; i < s_.layout.strips(); ++i) {
      ballistics(m.strip[i].out[0].take(), stripDisp_[i][0], stripHold_[i][0], stripHoldAge_[i][0]);
      ballistics(m.strip[i].out[1].take(), stripDisp_[i][1], stripHold_[i][1], stripHoldAge_[i][1]);
      ballistics(m.strip[i].in.take(), stripDisp_[i][2], stripHold_[i][2], stripHoldAge_[i][2]);
    }
    for (int b = 0; b < s_.layout.buses(); ++b)
      for (int ch = 0; ch < 2; ++ch) ballistics(m.bus[b].out[ch].take(), busDisp_[b][ch], busHold_[b][ch], busHoldAge_[b][ch]);
  }
  updateScope();
  // Status chip: sampled once a second, re-rendered only when its text would change.
  if (tick_ % tickHz_ == 1) {
    if (engine_) {
      dspLoad_ = engine_->meters().dspLoad.load();
      linkCount_ = engine_->managedLinkCount();
    }
    std::vector<int16_t> st = {static_cast<int16_t>(engine_ ? static_cast<int>(engine_->state()) : -1),
                               static_cast<int16_t>(sampleRate() / 100), static_cast<int16_t>(quantum()),
                               static_cast<int16_t>(std::lround(dspLoad_ * 1000.0)),
                               static_cast<int16_t>(std::lround(latencyMs() * 10.0)),
                               static_cast<int16_t>(linkCount_)};
    if (st != lastStatusSig_) {
      lastStatusSig_ = std::move(st);
      emit statusChanged();
    }
  }

  // What the meters and voice pages would show, quantised to what a pixel can
  // resolve (0.25 dB). Unchanged for long enough => skip the UI update.
  std::vector<int16_t> sig;
  sig.reserve(64);
  auto qdb = [](float db) { return static_cast<int16_t>(std::lround(std::max(db, kFloorDb - 1) * 4.0f)); };
  for (int i = 0; i < s_.layout.strips(); ++i)
    for (int ch = 0; ch < 3; ++ch) {
      sig.push_back(qdb(stripDisp_[i][ch]));
      sig.push_back(qdb(stripHold_[i][ch]));
    }
  for (int b = 0; b < s_.layout.buses(); ++b) {
    for (int ch = 0; ch < 2; ++ch) {
      sig.push_back(qdb(busDisp_[b][ch]));
      sig.push_back(qdb(busHold_[b][ch]));
    }
    if (engine_) sig.push_back(qdb(engine_->meters().bus[b].limiterGrDb.load()));
  }
  QVariantMap tel = telemetry(s_.selectedStrip);
  for (auto it = tel.cbegin(); it != tel.cend(); ++it)
    sig.push_back(static_cast<int16_t>(std::lround(std::clamp(it.value().toDouble(), -3000.0, 3000.0) * 10.0)));
  if (sig == lastSig_) {
    ++idleTicks_;
  } else {
    idleTicks_ = 0;
    lastSig_ = std::move(sig);
  }
  // Keep updating for 6 s after the last change so history graphs (90 points,
  // every 2nd tick) scroll to their resting state, then go quiet.
  if (idleTicks_ > int(kSettleSec * tickHz_)) return;
  if (lightMeters_ && (tick_ & 1)) return;   // "light": 15 redraws a second; the next tick still shows the last change
  selTel_ = std::move(tel);
  ++emittedTicks_;
  updateMeterPoints();
  emit ticked();
}

double Controller::stripMeter(int i, int ch) const {
  if (i < 0 || i >= bm::kMaxStrips || ch < 0 || ch > 2) return 0;
  return norm(stripDisp_[i][ch]);
}
double Controller::stripPeak(int i, int ch) const {
  if (i < 0 || i >= bm::kMaxStrips || ch < 0 || ch > 2) return 0;
  return norm(stripHold_[i][ch]);
}
double Controller::busMeter(int b, int ch) const {
  if (b < 0 || b >= bm::kMaxBuses || ch < 0 || ch > 1) return 0;
  return norm(busDisp_[b][ch]);
}
double Controller::busPeak(int b, int ch) const {
  if (b < 0 || b >= bm::kMaxBuses || ch < 0 || ch > 1) return 0;
  return norm(busHold_[b][ch]);
}
QObject* Controller::meterPoint(bool bus, int index, int ch) {
  if (index < 0 || ch < 0 || (bus ? (index >= bm::kMaxBuses || ch > 1) : (index >= bm::kMaxStrips || ch > 2))) return nullptr;
  const int key = (bus ? 100000 : 0) + index * 4 + ch;
  auto it = meterPoints_.find(key);
  if (it != meterPoints_.end()) return it->second;
  auto* m = new MeterPoint(this);   // parented: QML never takes ownership
  m->set(bus ? busMeter(index, ch) : stripMeter(index, ch), bus ? busPeak(index, ch) : stripPeak(index, ch));
  meterPoints_.emplace(key, m);
  return m;
}

void Controller::updateMeterPoints() {
  for (auto& [key, m] : meterPoints_) {
    const bool bus = key >= 100000;
    const int k = key % 100000, index = k / 4, ch = k % 4;
    m->set(bus ? busMeter(index, ch) : stripMeter(index, ch), bus ? busPeak(index, ch) : stripPeak(index, ch));
  }
}

double Controller::busLimiterGr(int b) const {
  return (engine_ && b >= 0 && b < bm::kMaxBuses) ? engine_->meters().bus[b].limiterGrDb.load() : 0.0;
}

// Fader taper: 0..0.75 covers -60..0 dB (curved, more resolution near 0 dB),
// 0.75..1 covers 0..+12 dB linearly. Position 0 is "off".
double Controller::faderToDb(double pos) const {
  pos = std::clamp(pos, 0.0, 1.0);
  if (pos >= 0.75) return (pos - 0.75) / 0.25 * 12.0;
  return -60.0 * std::pow(1.0 - pos / 0.75, 1.6);
}
double Controller::dbToFader(double db) const {
  db = std::clamp(db, -60.0, 12.0);
  if (db >= 0) return 0.75 + db / 12.0 * 0.25;
  return 0.75 * (1.0 - std::pow(-db / 60.0, 1.0 / 1.6));
}

// ---------------------------------------------------------------- params
void Controller::changed(bool publish) {
  QElapsedTimer t;
  if (uiTrace_) t.start();
  if (publish && engine_) engine_->setParams(s_.params);
  ++revision_;
  idleTicks_ = 0;
  emit paramsChanged();   // QML bindings that read the model re-evaluate here, synchronously
  saveTimer_.start();
  if (uiTrace_) {
    // One line per edit: how long publishing it and updating the UI took.
    qInfo("ui edit %lld us rev=%d", (long long)(t.nsecsElapsed() / 1000), revision_);
  }
}

void Controller::autosave() {
  std::string err;
  bm::saveSessionFile(s_, bm::statePath(), &err);
}

void Controller::showToast(const QString& t, const char* kind) {
  static const std::map<std::string, const char*> sw = {{"profiles", "notifyProfiles"}, {"presets", "notifyPresets"},
                                                         {"apps", "notifyApps"}, {"engine", "notifyEngine"},
                                                         {"devices", "notifyDevices"}};
  if (auto it = sw.find(kind); it != sw.end() && !pref(QLatin1String(it->second)).toBool()) return;
  const QString d = pref(QStringLiteral("toastDuration")).toString();
  toastTimer_.setInterval(d == QLatin1String("short") ? 1600 : d == QLatin1String("long") ? 5000 : 2600);
  toast_ = t;
  emit toastChanged();
  toastTimer_.start();
}

// ---------------------------------------------------------------- app preferences
namespace {
struct PrefSpec {
  const char* key;
  char type;   // 'b' bool, 'c' choice (string), 'n' choice (number), 'w' a short lowercase word
  const char* def;
  std::vector<const char*> choices;
};
const std::vector<PrefSpec>& prefSpecs() {
  static const std::vector<PrefSpec> specs = {
      // appearance
      {"theme", 'c', "blush", {"blush", "sakura", "rose"}},
      // interface size: normal 100 %, large 125 %, larger 150 %, largest 175 %
      {"uiSize", 'c', "large", {"normal", "large", "larger", "largest"}},
      {"decorations", 'b', "true", {}},
      {"translucent", 'b', "true", {}},
      {"motion", 'c', "full", {"full", "reduced", "off"}},
      // general
      // the page SweetCandy opens on ("last": the page open when it was closed)
      {"startPage", 'c', "welcome", {"welcome", "overview", "mixer", "microphone", "noise", "equalizer", "effects",
                                     "routing", "devices", "last"}},
      {"settingsPage", 'w', "welcome", {}},   // the page open last
      {"window", 'g', "", {}},                // "x,y,width,height,maximised"
      // sliders
      {"sliderSize", 'c', "regular", {"slim", "regular", "bold"}},
      {"sliderBubble", 'b', "true", {}},
      {"wheelStep", 'c', "normal", {"fine", "normal", "coarse"}},
      {"fineFactor", 'n', "5", {"5", "10"}},
      {"doubleClickReset", 'b', "true", {}},
      // performance
      {"meterRate", 'c', "smooth", {"fluid", "smooth", "balanced", "light"}},
      {"micBar", 'b', "true", {}},
      {"renderer", 'c', "auto", {"auto", "gpu", "software"}},
      // audio: make SweetCandy Microphone the system's default input
      {"defaultMic", 'b', "true", {}},
      // notifications
      {"notifyProfiles", 'b', "true", {}},
      {"notifyPresets", 'b', "true", {}},
      {"notifyApps", 'b', "true", {}},
      {"notifyEngine", 'b', "true", {}},
      {"notifyDevices", 'b', "true", {}},
      {"toastDuration", 'c', "normal", {"short", "normal", "long"}},
  };
  return specs;
}
const PrefSpec* findSpec(const QString& key) {
  for (const auto& p : prefSpecs())
    if (key == QLatin1String(p.key)) return &p;
  return nullptr;
}
QVariant typed(const PrefSpec& p, const std::string& v) {
  if (p.type == 'b') return v == "true";
  if (p.type == 'n') return std::stoi(v);
  return QString::fromStdString(v);
}
bool valid(const PrefSpec& p, const std::string& v) {
  if (p.type == 'b') return v == "true" || v == "false";
  if (p.type == 'w') {
    static const QRegularExpression word(QStringLiteral("^[a-z]{1,24}$"));
    return word.match(QString::fromStdString(v)).hasMatch();
  }
  if (p.type == 'g') {
    static const QRegularExpression geo(QStringLiteral("^(-?\\d{1,5},){2}\\d{2,5},\\d{2,5},[01]$"));
    return v.empty() || geo.match(QString::fromStdString(v)).hasMatch();
  }
  for (const char* c : p.choices)
    if (v == c) return true;
  return false;
}
}  // namespace

void Controller::rebuildPrefs() {
  prefsCache_.clear();
  // start pages saved before SweetCandy had one window
  if (auto it = s_.prefs.find("startPage"); it != s_.prefs.end()) {
    static const std::map<std::string, std::string> renamed = {
        {"home", "overview"}, {"mic", "microphone"}, {"eq", "equalizer"}, {"apps", "routing"}};
    if (auto r = renamed.find(it->second); r != renamed.end()) it->second = r->second;
  }
  for (const auto& p : prefSpecs()) {
    auto it = s_.prefs.find(p.key);
    const bool ok = it != s_.prefs.end() && valid(p, it->second);
    prefsCache_[QLatin1String(p.key)] = typed(p, ok ? it->second : std::string(p.def));
  }
  const QString rate = prefsCache_.value(QStringLiteral("meterRate")).toString();
  lightMeters_ = rate == QLatin1String("light");
  // Smooth and Fluid update 60 times a second; Balanced and Light 30 (Light draws every second one).
  const int hz = (rate == QLatin1String("balanced") || lightMeters_) ? 30 : 60;
  if (hz != tickHz_) {
    tickHz_ = hz;
    scope_.setFrameRate(hz);
    tickTimer_.setInterval(1000 / hz);
    emit tickHzChanged();
  }
  const bool bar = prefsCache_.value(QStringLiteral("micBar")).toBool();
  if (bar != micBarOn_) {
    micBarOn_ = bar;
    scope_.reset();
    scopeCalmSent_ = false;
  }
}

QVariantMap Controller::prefs() const { return prefsCache_; }

QVariant Controller::pref(const QString& key) const { return prefsCache_.value(key); }

bool Controller::setPref(const QString& key, const QVariant& value) {
  const PrefSpec* p = findSpec(key);
  if (!p) return false;
  std::string v;
  if (p->type == 'b') {
    if (value.typeId() != QMetaType::Bool && value.toString() != QLatin1String("true") &&
        value.toString() != QLatin1String("false"))
      return false;
    v = value.toBool() ? "true" : "false";
  } else {
    v = value.toString().toStdString();
  }
  if (!valid(*p, v)) return false;
  if (typed(*p, v) == prefsCache_.value(key)) return true;
  if (v == p->def) s_.prefs.erase(p->key);   // defaults are not written out
  else s_.prefs[p->key] = v;
  rebuildPrefs();
  emit prefsChanged();
  saveTimer_.start();
  if (key == QLatin1String("defaultMic") && engine_ && !anotherInstance_) {
    engine_->setDefaultSourceNode(defaultMicNode());
    refreshDevices();
  }
  return true;
}

void Controller::resetPrefs() {
  // Keep keys this version does not know (from a newer SweetCandy).
  for (const auto& p : prefSpecs()) s_.prefs.erase(p.key);
  rebuildPrefs();
  emit prefsChanged();
  saveTimer_.start();
  showToast(tr("App settings are back to their defaults"));
}

namespace {
/// The program to start SweetCandy again: inside an AppImage the running binary is
/// in a temporary mount that disappears, so use the AppImage file itself.
QString selfExecutable() {
  const QString appimage = qEnvironmentVariable("APPIMAGE");
  if (!appimage.isEmpty() && QFileInfo::exists(appimage)) return appimage;
  return QCoreApplication::applicationFilePath();
}
}  // namespace

QString Controller::autostartPath() {
  return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
         QStringLiteral("/autostart/bunnymix.desktop");
}

bool Controller::autostart() const { return QFileInfo::exists(autostartPath()); }

void Controller::setAutostart(bool on) {
  if (on == autostart()) return;
  const QString path = autostartPath();
  if (on) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QString exe = selfExecutable();
    if (exe.isEmpty()) exe = QStringLiteral("bunnymix");
    if (exe.contains(QLatin1Char(' '))) exe = QLatin1Char('"') + exe + QLatin1Char('"');
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
      f.write(QStringLiteral("[Desktop Entry]\n"
                             "Type=Application\n"
                             "Name=SweetCandy\n"
                             "Comment=PipeWire mixer and voice studio\n"
                             "Exec=%1 --minimized\n"
                             "Icon=sweetcandy\n"
                             "Terminal=false\n"
                             "X-GNOME-Autostart-enabled=true\n")
                  .arg(exe)
                  .toUtf8());
      f.commit();
    }
    if (!autostart()) showToast(tr("Could not write %1").arg(path));
  } else {
    QFile::remove(path);
  }
  emit autostartChanged();
}

bool Controller::appImage() { return !qEnvironmentVariable("APPIMAGE").isEmpty(); }

// Launcher files written before the app was called SweetCandy: the menu entry
// (cherry.desktop, marked X-Cherry-Generated) and its icon go, and an AppImage
// adds its new entry in their place; a launch-at-login entry with the old name
// is written again, pointing at this program.
void Controller::migrateMenuEntry() {
  const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  const QString oldEntry = data + QStringLiteral("/applications/cherry.desktop");
  QFile e(oldEntry);
  if (!e.open(QIODevice::ReadOnly)) return;
  const bool ours = e.readAll().contains("X-Cherry-Generated=true");
  e.close();
  if (!ours) return;
  QFile::remove(oldEntry);
  QFile::remove(data + QStringLiteral("/icons/hicolor/scalable/apps/cherry.svg"));
  if (appImage() && !QFileInfo::exists(menuEntryPath())) writeMenuEntry();
}

void Controller::migrateAutostart() {
  QFile a(autostartPath());
  if (!a.open(QIODevice::ReadOnly)) return;
  const bool older = a.readAll().contains("\nName=Cherry\n");
  a.close();
  if (!older) return;
  QFile::remove(autostartPath());
  setAutostart(true);
}

QString Controller::menuEntryPath() {
  return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
         QStringLiteral("/applications/sweetcandy.desktop");
}

bool Controller::menuEntry() const { return QFileInfo::exists(menuEntryPath()); }

bool Controller::writeMenuEntry(QString* error) {
  const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  const QString icon = data + QStringLiteral("/icons/hicolor/scalable/apps/sweetcandy.svg");
  const QString path = menuEntryPath();
  QDir().mkpath(QFileInfo(icon).absolutePath());
  QDir().mkpath(QFileInfo(path).absolutePath());
  QFile::remove(icon);
  if (!QFile::copy(QStringLiteral(":/assets/icons/sweetcandy.svg"), icon)) {
    if (error) *error = icon;
    return false;
  }
  QFile::setPermissions(icon, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup |
                                  QFileDevice::ReadOther);
  QString exe = selfExecutable();
  if (exe.contains(QLatin1Char(' '))) exe = QLatin1Char('"') + exe + QLatin1Char('"');
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
    if (error) *error = path;
    return false;
  }
  f.write(QStringLiteral("[Desktop Entry]\n"
                         "Type=Application\n"
                         "Name=SweetCandy\n"
                         "GenericName=Audio Mixer & Voice Studio\n"
                         "Comment=PipeWire mixer with noise reduction, voice processing and virtual microphones\n"
                         "Exec=%1\n"
                         "Icon=sweetcandy\n"
                         "Terminal=false\n"
                         "StartupNotify=true\n"
                         "Categories=AudioVideo;Audio;Mixer;\n"
                         "Keywords=mixer;pipewire;microphone;noise;equalizer;virtual;obs;discord;voice;\n"
                         "StartupWMClass=sweetcandy\n"
                         "X-SweetCandy-Generated=true\n")
              .arg(exe)
              .toUtf8());
  if (!f.commit()) {
    if (error) *error = path;
    return false;
  }
  return true;
}

void Controller::setMenuEntry(bool on) {
  if (on) {
    QString err;
    if (writeMenuEntry(&err)) showToast(tr("SweetCandy is in the app menu"));
    else showToast(tr("Could not write %1").arg(err));
  } else {
    QFile::remove(menuEntryPath());
    showToast(tr("Removed from the app menu"));
  }
  emit menuEntryChanged();
}

bool Controller::setQuantum(int samples) {
  if (samples < 64 || samples > 2048 || (samples & (samples - 1)) != 0) return false;
  if (samples == s_.quantum) return true;
  s_.quantum = samples;
  saveTimer_.start();
  if (!anotherInstance_) startEngine();
  else emit paramsChanged();
  showToast(tr("Buffer size: %1 samples").arg(samples), "engine");
  return true;
}

void Controller::restartApp() {
  autosave();
  QStringList args = QCoreApplication::arguments().mid(1);
  // The new process waits for this one to let go of the instance lock.
  QProcess p;
  p.setProgram(selfExecutable());
  p.setArguments(args);
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert(QStringLiteral("BM_WAIT_FOR_LOCK"), QStringLiteral("1"));
  p.setProcessEnvironment(env);
  if (p.startDetached()) QCoreApplication::exit(0);   // quit() would only hide the window
  else showToast(tr("Could not restart SweetCandy"));
}

double Controller::memoryMb() const {
  QFile f(QStringLiteral("/proc/self/status"));
  if (!f.open(QIODevice::ReadOnly)) return 0.0;
  for (const QByteArray& line : f.readAll().split('\n'))
    if (line.startsWith("VmRSS:")) return line.mid(6).trimmed().split(' ').value(0).toDouble() / 1024.0;
  return 0.0;
}

double Controller::cpuPercent() {
  timespec cpu{}, wall{};
  clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu);
  clock_gettime(CLOCK_MONOTONIC, &wall);
  const double c = cpu.tv_sec + cpu.tv_nsec * 1e-9, w = wall.tv_sec + wall.tv_nsec * 1e-9;
  double pct = 0.0;
  if (lastCpuS_ >= 0 && w > lastWallS_) pct = 100.0 * (c - lastCpuS_) / (w - lastWallS_);
  lastCpuS_ = c;
  lastWallS_ = w;
  return pct;
}

void Controller::testNotification() { showToast(tr("This is how SweetCandy lets you know something happened")); }

void Controller::setSelectedStrip(int i) {
  i = std::clamp(i, 0, std::max(0, s_.layout.strips() - 1));
  if (i == s_.selectedStrip) return;
  s_.selectedStrip = i;
  if (bm::isHwStrip(s_.layout, i) && i != micStrip_) {
    micStrip_ = i;
    applyScopeTap();
    emit micStripChanged();
  }
  idleTicks_ = 0;
  lastSig_.clear();
  emit selectedStripChanged();
  saveTimer_.start();
}

void Controller::setWelcomeSeen(bool v) {
  if (v == s_.welcomeSeen) return;
  s_.welcomeSeen = v;
  emit uiChanged();
  saveTimer_.start();
}

QString Controller::busName(int b) const {
  const auto& l = s_.layout;
  return b < l.aBuses ? QStringLiteral("A%1").arg(b + 1) : QStringLiteral("B%1").arg(b - l.aBuses + 1);
}

QVariantMap Controller::strip(int i) const {
  QVariantMap m;
  if (i < 0 || i >= s_.layout.strips()) return m;
  const auto& p = s_.params.strip[i];
  const bool hw = bm::isHwStrip(s_.layout, i);
  m["index"] = i;
  m["kind"] = hw ? "hardware" : "virtual";
  m["label"] = q(s_.strips[i].label);
  m["target"] = q(s_.strips[i].target);
  m["deviceName"] = hw ? q(s_.strips[i].target) : q(bm::virtualInputNodeName(i - s_.layout.hwInputs));
  m["gainDb"] = p.gainDb;
  m["fader"] = dbToFader(p.gainDb);
  m["balance"] = p.balance;
  m["mute"] = p.mute;
  m["solo"] = p.solo;
  m["mono"] = p.mono;
  QVariantList route;
  for (int b = 0; b < s_.layout.buses(); ++b) route << bool((p.route >> b) & 1u);
  m["route"] = route;
  const auto& c = p.chain;
  int active = 0;
  active += c.highPass.on + c.denoise.on + c.gate.on + c.expander.on + c.agc.on + c.eq.on + c.deEsser.on +
            c.compressor.on + c.reverb.on + c.limiter.on;
  m["activeModules"] = active;
  m["denoiseOn"] = c.denoise.on;
  return m;
}

void Controller::setStrip(int i, const QString& key, const QVariant& v) {
  if (i < 0 || i >= s_.layout.strips()) return;
  auto& p = s_.params.strip[i];
  if (key == "gainDb") p.gainDb = std::clamp(float(v.toDouble()), -60.0f, 12.0f);
  else if (key == "fader") p.gainDb = float(faderToDb(v.toDouble()));
  else if (key == "balance") p.balance = std::clamp(float(v.toDouble()), -1.0f, 1.0f);
  else if (key == "mute") p.mute = v.toBool();
  else if (key == "solo") p.solo = v.toBool();
  else if (key == "mono") p.mono = v.toBool();
  else return;
  changed();
}

void Controller::setRoute(int i, int b, bool on) {
  if (i < 0 || i >= s_.layout.strips() || b < 0 || b >= s_.layout.buses()) return;
  auto& r = s_.params.strip[i].route;
  r = on ? bm::RouteMask(r | (1u << b)) : bm::RouteMask(r & ~(1u << b));
  changed();
}

void Controller::setStripTarget(int i, const QString& name) {
  if (i < 0 || i >= s_.layout.hwInputs) return;
  s_.strips[i].target = s(name);
  if (engine_) engine_->setStripTarget(i, s_.strips[i].target);
  changed(false);
}

void Controller::setStripLabel(int i, const QString& label) {
  if (i < 0 || i >= s_.layout.strips()) return;
  const std::string l = s(label.trimmed().left(24));
  if (l.empty() || l == s_.strips[i].label) return;
  s_.strips[i].label = l;
  if (!bm::isHwStrip(s_.layout, i)) needsRestart_ = true;  // it names a PipeWire device
  changed(false);
}

QVariantMap Controller::bus(int b) const {
  QVariantMap m;
  if (b < 0 || b >= s_.layout.buses()) return m;
  const auto& p = s_.params.bus[b];
  const bool isA = b < s_.layout.aBuses;
  m["index"] = b;
  m["name"] = busName(b);
  m["isA"] = isA;
  m["label"] = q(s_.buses[b].label);
  m["target"] = q(s_.buses[b].target);
  m["deviceName"] = isA ? q(s_.buses[b].target) : q(bm::virtualMicNodeName(b - s_.layout.aBuses));
  m["gainDb"] = p.gainDb;
  m["fader"] = dbToFader(p.gainDb);
  m["mute"] = p.mute;
  m["mono"] = p.mono;
  m["limiterOn"] = p.limiter.on;
  m["ceilingDb"] = p.limiter.ceilingDb;
  return m;
}

void Controller::setBus(int b, const QString& key, const QVariant& v) {
  if (b < 0 || b >= s_.layout.buses()) return;
  auto& p = s_.params.bus[b];
  if (key == "gainDb") p.gainDb = std::clamp(float(v.toDouble()), -60.0f, 12.0f);
  else if (key == "fader") p.gainDb = float(faderToDb(v.toDouble()));
  else if (key == "mute") p.mute = v.toBool();
  else if (key == "mono") p.mono = v.toBool();
  else if (key == "limiterOn") p.limiter.on = v.toBool();
  else if (key == "ceilingDb") p.limiter.ceilingDb = std::clamp(float(v.toDouble()), -24.0f, 0.0f);
  else return;
  changed();
}

void Controller::setBusTarget(int b, const QString& name) {
  if (b < 0 || b >= s_.layout.aBuses) return;
  s_.buses[b].target = s(name);
  if (engine_) engine_->setBusTarget(b, s_.buses[b].target);
  changed(false);
}

void Controller::setBusLabel(int b, const QString& label) {
  if (b < 0 || b >= s_.layout.buses()) return;
  const std::string l = s(label.trimmed().left(24));
  if (l.empty() || l == s_.buses[b].label) return;
  s_.buses[b].label = l;
  if (b >= s_.layout.aBuses) needsRestart_ = true;
  changed(false);
}

// ---------------------------------------------------------------- chain
ChainParams* Controller::chainOf(int i) {
  return (i >= 0 && i < s_.layout.strips()) ? &s_.params.strip[i].chain : nullptr;
}
const ChainParams* Controller::chainOf(int i) const {
  return (i >= 0 && i < s_.layout.strips()) ? &s_.params.strip[i].chain : nullptr;
}

QStringList Controller::moduleIds() const {
  QStringList l;
  for (int m = 0; m < bm::dsp::kModuleCount; ++m) l << bm::dsp::moduleId(Module(m));
  return l;
}

QString Controller::moduleName(const QString& id) const {
  Module m;
  return bm::dsp::moduleFromId(s(id).c_str(), m) ? QString(bm::dsp::moduleName(m)) : id;
}

QStringList Controller::chainOrder(int i) const {
  QStringList l;
  if (const auto* c = chainOf(i))
    for (Module m : c->order) l << bm::dsp::moduleId(m);
  return l;
}

void Controller::moveModule(int i, int from, int to) {
  auto* c = chainOf(i);
  if (!c || from < 0 || to < 0 || from >= bm::dsp::kModuleCount || to >= bm::dsp::kModuleCount || from == to) return;
  auto o = c->order;
  const Module m = o[from];
  if (from < to) std::rotate(o.begin() + from, o.begin() + from + 1, o.begin() + to + 1);
  else std::rotate(o.begin() + to, o.begin() + from, o.begin() + from + 1);
  o[to] = m;
  c->order = bm::dsp::sanitizeOrder(o);
  changed();
}

QVariantMap Controller::module(int i, const QString& id) const {
  const auto* c = chainOf(i);
  if (!c) return {};
  const auto j = bm::chainToJson(*c);
  const auto it = j.find(s(id));
  return it == j.end() ? QVariantMap() : jsonToVariant(*it).toMap();
}

void Controller::setModuleParam(int i, const QString& id, const QString& key, const QVariant& value) {
  auto* c = chainOf(i);
  if (!c) return;
  auto j = bm::chainToJson(*c);
  if (!j.contains(s(id)) || !j[s(id)].contains(s(key))) return;
  j[s(id)][s(key)] = variantToJson(value);
  bm::chainFromJson(j, *c);
  changed();
}

void Controller::setEqBand(int i, int band, double freq, double gainDb, double qv) {
  auto* c = chainOf(i);
  if (!c || band < 0 || band >= bm::dsp::kEqBands) return;
  auto& b = c->eq.band[band];
  b.freq = float(std::clamp(freq, 20.0, 20000.0));
  b.gainDb = float(std::clamp(gainDb, -18.0, 18.0));
  b.q = float(std::clamp(qv, 0.2, 8.0));
  changed();
}

QVariantList Controller::eqResponse(int i, int points) const {
  QVariantList out;
  const auto* c = chainOf(i);
  if (!c || points < 2) return out;
  std::vector<double> f(points), r(points);
  for (int k = 0; k < points; ++k) f[k] = 20.0 * std::pow(1000.0, double(k) / (points - 1));  // 20 Hz..20 kHz
  bm::dsp::Equalizer::response(c->eq, 48000.0, f.data(), r.data(), points);
  for (double v : r) out << v;
  return out;
}

QVariantMap Controller::telemetry(int i) const {
  QVariantMap m;
  if (!engine_ || i < 0 || i >= s_.layout.strips()) return m;
  const auto& t = engine_->meters().strip[i];
  m["gate"] = t.gateGainDb.load();
  m["expander"] = t.expanderGrDb.load();
  m["agc"] = t.agcGainDb.load();
  m["deesser"] = t.deEsserGrDb.load();
  m["compressor"] = t.compressorGrDb.load();
  m["limiter"] = t.limiterGrDb.load();
  m["vad"] = t.vad.load();
  m["denoiseAvailable"] = t.denoiseAvailable.load();
  m["latencyMs"] = sampleRate() > 0 ? 1000.0 * t.latencySamples.load() / sampleRate() : 0.0;
  return m;
}

void Controller::applyVoicePreset(int i, const QString& preset) {
  auto* c = chainOf(i);
  if (!c) return;
  ChainParams p;
  if (!bm::dsp::voicePreset(preset.toStdString(), p)) return;
  p.order = c->order;  // keep the user's module order
  *c = p;
  changed();
  showToast(tr("Applied “%1” to %2").arg(preset, q(s_.strips[i].label)), "presets");
}

// ---------------------------------------------------------------- devices / apps
void Controller::refreshDevices() {
  devicesPending_ = false;
  if (!engine_) return;
  recoverEngine();
  const auto devs = engine_->devices();
  // Label "System default" with the device SweetCandy really uses: when the
  // session default is a SweetCandy device, that is the last real default.
  const std::string defSink = engine_->effectiveDefaultName(false), defSrc = engine_->effectiveDefaultName(true);
  // Remember the last real defaults across restarts.
  for (const bool source : {false, true}) {
    const std::string last = engine_->lastRealDefaultName(source);
    std::string& saved = source ? s_.lastRealDefaultSource : s_.lastRealDefaultSink;
    if (!last.empty() && last != saved) {
      saved = last;
      saveTimer_.start();
    }
  }
  auto descOf = [&](const std::string& name) -> QString {
    for (const auto& d : devs)
      if (d.name == name) return q(d.description);
    return {};
  };
  auto entry = [](const QString& name, const QString& label, const QString& kind) {
    QVariantMap m;
    m["name"] = name;
    m["label"] = label;
    m["kind"] = kind;
    return m;
  };
  inputDevices_.clear();
  outputDevices_.clear();
  playbackApps_.clear();
  recordingApps_.clear();
  playbackTargets_.clear();
  recordingTargets_.clear();
  inputDevices_ << entry("", tr("No input"), "none");
  const QString ds = descOf(defSrc);
  inputDevices_ << entry("@default", ds.isEmpty() ? tr("System default") : tr("Default · %1").arg(ds), "default");
  outputDevices_ << entry("", tr("No output"), "none");
  const QString dk = descOf(defSink);
  outputDevices_ << entry("@default", dk.isEmpty() ? tr("System default") : tr("Default · %1").arg(dk), "default");

  std::map<uint32_t, const bm::DeviceInfo*> byId;
  for (const auto& d : devs) byId[d.id] = &d;
  for (const auto& d : devs) {
    if (d.ours) {
      if (d.mediaClass == "Audio/Sink") playbackTargets_ << entry(q(d.name), q(d.description), "virtual");
      if (d.mediaClass == "Audio/Source/Virtual") recordingTargets_ << entry(q(d.name), q(d.description), "virtual");
      continue;
    }
    if (d.mediaClass.rfind("Audio/Source", 0) == 0 && d.outPorts > 0) {
      inputDevices_ << entry(q(d.name), q(d.description), "source");
      recordingTargets_ << entry(q(d.name), q(d.description), "hardware");
    } else if (d.mediaClass == "Audio/Sink") {
      outputDevices_ << entry(q(d.name), q(d.description), "sink");
      playbackTargets_ << entry(q(d.name), q(d.description), "hardware");
      if (d.outPorts > 0) inputDevices_ << entry(q(d.name), tr("Monitor · %1").arg(q(d.description)), "monitor");
    } else if (d.mediaClass == "Stream/Output/Audio" || d.mediaClass == "Stream/Input/Audio") {
      QVariantMap a;
      a["id"] = int(d.id);
      a["name"] = d.appName.empty() ? q(d.description) : q(d.appName);
      a["media"] = q(d.mediaName.empty() ? d.description : d.mediaName);
      QString cur, curLabel;
      if (auto it = byId.find(d.linkedTo); it != byId.end()) {
        cur = q(it->second->name);
        curLabel = q(it->second->description);
      }
      a["current"] = cur;
      a["currentLabel"] = curLabel;
      (d.mediaClass == "Stream/Output/Audio" ? playbackApps_ : recordingApps_) << a;
    }
  }
  // "Headset connected" / "... disconnected" for hardware inputs and outputs.
  // The registry is still filling in for a few seconds after the engine
  // starts: learn what is there without announcing it.
  std::map<std::string, std::string> now;
  for (const auto& d : devs)
    if (!d.ours && ((d.mediaClass.rfind("Audio/Source", 0) == 0 && d.outPorts > 0) || d.mediaClass == "Audio/Sink"))
      now[d.name] = d.description.empty() ? d.name : d.description;
  const bool settled = QDateTime::currentMSecsSinceEpoch() - engineStartedMs_ > 3000;
  if (settled && !knownDevices_.empty()) {
    QStringList added, removed;
    for (const auto& [name, desc] : now)
      if (!knownDevices_.count(name)) added << q(desc);
    for (const auto& [name, desc] : knownDevices_)
      if (!now.count(name)) removed << q(desc);
    if (added.size() == 1 && removed.isEmpty()) showToast(tr("%1 connected").arg(added[0]), "devices");
    else if (removed.size() == 1 && added.isEmpty()) showToast(tr("%1 disconnected").arg(removed[0]), "devices");
    else if (!added.isEmpty() || !removed.isEmpty()) showToast(tr("Audio devices changed"), "devices");
  }
  knownDevices_ = std::move(now);

  const std::string micNode = defaultMicNode();
  const int b = s_.layout.bBuses;
  const std::string micShown = b ? bm::virtualMicNodeName(b > 1 ? 1 : 0) : std::string();
  defaultMicName_ = descOf(micShown);
  if (defaultMicName_.isEmpty() && b)
    defaultMicName_ = QStringLiteral("SweetCandy ") + q(s_.buses[s_.layout.aBuses + (b > 1 ? 1 : 0)].label);
  if (micNode.empty()) defaultMicState_ = QStringLiteral("off");
  else if (descOf(micNode).isEmpty()) defaultMicState_ = QStringLiteral("starting");
  else if (engine_->defaultSourceName() == micNode) defaultMicState_ = QStringLiteral("default");
  else defaultMicState_ = QStringLiteral("ready");
  emit devicesChanged();
}

void Controller::moveApp(int streamId, const QString& target) {
  if (!engine_) return;
  if (engine_->moveStream(uint32_t(streamId), s(target)))
    showToast(tr("Moved — the session manager will re-link it"), "apps");
  else
    showToast(tr("Could not move the app (is WirePlumber running?)"));
}

// ---------------------------------------------------------------- profiles
void Controller::saveProfile(const QString& name) {
  std::string err;
  const std::string n = bm::sanitizeProfileName(s(name));
  if (n.empty() || !bm::saveProfile(s_, n, &err)) {
    showToast(tr("Could not save profile: %1").arg(q(err.empty() ? "invalid name" : err)));
    return;
  }
  profiles_.clear();
  for (const auto& p : bm::listProfiles()) profiles_ << q(p);
  currentProfile_ = q(n);
  emit profilesChanged();
  showToast(tr("Saved profile “%1”").arg(currentProfile_), "profiles");
}

void Controller::loadProfile(const QString& name) {
  bm::Session t;
  std::string err;
  if (!bm::loadProfile(s(name), t, &err)) {
    showToast(tr("Could not load: %1").arg(q(err)));
    return;
  }
  const bool layoutChange = !(t.layout == s_.layout);
  bool namesChange = false;
  for (int v = 0; v < t.layout.virtualInputs && !layoutChange; ++v)
    namesChange |= t.strips[t.layout.hwInputs + v].label != s_.strips[s_.layout.hwInputs + v].label;
  for (int b = 0; b < t.layout.bBuses && !layoutChange; ++b)
    namesChange |= t.buses[t.layout.aBuses + b].label != s_.buses[s_.layout.aBuses + b].label;
  keepLocalSettings(t);
  s_ = t;
  currentProfile_ = name;
  if (layoutChange || namesChange) {
    if (!anotherInstance_) startEngine();
    emit layoutChanged();
  } else if (engine_) {
    engine_->setParams(s_.params);
    for (int i = 0; i < s_.layout.hwInputs; ++i) engine_->setStripTarget(i, s_.strips[i].target);
    for (int b = 0; b < s_.layout.aBuses; ++b) engine_->setBusTarget(b, s_.buses[b].target);
  }
  emit profilesChanged();
  emit selectedStripChanged();
  emit uiChanged();
  changed(false);
  showToast(tr("Loaded “%1”").arg(name), "profiles");
}

void Controller::deleteProfile(const QString& name) {
  bm::deleteProfile(s(name));
  profiles_.clear();
  for (const auto& p : bm::listProfiles()) profiles_ << q(p);
  if (currentProfile_ == name) currentProfile_.clear();
  emit profilesChanged();
  showToast(tr("Deleted “%1”").arg(name), "profiles");
}

/// A profile describes a mixer setup. What belongs to this computer and this
/// user (remembered real default devices, UI preferences) is kept when a
/// profile is loaded or the setup is reset.
void Controller::keepLocalSettings(bm::Session& incoming) const {
  incoming.lastRealDefaultSink = s_.lastRealDefaultSink;
  incoming.lastRealDefaultSource = s_.lastRealDefaultSource;
  incoming.prefs = s_.prefs;
  incoming.welcomeSeen = s_.welcomeSeen;
  incoming.micView = s_.micView;
  incoming.micProcessed = s_.micProcessed;
  incoming.selectedStrip = std::clamp(s_.selectedStrip, 0, std::max(0, incoming.layout.strips() - 1));
}

void Controller::resetToDefaults() {
  const bool layoutChange = !(bm::defaultSession().layout == s_.layout);
  bm::Session fresh = bm::defaultSession();
  keepLocalSettings(fresh);
  s_ = fresh;
  currentProfile_.clear();
  if (!anotherInstance_) startEngine();
  if (layoutChange) emit layoutChanged();
  emit profilesChanged();
  emit selectedStripChanged();
  changed(false);
  showToast(tr("Back to the default setup"), "profiles");
}

void Controller::setTrimHook(std::function<void()> hook) {
  trimHook_ = std::move(hook);
  trimTimer_.setSingleShot(true);
  trimTimer_.setInterval(2000);
  if (!trimConnected_) {
    connect(&trimTimer_, &QTimer::timeout, this, [this] { if (trimHook_) trimHook_(); });
    trimConnected_ = true;
  }
  trimTimer_.start();   // once after start-up as well
}
