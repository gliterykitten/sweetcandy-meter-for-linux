// SPDX-License-Identifier: GPL-3.0-or-later
// The theme store without a window: draft and applied looks, undo and redo,
// validation of theme files, saved themes, import and export, fonts and
// pictures, and the readability check.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlPropertyMap>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "app/theme_store.h"
#include "test_util.h"

static QString tmp;   // a scratch folder for files the tests write

static QJsonObject readJson(const QString& path) {
  QFile f(path);
  f.open(QIODevice::ReadOnly);
  return QJsonDocument::fromJson(f.readAll()).object();
}
static void writeJson(const QString& path, const QJsonObject& o) {
  QFile f(path);
  f.open(QIODevice::WriteOnly);
  f.write(QJsonDocument(o).toJson());
}
static QVariant token(ThemeStore& s, const char* k) { return static_cast<QQmlPropertyMap*>(s.tokens())->value(QLatin1String(k)); }

BM_TEST(defaults_are_candy_pink) {
  ThemeStore s;
  s.init();
  BM_CHECK(s.currentTheme() == "candy-pink", "base %s", qPrintable(s.currentTheme()));
  BM_CHECK(token(s, "panel").value<QColor>() == QColor("#ffffff"), "white cards");
  BM_CHECK(token(s, "bodySize").toInt() == 13, "body size");
  BM_CHECK(token(s, "headingFamily").toString() == "Rubik", "heading follows body");
  BM_CHECK(token(s, "sliderFill").value<QColor>() == QColor("#f27fab"), "slider fill follows the accent");
  BM_CHECK(!s.dirty() && !s.canUndo() && !s.canRedo(), "clean start");
  BM_CHECK(s.mode() == "light", "light");
  BM_CHECK(s.themes().size() == 10, "ten built-in themes, got %d", int(s.themes().size()));
}

BM_TEST(draft_is_not_saved_until_apply) {
  ThemeStore s;
  s.init();
  BM_CHECK(s.setNow("hot", "#3366ff"), "set");
  BM_CHECK(token(s, "hot").value<QColor>() == QColor("#3366ff"), "the preview follows");
  BM_CHECK(token(s, "sliderFill").value<QColor>() == QColor("#3366ff"), "an automatic colour follows its link");
  BM_CHECK(s.dirty(), "dirty");
  BM_CHECK(!QFile::exists(ThemeStore::lookPath()), "nothing written yet");
  ThemeStore other;   // a restart before Apply
  other.init();
  BM_CHECK(token(other, "hot").value<QColor>() == QColor("#f27fab"), "a restart before Apply keeps the old look");
  BM_CHECK(s.apply(), "apply");
  BM_CHECK(!s.dirty() && QFile::exists(ThemeStore::lookPath()), "written");
  ThemeStore again;
  again.init();
  BM_CHECK(token(again, "hot").value<QColor>() == QColor("#3366ff"), "applied look comes back");
  s.restoreDefaults();
  s.apply();
}

BM_TEST(undo_redo_reset) {
  ThemeStore s;
  s.init();
  s.setNow("radius", 4);
  s.set("bodySize", 14);   // a drag: live, one step on commit
  s.set("bodySize", 15);
  s.set("bodySize", 16);
  s.commit();
  BM_CHECK(token(s, "bodySize").toInt() == 16, "dragged");
  s.undo();
  BM_CHECK(token(s, "bodySize").toInt() == 13 && token(s, "radius").toInt() == 4, "a drag is one step");
  s.undo();
  BM_CHECK(token(s, "radius").toInt() == 12 && !s.canUndo(), "back to the start");
  s.redo();
  s.redo();
  BM_CHECK(token(s, "radius").toInt() == 4 && token(s, "bodySize").toInt() == 16 && !s.canRedo(), "redo twice");
  s.set("radius", 20);   // not committed yet: undo still takes it back
  s.undo();
  BM_CHECK(token(s, "radius").toInt() == 4, "undo a change still in progress");
  s.reset();
  BM_CHECK(!s.dirty() && token(s, "radius").toInt() == 12, "reset to the applied look");
  s.undo();
  BM_CHECK(token(s, "radius").toInt() == 4, "reset can be undone");
  s.restoreDefaults();
  BM_CHECK(!s.dirty(), "defaults == applied here");
}

BM_TEST(values_are_checked_and_clamped) {
  ThemeStore s;
  s.init();
  BM_CHECK(!s.set("nope", 1), "unknown key");
  BM_CHECK(!s.set("panel", "not a colour"), "bad colour");
  BM_CHECK(!s.set("panel", ""), "panel has no automatic value");
  BM_CHECK(s.set("focus", ""), "focus can be automatic");
  s.set("bodySize", 99);
  BM_CHECK(token(s, "bodySize").toInt() == 18, "clamped to 18");
  BM_CHECK(!s.set("density", "huge"), "bad choice");
  BM_CHECK(!s.set("bgImage", "../../etc/passwd"), "picture name must be SweetCandy's own");
  s.set("bodyFamily", "No Such Font 123");
  BM_CHECK(token(s, "bodyFamily").toString() == "Rubik", "missing font falls back");
  BM_CHECK(s.issues().join(' ').contains("No Such Font 123"), "and says so");
  s.reset();
}

BM_TEST(validate_theme_documents) {
  QStringList p;
  bool ok = true;
  ThemeStore::validate(QJsonObject{{"format", "other"}}, &p, &ok);
  BM_CHECK(!ok, "not a theme");
  p.clear();
  ThemeStore::validate(QJsonObject{{"format", "sweetcandy-theme"}}, &p, &ok);
  BM_CHECK(!ok, "no version");
  p.clear();
  const QJsonObject doc{{"format", "sweetcandy-theme"}, {"version", 1},
                        {"colors", QJsonObject{{"panel", "#123456"}, {"text", 42}, {"bogus", "#fff"}}},
                        {"type", QJsonObject{{"bodySize", 400}}}, {"ui", QJsonObject{{"radius", "x"}}}};
  const QVariantMap m = ThemeStore::validate(doc, &p, &ok);
  BM_CHECK(ok, "valid");
  BM_CHECK(m["panel"] == "#123456" && m["text"] == "#231a20" && m["bodySize"] == 18 && m["radius"] == 12, "values");
  BM_CHECK(p.size() == 3, "three problems: %s", qPrintable(p.join(" | ")));
  p.clear();
  ThemeStore::validate(QJsonObject{{"format", "sweetcandy-theme"}, {"version", 7}, {"zzz", QJsonObject{{"a", 1}}}}, &p, &ok);
  BM_CHECK(ok && p.size() == 1, "a newer version still loads what it can");
  // round trip
  QVariantMap look = ThemeStore::defaults();
  look["hot"] = "#112233";
  look["density"] = "compact";
  const QVariantMap back = ThemeStore::validate(ThemeStore::toDocument(look, "x"), nullptr, &ok);
  BM_CHECK(ok && back == look, "document round trip");
}

BM_TEST(every_builtin_theme_is_readable) {
  ThemeStore s;
  s.init();
  const QStringList frames{"line", "double", "stitched", "pearls", "lace", "ribbon", "glow", "none"};
  for (const auto& v : s.themes()) {
    const QVariantMap t = v.toMap();
    s.loadTheme(t["id"].toString());
    BM_CHECK(!s.modified(), "%s loads as it is", qPrintable(t["name"].toString()));
    BM_CHECK(s.issues().isEmpty(), "%s: %s", qPrintable(t["name"].toString()), qPrintable(s.issues().join(" | ")));
    BM_CHECK(s.mode() == t["base"].toString(), "%s is %s", qPrintable(t["name"].toString()), qPrintable(s.mode()));
    BM_CHECK(frames.contains(s.themeColors(t["id"].toString())["frame"].toString()), "%s: frame", qPrintable(t["name"].toString()));
  }
  s.loadTheme("sakura");
  BM_CHECK(token(s, "frame").toString() == "lace" && token(s, "frameColor").value<QColor>().isValid(), "Sakura comes with lace");
  s.loadTheme("candy-pink");
  BM_CHECK(token(s, "frame").toString() == "line" && token(s, "frameColor").value<QColor>() == token(s, "line").value<QColor>(), "Candy Pink keeps its line");
}

BM_TEST(every_colour_from_one) {
  ThemeStore s;
  s.init();
  for (const char* c : {"#ff9ec4", "#c0548a", "#a83a65", "#00aa77", "#ffff00", "#000080", "#ffffff", "#000000"})
    for (bool dark : {false, true}) {
      s.setNow("sliderFill", "#123456");
      s.fromColor(QColor(c), dark);
      BM_CHECK(s.issues().isEmpty(), "%s %s: %s", c, dark ? "dark" : "light", qPrintable(s.issues().join(" | ")));
      BM_CHECK(s.mode() == (dark ? "dark" : "light"), "%s stays %s", c, dark ? "dark" : "light");
      BM_CHECK(s.look()["sliderFill"].toString().isEmpty(), "single colours follow again");
    }
  const QVariantMap before = s.look();
  s.fromColor(QColor(), false);
  BM_CHECK(s.look() == before, "no colour, no change");
  s.undo();
  BM_CHECK(s.look() != before, "one undo step");
  s.restoreDefaults();
  s.apply();
}

BM_TEST(frames_patterns_and_older_files) {
  QStringList problems;
  bool ok = false;
  // a theme file from before frames and patterns: everything new gets its default
  QJsonObject doc = ThemeStore::toDocument(ThemeStore::defaults(), "Old");
  doc.remove("frame");
  const QVariantMap look = ThemeStore::validate(doc, &problems, &ok);
  BM_CHECK(ok && problems.isEmpty() && look == ThemeStore::defaults(), "an older file still loads: %s", qPrintable(problems.join(" | ")));
  doc["frame"] = QJsonObject{{"frame", "spikes"}, {"frameWidth", 90}, {"windowFrame", true}};
  const QVariantMap odd = ThemeStore::validate(doc, &problems, &ok);
  BM_CHECK(odd["frame"] == "line" && odd["frameWidth"].toInt() <= 5 && odd["windowFrame"].toBool(), "an unknown frame falls back to the line");
  ThemeStore s;
  s.init();
  for (const char* f : {"double", "stitched", "pearls", "lace", "ribbon", "glow", "none", "line"}) BM_CHECK(s.setNow("frame", f), "%s", f);
  BM_CHECK(!s.setNow("frame", "spikes"), "unknown frame");
  BM_CHECK(s.setNow("bgMode", "pattern"), "pattern background");
  for (const char* f : {"dots", "gingham", "stripes", "candies", "hearts"}) BM_CHECK(s.setNow("pattern", f), "%s", f);
  s.restoreDefaults();
  s.apply();
}

// Every option, changed, applied, and still there in the next start.
BM_TEST(every_option_stays) {
  ThemeStore s;
  s.init();
  QVariantMap want;
  for (const QString& k : ThemeStore::keys()) {
    const QVariantMap sp = s.spec(k);
    const QString kind = sp["kind"].toString();
    if (kind == "c") want[k] = "#7a30d0";
    else if (kind == "i") want[k] = sp["min"].toInt() == sp["def"].toInt() ? sp["max"].toInt() : sp["min"].toInt();
    else if (kind == "b") want[k] = !sp["def"].toBool();
    else if (kind == "f") want[k] = "DejaVu Sans";
    else if (kind == "p") want[k] = QString(40, 'a') + ".png";
    else for (const QString& o : sp["options"].toStringList()) if (o != sp["def"].toString()) want[k] = o;
    BM_CHECK(s.setNow(k, want[k]), "%s", qPrintable(k));
  }
  BM_CHECK(s.apply(), "apply");
  ThemeStore again;
  again.init();
  for (auto it = want.begin(); it != want.end(); ++it)
    BM_CHECK(again.look()[it.key()].toString() == it.value().toString(), "%s after a restart", qPrintable(it.key()));
  again.restoreDefaults();
  BM_CHECK(again.apply() && again.look() == ThemeStore::defaults(), "the defaults come back");
}

BM_TEST(every_palette_is_readable) {
  ThemeStore s;
  s.init();
  const auto check = [&](const QString& what) {
    const auto need = [&](const char* fg, const char* on, double ratio) {
      const double c = ThemeStore::contrast(token(s, fg).value<QColor>().name(), token(s, on).value<QColor>().name());
      BM_CHECK(c >= ratio, "%s: %s on %s is %.2f", qPrintable(what), fg, on, c);
    };
    need("text", "panel", 7); need("plum", "bg", 7); need("textDim", "panel", 4.5); need("textSoft", "bg", 4.5); need("textDim", "well", 4.3);
    need("roseText", "panel", 4.5); need("roseText", "baby", 4.2); need("onAccent", "pink", 4.5); need("rose", "panel", 4.5);
    need("textFaint", "panel", 3); need("lilacText", "panel", 4.5); need("onStrong", "rose", 4);
  };
  for (const auto& t : s.themes()) { s.loadTheme(t.toMap()["id"].toString()); check(t.toMap()["name"].toString()); }
  for (const char* c : {"#ff9ec4", "#ffe100", "#101010", "#ffffff", "#3050ff", "#a83a65"})
    for (bool dark : {false, true}) { s.fromColor(QColor(c), dark); check(QString(c) + (dark ? " dark" : " light")); }
  s.restoreDefaults();
  s.apply();
}

BM_TEST(manage_themes) {
  ThemeStore s;
  s.init();
  s.setNow("hot", "#00aa77");
  const QString id = s.saveTheme("Mint  Night");
  BM_CHECK(id == "my-mint-night" && s.currentTheme() == id && !s.modified(), "saved as %s", qPrintable(id));
  BM_CHECK(QFile::exists(ThemeStore::themesDir() + "/my-mint-night.json"), "file");
  BM_CHECK(s.themes().size() == 11, "listed");
  const QString dup = s.duplicateTheme(id);
  BM_CHECK(dup == "my-mint-night-copy" && s.themes().size() == 12, "duplicate %s", qPrintable(dup));
  BM_CHECK(s.renameTheme(dup, "Mint  Night"), "rename");
  bool found = false;
  for (const auto& t : s.themes()) found |= t.toMap()["name"] == "Mint Night 2";
  BM_CHECK(found, "a taken name gets a number");
  BM_CHECK(!s.renameTheme("candy-pink", "x") && !s.deleteTheme("licorice"), "built-ins can't change");
  s.setNow("hot", "#000000");
  BM_CHECK(s.modified() && s.saveToCurrent() && !s.modified(), "save changes to the theme");
  BM_CHECK(!s.deleteTheme("nope"), "unknown");
  BM_CHECK(s.deleteTheme(dup) && s.themes().size() == 11, "delete");
  ThemeStore r;
  r.init();
  BM_CHECK(r.themes().size() == 11, "themes come back after a restart");
  s.loadTheme("licorice");
  BM_CHECK(s.mode() == "dark" && token(s, "panel").value<QColor>() == QColor("#211b1f"), "dark theme");
  s.apply();
  s.setMode("light");
  BM_CHECK(s.mode() == "light" && s.currentTheme() == "candy-pink", "mode switch picks the light theme");
  s.setMode("dark");
  BM_CHECK(s.currentTheme() == "licorice", "and back");
  BM_CHECK(s.deleteTheme(id), "clean up");
  s.restoreDefaults();
  s.apply();
}

BM_TEST(import_and_export) {
  ThemeStore s;
  s.init();
  s.setNow("pink", "#abcdef");
  const QString out = tmp + "/exported";
  const QVariantMap e = s.exportTheme(QString(), out);
  BM_CHECK(e["ok"].toBool() && QFile::exists(out + ".json"), "export: %s", qPrintable(e["message"].toString()));
  const QJsonObject doc = readJson(out + ".json");
  BM_CHECK(doc["format"] == "sweetcandy-theme" && doc["version"] == 1 && doc["colors"].toObject()["pink"] == "#abcdef", "format");
  const QVariantMap i = s.importTheme(out + ".json");
  BM_CHECK(i["ok"].toBool() && s.themes().size() == 11, "import: %s", qPrintable(i["message"].toString()));
  s.loadTheme(i["id"].toString());
  BM_CHECK(token(s, "pink").value<QColor>() == QColor("#abcdef"), "imported colours");
  // bad files
  writeJson(tmp + "/bad.json", QJsonObject{{"hello", 1}});
  BM_CHECK(!s.importTheme(tmp + "/bad.json")["ok"].toBool(), "not a theme");
  QFile junk(tmp + "/junk.json");
  junk.open(QIODevice::WriteOnly);
  junk.write("{{{ not json");
  junk.close();
  BM_CHECK(!s.importTheme(tmp + "/junk.json")["ok"].toBool(), "not json");
  BM_CHECK(!s.importTheme(tmp + "/missing.json")["ok"].toBool(), "missing file");
  // a theme naming a font that isn't here imports, with a note
  QJsonObject f = doc;
  QJsonObject type = f["type"].toObject();
  type["bodyFamily"] = "Nonexistent Sans";
  f["type"] = type;
  f["name"] = "Fonty";
  writeJson(tmp + "/fonty.json", f);
  const QVariantMap fi = s.importTheme(tmp + "/fonty.json");
  BM_CHECK(fi["ok"].toBool() && fi["message"].toString().contains("Nonexistent Sans"), "font note: %s", qPrintable(fi["message"].toString()));
  s.deleteTheme(i["id"].toString());
  s.deleteTheme(fi["id"].toString());
  s.restoreDefaults();
}

BM_TEST(pictures_and_fonts) {
  ThemeStore s;
  s.init();
  QImage img(64, 40, QImage::Format_RGB32);
  img.fill(QColor("#204060"));
  img.save(tmp + "/bg.png");
  const QVariantMap r = s.setBackgroundImage(tmp + "/bg.png");
  BM_CHECK(r["ok"].toBool(), "picture: %s", qPrintable(r["message"].toString()));
  BM_CHECK(s.look()["bgMode"] == "image" && s.look()["bgImage"].toString().endsWith(".png"), "picture set");
  QSignalSpy spy(&s, &ThemeStore::backgroundChanged);
  for (int i = 0; i < 50 && s.backgroundSource().isEmpty(); ++i) spy.wait(100);
  BM_CHECK(s.backgroundSource().isLocalFile() && QFile::exists(s.backgroundSource().toLocalFile()), "shown");
  s.setNow("bgBlur", 12);
  for (int i = 0; i < 50 && (s.backgroundBusy() || !s.backgroundSource().toLocalFile().contains("-b12")); ++i) spy.wait(100);
  BM_CHECK(s.backgroundSource().toLocalFile().contains("-b12") && QImage(s.backgroundSource().toLocalFile()).width() == 64, "blurred copy");
  // a dark picture under dark text: the readability check notices
  s.setNow("bgScrim", 0);
  s.setNow("panelOpacity", 60);
  BM_CHECK(s.issues().join(' ').contains("hard to read", Qt::CaseInsensitive), "readability: %s", qPrintable(s.issues().join(" | ")));
  QFile txt(tmp + "/fake.png");
  txt.open(QIODevice::WriteOnly);
  txt.write("not a picture");
  txt.close();
  BM_CHECK(!s.setBackgroundImage(tmp + "/fake.png")["ok"].toBool(), "not a picture");
  // export with the picture inside, import elsewhere
  const QVariantMap e = s.exportTheme(QString(), tmp + "/withpic.json");
  BM_CHECK(readJson(tmp + "/withpic.json")["background"].toObject().contains("imageData"), "picture travels in the file");
  QDir(ThemeStore::dataDir() + "/backgrounds").removeRecursively();
  const QVariantMap i = s.importTheme(tmp + "/withpic.json");
  s.loadTheme(i["id"].toString());
  BM_CHECK(QFile::exists(ThemeStore::dataDir() + "/backgrounds/" + s.look()["bgImage"].toString()), "picture restored on import");
  s.deleteTheme(i["id"].toString());
  // fonts: Rubik from the resources is a real font file
  BM_CHECK(!s.importFont(tmp + "/fake.png")["ok"].toBool(), "not a font");
  QFile::copy(QStringLiteral(BM_SOURCE_DIR "/assets/fonts/Rubik-Bold.ttf"), tmp + "/MyFont.ttf");
  const QVariantMap f = s.importFont(tmp + "/MyFont.ttf");
  BM_CHECK(f["ok"].toBool() && s.importedFonts().size() == 1, "font: %s", qPrintable(f["message"].toString()));
  BM_CHECK(!s.importFont(tmp + "/MyFont.ttf")["ok"].toBool(), "added twice");
  BM_CHECK(s.removeFont("MyFont.ttf") && s.importedFonts().isEmpty(), "removed");
  s.restoreDefaults();
}

BM_TEST(your_pictures_and_cleanup) {
  // a Pictures folder with pictures, a sub-folder, a text file and an empty file
  const QString pics = tmp + "/Pictures";
  QDir().mkpath(pics + "/Wallpapers");
  QFile ud(tmp + "/config/user-dirs.dirs");
  ud.open(QIODevice::WriteOnly);
  ud.write(QStringLiteral("XDG_PICTURES_DIR=\"%1\"\nXDG_DOWNLOAD_DIR=\"%2/none\"\nXDG_DESKTOP_DIR=\"%2/none\"\n").arg(pics, tmp).toUtf8());
  ud.close();
  QImage img(32, 20, QImage::Format_RGB32);
  img.fill(QColor("#c04070"));
  img.save(pics + "/a b.png");
  img.save(pics + "/Wallpapers/c#1.jpg");
  img.save(pics + "/UPPER.PNG");
  QFile(pics + "/notes.txt").open(QIODevice::WriteOnly);
  QFile(pics + "/empty.png").open(QIODevice::WriteOnly);
  ThemeStore s;
  s.init();
  const QStringList found = s.findPictures(10);
  BM_CHECK(found.size() == 3 && found.contains(pics + "/a b.png") && found.contains(pics + "/Wallpapers/c#1.jpg") &&
               found.contains(pics + "/UPPER.PNG"),
           "found: %s", qPrintable(found.join(" | ")));
  BM_CHECK(s.findPictures(1).size() == 1, "limit");
  // a picture that nothing uses any more is removed on the next start; the one in use stays
  BM_CHECK(s.setBackgroundImage(pics + "/a b.png")["ok"].toBool(), "first picture");
  const QString first = s.look()["bgImage"].toString();
  img.fill(QColor("#40c070"));
  img.save(pics + "/second.png");
  BM_CHECK(s.setBackgroundImage(pics + "/second.png")["ok"].toBool(), "second picture");
  s.apply();
  const QString second = s.look()["bgImage"].toString();
  const QString dir = ThemeStore::dataDir() + "/backgrounds/";
  BM_CHECK(first != second && QFile::exists(dir + first) && QFile::exists(dir + second), "both copied");
  ThemeStore again;
  again.init();
  BM_CHECK(!QFile::exists(dir + first) && QFile::exists(dir + second), "unused copy cleaned up, used one kept");
  BM_CHECK(again.look()["bgImage"] == second, "the applied picture comes back");
  again.restoreDefaults();
  again.apply();
  QFile::remove(tmp + "/config/user-dirs.dirs");
}

BM_TEST(contrast_math) {
  BM_CHECK(std::fabs(ThemeStore::contrast("#000000", "#ffffff") - 21.0) < 0.01, "black on white");
  BM_CHECK(std::fabs(ThemeStore::contrast("#777777", "#777777") - 1.0) < 0.01, "same");
  ThemeStore s;
  s.init();
  BM_CHECK(s.issues().isEmpty(), "the default look reads well: %s", qPrintable(s.issues().join(" | ")));
  s.loadTheme("licorice");
  BM_CHECK(s.issues().isEmpty(), "so does Licorice: %s", qPrintable(s.issues().join(" | ")));
  for (const char* id : {"vanilla-cream", "bubblegum"}) {
    s.loadTheme(id);
    BM_CHECK(s.issues().isEmpty(), "%s: %s", id, qPrintable(s.issues().join(" | ")));
  }
  s.setNow("text", "#fff0f6");
  BM_CHECK(s.issues().join(' ').contains("Text on cards"), "light text on light cards is flagged");
  s.restoreDefaults();
}

BM_TEST(migrates_older_settings) {
  QFile::remove(ThemeStore::lookPath());
  ThemeStore s;
  s.init({{"theme", "rose"}, {"translucent", false}, {"decorations", false}, {"motion", "reduced"}, {"sliderSize", "bold"}});
  BM_CHECK(s.currentTheme() == "bubblegum", "rose -> Bubblegum");
  BM_CHECK(token(s, "windowOpacity").toInt() == 100 && !token(s, "decorations").toBool()
           && token(s, "motion") == "reduced" && token(s, "sliderSize") == "bold", "kept");
}

BM_TEST(looks_from_before_the_rename) {
  // look.json and theme files written under the old name still load
  auto oldLook = [](const QString& theme, const QString& text) {
    QJsonObject look{{"format", "cherry-theme"}, {"version", 1},
                     {"colors", QJsonObject{{"text", text}, {"bg", "#fde2ed"}, {"panel", "#fff8fb"}, {"hot", "#ee82ad"}}},
                     {"type", QJsonObject{{"bodySize", 15}}}};
    writeJson(ThemeStore::lookPath(), QJsonObject{{"format", "cherry-look"}, {"version", 1}, {"theme", theme},
                                                  {"light", theme}, {"dark", "cherry-dark"}, {"look", look}});
  };
  oldLook("cherry-blush", "#4b1f3e");
  ThemeStore a;
  a.init();
  BM_CHECK(a.currentTheme() == "candy-pink", "old id becomes Candy Pink, got %s", qPrintable(a.currentTheme()));
  BM_CHECK(token(a, "text").value<QColor>() == QColor("#231a20") && token(a, "panel").value<QColor>() == QColor("#ffffff"),
           "the old built-in colours move to the new palette");
  BM_CHECK(token(a, "bodySize").toInt() == 15, "other settings are kept");
  a.setMode("dark");
  BM_CHECK(a.currentTheme() == "licorice", "the old dark theme id becomes Licorice");
  oldLook("cherry-blush", "#102030");
  ThemeStore b;
  b.init();
  BM_CHECK(b.currentTheme() == "candy-pink" && token(b, "text").value<QColor>() == QColor("#102030") &&
               token(b, "panel").value<QColor>() == QColor("#fff8fb"),
           "colours someone changed stay theirs");
  bool ok = false;
  ThemeStore::validate(QJsonObject{{"format", "cherry-theme"}, {"version", 1}}, nullptr, &ok);
  BM_CHECK(ok, "an old theme file can be imported");
  QFile::remove(ThemeStore::lookPath());
}

int main(int argc, char** argv) {
  QTemporaryDir dir;
  tmp = dir.path();
  qputenv("XDG_CONFIG_HOME", (tmp + "/config").toUtf8());
  qputenv("XDG_DATA_HOME", (tmp + "/data").toUtf8());
  qputenv("XDG_CACHE_HOME", (tmp + "/cache").toUtf8());
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QGuiApplication app(argc, argv);
  QFontDatabase::addApplicationFont(QStringLiteral(BM_SOURCE_DIR "/assets/fonts/Rubik-Regular.ttf"));
  return bmtest::runAll();
}
