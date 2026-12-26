// SPDX-License-Identifier: GPL-3.0-or-later
#include "theme_store.h"

#include <QColor>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlPropertyMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThreadPool>
#include <QtMath>

#include <algorithm>
#include <cmath>

#include "core/session.h"

namespace {

// ---- the tokens ------------------------------------------------------------------
// kind: c colour, f font family, i number, e choice, b on/off, p picture file
struct Spec {
  const char* key;
  const char* group;
  char kind;
  const char* def;      // Candy Pink, SweetCandy's own theme
  double min = 0, max = 0;
  const char* options = "";   // e: "a|b|c"
  const char* link = "";      // "" in the look means "same as this token"
};

const Spec kSpecs[] = {
    // surfaces
    {"bgTop", "colors", 'c', "#fff1f6"},
    {"bg", "colors", 'c', "#fde4ee"},
    {"panel", "colors", 'c', "#ffffff"},
    {"panelHi", "colors", 'c', "#fff5f9"},
    {"raised", "colors", 'c', "#ffedf4"},      // hover
    {"pressed", "colors", 'c', "#fddfea"},     // pressed / active
    {"well", "colors", 'c', "#fdedf3"},
    {"trackBg", "colors", 'c', "#fadbe7"},
    {"line", "colors", 'c', "#f2c9da"},
    {"lineSoft", "colors", 'c', "#f8e0ea"},
    {"focus", "colors", 'c', "", 0, 0, "", "hot"},
    {"shadow", "colors", 'c', "#9a4a6c"},
    // accents
    {"pink", "colors", 'c', "#ffb9d2"},
    {"baby", "colors", 'c', "#ffe3ee"},
    {"hot", "colors", 'c', "#f27fab"},
    {"lavender", "colors", 'c', "#f1cbdd"},
    {"lilac", "colors", 'c', "#c0548a"},
    {"rose", "colors", 'c', "#d1386f"},
    // text: soft black, warm like the pinks
    {"plum", "colors", 'c', "#1f181c"},
    {"text", "colors", 'c', "#231a20"},
    {"textSoft", "colors", 'c', "#463840"},
    {"textDim", "colors", 'c', "#6a5560"},
    {"textFaint", "colors", 'c', "#94808a"},
    {"roseText", "colors", 'c', "#b0305e"},
    {"lilacText", "colors", 'c', "#9a4373"},
    {"onAccent", "colors", 'c', "#231a20"},
    {"onStrong", "colors", 'c', "#ffffff"},
    {"icon", "colors", 'c', "#2b2127"},          // line icons
    // controls and meters
    {"buttonBg", "colors", 'c', "", 0, 0, "", "panel"},
    {"buttonText", "colors", 'c', "", 0, 0, "", "text"},
    {"thumb", "colors", 'c', "#ffffff"},
    {"sliderFill", "colors", 'c', "", 0, 0, "", "hot"},
    {"meterLow", "colors", 'c', "", 0, 0, "", "baby"},
    {"meterMid", "colors", 'c', "", 0, 0, "", "pink"},
    {"meterHigh", "colors", 'c', "", 0, 0, "", "hot"},
    {"meterClip", "colors", 'c', "", 0, 0, "", "rose"},

    // frames
    {"frame", "frame", 'e', "line", 0, 0, "none|line|double|stitched|pearls|lace|ribbon|glow"},
    {"frameColor", "frame", 'c', "", 0, 0, "", "line"},
    {"frameWidth", "frame", 'i', "1", 1, 5},              // of the ornaments; a plain line follows `border`
    {"frameOn", "frame", 'e', "all", 0, 0, "all|main"},
    {"windowFrame", "frame", 'b', "false"},

    // typography
    {"bodyFamily", "type", 'f', "Rubik"},
    {"bodySize", "type", 'i', "13", 10, 18},
    {"bodyWeight", "type", 'e', "400", 0, 0, "300|400|500|600|700"},
    {"headingFamily", "type", 'f', "", 0, 0, "", "bodyFamily"},
    {"headingWeight", "type", 'e', "600", 0, 0, "400|500|600|700|800"},
    {"headingScale", "type", 'i', "100", 80, 140},
    {"buttonFamily", "type", 'f', "", 0, 0, "", "bodyFamily"},
    {"buttonSize", "type", 'i', "12", 10, 16},
    {"buttonWeight", "type", 'e', "600", 0, 0, "400|500|600|700"},
    {"labelFamily", "type", 'f', "", 0, 0, "", "bodyFamily"},
    {"labelSize", "type", 'i', "12", 10, 16},
    {"labelWeight", "type", 'e', "400", 0, 0, "300|400|500|600"},

    // shape and controls
    {"radius", "ui", 'i', "12", 0, 24},
    {"border", "ui", 'i', "1", 0, 3},
    {"shadowStrength", "ui", 'i', "100", 0, 200},
    {"density", "ui", 'e', "regular", 0, 0, "compact|regular|comfortable"},
    {"controlSize", "ui", 'e', "regular", 0, 0, "small|regular|large"},
    {"buttonStyle", "ui", 'e', "soft", 0, 0, "soft|filled|outline"},
    {"sliderSize", "ui", 'e', "regular", 0, 0, "slim|regular|bold"},
    {"sliderStyle", "ui", 'e', "solid", 0, 0, "solid|gradient"},
    {"meterStyle", "ui", 'e', "gradient", 0, 0, "gradient|solid"},
    {"disabledOpacity", "ui", 'i', "50", 25, 80},

    // layout
    {"sidebarWidth", "layout", 'i', "196", 168, 300},
    {"contentMaxWidth", "layout", 'i', "0", 0, 2400},     // 0: as wide as the window
    {"cardMinWidth", "layout", 'i', "340", 260, 520},     // pages put as many columns side by side as fit

    {"sidebar", "layout", 'e', "full", 0, 0, "full|icons"},

    // effects
    {"windowOpacity", "effects", 'i', "97", 70, 100},
    {"panelOpacity", "effects", 'i', "100", 60, 100},
    {"decorations", "effects", 'b', "true"},
    {"wash", "effects", 'b', "true"},
    {"motion", "effects", 'e', "full", 0, 0, "full|reduced|off"},
    {"speed", "effects", 'i', "100", 50, 200},

    // background
    {"bgMode", "background", 'e', "theme", 0, 0, "theme|solid|gradient|pattern|image"},
    {"bgColor", "background", 'c', "", 0, 0, "", "bg"},
    {"bgColor2", "background", 'c', "", 0, 0, "", "bgTop"},
    {"bgDirection", "background", 'e', "vertical", 0, 0, "vertical|horizontal|diagonal"},
    {"pattern", "background", 'e', "hearts", 0, 0, "hearts|dots|gingham|stripes|candies"},
    {"patternStrength", "background", 'i', "35", 5, 100},
    {"bgImage", "background", 'p', ""},
    {"bgFill", "background", 'e', "cover", 0, 0, "cover|fit|stretch|tile|center"},
    {"bgAlign", "background", 'e', "center", 0, 0, "center|top|bottom|left|right"},
    {"bgOpacity", "background", 'i', "100", 0, 100},
    {"bgBlur", "background", 'i', "0", 0, 40},
    {"bgScrim", "background", 'i', "25", 0, 80},
};

const Spec* specFor(const QString& key) {
  for (const auto& s : kSpecs)
    if (key == QLatin1String(s.key)) return &s;
  return nullptr;
}

QStringList optionsOf(const Spec& s) { return QString::fromLatin1(s.options).split('|', Qt::SkipEmptyParts); }

QVariant defaultOf(const Spec& s) {
  switch (s.kind) {
    case 'i': return QString::fromLatin1(s.def).toInt();
    case 'b': return QLatin1String(s.def) == QLatin1String("true");
    case 'e': {
      bool num = false;
      const int n = QString::fromLatin1(s.def).toInt(&num);
      return num ? QVariant(n) : QVariant(QString::fromLatin1(s.def));
    }
    default: return QString::fromLatin1(s.def);
  }
}

const QRegularExpression& pictureName() {
  static const QRegularExpression re(QStringLiteral("^[0-9a-f]{40}\\.(png|jpg|jpeg|webp|bmp|gif)$"));
  return re;
}

// Checks one value; returns the value to store, or an invalid QVariant.
QVariant check(const Spec& s, const QVariant& v) {
  switch (s.kind) {
    case 'c': {
      const QString str = v.toString().trimmed();
      if (str.isEmpty() && *s.link) return QString();
      if (str.size() > 32) return {};
      const QColor c = QColor::fromString(str);
      if (!c.isValid()) return {};
      return c.alpha() == 255 ? c.name(QColor::HexRgb) : c.name(QColor::HexArgb);
    }
    case 'f': {
      const QString str = v.toString().trimmed();
      if (str.isEmpty()) return *s.link ? QVariant(QString()) : QVariant();
      if (str.size() > 100) return {};
      for (const QChar ch : str)
        if (ch.category() == QChar::Other_Control) return {};
      return str;
    }
    case 'i': {
      bool ok = false;
      const double d = v.toDouble(&ok);
      if (!ok || !std::isfinite(d)) return {};
      return int(std::lround(std::clamp(d, s.min, s.max)));
    }
    case 'e': {
      const QString str = v.toString();
      if (!optionsOf(s).contains(str)) return {};
      bool num = false;
      const int n = str.toInt(&num);   // font weights are numbers
      return num ? QVariant(n) : QVariant(str);
    }
    case 'b':
      if (v.typeId() == QMetaType::Bool) return v.toBool();
      if (v.toString() == QLatin1String("true")) return true;
      if (v.toString() == QLatin1String("false")) return false;
      return {};
    case 'p': {
      const QString str = v.toString();
      if (str.isEmpty() || pictureName().match(str).hasMatch()) return str;
      return {};
    }
  }
  return {};
}

// ---- the built-in themes (only what differs from Candy Pink)
struct Builtin {
  const char* id;
  const char* name;
  std::initializer_list<std::pair<const char*, const char*>> colors;
};

const Builtin kBuiltins[] = {
    {"candy-pink", "Candy Pink", {}},
    {"vanilla-cream", "Vanilla Cream",
     {{"bgTop", "#fffaf7"}, {"bg", "#fbf1ee"}, {"panelHi", "#fffaf8"}, {"raised", "#fbf0f1"}, {"pressed", "#f8e4e8"},
      {"well", "#faf0ef"}, {"trackBg", "#f4e2e4"}, {"line", "#ecd5d8"}, {"lineSoft", "#f5e8e9"},
      {"pink", "#f9c8d8"}, {"baby", "#fdecf1"}, {"hot", "#ea8fb2"}, {"lavender", "#efd6e0"}}},
    {"bubblegum", "Bubblegum",
     {{"bgTop", "#ffe3ef"}, {"bg", "#fcd1e3"}, {"panel", "#fffafc"}, {"panelHi", "#ffeef5"}, {"raised", "#ffe2ee"},
      {"pressed", "#fbcfe1"}, {"well", "#fbdbe8"}, {"trackBg", "#f6c4d9"}, {"line", "#eeadc8"}, {"lineSoft", "#f6cadc"},
      {"pink", "#ffa8ca"}, {"baby", "#ffd8e8"}, {"hot", "#ec6ca0"}, {"lavender", "#eab1cf"}}},
    {"licorice", "Licorice",
     {{"bgTop", "#1d181b"}, {"bg", "#131012"}, {"panel", "#211b1f"}, {"panelHi", "#2a2227"}, {"raised", "#322930"},
      {"pressed", "#3c3139"}, {"well", "#191417"}, {"trackBg", "#3a2f36"}, {"line", "#4a3c45"}, {"lineSoft", "#352b32"},
      {"shadow", "#000000"}, {"pink", "#f5a3c3"}, {"baby", "#3e2a36"}, {"hot", "#ff8dba"}, {"lavender", "#62445a"},
      {"lilac", "#e48dbf"}, {"rose", "#ff6b98"}, {"plum", "#ffe6f0"}, {"text", "#fbf1f5"}, {"textSoft", "#ecd5e0"},
      {"textDim", "#cbb1bd"}, {"textFaint", "#9e8793"}, {"roseText", "#ffa3c8"}, {"lilacText", "#efb3d5"},
      {"onAccent", "#1a1216"}, {"onStrong", "#1a1216"}, {"thumb", "#fbeef4"}, {"icon", "#f6bcd4"}}},
};

// ---- looks and themes saved before the app was called SweetCandy ----------------
// Same files, older names: the format strings and the four built-in theme ids.
// A look that still has an old built-in theme's own colours gets the new
// palette of the theme that replaced it; colours someone chose stay theirs.
const char* const kOldThemeFormat = "cherry-theme";
const char* const kOldLookFormat = "cherry-look";
struct OldTheme {
  const char* oldId;
  const char* newId;
  const char* text;   // the old theme's own text, background, card and accent colours
  const char* bg;
  const char* panel;
  const char* hot;
};
const OldTheme kOldThemes[] = {
    {"cherry-blush", "candy-pink", "#4b1f3e", "#fde2ed", "#fff8fb", "#ee82ad"},
    {"cherry-cream", "vanilla-cream", "#4b1f3e", "#fdeef3", "#fffcfd", "#ec8fb2"},
    {"cherry-rose", "bubblegum", "#4b1f3e", "#fad5e4", "#fff4f8", "#e5709f"},
    {"cherry-dark", "licorice", "#f9e8f1", "#1e1019", "#2e1a27", "#ff86b5"},
};
const OldTheme* oldTheme(const QString& id) {
  for (const auto& t : kOldThemes)
    if (id == QLatin1String(t.oldId)) return &t;
  return nullptr;
}
QString renamedTheme(const QString& id) {
  const OldTheme* t = oldTheme(id);
  return t ? QString::fromLatin1(t->newId) : id;
}

double luminance(const QColor& c) {
  auto ch = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
  return 0.2126 * ch(c.redF()) + 0.7152 * ch(c.greenF()) + 0.0722 * ch(c.blueF());
}

QColor mix(const QColor& a, const QColor& b, double t) {   // t = share of b
  return QColor::fromRgbF(float(a.redF() * (1 - t) + b.redF() * t), float(a.greenF() * (1 - t) + b.greenF() * t),
                          float(a.blueF() * (1 - t) + b.blueF() * t));
}

// Three box blurs approximate a Gaussian. Works in place on RGB32/ARGB32.
void boxBlur(QImage& img, int r) {
  if (r < 1) return;
  const int w = img.width(), h = img.height();
  std::vector<uint32_t> tmp(size_t(std::max(w, h)));
  auto pass = [&](bool horizontal) {
    const int n = horizontal ? w : h, lines = horizontal ? h : w;
    for (int l = 0; l < lines; ++l) {
      auto px = [&](int i) -> uint32_t& {
        return horizontal ? reinterpret_cast<uint32_t*>(img.scanLine(l))[i]
                          : reinterpret_cast<uint32_t*>(img.scanLine(i))[l];
      };
      int sa = 0, sr = 0, sg = 0, sb = 0;
      const int win = 2 * r + 1;
      for (int i = -r; i <= r; ++i) {
        const uint32_t p = px(std::clamp(i, 0, n - 1));
        sa += p >> 24; sr += (p >> 16) & 255; sg += (p >> 8) & 255; sb += p & 255;
      }
      for (int i = 0; i < n; ++i) {
        tmp[size_t(i)] = (uint32_t(sa / win) << 24) | (uint32_t(sr / win) << 16) | (uint32_t(sg / win) << 8) | uint32_t(sb / win);
        const uint32_t out = px(std::clamp(i - r, 0, n - 1)), in = px(std::clamp(i + r + 1, 0, n - 1));
        sa += int(in >> 24) - int(out >> 24);
        sr += int((in >> 16) & 255) - int((out >> 16) & 255);
        sg += int((in >> 8) & 255) - int((out >> 8) & 255);
        sb += int(in & 255) - int(out & 255);
      }
      for (int i = 0; i < n; ++i) px(i) = tmp[size_t(i)];
    }
  };
  for (int k = 0; k < 3; ++k) { pass(true); pass(false); }
}

double ratioOf(const QColor& a, const QColor& b) {
  const double x = luminance(a), y = luminance(b);
  return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

QString slug(const QString& name) {
  QString s;
  for (const QChar ch : name.toLower()) {
    if (ch.isLetterOrNumber() && ch.unicode() < 128) s += ch;
    else if (!s.endsWith('-')) s += '-';
  }
  while (s.endsWith('-')) s.chop(1);
  while (s.startsWith('-')) s.remove(0, 1);
  return s.left(40).isEmpty() ? QStringLiteral("theme") : s.left(40);
}

QString cleanName(const QString& name) {
  QString n = name.simplified();
  n.remove(QRegularExpression(QStringLiteral("[\\x00-\\x1f]")));
  return n.left(60);
}

const QStringList kPictureTypes = {"png", "jpg", "jpeg", "webp", "bmp", "gif"};
constexpr qint64 kMaxPicture = 64ll << 20, kMaxFont = 25ll << 20, kMaxThemeFile = 16ll << 20, kMaxEmbed = 8ll << 20;

}  // namespace

// ---- the portal's filter list: a(sa(us))
struct PortalRule { uint type; QString pattern; };
struct PortalFilter { QString name; QList<PortalRule> rules; };
Q_DECLARE_METATYPE(PortalRule)
Q_DECLARE_METATYPE(PortalFilter)
QDBusArgument& operator<<(QDBusArgument& a, const PortalRule& r) { a.beginStructure(); a << r.type << r.pattern; a.endStructure(); return a; }
const QDBusArgument& operator>>(const QDBusArgument& a, PortalRule& r) { a.beginStructure(); a >> r.type >> r.pattern; a.endStructure(); return a; }
QDBusArgument& operator<<(QDBusArgument& a, const PortalFilter& f) { a.beginStructure(); a << f.name << f.rules; a.endStructure(); return a; }
const QDBusArgument& operator>>(const QDBusArgument& a, PortalFilter& f) { a.beginStructure(); a >> f.name >> f.rules; a.endStructure(); return a; }

// =====================================================================================

ThemeStore::ThemeStore(QObject* parent) : QObject(parent), tokens_(new QQmlPropertyMap(this)) {
  draft_ = applied_ = committed_ = defaults();
  base_ = appliedBase_ = committedBase_ = QStringLiteral("candy-pink");
  bgTimer_.setSingleShot(true);
  bgTimer_.setInterval(120);
  connect(&bgTimer_, &QTimer::timeout, this, &ThemeStore::processBackground);
  publish();
}

ThemeStore::~ThemeStore() = default;

QObject* ThemeStore::tokens() const { return tokens_; }

QString ThemeStore::themesDir() { return QString::fromStdString(bm::configDir()) + QStringLiteral("/themes"); }
QString ThemeStore::lookPath() { return QString::fromStdString(bm::configDir()) + QStringLiteral("/look.json"); }
QString ThemeStore::dataDir() {
  return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/bunnymix");
}

QVariantMap ThemeStore::defaults() {
  QVariantMap m;
  for (const auto& s : kSpecs) m.insert(QString::fromLatin1(s.key), defaultOf(s));
  return m;
}

QStringList ThemeStore::keys() {
  QStringList k;
  for (const auto& s : kSpecs) k << QString::fromLatin1(s.key);
  return k;
}

QVariantMap ThemeStore::spec(const QString& key) const {
  const Spec* s = specFor(key);
  if (!s) return {};
  return {{"kind", QString(QChar::fromLatin1(s->kind))}, {"group", QString::fromLatin1(s->group)},
          {"min", s->min}, {"max", s->max}, {"options", optionsOf(*s)}, {"def", defaultOf(*s)},
          {"link", QString::fromLatin1(s->link)}};
}

QVariantMap ThemeStore::validate(const QJsonObject& doc, QStringList* problems, bool* ok) {
  QVariantMap out = defaults();
  const QString format = doc.value(QStringLiteral("format")).toString();
  const bool isTheme = format == QLatin1String("sweetcandy-theme") || format == QLatin1String(kOldThemeFormat);
  if (ok) *ok = isTheme;
  if (!isTheme) {
    if (problems) *problems << QStringLiteral("This is not a SweetCandy theme file.");
    return out;
  }
  const int version = doc.value(QStringLiteral("version")).toInt(0);
  if (version < 1) {
    if (ok) *ok = false;
    if (problems) *problems << QStringLiteral("The theme file has no version.");
    return out;
  }
  if (version > 1 && problems)
    *problems << QStringLiteral("This theme was made by a newer SweetCandy; settings this version doesn't know are skipped.");
  for (const char* group : {"colors", "frame", "type", "ui", "layout", "effects", "background"}) {
    const QJsonObject g = doc.value(QLatin1String(group)).toObject();
    for (auto it = g.begin(); it != g.end(); ++it) {
      const Spec* s = specFor(it.key());
      if (!s || QLatin1String(s->group) != QLatin1String(group)) {
        if (version == 1 && problems) *problems << QStringLiteral("Unknown setting “%1” skipped.").arg(it.key().left(40));
        continue;
      }
      const QVariant v = check(*s, it.value().toVariant());
      if (!v.isValid()) {
        if (problems) *problems << QStringLiteral("“%1” has a value SweetCandy can't use; the default is used.").arg(it.key());
        continue;
      }
      out.insert(it.key(), v);
    }
  }
  return out;
}

QJsonObject ThemeStore::toDocument(const QVariantMap& look, const QString& name) {
  QJsonObject doc{{"format", "sweetcandy-theme"}, {"version", 1}, {"name", name}};
  QHash<QString, QJsonObject> groups;
  for (const auto& s : kSpecs) {
    const QString k = QString::fromLatin1(s.key);
    groups[QString::fromLatin1(s.group)].insert(k, QJsonValue::fromVariant(look.value(k, defaultOf(s))));
  }
  for (auto it = groups.begin(); it != groups.end(); ++it) doc.insert(it.key(), it.value());
  const QColor bg = QColor::fromString(look.value(QStringLiteral("bg")).toString());
  doc.insert(QStringLiteral("base"), luminance(bg) < 0.25 ? "dark" : "light");
  return doc;
}

// ---- start --------------------------------------------------------------------------

void ThemeStore::init(const QVariantMap& prefs) {
  qDBusRegisterMetaType<PortalRule>();
  qDBusRegisterMetaType<QList<PortalRule>>();
  qDBusRegisterMetaType<PortalFilter>();
  qDBusRegisterMetaType<QList<PortalFilter>>();
  loadFonts();
  loadThemes();

  QFile f(lookPath());
  bool loaded = false;
  if (f.open(QIODevice::ReadOnly) && f.size() < kMaxThemeFile) {
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const QString format = o.value(QStringLiteral("format")).toString();
    const bool older = format == QLatin1String(kOldLookFormat);
    if (format == QLatin1String("sweetcandy-look") || older) {
      QStringList problems;
      bool ok = false;
      const QJsonObject saved = o.value(QStringLiteral("look")).toObject();
      const QVariantMap look = validate(saved, &problems, &ok);
      if (ok) {
        applied_ = look;
        const QString oldBase = o.value(QStringLiteral("theme")).toString();
        appliedBase_ = renamedTheme(oldBase);
        if (!find(appliedBase_)) appliedBase_ = QStringLiteral("candy-pink");
        if (const OldTheme* t = older ? oldTheme(oldBase) : nullptr) {
          const QJsonObject c = saved.value(QStringLiteral("colors")).toObject();
          auto is = [&c](const char* k, const char* v) { return c.value(QLatin1String(k)).toString() == QLatin1String(v); };
          if (is("text", t->text) && is("bg", t->bg) && is("panel", t->panel) && is("hot", t->hot)) {
            const QVariantMap fresh = find(appliedBase_)->look;
            for (const auto& sp : kSpecs)
              if (sp.kind == 'c' && QLatin1String(sp.group) == QLatin1String("colors"))
                applied_[QLatin1String(sp.key)] = fresh.value(QLatin1String(sp.key));
          }
        }
        const QString l = renamedTheme(o.value(QStringLiteral("light")).toString()),
                      d = renamedTheme(o.value(QStringLiteral("dark")).toString());
        if (find(l)) lightTheme_ = l;
        if (find(d)) darkTheme_ = d;
        loaded = true;
      }
    }
  }
  if (!loaded) {   // first start with this SweetCandy: keep the look the older settings gave
    const QString old = prefs.value(QStringLiteral("theme")).toString();
    appliedBase_ = old == QLatin1String("sakura") ? QStringLiteral("vanilla-cream")
                 : old == QLatin1String("rose")   ? QStringLiteral("bubblegum")
                                                  : QStringLiteral("candy-pink");
    applied_ = find(appliedBase_)->look;
    if (prefs.contains(QStringLiteral("translucent")) && !prefs.value(QStringLiteral("translucent")).toBool())
      applied_[QStringLiteral("windowOpacity")] = 100;
    if (prefs.contains(QStringLiteral("decorations")))
      applied_[QStringLiteral("decorations")] = prefs.value(QStringLiteral("decorations")).toBool();
    for (const char* k : {"motion", "sliderSize"}) {
      const Spec* s = specFor(QLatin1String(k));
      const QVariant v = check(*s, prefs.value(QLatin1String(k)));
      if (v.isValid()) applied_[QLatin1String(k)] = v;
    }
  }
  draft_ = committed_ = applied_;
  base_ = committedBase_ = appliedBase_;
  undo_.clear();
  redo_.clear();
  prunePictures();   // pictures tried once and never kept
  changed();
}

// The colour, moved towards black or white until it can be read on `paper`.
static QColor readable(QColor c, const QColor& paper, double ratio) {
  const QColor to = ratioOf(paper, Qt::black) > ratioOf(paper, Qt::white) ? Qt::black : Qt::white;
  for (int i = 0; i < 40 && ratioOf(c, paper) < ratio; ++i) c = mix(c, to, 0.06);
  return ratioOf(c, paper) < ratio ? to : c;
}

QVariantMap ThemeStore::palette(const QColor& accent, const QColor& paper, const QColor& window, bool dark) {
  const QColor ink = dark ? mix(QColor("#ffffff"), accent, 0.06) : mix(QColor("#1c1519"), accent, 0.04);
  const auto tint = [&](double t) { return mix(paper, accent, t); };
  const auto text = [&](double fade, double ratio) { return readable(mix(ink, mix(paper, accent, 0.35), fade), tint(dark ? 0.12 : 0.10), ratio); };
  const QColor hot = dark ? readable(accent, paper, 5) : accent, pink = dark ? mix(accent, Qt::white, 0.12) : mix(accent, Qt::white, 0.46);
  const QColor onPink = ratioOf(ink, pink) >= 4.5 ? ink : readable(dark ? QColor("#1a1216") : ink, pink, 7);
  const QColor lilac = readable(mix(accent, QColor("#8a4fc0"), 0.35), paper, 3.2), rose = readable(QColor(dark ? "#ff6b98" : "#d1386f"), paper, 4.5);
  const QHash<QString, QColor> c = {
      {"bgTop", dark ? mix(window, Qt::white, 0.05) : mix(window, Qt::white, 0.45)}, {"bg", window}, {"panel", paper}, {"panelHi", tint(dark ? 0.06 : 0.07)},
      {"raised", tint(dark ? 0.10 : 0.14)}, {"pressed", tint(dark ? 0.17 : 0.25)}, {"well", dark ? mix(paper, Qt::black, 0.25) : tint(0.13)}, {"trackBg", tint(dark ? 0.18 : 0.27)},
      {"line", tint(dark ? 0.27 : 0.42)}, {"lineSoft", tint(dark ? 0.14 : 0.23)}, {"shadow", dark ? QColor(Qt::black) : mix(accent, Qt::black, 0.45)},
      {"pink", pink}, {"baby", tint(dark ? 0.20 : 0.22)}, {"hot", hot}, {"lavender", mix(paper, lilac, dark ? 0.35 : 0.3)}, {"lilac", lilac}, {"rose", rose},
      {"plum", ink}, {"text", ink}, {"textSoft", text(0.18, 7)}, {"textDim", text(0.42, 4.6)}, {"textFaint", text(0.6, 3.2)},
      {"roseText", readable(accent, tint(dark ? 0.2 : 0.27), 4.6)}, {"lilacText", readable(lilac, tint(dark ? 0.2 : 0.27), 4.6)}, {"onAccent", onPink}, {"onStrong", readable(paper, rose, 4.5)},
      {"icon", dark ? mix(accent, Qt::white, 0.4) : mix(ink, accent, 0.08)}, {"thumb", dark ? ink : QColor(Qt::white)}};
  QVariantMap m;
  for (auto it = c.begin(); it != c.end(); ++it) m[it.key()] = it.value().name();
  return m;
}

void ThemeStore::fromColor(const QColor& accent, bool dark) {
  if (!accent.isValid()) return;
  QVariantMap l = dark ? palette(accent, mix(QColor("#1d181b"), accent, 0.05), mix(QColor("#110e10"), accent, 0.04), true)
                       : palette(accent, mix(QColor("#ffffff"), accent, 0.015), mix(QColor("#ffffff"), accent, 0.2), false);
  for (const auto& s : kSpecs)
    if (s.kind == 'c' && *s.link) l[QString::fromLatin1(s.key)] = QString();   // the rest follows
  setMany(l);
}

void ThemeStore::loadFonts() {
  const QString dir = dataDir() + QStringLiteral("/fonts");
  for (const QFileInfo& fi : QDir(dir).entryInfoList({"*.ttf", "*.otf", "*.TTF", "*.OTF"}, QDir::Files)) {
    if (fontIds_.contains(fi.fileName())) continue;
    const int id = QFontDatabase::addApplicationFont(fi.absoluteFilePath());
    if (id >= 0) fontIds_.insert(fi.fileName(), id);
  }
  refreshFamilies();
}

void ThemeStore::refreshFamilies() {
  QStringList all;
  for (const QString& fam : QFontDatabase::families()) {
    if (fam.startsWith('.') || QFontDatabase::isPrivateFamily(fam)) continue;
    all << fam;
  }
  all.removeDuplicates();
  std::sort(all.begin(), all.end(), [](const QString& a, const QString& b) { return a.compare(b, Qt::CaseInsensitive) < 0; });
  families_ = all;
  familySet_ = QSet<QString>(all.begin(), all.end());
  emit fontsChanged();
}

QVariantList ThemeStore::importedFonts() const {
  QVariantList out;
  for (auto it = fontIds_.begin(); it != fontIds_.end(); ++it)
    out << QVariantMap{{"file", it.key()}, {"families", QFontDatabase::applicationFontFamilies(it.value())}};
  std::sort(out.begin(), out.end(), [](const QVariant& a, const QVariant& b) {
    return a.toMap().value("file").toString() < b.toMap().value("file").toString();
  });
  return out;
}

void ThemeStore::loadThemes() {
  themes_.clear();
  for (const auto& b : kBuiltins) {
    Theme t;
    t.id = QString::fromLatin1(b.id);
    t.name = QString::fromLatin1(b.name);
    t.builtin = true;
    t.look = defaults();
    for (const auto& [k, v] : b.colors) t.look[QLatin1String(k)] = QString::fromLatin1(v);
    themes_ << t;
  }
  struct Seed { const char *id, *name, *accent, *paper, *window; bool dark; const char* frame; };
  static const Seed seeds[] = {
      {"strawberry-milk", "Strawberry Milk", "#f0788f", "#fffbfa", "#ffe1e1", false, "stitched"},
      {"cotton-candy", "Cotton Candy", "#d983cf", "#fffcff", "#f3e2f8", false, "pearls"},
      {"sakura", "Sakura", "#e7859f", "#fffefe", "#f9e9ec", false, "lace"},
      {"ballet-ribbon", "Ballet Ribbon", "#dd8a9c", "#fffaf8", "#f6dfdc", false, "ribbon"},
      {"midnight-berry", "Midnight Berry", "#f07cc0", "#241a2c", "#150f1c", true, "glow"},
      {"cherry-cola", "Cherry Cola", "#ff7f96", "#2a191b", "#190d0f", true, "stitched"},
  };
  for (const auto& s : seeds) {
    Theme t;
    t.id = QString::fromLatin1(s.id);
    t.name = QString::fromLatin1(s.name);
    t.builtin = true;
    t.look = defaults();
    t.look.insert(palette(QColor(s.accent), QColor(s.paper), QColor(s.window), s.dark));
    t.look[QStringLiteral("frame")] = QString::fromLatin1(s.frame);
    t.look[QStringLiteral("frameColor")] = s.dark ? QString::fromLatin1(s.accent) : mix(QColor(s.accent), QColor(s.paper), 0.25).name();
    themes_ << t;
  }
  QVector<Theme> mine;
  for (const QFileInfo& fi : QDir(themesDir()).entryInfoList({"*.json"}, QDir::Files, QDir::Name)) {
    if (fi.size() > kMaxThemeFile) continue;
    QFile f(fi.absoluteFilePath());
    if (!f.open(QIODevice::ReadOnly)) continue;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    bool ok = false;
    Theme t;
    t.look = validate(o, nullptr, &ok);
    if (!ok) continue;
    t.id = fi.completeBaseName();
    if (find(t.id)) continue;   // a file named like a built-in theme
    t.name = cleanName(o.value(QStringLiteral("name")).toString());
    if (t.name.isEmpty()) t.name = t.id;
    t.file = fi.absoluteFilePath();
    mine << t;
  }
  std::sort(mine.begin(), mine.end(), [](const Theme& a, const Theme& b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
  themes_ += mine;
  emit themesChanged();
}

// ---- the draft ------------------------------------------------------------------------

QVariant ThemeStore::resolve(const QString& key, const QVariantMap& look) const {
  const Spec* s = specFor(key);
  if (!s) return {};
  QVariant v = look.value(key, defaultOf(*s));
  for (int hops = 0; hops < 4 && *s->link && v.toString().isEmpty(); ++hops) {   // automatic: follow the link
    const QString to = QString::fromLatin1(s->link);
    s = specFor(to);
    v = look.value(to, defaultOf(*s));
  }
  if (s->kind == 'f' && !familySet_.contains(v.toString())) return QStringLiteral("Rubik");
  return v;
}

QVariant ThemeStore::value(const QString& key) const { return resolve(key, draft_); }

void ThemeStore::publish() {
  for (const auto& s : kSpecs) {
    const QString k = QString::fromLatin1(s.key);
    QVariant v = resolve(k, draft_);
    if (s.kind == 'c') v = QColor::fromString(v.toString());
    if (tokens_->value(k) != v) tokens_->insert(k, v);
  }
}

void ThemeStore::changed() {
  publish();
  updateIssues();
  scheduleBackground();
  emit lookChanged();
  emit stateChanged();
}

bool ThemeStore::set(const QString& key, const QVariant& value) {
  const Spec* s = specFor(key);
  if (!s) return false;
  const QVariant v = check(*s, value);
  if (!v.isValid()) return false;
  if (draft_.value(key) == v) return true;
  draft_[key] = v;
  changed();
  return true;
}

bool ThemeStore::setNow(const QString& key, const QVariant& value) {
  const bool ok = set(key, value);
  commit();
  return ok;
}

void ThemeStore::setMany(const QVariantMap& values) {
  bool any = false;
  for (auto it = values.begin(); it != values.end(); ++it) {
    const Spec* s = specFor(it.key());
    if (!s) continue;
    const QVariant v = check(*s, it.value());
    if (!v.isValid() || draft_.value(it.key()) == v) continue;
    draft_[it.key()] = v;
    any = true;
  }
  if (any) changed();
  commit();
}

void ThemeStore::pushHistory() {
  undo_.push_back({committed_, committedBase_});
  if (undo_.size() > 100) undo_.pop_front();
  redo_.clear();
}

void ThemeStore::commit() {
  if (draft_ == committed_ && base_ == committedBase_) return;
  pushHistory();
  committed_ = draft_;
  committedBase_ = base_;
  emit stateChanged();
}

void ThemeStore::undo() {
  commit();   // a change still being dragged is a step of its own
  if (undo_.isEmpty()) return;
  redo_.push_back({draft_, base_});
  const Step s = undo_.takeLast();
  draft_ = committed_ = s.look;
  base_ = committedBase_ = s.base;
  changed();
}

void ThemeStore::redo() {
  if (redo_.isEmpty()) return;
  undo_.push_back({draft_, base_});
  const Step s = redo_.takeLast();
  draft_ = committed_ = s.look;
  base_ = committedBase_ = s.base;
  changed();
}

void ThemeStore::reset() {
  if (!dirty()) return;
  commit();
  draft_ = applied_;
  base_ = appliedBase_;
  changed();
  commit();
}

void ThemeStore::restoreDefaults() {
  commit();
  draft_ = find(QStringLiteral("candy-pink"))->look;
  base_ = QStringLiteral("candy-pink");
  changed();
  commit();
}

bool ThemeStore::writeLook() {
  QDir().mkpath(QString::fromStdString(bm::configDir()));
  QSaveFile f(lookPath());
  if (!f.open(QIODevice::WriteOnly)) return false;
  QJsonObject o{{"format", "sweetcandy-look"}, {"version", 1}, {"theme", appliedBase_},
                {"light", lightTheme_}, {"dark", darkTheme_}, {"look", toDocument(applied_, currentName())}};
  f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
  return f.commit();
}

bool ThemeStore::apply() {
  commit();
  applied_ = draft_;
  appliedBase_ = base_;
  if (const Theme* t = find(base_)) (mode() == QLatin1String("dark") ? darkTheme_ : lightTheme_) = t->id;
  const bool ok = writeLook();
  emit stateChanged();
  return ok;
}

QString ThemeStore::mode() const {
  const QColor bg = QColor::fromString(resolve(QStringLiteral("bg"), draft_).toString());
  return luminance(bg) < 0.25 ? QStringLiteral("dark") : QStringLiteral("light");
}

// ---- themes --------------------------------------------------------------------------

const ThemeStore::Theme* ThemeStore::find(const QString& id) const {
  for (const auto& t : themes_)
    if (t.id == id) return &t;
  return nullptr;
}

ThemeStore::Theme* ThemeStore::findMutable(const QString& id) {
  for (auto& t : themes_)
    if (t.id == id) return &t;
  return nullptr;
}

QString ThemeStore::currentName() const {
  const Theme* t = find(base_);
  return t ? t->name : QStringLiteral("Candy Pink");
}

bool ThemeStore::modified() const {
  const Theme* t = find(base_);
  return !t || t->look != draft_;
}

QVariantList ThemeStore::themes() const {
  QVariantList out;
  for (const auto& t : themes_) {
    const QColor bg = QColor::fromString(resolve(QStringLiteral("bg"), t.look).toString());
    out << QVariantMap{{"id", t.id}, {"name", t.name}, {"builtin", t.builtin},
                       {"base", luminance(bg) < 0.25 ? "dark" : "light"}};
  }
  return out;
}

QVariantMap ThemeStore::themeColors(const QString& id) const {
  const Theme* t = find(id);
  if (!t) return {};
  QVariantMap m{{"frame", t->look.value(QStringLiteral("frame"))}, {"frameColor", QColor::fromString(resolve(QStringLiteral("frameColor"), t->look).toString())}};
  for (const char* k : {"bgTop", "bg", "panel", "line", "lineSoft", "pink", "hot", "lavender", "trackBg", "text", "textDim", "baby"})
    m.insert(QLatin1String(k), QColor::fromString(resolve(QLatin1String(k), t->look).toString()));
  // the theme's background for the preview: two colours (top/start, bottom/end) or a picture
  const QString mode = t->look.value(QStringLiteral("bgMode")).toString();
  QColor a = m.value(QStringLiteral("bgTop")).value<QColor>(), b = m.value(QStringLiteral("bg")).value<QColor>();
  if (mode == QLatin1String("solid")) {
    a = b = QColor::fromString(resolve(QStringLiteral("bgColor"), t->look).toString());
  } else if (mode == QLatin1String("gradient") || mode == QLatin1String("pattern")) {
    a = QColor::fromString(resolve(QStringLiteral("bgColor2"), t->look).toString());
    b = QColor::fromString(resolve(QStringLiteral("bgColor"), t->look).toString());
  }
  m.insert(QStringLiteral("bgA"), a);
  m.insert(QStringLiteral("bgB"), b);
  m.insert(QStringLiteral("bgAcross"), (mode == QLatin1String("gradient") || mode == QLatin1String("pattern")) && t->look.value(QStringLiteral("bgDirection")).toString() != QLatin1String("vertical"));
  const QString pic = dataDir() + QStringLiteral("/backgrounds/") + t->look.value(QStringLiteral("bgImage")).toString();
  m.insert(QStringLiteral("picture"), mode == QLatin1String("image") && !t->look.value(QStringLiteral("bgImage")).toString().isEmpty() && QFile::exists(pic)
                                          ? QUrl::fromLocalFile(pic) : QUrl());
  return m;
}

void ThemeStore::loadTheme(const QString& id) {
  const Theme* t = find(id);
  if (!t) return;
  commit();
  draft_ = t->look;
  base_ = t->id;
  changed();
  commit();
}

void ThemeStore::setMode(const QString& m) {
  if (m == mode()) return;
  loadTheme(m == QLatin1String("dark") ? darkTheme_ : lightTheme_);
  if (mode() != m) loadTheme(m == QLatin1String("dark") ? QStringLiteral("licorice") : QStringLiteral("candy-pink"));
}

QString ThemeStore::uniqueName(const QString& name) const {
  QString n = cleanName(name);
  if (n.isEmpty()) n = QStringLiteral("My theme");
  auto taken = [&](const QString& x) {
    for (const auto& t : themes_)
      if (t.name.compare(x, Qt::CaseInsensitive) == 0) return true;
    return false;
  };
  if (!taken(n)) return n;
  for (int i = 2;; ++i)
    if (!taken(QStringLiteral("%1 %2").arg(n).arg(i))) return QStringLiteral("%1 %2").arg(n).arg(i);
}

QString ThemeStore::uniqueId(const QString& name) const {
  const QString sl = slug(name);
  const QString s = sl.startsWith(QLatin1String("my-")) ? sl : QStringLiteral("my-") + sl;
  if (!find(s) && !QFile::exists(themesDir() + '/' + s + ".json")) return s;
  for (int i = 2;; ++i) {
    const QString c = QStringLiteral("%1-%2").arg(s).arg(i);
    if (!find(c) && !QFile::exists(themesDir() + '/' + c + ".json")) return c;
  }
}

bool ThemeStore::writeTheme(const Theme& t) {
  if (t.builtin) return false;
  QDir().mkpath(themesDir());
  QSaveFile f(themesDir() + '/' + t.id + ".json");
  if (!f.open(QIODevice::WriteOnly)) return false;
  f.write(QJsonDocument(toDocument(t.look, t.name)).toJson(QJsonDocument::Indented));
  return f.commit();
}

QString ThemeStore::saveTheme(const QString& name) {
  Theme t;
  t.name = uniqueName(name);
  t.id = uniqueId(t.name);
  t.look = draft_;
  t.file = themesDir() + '/' + t.id + ".json";
  if (!writeTheme(t)) return {};
  themes_ << t;
  commit();
  base_ = t.id;   // the draft now is this theme, unchanged
  commit();
  loadThemes();
  emit stateChanged();
  return t.id;
}

bool ThemeStore::saveToCurrent() {
  Theme* t = findMutable(base_);
  if (!t || t->builtin) return false;
  t->look = draft_;
  const bool ok = writeTheme(*t);
  emit themesChanged();
  emit stateChanged();
  return ok;
}

bool ThemeStore::renameTheme(const QString& id, const QString& name) {
  Theme* t = findMutable(id);
  if (!t || t->builtin) return false;
  const QString n = cleanName(name);
  if (n.isEmpty()) return false;
  if (n.compare(t->name, Qt::CaseInsensitive) != 0) t->name = uniqueName(n);
  else t->name = n;
  const bool ok = writeTheme(*t);
  loadThemes();
  emit stateChanged();
  return ok;
}

QString ThemeStore::duplicateTheme(const QString& id) {
  const Theme* src = find(id);
  if (!src) return {};
  Theme t;
  t.name = uniqueName(src->name + QStringLiteral(" copy"));
  t.id = uniqueId(t.name);
  t.look = src->look;
  if (!writeTheme(t)) return {};
  loadThemes();
  return t.id;
}

bool ThemeStore::deleteTheme(const QString& id) {
  const Theme* t = find(id);
  if (!t || t->builtin) return false;
  if (!QFile::remove(t->file)) return false;
  if (lightTheme_ == id) lightTheme_ = QStringLiteral("candy-pink");
  if (darkTheme_ == id) darkTheme_ = QStringLiteral("licorice");
  loadThemes();
  // The look stays as it is; it is just no longer a saved theme.
  if (base_ == id) base_ = committedBase_ = QString();
  if (appliedBase_ == id) {
    appliedBase_ = QString();
    writeLook();
  }
  for (auto& s : undo_) if (s.base == id) s.base.clear();
  for (auto& s : redo_) if (s.base == id) s.base.clear();
  emit stateChanged();
  return true;
}

QVariantMap ThemeStore::importTheme(const QString& path) {
  auto fail = [](const QString& m) { return QVariantMap{{"ok", false}, {"message", m}}; };
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return fail(QStringLiteral("SweetCandy can't open that file."));
  if (f.size() > kMaxThemeFile) return fail(QStringLiteral("That file is too big to be a theme."));
  QJsonParseError err{};
  const QJsonDocument d = QJsonDocument::fromJson(f.readAll(), &err);
  if (err.error != QJsonParseError::NoError || !d.isObject()) return fail(QStringLiteral("That file isn't a SweetCandy theme (it isn't valid JSON)."));
  QStringList problems;
  bool ok = false;
  QVariantMap look = validate(d.object(), &problems, &ok);
  if (!ok) return fail(problems.value(0, QStringLiteral("That file isn't a SweetCandy theme.")));

  // a picture travels inside the file
  const QJsonObject bgGroup = d.object().value(QStringLiteral("background")).toObject();
  const QString data = bgGroup.value(QStringLiteral("imageData")).toString();
  if (!data.isEmpty()) {
    const QByteArray bytes = QByteArray::fromBase64(data.toLatin1());
    QImage probe;
    const QString ext = bgGroup.value(QStringLiteral("imageType")).toString().toLower();
    if (bytes.size() <= kMaxEmbed && kPictureTypes.contains(ext) && probe.loadFromData(bytes)) {
      const QString name = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex()) + '.' + ext;
      const QString dir = dataDir() + QStringLiteral("/backgrounds");
      QDir().mkpath(dir);
      QFile out(dir + '/' + name);
      if (out.exists() || (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size())) look[QStringLiteral("bgImage")] = name;
    } else {
      problems << QStringLiteral("The background picture in the theme couldn't be read; it is left out.");
      look[QStringLiteral("bgImage")] = QString();
    }
  }
  if (look.value(QStringLiteral("bgMode")) == QLatin1String("image") && look.value(QStringLiteral("bgImage")).toString().isEmpty())
    look[QStringLiteral("bgMode")] = QStringLiteral("theme");
  for (const char* k : {"bodyFamily", "headingFamily", "buttonFamily", "labelFamily"}) {
    const QString fam = look.value(QLatin1String(k)).toString();
    if (!fam.isEmpty() && !familySet_.contains(fam))
      problems << QStringLiteral("The font “%1” isn't installed; Rubik is used instead until you add it.").arg(fam);
  }

  Theme t;
  t.name = uniqueName(d.object().value(QStringLiteral("name")).toString());
  t.id = uniqueId(t.name);
  t.look = look;
  if (!writeTheme(t)) return fail(QStringLiteral("SweetCandy couldn't save the theme."));
  loadThemes();
  problems.removeDuplicates();
  return {{"ok", true}, {"id", t.id}, {"name", t.name},
          {"message", problems.isEmpty() ? QStringLiteral("“%1” was added to your themes.").arg(t.name) : problems.join(' ')}};
}

QVariantMap ThemeStore::exportTheme(const QString& id, const QString& path) {
  QVariantMap look;
  QString name;
  if (id.isEmpty()) {   // the look on screen
    look = draft_;
    name = modified() ? currentName() + QStringLiteral(" (edited)") : currentName();
  } else {
    const Theme* t = find(id);
    if (!t) return {{"ok", false}, {"message", QStringLiteral("That theme no longer exists.")}};
    look = t->look;
    name = t->name;
  }
  QJsonObject doc = toDocument(look, name);
  const QString pic = look.value(QStringLiteral("bgImage")).toString();
  QString note;
  if (!pic.isEmpty()) {
    QFile p(dataDir() + QStringLiteral("/backgrounds/") + pic);
    if (p.size() <= kMaxEmbed && p.open(QIODevice::ReadOnly)) {
      QJsonObject g = doc.value(QStringLiteral("background")).toObject();
      g.insert(QStringLiteral("imageData"), QString::fromLatin1(p.readAll().toBase64()));
      g.insert(QStringLiteral("imageType"), QFileInfo(pic).suffix());
      doc.insert(QStringLiteral("background"), g);
    } else {
      note = QStringLiteral(" The background picture is too big to go inside the file, so it is left out.");
    }
  }
  QString out = path;
  if (!out.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) out += QStringLiteral(".json");
  QSaveFile f(out);
  if (!f.open(QIODevice::WriteOnly)) return {{"ok", false}, {"message", QStringLiteral("SweetCandy can't write to that place.")}};
  f.write(QJsonDocument(doc).toJson(QJsonDocument::Indented));
  if (!f.commit()) return {{"ok", false}, {"message", QStringLiteral("SweetCandy couldn't save the file.")}};
  return {{"ok", true}, {"path", out}, {"message", QStringLiteral("Saved “%1”.").arg(QFileInfo(out).fileName()) + note}};
}

// ---- fonts and pictures ------------------------------------------------------------------

QVariantMap ThemeStore::importFont(const QString& path) {
  auto fail = [](const QString& m) { return QVariantMap{{"ok", false}, {"message", m}}; };
  const QFileInfo fi(path);
  const QString ext = fi.suffix().toLower();
  if (ext != QLatin1String("ttf") && ext != QLatin1String("otf")) return fail(QStringLiteral("SweetCandy can use .ttf and .otf font files."));
  if (!fi.isFile() || !fi.isReadable()) return fail(QStringLiteral("SweetCandy can't open that file."));
  if (fi.size() > kMaxFont) return fail(QStringLiteral("That font file is too big."));
  const QString dir = dataDir() + QStringLiteral("/fonts");
  QDir().mkpath(dir);
  QString name = fi.fileName();
  name.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._ -]")), QStringLiteral("_"));
  if (fontIds_.contains(name)) return fail(QStringLiteral("That font is already added."));
  const QString dest = dir + '/' + name;
  if (QFile::exists(dest) || !QFile::copy(path, dest)) return fail(QStringLiteral("SweetCandy couldn't copy the font."));
  const int id = QFontDatabase::addApplicationFont(dest);
  const QStringList fams = id >= 0 ? QFontDatabase::applicationFontFamilies(id) : QStringList();
  if (fams.isEmpty()) {
    if (id >= 0) QFontDatabase::removeApplicationFont(id);
    QFile::remove(dest);
    return fail(QStringLiteral("That file isn't a font SweetCandy can read."));
  }
  fontIds_.insert(name, id);
  refreshFamilies();
  changed();   // a missing font in the look may be here now
  return {{"ok", true}, {"families", fams}, {"message", QStringLiteral("Added %1.").arg(fams.join(QStringLiteral(", ")))}};
}

bool ThemeStore::removeFont(const QString& file) {
  if (!fontIds_.contains(file)) return false;
  QFontDatabase::removeApplicationFont(fontIds_.take(file));
  QFile::remove(dataDir() + QStringLiteral("/fonts/") + file);
  refreshFamilies();
  changed();
  return true;
}

QVariantMap ThemeStore::setBackgroundImage(const QString& path) {
  auto fail = [](const QString& m) { return QVariantMap{{"ok", false}, {"message", m}}; };
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return fail(QStringLiteral("SweetCandy can't open that file."));
  if (f.size() > kMaxPicture) return fail(QStringLiteral("That picture is too big (over 64 MB)."));
  QImageReader r(path);
  const QString fmt = QString::fromLatin1(r.format()).toLower();
  const QString ext = fmt == QLatin1String("jpeg") ? QStringLiteral("jpg") : fmt;
  if (!r.canRead() || !kPictureTypes.contains(ext)) return fail(QStringLiteral("That file isn't a picture SweetCandy can show (PNG, JPEG, WebP, BMP or GIF)."));
  const QSize sz = r.size();
  if (!sz.isValid() || sz.width() > 16384 || sz.height() > 16384) return fail(QStringLiteral("That picture is too large."));
  const QByteArray bytes = f.readAll();
  const QString name = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex()) + '.' + ext;
  const QString dir = dataDir() + QStringLiteral("/backgrounds");
  QDir().mkpath(dir);
  QFile out(dir + '/' + name);
  if (!out.exists() && !(out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size()))
    return fail(QStringLiteral("SweetCandy couldn't copy the picture."));
  setMany({{"bgImage", name}, {"bgMode", "image"}});
  return {{"ok", true}, {"message", QString()}};
}

void ThemeStore::scheduleBackground() {
  const QString pic = draft_.value(QStringLiteral("bgMode")) == QLatin1String("image") ? draft_.value(QStringLiteral("bgImage")).toString() : QString();
  const QString wanted = pic.isEmpty() ? QString() : pic + '|' + draft_.value(QStringLiteral("bgBlur")).toString();
  if (wanted == bgWanted_) return;
  bgWanted_ = wanted;
  if (wanted.isEmpty()) {
    bgTimer_.stop();
    bgBusy_ = false;
    bgAverage_.clear();
    if (!bgSource_.isEmpty()) bgSource_ = QUrl();
    emit backgroundChanged();
    updateIssues();
    return;
  }
  bgBusy_ = true;
  emit backgroundChanged();
  bgTimer_.start();   // a blur slider being dragged makes one picture, at the end
}

void ThemeStore::processBackground() {
  const QString wanted = bgWanted_;
  if (wanted.isEmpty()) return;
  const QString pic = wanted.section('|', 0, 0);
  const int blur = wanted.section('|', 1, 1).toInt();
  const QString src = dataDir() + QStringLiteral("/backgrounds/") + pic;
  const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/bunnymix/backgrounds");
  QPointer<ThemeStore> self(this);
  QThreadPool::globalInstance()->start([self, wanted, src, blur, cacheDir, pic] {
    QString path, average;
    QImageReader r(src);
    r.setAutoTransform(true);
    const QSize full = r.size();
    if (full.isValid()) {
      if (blur == 0) {
        path = src;
        QImageReader small(src);
        small.setScaledSize(full.scaled(32, 32, Qt::KeepAspectRatio));
        const QImage tiny = small.read().scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (!tiny.isNull()) average = QColor(tiny.pixel(0, 0)).name();
      } else {
        const QString out = cacheDir + '/' + QFileInfo(pic).completeBaseName() + QStringLiteral("-b%1.jpg").arg(blur);
        QImage img;
        if (QFile::exists(out)) {
          img = QImage(out);
          path = out;
        } else {
          // A blurred picture needs few pixels: decode it small, blur, keep it.
          const int longest = 1280;
          if (std::max(full.width(), full.height()) > longest) r.setScaledSize(full.scaled(longest, longest, Qt::KeepAspectRatio));
          img = r.read().convertToFormat(QImage::Format_RGB32);
          if (!img.isNull()) {
            boxBlur(img, std::max(1, int(std::lround(blur * img.width() / 1280.0))));
            QDir().mkpath(cacheDir);
            if (img.save(out, "JPG", 90)) path = out;
          }
        }
        if (!img.isNull()) average = QColor(img.scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).pixel(0, 0)).name();
      }
    }
    QMetaObject::invokeMethod(qApp, [self, wanted, path, average] {
      if (!self || self->bgWanted_ != wanted) return;   // something newer was asked for
      self->bgBusy_ = false;
      self->bgSource_ = path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
      self->bgAverage_ = path.isEmpty() ? QString() : average;
      emit self->backgroundChanged();
      self->updateIssues();
    }, Qt::QueuedConnection);
  });
}

// ---- readability ----------------------------------------------------------------------

double ThemeStore::contrast(const QString& a, const QString& b) {
  const double la = luminance(QColor::fromString(a)), lb = luminance(QColor::fromString(b));
  return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

void ThemeStore::updateIssues() {
  QStringList out;
  auto col = [&](const char* k) { return QColor::fromString(resolve(QLatin1String(k), draft_).toString()); };
  for (const char* k : {"bodyFamily", "headingFamily", "buttonFamily", "labelFamily"}) {
    const QString fam = draft_.value(QLatin1String(k)).toString();
    if (!fam.isEmpty() && !familySet_.contains(fam))
      out << QStringLiteral("The font “%1” isn't installed, so Rubik is used instead.").arg(fam);
  }
  out.removeDuplicates();
  // what the cards really look like: their colour over the window behind them
  QColor back = col("bg");
  const QString mode = draft_.value(QStringLiteral("bgMode")).toString();
  if (mode == QLatin1String("solid")) back = col("bgColor");
  else if (mode == QLatin1String("gradient") || mode == QLatin1String("pattern")) back = mix(col("bgColor"), col("bgColor2"), 0.5);
  else if (mode == QLatin1String("image")) {
    if (draft_.value(QStringLiteral("bgImage")).toString().isEmpty()) out << QStringLiteral("No background picture is chosen yet.");
    else if (!bgBusy_ && bgSource_.isEmpty()) out << QStringLiteral("The background picture can't be read, so the theme's colours are shown.");
    if (!bgAverage_.isEmpty()) {
      const double shown = draft_.value(QStringLiteral("bgOpacity")).toInt() / 100.0;
      back = mix(col("bg"), QColor::fromString(bgAverage_), shown);
      back = mix(back, col("bg"), draft_.value(QStringLiteral("bgScrim")).toInt() / 100.0);
    }
  }
  const QColor card = mix(back, col("panel"), draft_.value(QStringLiteral("panelOpacity")).toInt() / 100.0);
  auto check = [&](const QColor& fg, const QColor& bg, double need, const QString& what) {
    const double c = contrast(fg.name(), bg.name());
    if (c < need) out << QStringLiteral("Hard to read: %1 (contrast %2:1, aim for %3:1).").arg(what).arg(c, 0, 'f', 1).arg(need, 0, 'f', 1);
  };
  check(col("text"), card, 4.5, QStringLiteral("Text on cards"));
  check(col("textDim"), card, 3.0, QStringLiteral("Descriptions on cards"));
  check(col("textDim"), back, 3.0, QStringLiteral("Page headers on the background"));
  check(col("onAccent"), col("pink"), 3.0, QStringLiteral("Text on pink buttons"));
  check(col("onStrong"), col("rose"), 3.0, QStringLiteral("Text on warning colours"));
  check(col("buttonText"), col("buttonBg"), 4.5, QStringLiteral("Button text"));
  if (out != issues_) {
    issues_ = out;
    emit issuesChanged();
  }
}

// ---- the desktop's file window -----------------------------------------------------------

bool ThemeStore::portalAvailable() const {
  // The portal service alone is not enough: on Hyprland or wlroots desktops it
  // often runs without a file-chooser backend (xdg-desktop-portal-gtk or -kde).
  // Asking for the FileChooser interface's version tells for sure, and starts
  // the portal if it is only activatable. Checked once.
  if (portal_ >= 0) return portal_ == 1;
  portal_ = 0;
  if (!QDBusConnection::sessionBus().isConnected()) return false;
  QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"), QStringLiteral("/org/freedesktop/portal/desktop"),
                                                  QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
  m << QStringLiteral("org.freedesktop.portal.FileChooser") << QStringLiteral("version");
  const QDBusMessage reply = QDBusConnection::sessionBus().call(m, QDBus::Block, 2000);
  portal_ = reply.type() == QDBusMessage::ReplyMessage ? 1 : 0;
  return portal_ == 1;
}

QStringList ThemeStore::findPictures(int limit) const {
  QStringList roots;
  for (auto loc : {QStandardPaths::PicturesLocation, QStandardPaths::DownloadLocation, QStandardPaths::DesktopLocation}) {
    const QString d = QStandardPaths::writableLocation(loc);
    if (!d.isEmpty() && d != QDir::homePath() && !roots.contains(d)) roots << d;
  }
  QStringList filters;   // only kinds this Qt can open (WebP needs its image plugin)
  const QList<QByteArray> readable = QImageReader::supportedImageFormats();
  for (const QString& e : kPictureTypes)
    if (readable.contains(e.toLatin1())) filters << QStringLiteral("*.") + e;
  QFileInfoList found;
  int looked = 0;   // a folder with thousands of files is not read to the end
  auto scan = [&](const QString& dir) {
    for (const QFileInfo& fi : QDir(dir).entryInfoList(filters, QDir::Files | QDir::Readable)) {
      if (++looked > 4000) return;
      if (fi.size() > 0 && fi.size() <= kMaxPicture) found << fi;
    }
  };
  for (const QString& r : roots) {
    scan(r);
    for (const QFileInfo& sub : QDir(r).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable)) scan(sub.absoluteFilePath());
  }
  std::sort(found.begin(), found.end(), [](const QFileInfo& a, const QFileInfo& b) { return a.lastModified() > b.lastModified(); });
  QStringList out;
  for (const QFileInfo& fi : found) {
    if (out.size() >= limit) break;
    if (!out.contains(fi.absoluteFilePath())) out << fi.absoluteFilePath();
  }
  return out;
}

int ThemeStore::prunePictures() {
  QSet<QString> used{applied_.value(QStringLiteral("bgImage")).toString(), draft_.value(QStringLiteral("bgImage")).toString()};
  for (const Theme& t : themes_) used.insert(t.look.value(QStringLiteral("bgImage")).toString());
  int removed = 0;
  const QString dir = dataDir() + QStringLiteral("/backgrounds");
  const QString cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/bunnymix/backgrounds");
  for (const QFileInfo& fi : QDir(dir).entryInfoList(QDir::Files)) {
    if (used.contains(fi.fileName()) || !pictureName().match(fi.fileName()).hasMatch()) continue;
    if (QFile::remove(fi.absoluteFilePath())) ++removed;
  }
  for (const QFileInfo& fi : QDir(cache).entryInfoList({QStringLiteral("*.jpg")}, QDir::Files)) {
    const QString base = fi.completeBaseName().section('-', 0, 0);
    bool keep = false;
    for (const QString& u : used) keep = keep || (!u.isEmpty() && QFileInfo(u).completeBaseName() == base);
    if (!keep) QFile::remove(fi.absoluteFilePath());
  }
  return removed;
}

void ThemeStore::pickFile(const QString& purpose, bool save, const QString& suggestedName) {
  QDBusConnection bus = QDBusConnection::sessionBus();
  if (!pickPath_.isEmpty()) {   // one file window at a time
    bus.disconnect(QStringLiteral("org.freedesktop.portal.Desktop"), pickPath_, QStringLiteral("org.freedesktop.portal.Request"),
                   QStringLiteral("Response"), this, SLOT(portalResponse(uint,QVariantMap)));
    emit pickFailed(pickPurpose_, QString());
  }
  const QString token = QStringLiteral("sweetcandy%1").arg(++pickSerial_);
  QString sender = bus.baseService().mid(1);
  sender.replace('.', '_');
  pickPurpose_ = purpose;
  pickPath_ = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
  // listen before asking, so a quick answer is not missed
  bus.connect(QStringLiteral("org.freedesktop.portal.Desktop"), pickPath_, QStringLiteral("org.freedesktop.portal.Request"),
              QStringLiteral("Response"), this, SLOT(portalResponse(uint,QVariantMap)));

  PortalFilter filter;
  QString title;
  if (purpose == QLatin1String("font")) {
    title = QStringLiteral("Add a font");
    filter = {QStringLiteral("Fonts (.ttf, .otf)"), {{0, "*.ttf"}, {0, "*.otf"}, {0, "*.TTF"}, {0, "*.OTF"}}};
  } else if (purpose == QLatin1String("background")) {
    title = QStringLiteral("Choose a background picture");
    filter = {QStringLiteral("Pictures"), {{0, "*.png"}, {0, "*.jpg"}, {0, "*.jpeg"}, {0, "*.webp"}, {0, "*.bmp"}, {0, "*.gif"},
                                           {1, "image/png"}, {1, "image/jpeg"}, {1, "image/webp"}}};
  } else {
    title = save ? QStringLiteral("Export theme") : QStringLiteral("Import a theme");
    filter = {QStringLiteral("SweetCandy themes (.json)"), {{0, "*.json"}}};
  }
  QVariantMap options{{"handle_token", token}, {"modal", true},
                      {"filters", QVariant::fromValue(QList<PortalFilter>{filter})}};
  if (save && !suggestedName.isEmpty()) options.insert(QStringLiteral("current_name"), suggestedName);
  QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"), QStringLiteral("/org/freedesktop/portal/desktop"),
                                                  QStringLiteral("org.freedesktop.portal.FileChooser"),
                                                  save ? QStringLiteral("SaveFile") : QStringLiteral("OpenFile"));
  m << QString() << title << options;
  auto* w = new QDBusPendingCallWatcher(bus.asyncCall(m), this);
  const QString p = purpose;
  connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, p] {
    w->deleteLater();
    if (w->isError()) {
      QDBusConnection::sessionBus().disconnect(QStringLiteral("org.freedesktop.portal.Desktop"), pickPath_,
                                               QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                                               this, SLOT(portalResponse(uint,QVariantMap)));
      pickPath_.clear();
      emit pickFailed(p, QStringLiteral("The desktop's file window isn't available. Type the file's path instead."));
    }
  });
}

void ThemeStore::portalResponse(uint response, const QVariantMap& results) {
  const QString purpose = pickPurpose_;
  QDBusConnection::sessionBus().disconnect(QStringLiteral("org.freedesktop.portal.Desktop"), pickPath_,
                                           QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                                           this, SLOT(portalResponse(uint,QVariantMap)));
  pickPath_.clear();
  if (response != 0) {   // cancelled
    emit pickFailed(purpose, QString());
    return;
  }
  const QStringList uris = results.value(QStringLiteral("uris")).toStringList();
  const QUrl url(uris.value(0));
  if (!url.isLocalFile()) {
    emit pickFailed(purpose, QStringLiteral("SweetCandy can only use files on this computer."));
    return;
  }
  emit filePicked(purpose, url.toLocalFile());
}
