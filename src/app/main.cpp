// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — application entry point.
#include <QCommandLineParser>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtQml/qqml.h>
#include <QQuickWindow>
#include <QDir>
#include <QFile>
#include <QSGRendererInterface>
#include <QThread>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <malloc.h>
#include <nlohmann/json.hpp>

#include "controller.h"
#include "mic_visualizer.h"
#include "frame_item.h"
#include "icon_provider.h"
#include "pattern_provider.h"
#include "theme_store.h"
#include "tray.h"
#include "core/instance_lock.h"

namespace {
/// Tells the controller whether anyone can see the window. Hidden, minimised
/// or (on Wayland) no longer receiving frame callbacks => not exposed.
class ExposureWatch : public QObject {
 public:
  ExposureWatch(QQuickWindow* w, Controller* c) : QObject(w), win_(w), ctl_(c) {
    w->installEventFilter(this);
    connect(w, &QWindow::visibilityChanged, this, [this] { update(); });
    update();
  }
  bool eventFilter(QObject*, QEvent* e) override {
    switch (e->type()) {
      case QEvent::Expose:
      case QEvent::Show:
      case QEvent::Hide:
      case QEvent::WindowStateChange:
        QTimer::singleShot(0, this, [this] { update(); });
        break;
      default:
        break;
    }
    return false;
  }

 private:
  void update() {
    const auto v = win_->visibility();
    ctl_->setUiActive(win_->isExposed() && v != QWindow::Minimized && v != QWindow::Hidden);
  }
  QQuickWindow* win_;
  Controller* ctl_;
};
}  // namespace

namespace {
/// "auto" is Qt's software renderer. SweetCandy's window is flat 2D, and the
/// software renderer only repaints what changed (see docs/ARCHITECTURE.md).
/// It also works the same on every machine: Qt's OpenGL path left some
/// setups (GPU drivers on Wayland) with a blank white window. "gpu" stays
/// available as an explicit choice. QT_QUICK_BACKEND, if set, always wins.
QString pickRenderer(const QString& requested) {
  if (!qEnvironmentVariableIsEmpty("QT_QUICK_BACKEND") || !qEnvironmentVariableIsEmpty("QSG_RHI_BACKEND"))
    return QStringLiteral("environment");
  if (requested == QLatin1String("gpu")) return requested;
  return QStringLiteral("software");
}
}  // namespace

namespace {
/// A pref from the saved state, read before Qt starts: QT_SCALE_FACTOR and the
/// platform's GL integration only take effect when set before QGuiApplication.
std::string savedPref(const char* name, const std::string& fallback) {
  std::ifstream f(bm::statePath());
  if (!f) return fallback;
  const auto j = nlohmann::json::parse(f, nullptr, false);
  if (j.is_discarded()) return fallback;
  const auto* ui = j.contains("ui") ? &j["ui"] : nullptr;
  if (!ui || !ui->contains("prefs") || !(*ui)["prefs"].contains(name)) return fallback;
  const auto& v = (*ui)["prefs"][name];
  return v.is_string() ? v.get<std::string>() : fallback;
}
std::string savedUiSize() { return savedPref("uiSize", "large"); }

/// The renderer as main() will pick it, worked out before QGuiApplication from
/// the same sources: --renderer, $BM_RENDERER, the saved Performance setting.
QString earlyRenderer(int argc, char** argv) {
  QString wanted;
  for (int i = 1; i < argc; ++i) {
    const QString a = QString::fromLocal8Bit(argv[i]);
    if (a == QLatin1String("--renderer") && i + 1 < argc) wanted = QString::fromLocal8Bit(argv[i + 1]);
    else if (a.startsWith(QLatin1String("--renderer="))) wanted = a.mid(11);
  }
  if (wanted.isEmpty()) wanted = qEnvironmentVariable("BM_RENDERER");
  if (wanted.isEmpty()) wanted = QString::fromStdString(savedPref("renderer", "auto"));
  return pickRenderer(wanted);
}

/// With the software renderer SweetCandy never draws with OpenGL, but Qt's Wayland
/// and X11 plugins still open EGL/GLX at startup, which loads the GPU driver
/// (Mesa, and with it LLVM): tens of MB that are never used. Skip that.
/// BM_NO_GL marks variables we set ourselves, so "Restart SweetCandy" after
/// switching to GPU drops them again; a value the user set is left alone.
void skipGlWhenSoftware(const QString& rend) {
  const bool ours = !qEnvironmentVariableIsEmpty("BM_NO_GL");
  if (rend == QLatin1String("software")) {
    if (ours || qEnvironmentVariableIsEmpty("QT_WAYLAND_CLIENT_BUFFER_INTEGRATION")) {
      qputenv("QT_WAYLAND_CLIENT_BUFFER_INTEGRATION", "none");
      qputenv("BM_NO_GL", "1");
    }
    if (ours || qEnvironmentVariableIsEmpty("QT_XCB_GL_INTEGRATION")) {
      qputenv("QT_XCB_GL_INTEGRATION", "none");
      qputenv("BM_NO_GL", "1");
    }
  } else if (ours) {
    qunsetenv("QT_WAYLAND_CLIENT_BUFFER_INTEGRATION");
    qunsetenv("QT_XCB_GL_INTEGRATION");
    qunsetenv("BM_NO_GL");
  }
}

/// Qt reports the skipped integration as a warning; it is on purpose, so keep
/// it out of the log. Everything else goes to Qt's normal handler.
QtMessageHandler previousHandler = nullptr;
void quietHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg) {
  if (type == QtWarningMsg && ctx.category && qstrcmp(ctx.category, "qt.qpa.wayland") == 0 &&
      (msg.startsWith(QLatin1String("Failed to load client buffer integration")) ||
       msg.startsWith(QLatin1String("Available client buffer integrations"))))
    return;
  if (previousHandler) previousHandler(type, ctx, msg);
  else std::fprintf(stderr, "%s\n", qPrintable(qFormatLogMessage(type, ctx, msg)));
}
const char* uiScaleFor(const std::string& size) {
  if (size == "normal") return "1";
  if (size == "larger") return "1.5";
  if (size == "largest") return "1.75";
  return "1.25";   // "large", the default
}
}  // namespace

int main(int argc, char** argv) {
  // At most two malloc arenas: SweetCandy's GUI threads allocate little, and the
  // default (8 per core) keeps freed memory spread over many arenas. The audio
  // thread does not allocate, so this costs nothing there.
  mallopt(M_ARENA_MAX, 2);
  // X11 window class "sweetcandy" (as StartupWMClass in sweetcandy.desktop), whatever the
  // binary is called: bunnymix, the sweetcandy link, or AppRun inside the AppImage.
  if (qEnvironmentVariableIsEmpty("RESOURCE_NAME")) qputenv("RESOURCE_NAME", "sweetcandy");
  // Interface size: scale the whole UI (text, controls and spacing together, so
  // nothing gets clipped). A QT_SCALE_FACTOR set by the user wins; one we set
  // ourselves (BM_UI_SCALE marks it, e.g. inherited across "Restart SweetCandy")
  // is recomputed from the pref.
  const std::string uiSize = savedUiSize();
  if (qEnvironmentVariableIsEmpty("QT_SCALE_FACTOR") || !qEnvironmentVariableIsEmpty("BM_UI_SCALE")) {
    qputenv("QT_SCALE_FACTOR", uiScaleFor(uiSize));
    qputenv("BM_UI_SCALE", "1");
  }
  skipGlWhenSoftware(earlyRenderer(argc, argv));
  previousHandler = qInstallMessageHandler(quietHandler);
  QGuiApplication app(argc, argv);
  // The app is called SweetCandy; "bunnymix" stays as the internal name (binary,
  // config folder, PipeWire node names), so existing setups keep working.
  QGuiApplication::setApplicationName("SweetCandy");
  QGuiApplication::setApplicationDisplayName("SweetCandy");
  QGuiApplication::setOrganizationName("bunnymix");
  QGuiApplication::setDesktopFileName("sweetcandy");    // Wayland app id: matches sweetcandy.desktop
  QGuiApplication::setApplicationVersion(BM_VERSION);
  QGuiApplication::setWindowIcon(QIcon(":/assets/icons/sweetcandy.svg"));

  QCommandLineParser cli;
  cli.setApplicationDescription("SweetCandy — PipeWire mixer & voice studio");
  cli.addHelpOption();
  cli.addVersionOption();
  QCommandLineOption shot("screenshot", "Render the window to FILE after a delay and quit (docs/tests).", "file");
  QCommandLineOption delay("delay", "Screenshot delay in ms (default 2500).", "ms", "2500");
  QCommandLineOption size("size", "Window size WxH.", "size");
  QCommandLineOption page("page",
                          "Open a page: welcome | overview | general | typography | colors | themes | backgrounds | appearance | layout | visual-effects | presets | devices | microphone | "
                          "processing | noise | equalizer | effects | mixer | channels | outputs | routing | sliders | "
                          "performance | notifications | about, or a group: audio | application.",
                          "page");
  QCommandLineOption select("select", "Select strip N (1-based) on the voice pages.", "n");
  QCommandLineOption settingsPage("settings-page", "Same as --page (kept for older scripts).", "page");
  QCommandLineOption minimized("minimized", "Start hidden, in the tray (used by \"Start with System\").");
  QCommandLineOption renderer("renderer",
                              "Renderer: auto | gpu | software (default: the Performance setting, or $BM_RENDERER).",
                              "name");
  QCommandLineOption menuEntry("install-menu-entry",
                               "Add SweetCandy to the app menu (for the AppImage: the entry starts this file) and quit.");
  cli.addOptions({shot, delay, size, page, select, settingsPage, minimized, renderer, menuEntry});
  cli.process(app);

  Controller::migrateMenuEntry();
  if (cli.isSet(menuEntry)) {
    QString err;
    if (!Controller::writeMenuEntry(&err)) {
      std::fprintf(stderr, "sweetcandy: could not write %s\n", qPrintable(err));
      return 1;
    }
    std::printf("SweetCandy is in the app menu: %s\n", qPrintable(Controller::menuEntryPath()));
    return 0;
  }
  // An AppImage moved since it added itself to the menu: point the entry at it again.
  if (Controller::appImage()) {
    QFile f(Controller::menuEntryPath());
    if (f.open(QIODevice::ReadOnly)) {
      const QString text = QString::fromUtf8(f.readAll());
      f.close();
      if (text.contains(QStringLiteral("X-SweetCandy-Generated=true")) &&
          !text.contains(QStringLiteral("Exec=") + qEnvironmentVariable("APPIMAGE")))
        Controller::writeMenuEntry();
    }
  }

  for (const char* f : {"Rubik-Light.ttf", "Rubik-Regular.ttf", "Rubik-Medium.ttf", "Rubik-SemiBold.ttf", "Rubik-Bold.ttf", "Rubik-ExtraBold.ttf"})
    QFontDatabase::addApplicationFont(QStringLiteral(":/assets/fonts/") + f);
  QFont base(QStringLiteral("Rubik"));
  base.setPixelSize(13);
  base.setHintingPreference(QFont::PreferNoHinting);
  QGuiApplication::setFont(base);

  // A second instance (or the bunnymix-engine service) would fight over the
  // same virtual devices; the UI then explains instead of starting an engine.
  bm::InstanceLock lock;
  bool another = !lock.acquire();
  // "Restart now" (settings window): the old process is still quitting.
  if (another && qEnvironmentVariableIsSet("BM_WAIT_FOR_LOCK")) {
    for (int i = 0; i < 50 && another; ++i) {
      QThread::msleep(100);
      another = !lock.acquire();
    }
  }
  qunsetenv("BM_WAIT_FOR_LOCK");
  // SweetCandy is already running (maybe hidden in the tray): show that window.
  if (another && !cli.isSet(shot) && Tray::activateRunningInstance()) return 0;

  Controller controller(another);
  controller.migrateAutostart();
  if (cli.isSet(select)) controller.setSelectedStrip(cli.value(select).toInt() - 1);

  // Renderer: --renderer, else $BM_RENDERER, else the Performance setting.
  QString wanted = cli.value(renderer);
  if (wanted.isEmpty()) wanted = qEnvironmentVariable("BM_RENDERER");
  if (wanted.isEmpty()) wanted = controller.pref(QStringLiteral("renderer")).toString();
  const QString rend = pickRenderer(wanted);
  if (rend == QLatin1String("software")) QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
  controller.setRenderer(rend, controller.pref(QStringLiteral("renderer")).toString());
  controller.setUiSizeAtStart(QString::fromStdString(uiSize));
  qInfo("sweetcandy: renderer %s", qPrintable(rend));

  // Start page: --page (or --settings-page), else General > Open on.
  // "last" is the page that was open when SweetCandy was closed.
  QString start = cli.isSet(page) ? cli.value(page) : cli.value(settingsPage);
  if (start.isEmpty()) start = controller.pref(QStringLiteral("startPage")).toString();
  if (start == QLatin1String("last")) start = controller.pref(QStringLiteral("settingsPage")).toString();
  // A fixed size (--size, screenshots) is not overridden by the saved one.
  const bool keepGeometry = cli.isSet(size) || cli.isSet(shot);

  qmlRegisterType<MicVisualizer>("BunnyMix", 1, 0, "MicVisualizer");
  qmlRegisterType<FrameItem>("BunnyMix", 1, 0, "FrameItem");
  // The look: design tokens, saved themes and the Customization pages' preview.
  ThemeStore studio;
  studio.init(controller.prefs());
  qmlRegisterSingletonInstance("BunnyMix", 1, 0, "Studio", &studio);
  QQmlApplicationEngine engine;
  engine.addImageProvider(QStringLiteral("icon"), new IconProvider);
  engine.addImageProvider(QStringLiteral("pattern"), new PatternProvider);
  engine.rootContext()->setContextProperty("bm", &controller);
  engine.rootContext()->setContextProperty("startPage", start);
  engine.rootContext()->setContextProperty("keepGeometry", keepGeometry);
  // Closing the window hides it; the audio keeps running. Quit from the tray
  // or with Ctrl+Q. (Not for screenshots, nor when another SweetCandy owns the
  // engine: then there is nothing to keep running.)
  engine.rootContext()->setContextProperty("hideOnClose", !cli.isSet(shot) && !another);
  engine.rootContext()->setContextProperty("startHidden", cli.isSet(minimized) && !cli.isSet(shot) && !another);
  // --size WxH: the window opens at that size (set before it is shown, so it
  // never appears at the default size first).
  QSize startSize;
  if (cli.isSet(size)) {
    const auto parts = cli.value(size).split('x');
    if (parts.size() == 2) startSize = QSize(parts[0].toInt(), parts[1].toInt());
  }
  engine.rootContext()->setContextProperty("startSize", startSize);
  // Memory housekeeping, 2 s after the last page switch: free the QML of pages
  // that are no longer shown (a page is rebuilt from the compiled cache when it
  // is opened again) and hand the freed heap back to the system. Nothing on
  // screen or in the audio changes.
  controller.setTrimHook([&engine] {
    engine.collectGarbage();
    engine.trimComponentCache();
    malloc_trim(0);
  });
  // a new or re-blurred background picture leaves big decode buffers behind: tidy up after it too
  QObject::connect(&studio, &ThemeStore::backgroundChanged, &controller, &Controller::pageShown);
  engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
  if (engine.rootObjects().isEmpty()) return 1;
  auto* win = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
  if (win && !cli.isSet(shot)) new ExposureWatch(win, &controller);
  Tray tray;
  if (win && !cli.isSet(shot) && !another && tray.start()) {
    tray.setAutostart(controller.autostart());
    QObject::connect(&tray, &Tray::showRequested, win, [win] {
      if (win->visibility() == QWindow::Minimized) win->showNormal();
      else win->show();
      win->raise();
      win->requestActivate();
    });
    QObject::connect(&tray, &Tray::hideRequested, win, &QWindow::hide);
    // exit(), not quit(): Qt's quit first asks the window to close, which hides it instead.
    QObject::connect(&tray, &Tray::quitRequested, &app, [] { QCoreApplication::exit(0); });
    QObject::connect(&tray, &Tray::autostartToggled, &controller, &Controller::setAutostart);
    QObject::connect(&controller, &Controller::autostartChanged, &tray,
                     [&] { tray.setAutostart(controller.autostart()); });
  }

  if (win && cli.isSet(shot)) {
    const QString file = cli.value(shot);
    QTimer::singleShot(cli.value(delay).toInt(), win, [win, file] {
      win->grabWindow().save(file);
      QGuiApplication::quit();
    });
  }
  return app.exec();
}
