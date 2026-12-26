// SPDX-License-Identifier: GPL-3.0-or-later
// The real window, without a screen or an audio engine: every page in light
// and dark, odd sizes, and every option of the look. Nothing may be cut off or
// overlap, every option has to show, and nothing may stay behind when it is
// set back. Parts run side by side: test_ui pages | sizes | scaled | looks1..3 [folder for pictures]
#include <QDir>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlPropertyMap>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/qqml.h>

#include "app/controller.h"
#include "app/frame_item.h"
#include "app/icon_provider.h"
#include "app/mic_visualizer.h"
#include "app/pattern_provider.h"
#include "app/theme_store.h"

static int failures = 0;
static QString where, pictures;

static void fail(const QString& what) {
  static QSet<QString> told;
  const QString line = where + ": " + what;
  if (told.contains(line)) return;
  told.insert(line);
  ++failures;
  printf("FAIL %s\n", qPrintable(line));
}
static void expect(bool ok, const QString& what) { if (!ok) fail(what); }

static void onMessage(QtMsgType type, const QMessageLogContext&, const QString& text) {
  if (type == QtDebugMsg || type == QtInfoMsg || text.contains("propagateSizeHints") || text.contains("XDG_RUNTIME_DIR")) return;
  if (text.contains("minimum bearings for")) return;   // an odd font somewhere on this computer
  fail("message: " + text);
}

static const QStringList kPages = {"welcome", "overview", "general", "typography", "colors", "themes", "backgrounds", "frames", "appearance",
                                   "layout", "visual-effects", "presets", "devices", "microphone", "processing", "noise", "equalizer", "effects",
                                   "mixer", "channels", "outputs", "routing", "sliders", "performance", "notifications", "about"};

struct Text { QRectF seen, full; QString text; QQuickItem* item; };

// What is visible, cut to every clipping ancestor.
static void texts(QQuickItem* item, QRectF clip, QList<Text>& out) {
  if (!item->isVisible() || item->opacity() < 0.05) return;
  if (item->clip()) clip &= item->mapRectToScene(item->clipRect());
  if (item->inherits("QQuickText") && !item->property("text").toString().isEmpty()) {
    const double w = item->property("contentWidth").toDouble(), h = item->property("contentHeight").toDouble();
    const int align = item->property("effectiveHorizontalAlignment").toInt();
    const double x = align == Qt::AlignHCenter ? (item->width() - w) / 2 : align == Qt::AlignRight ? item->width() - w : 0;
    const QRectF full = item->mapRectToScene(QRectF(x, 0, w, h));
    if (!(full & clip).isEmpty()) out.append({full & clip, full, item->property("text").toString(), item});
  }
  for (auto* child : item->childItems()) texts(child, clip, out);
}

struct Ui {
  Controller controller{true};   // as when another SweetCandy has the engine: no audio here
  ThemeStore look;
  QQmlApplicationEngine engine;
  QQuickWindow* win = nullptr;

  Ui() {
    look.init(controller.prefs());
    qmlRegisterType<MicVisualizer>("BunnyMix", 1, 0, "MicVisualizer");
    qmlRegisterType<FrameItem>("BunnyMix", 1, 0, "FrameItem");
    qmlRegisterSingletonInstance("BunnyMix", 1, 0, "Studio", &look);
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider);
    engine.addImageProvider(QStringLiteral("pattern"), new PatternProvider);
    auto* c = engine.rootContext();
    c->setContextProperty("bm", &controller);
    c->setContextProperty("startPage", "overview");
    c->setContextProperty("keepGeometry", true);
    c->setContextProperty("hideOnClose", false);
    c->setContextProperty("startHidden", false);
    c->setContextProperty("startSize", QSize(1180, 780));
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (!engine.rootObjects().isEmpty()) win = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    if (win) uncover(win->contentItem());
  }

  // The start screen waits for the audio engine, which this test doesn't have.
  static void uncover(QQuickItem* item) {
    if (QString::fromLatin1(item->metaObject()->className()).startsWith("Welcome_")) item->setVisible(false);
    else for (auto* child : item->childItems()) uncover(child);
  }

  void settle(int ms = 60) { QTest::qWait(ms); }

  QImage shot(const QString& name) {
    where = name;
    settle();
    QImage img = win->grabWindow();
    if (!pictures.isEmpty()) img.save(pictures + "/" + QString(name).replace(QRegularExpression("[^A-Za-z0-9]+"), "-") + ".png");
    return img;
  }

  void inspect() {
    QList<Text> all;
    const QRectF screen(0, 0, win->width(), win->height());
    texts(win->contentItem(), screen, all);
    if (all.size() < 5) fail("the page is empty");
    for (const auto& t : all) {
      if (t.full.right() > screen.right() + 1 || t.full.left() < -1) fail(QString("'%1' runs out of the window").arg(t.text.left(40)));
      if (t.seen.width() < t.full.width() - 2) fail(QString("'%1' is cut off sideways").arg(t.text.left(40)));
    }
    // an open list or a message lies over the page, and covers it on purpose
    const auto layer = [](QQuickItem* i) { while (i && i->z() < 50) i = i->parentItem(); return i; };
    for (int i = 0; i < all.size(); ++i)
      for (int k = i + 1; k < all.size(); ++k) {
        if (layer(all[i].item) != layer(all[k].item)) continue;
        const QRectF both = all[i].seen & all[k].seen;
        if (both.width() > 2 && both.height() > 4) fail(QString("'%1' and '%2' overlap").arg(all[i].text.left(30), all[k].text.left(30)));
      }
  }

  void go(const QString& page) {
    where = page;
    QMetaObject::invokeMethod(win, "open", Q_ARG(QVariant, page));
    settle(30);
    expect(win->property("shown").toString() == page, "the page didn't open");
  }
};

static void pages(Ui& ui) {
  for (const char* theme : {"candy-pink", "ballet-ribbon", "midnight-berry"}) {
    ui.look.loadTheme(theme);
    for (const auto& p : kPages) { ui.go(p); ui.settle(200); ui.shot(p + " " + theme); ui.inspect(); }
  }
  for (const auto& t : ui.look.themes()) {
    const QString id = t.toMap()["id"].toString();
    ui.look.loadTheme(id);
    ui.go("mixer"); ui.settle(200); ui.shot("theme " + id); ui.inspect();
  }
}

static void sizes(Ui& ui) {
  struct Case { QSize size; QVariantMap look; const char* name; };
  const QVariantMap big{{"bodySize", 16}, {"labelSize", 14}, {"buttonSize", 14}, {"headingScale", 120}, {"density", "comfortable"}};
  QVariantMap framed{{"frame", "lace"}, {"frameWidth", 5}, {"windowFrame", true}};
  const Case cases[] = {{ui.win->minimumSize(), {}, "smallest"}, {ui.win->minimumSize(), framed, "smallest, widest frame"}, {{1180, 780}, big, "big text"},
                        {{1920, 1080}, {{"density", "compact"}, {"sidebar", "icons"}, {"controlSize", "small"}, {"bodySize", 10}, {"labelSize", 10}, {"buttonSize", 10}}, "full screen, compact, icons"}};
  for (const auto& c : cases) {
    ui.look.restoreDefaults();
    ui.look.setMany(c.look);
    ui.win->resize(c.size);
    ui.settle(300);
    for (const auto& p : kPages) { ui.go(p); ui.settle(200); ui.shot(QString(c.name) + " " + p); ui.inspect(); }
  }
}

static double difference(const QImage& a, const QImage& b, int* worst = nullptr) {
  if (a.size() != b.size()) return 1;
  qint64 n = 0;
  for (int y = 0; y < a.height(); ++y) {
    const auto* p = reinterpret_cast<const QRgb*>(a.constScanLine(y));
    const auto* q = reinterpret_cast<const QRgb*>(b.constScanLine(y));
    for (int x = 0; x < a.width(); ++x)
      if (p[x] != q[x]) {
        ++n;
        if (worst) *worst = std::max({*worst, qAbs(qRed(p[x]) - qRed(q[x])), qAbs(qGreen(p[x]) - qGreen(q[x])), qAbs(qBlue(p[x]) - qBlue(q[x]))});
      }
  }
  return double(n) / (a.width() * a.height());
}

// Every option of the look, in three parts that run side by side.
static void looks(Ui& ui, int share, const QString& tmp) {
  ThemeStore& l = ui.look;
  const QString pic = tmp + "/picture.png";
  { QImage i(600, 400, QImage::Format_RGB32); for (int y = 0; y < 400; ++y) for (int x = 0; x < 600; ++x) i.setPixel(x, y, qRgb(x % 256, y % 256, 180)); i.save(pic); }
  const QVariantMap photo{{"bgMode", "image"}}, pattern{{"bgMode", "pattern"}}, gradient{{"bgMode", "gradient"}};
  const QHash<QString, QVariantMap> needs = {{"bgColor", {{"bgMode", "solid"}}}, {"bgColor2", gradient}, {"bgDirection", gradient}, {"pattern", pattern}, {"patternStrength", pattern},
      {"panelOpacity", pattern}, {"bgScrim", photo}, {"bgBlur", photo}, {"bgOpacity", photo}, {"bgFill", photo}, {"bgAlign", {{"bgMode", "image"}, {"bgFill", "center"}}},
      {"bgMode", {{"bgColor", "#d8a0e8"}}}, {"frameWidth", {{"frame", "double"}}}, {"frameOn", {{"frame", "lace"}}}, {"frameColor", {{"frame", "double"}}}, {"windowFrame", {{"frame", "pearls"}}}};
  // Where an option shows: the preview beside Backgrounds has nearly everything.
  const auto pageFor = [](const QString& key, const QString& group) -> QString {
    if (key == "cardMinWidth") return "overview";
    if (group == "layout" || group == "frame" || group == "background" || group == "effects" || key == "bg" || key == "bgTop") return "overview";
    if (key.startsWith("slider") || (key.startsWith("meter") && key != "meterClip") || key == "thumb") return "backgrounds";
    return group == "colors" ? "colors" : "backgrounds";
  };
  ui.win->resize(1180, 1500);   // tall enough for every colour and the preview
  ui.settle(500);
  const QStringList keys = ThemeStore::keys();
  for (int n = 0; n < keys.size(); ++n) {
    const QString key = keys[n];
    if (n % 3 != share || key == "motion" || key == "speed" || key == "bgImage" || key == "focus") continue;   // not in a still picture
    l.restoreDefaults();
    l.setNow("motion", "off");
    const auto spec = l.spec(key);
    const QString kind = spec["kind"].toString();
    const bool pictured = key == "bgMode" || needs[key].value("bgMode") == "image";
    if (pictured) l.setBackgroundImage(pic);
    if (key == "bgMode") l.setNow(key, "theme");
    l.setMany(needs[key]);
    ui.go(pageFor(key, spec["group"].toString()));
    const auto ready = [&] { if (pictured) { expect(QTest::qWaitFor([&] { return !l.property("backgroundBusy").toBool(); }, 4000), "the picture was never ready"); ui.settle(150); } };
    ready();
    QVariantList values;
    if (kind == "e") values = spec["options"].toList();
    else if (kind == "c") values = {"#7a30d0"};
    else if (kind == "b") values = {!l.look()[key].toBool()};
    else if (kind == "f") { for (const auto& f : QFontDatabase::families()) if (f.startsWith("DejaVu Sans") || f.startsWith("Liberation") || f.startsWith("Noto Sans")) { values = {f}; break; } }
    else if (key == "contentMaxWidth") values = {700};   // the window here is narrower than the largest
    else values = {spec["min"], spec["max"]};
    if (kind == "f" && values.isEmpty()) continue;       // no other font on this computer
    const QVariant start = l.look()[key];
    const QImage before = ui.shot("look " + key + " before");
    int checked = 0;
    for (const auto& v : values) {
      if (v.toString() == start.toString()) continue;
      ++checked;
      expect(l.setNow(key, v), "refused " + v.toString());
      ready();
      const QImage after = ui.shot("look " + key + " " + v.toString());
      expect(difference(before, after) > 0.00002, "no visible change");
      if (!(kind == "i" && spec["group"] == "type" && v == spec["max"])) ui.inspect();   // `sizes` has the big text
    }
    expect(checked > 0, "nothing was checked for " + key);
    l.setNow(key, start);
    ready();
    int worst = 0;
    const double left = difference(before, ui.shot("look " + key + " back again"), &worst);
    expect(left < 0.00005 || worst <= 2, QString("%1 of the picture didn't change back (by up to %2)").arg(left).arg(worst));
  }
  if (share) return;
  // Animations: "off" ends at once, slow ones take longer than fast ones.
  auto* probe = ui.win->findChild<QObject*>("probe");
  if (!probe) { fail("no probe"); return; }
  const auto ms = [&] { return probe->property("ms").toInt(); };
  l.restoreDefaults(); const int full = ms();
  l.setNow("motion", "off"); expect(ms() == 0, "off still animates");
  l.setNow("motion", "reduced"); expect(ms() > 0 && ms() < full, "reduced isn't shorter");
  l.setNow("motion", "full"); l.setNow("speed", 50); expect(ms() > full, "half speed isn't slower");
  l.setNow("speed", 200); expect(ms() < full, "double speed isn't faster");
  // a hundred quick changes in a row
  for (int i = 0; i < 100; ++i) {
    l.setNow("frame", QStringList{"lace", "ribbon", "pearls", "none", "glow"}[i % 5]);
    l.loadTheme(l.themes()[i % 10].toMap()["id"].toString());
    QCoreApplication::processEvents();
  }
  ui.settle(300); ui.shot("after a hundred changes"); ui.inspect();
}

// At 125 % see-through boxes must stay one flat colour: the selected row of the
// sidebar, on every page (so at every fraction of a pixel), looked at near its right end.
static void scaled(Ui& ui) {
  const double d = ui.win->effectiveDevicePixelRatio();
  expect(d == 1.25, "the window isn't at 125 %");
  int seen = 0;
  for (const int radius : {7, 12, 16, 20, 24}) {
    ui.look.loadTheme("licorice");
    ui.look.setMany({{"radius", radius}, {"motion", "off"}});
    for (const auto& p : kPages) {
      ui.go(p);
      const QImage img = ui.shot(QString("125 % radius %1 %2").arg(radius).arg(p));
      ui.inspect();
      QQuickItem* row = nullptr;
      QList<QQuickItem*> todo{ui.win->contentItem()};
      while (!row && !todo.isEmpty()) {
        auto* i = todo.takeFirst();
        if (!i->isVisible()) continue;
        if (i->property("categoryId").toString() == p) row = i;
        todo += i->childItems();
      }
      if (!row) continue;                                    // About has its own row
      const QRectF r = row->mapRectToScene(QRectF(row->width() - 30, 3, 26, row->height() - 6));
      if (r.bottom() > ui.win->height() - 60) continue;      // scrolled out of sight
      const QRect px(qCeil(r.x() * d), qCeil(r.y() * d), int(r.width() * d), int(r.height() * d));
      const QColor flat = img.pixelColor(px.left(), px.center().y() + 4);
      int lines = 0;
      for (int y = px.top(); y < px.bottom(); ++y) for (int x = px.left(); x < px.right(); ++x) lines += img.pixelColor(x, y).lightness() > flat.lightness() + 12;
      expect(!lines, QString("%1 pixels of lines in the selected row").arg(lines));
      ++seen;
    }
  }
  expect(seen > 50, QString("only %1 selected rows looked at").arg(seen));
}

static void frames() {
  for (const char* kind : {"none", "line", "double", "stitched", "pearls", "lace", "ribbon", "glow"})
    for (const QSize size : {QSize(3, 3), QSize(30, 20), QSize(400, 120)}) {
      where = QString("frame %1 %2x%3").arg(kind).arg(size.width()).arg(size.height());
      QImage img(size + QSize(20, 20), QImage::Format_ARGB32_Premultiplied);
      img.fill(Qt::transparent);
      FrameItem f;
      f.setSize(size);
      f.setProperty("kind", kind); f.setProperty("color", QColor("#c03060")); f.setProperty("fill", QColor(Qt::white));
      f.setProperty("thickness", 5); f.setProperty("radius", 24);
      QPainter p(&img);
      p.translate(10, 10);
      f.paint(&p, size, QRectF(QPointF(), size));
      p.end();
      bool drawn = false;
      for (int y = 0; y < img.height() && !drawn; ++y) for (int x = 0; x < img.width(); ++x) drawn |= qAlpha(img.pixel(x, y)) > 0;
      if (size.width() > 100) expect(drawn == (QLatin1String(kind) != QLatin1String("none")), "drawn or not");
    }
}

int main(int argc, char** argv) {
  QTemporaryDir home;
  for (const char* v : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"}) qputenv(v, home.path().toUtf8() + "/" + QByteArray(v).mid(4, 4));
  qputenv("QT_SCALE_FACTOR", argc > 1 && !qstrcmp(argv[1], "scaled") ? "1.25" : "1");
  QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
  QGuiApplication app(argc, argv);
  QCoreApplication::setApplicationName(QStringLiteral("bunnymix"));
  for (const char* f : {"Light", "Regular", "Medium", "SemiBold", "Bold", "ExtraBold"}) QFontDatabase::addApplicationFont(QStringLiteral(":/assets/fonts/Rubik-%1.ttf").arg(f));
  app.setFont(QFont(QStringLiteral("Rubik")));
  qInstallMessageHandler(onMessage);
  const QString part = app.arguments().value(1);
  pictures = app.arguments().value(2);
  if (!pictures.isEmpty()) QDir().mkpath(pictures);
  {
    Ui ui;
    if (!ui.win) { printf("FAIL the window doesn't open\n"); return 1; }
    ui.settle(300);
    if (part == "pages") { frames(); pages(ui); }
    else if (part == "sizes") sizes(ui);
    else if (part == "scaled") scaled(ui);
    else if (part.startsWith("looks")) looks(ui, part.right(1).toInt() - 1, home.path());
    else { printf("test_ui pages | sizes | scaled | looks1 | looks2 | looks3\n"); return 2; }
  }
  printf("%s: %d failure(s)\n", qPrintable(part), failures);
  return failures ? 1 : 0;
}
