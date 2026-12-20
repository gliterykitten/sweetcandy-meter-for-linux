// SPDX-License-Identifier: GPL-3.0-or-later
#include "tray.h"

#include <QCoreApplication>
#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QIcon>
#include <QImage>
#include <QStandardPaths>
#include <QtEndian>

namespace {
const QString kWatcher = QStringLiteral("org.kde.StatusNotifierWatcher");
const QString kInstanceService = QStringLiteral("io.github.gliterykitten.SweetCandy");
const QString kInstancePath = QStringLiteral("/io/github/gliterykitten/SweetCandy");
}  // namespace

// ---------------------------------------------------------------- D-Bus types
struct IconPixmap {
  int width = 0, height = 0;
  QByteArray argb;   // ARGB32, network byte order, not premultiplied
};
using IconPixmapList = QList<IconPixmap>;
struct ToolTip {
  QString iconName;
  IconPixmapList pixmaps;
  QString title, text;
};
struct MenuLayout {   // dbusmenu (ia{sv}av)
  int id = 0;
  QVariantMap props;
  QList<MenuLayout> children;
};
struct MenuItemProps {   // (ia{sv})
  int id = 0;
  QVariantMap props;
};
using MenuItemPropsList = QList<MenuItemProps>;
struct MenuItemKeys {   // (ias)
  int id = 0;
  QStringList keys;
};
using MenuItemKeysList = QList<MenuItemKeys>;
struct MenuEvent {   // (isvu)
  int id = 0;
  QString eventId;
  QDBusVariant data;
  uint timestamp = 0;
};
using MenuEventList = QList<MenuEvent>;

Q_DECLARE_METATYPE(IconPixmap)
Q_DECLARE_METATYPE(ToolTip)
Q_DECLARE_METATYPE(MenuLayout)
Q_DECLARE_METATYPE(MenuItemProps)
Q_DECLARE_METATYPE(MenuItemKeys)
Q_DECLARE_METATYPE(MenuEvent)

QDBusArgument& operator<<(QDBusArgument& a, const IconPixmap& p) {
  a.beginStructure();
  a << p.width << p.height << p.argb;
  a.endStructure();
  return a;
}
const QDBusArgument& operator>>(const QDBusArgument& a, IconPixmap& p) {
  a.beginStructure();
  a >> p.width >> p.height >> p.argb;
  a.endStructure();
  return a;
}
QDBusArgument& operator<<(QDBusArgument& a, const ToolTip& t) {
  a.beginStructure();
  a << t.iconName << t.pixmaps << t.title << t.text;
  a.endStructure();
  return a;
}
const QDBusArgument& operator>>(const QDBusArgument& a, ToolTip& t) {
  a.beginStructure();
  a >> t.iconName >> t.pixmaps >> t.title >> t.text;
  a.endStructure();
  return a;
}
QDBusArgument& operator<<(QDBusArgument& a, const MenuLayout& m) {
  a.beginStructure();
  a << m.id << m.props;
  a.beginArray(qMetaTypeId<QDBusVariant>());
  for (const auto& c : m.children) a << QDBusVariant(QVariant::fromValue(c));
  a.endArray();
  a.endStructure();
  return a;
}
const QDBusArgument& operator>>(const QDBusArgument& a, MenuLayout& m) {
  // SweetCandy only sends layouts; read the id and properties for completeness.
  a.beginStructure();
  a >> m.id >> m.props;
  a.beginArray();
  while (!a.atEnd()) {
    QDBusVariant v;
    a >> v;
  }
  a.endArray();
  a.endStructure();
  return a;
}
QDBusArgument& operator<<(QDBusArgument& a, const MenuItemProps& m) {
  a.beginStructure();
  a << m.id << m.props;
  a.endStructure();
  return a;
}
const QDBusArgument& operator>>(const QDBusArgument& a, MenuItemProps& m) {
  a.beginStructure();
  a >> m.id >> m.props;
  a.endStructure();
  return a;
}
QDBusArgument& operator<<(QDBusArgument& a, const MenuItemKeys& m) {
  a.beginStructure();
  a << m.id << m.keys;
  a.endStructure();
  return a;
}
const QDBusArgument& operator>>(const QDBusArgument& a, MenuItemKeys& m) {
  a.beginStructure();
  a >> m.id >> m.keys;
  a.endStructure();
  return a;
}
QDBusArgument& operator<<(QDBusArgument& a, const MenuEvent& e) {
  a.beginStructure();
  a << e.id << e.eventId << e.data << e.timestamp;
  a.endStructure();
  return a;
}
const QDBusArgument& operator>>(const QDBusArgument& a, MenuEvent& e) {
  a.beginStructure();
  a >> e.id >> e.eventId >> e.data >> e.timestamp;
  a.endStructure();
  return a;
}

// ---------------------------------------------------------------- the menu
enum MenuId { kRoot = 0, kShow = 1, kHide = 2, kSep1 = 3, kAutostart = 4, kSep2 = 5, kQuit = 6 };

class MenuAdaptor : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
  Q_PROPERTY(uint Version READ version)
  Q_PROPERTY(QString TextDirection READ textDirection)
  Q_PROPERTY(QString Status READ status)
  Q_PROPERTY(QStringList IconThemePath READ iconThemePath)

 public:
  MenuAdaptor(QObject* obj, Tray* tray) : QDBusAbstractAdaptor(obj), tray_(tray) {}
  uint version() const { return 3; }
  QString textDirection() const { return QStringLiteral("ltr"); }
  QString status() const { return QStringLiteral("normal"); }
  QStringList iconThemePath() const { return {}; }

  void changed() {
    ++revision_;
    emit LayoutUpdated(revision_, kRoot);
  }

 public slots:
  uint GetLayout(int parentId, int /*recursionDepth*/, const QStringList& /*propertyNames*/, MenuLayout& layout) {
    layout = MenuLayout{};
    layout.id = parentId;
    layout.props = props(parentId);
    if (parentId == kRoot)
      for (int id : {kShow, kHide, kSep1, kAutostart, kSep2, kQuit}) layout.children.push_back({id, props(id), {}});
    return revision_;
  }
  MenuItemPropsList GetGroupProperties(const QList<int>& ids, const QStringList& /*propertyNames*/) {
    MenuItemPropsList out;
    const QList<int> all = ids.isEmpty() ? QList<int>{kRoot, kShow, kHide, kSep1, kAutostart, kSep2, kQuit} : ids;
    for (int id : all) out.push_back({id, props(id)});
    return out;
  }
  QDBusVariant GetProperty(int id, const QString& name) { return QDBusVariant(props(id).value(name)); }
  void Event(int id, const QString& eventId, const QDBusVariant& /*data*/, uint /*timestamp*/) {
    if (eventId != QLatin1String("clicked")) return;
    switch (id) {
      case kShow: emit tray_->showRequested(); break;
      case kHide: emit tray_->hideRequested(); break;
      case kAutostart: emit tray_->autostartToggled(!tray_->autostart_); break;
      case kQuit: emit tray_->quitRequested(); break;
      default: break;
    }
  }
  QList<int> EventGroup(const MenuEventList& events) {
    for (const auto& e : events) Event(e.id, e.eventId, e.data, e.timestamp);
    return {};
  }
  bool AboutToShow(int /*id*/) { return false; }
  QList<int> AboutToShowGroup(const QList<int>& /*ids*/, QList<int>& idErrors) {
    idErrors.clear();
    return {};
  }

 signals:
  void ItemsPropertiesUpdated(const MenuItemPropsList& updated, const MenuItemKeysList& removed);
  void LayoutUpdated(uint revision, int parent);
  void ItemActivationRequested(int id, uint timestamp);

 private:
  QVariantMap props(int id) const {
    QVariantMap m;
    auto item = [&](const QString& label) {
      m[QStringLiteral("label")] = label;
      m[QStringLiteral("enabled")] = true;
      m[QStringLiteral("visible")] = true;
    };
    switch (id) {
      case kRoot: m[QStringLiteral("children-display")] = QStringLiteral("submenu"); break;
      case kShow: item(QStringLiteral("Show SweetCandy")); break;
      case kHide: item(QStringLiteral("Hide SweetCandy")); break;
      case kAutostart:
        item(QStringLiteral("Start with System"));
        m[QStringLiteral("toggle-type")] = QStringLiteral("checkmark");
        m[QStringLiteral("toggle-state")] = tray_->autostart_ ? 1 : 0;
        break;
      case kQuit: item(QStringLiteral("Quit SweetCandy")); break;
      case kSep1:
      case kSep2: m[QStringLiteral("type")] = QStringLiteral("separator"); break;
      default: break;
    }
    return m;
  }
  Tray* tray_;
  uint revision_ = 1;
};

// ---------------------------------------------------------------- the icon
class ItemAdaptor : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")
  Q_PROPERTY(QString Category READ category)
  Q_PROPERTY(QString Id READ id)
  Q_PROPERTY(QString Title READ title)
  Q_PROPERTY(QString Status READ status)
  Q_PROPERTY(int WindowId READ windowId)
  Q_PROPERTY(QString IconName READ iconName)
  Q_PROPERTY(IconPixmapList IconPixmap READ iconPixmap)
  Q_PROPERTY(QString OverlayIconName READ empty)
  Q_PROPERTY(IconPixmapList OverlayIconPixmap READ noPixmap)
  Q_PROPERTY(QString AttentionIconName READ empty)
  Q_PROPERTY(IconPixmapList AttentionIconPixmap READ noPixmap)
  Q_PROPERTY(QString AttentionMovieName READ empty)
  Q_PROPERTY(QString IconThemePath READ empty)
  Q_PROPERTY(ToolTip ToolTip READ toolTip)
  Q_PROPERTY(bool ItemIsMenu READ itemIsMenu)
  Q_PROPERTY(QDBusObjectPath Menu READ menu)

 public:
  ItemAdaptor(QObject* obj, Tray* tray) : QDBusAbstractAdaptor(obj), tray_(tray) {
    // A bar looks the icon up by name when SweetCandy is installed (the package,
    // or the AppImage's "App menu" entry), else it draws these pixels.
    if (!QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                QStringLiteral("icons/hicolor/scalable/apps/sweetcandy.svg"))
             .isEmpty())
      iconName_ = QStringLiteral("sweetcandy");
    const QIcon icon(QStringLiteral(":/assets/icons/sweetcandy.svg"));
    for (int s : {16, 22, 24, 32, 48, 64}) {
      const QImage img = icon.pixmap(QSize(s, s)).toImage().convertToFormat(QImage::Format_ARGB32);
      if (img.isNull()) continue;
      IconPixmap p;
      p.width = img.width();
      p.height = img.height();
      p.argb.resize(img.width() * img.height() * 4);
      auto* out = reinterpret_cast<quint32*>(p.argb.data());
      for (int y = 0; y < img.height(); ++y) {
        const auto* line = reinterpret_cast<const quint32*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) *out++ = qToBigEndian(line[x]);
      }
      pixmaps_.push_back(p);
    }
  }
  QString category() const { return QStringLiteral("ApplicationStatus"); }
  QString id() const { return QStringLiteral("sweetcandy"); }
  QString title() const { return QStringLiteral("SweetCandy"); }
  QString status() const { return QStringLiteral("Active"); }
  int windowId() const { return 0; }
  QString iconName() const { return iconName_; }
  IconPixmapList iconPixmap() const { return pixmaps_; }
  IconPixmapList noPixmap() const { return {}; }
  QString empty() const { return {}; }
  ToolTip toolTip() const { return {QString(), {}, QStringLiteral("SweetCandy"), QString()}; }
  bool itemIsMenu() const { return false; }
  QDBusObjectPath menu() const { return QDBusObjectPath(QStringLiteral("/MenuBar")); }

 public slots:
  void Activate(int, int) { emit tray_->showRequested(); }
  void SecondaryActivate(int, int) { emit tray_->showRequested(); }
  void ContextMenu(int, int) {}   // the host shows the dbusmenu
  void Scroll(int, const QString&) {}

 signals:
  void NewTitle();
  void NewIcon();
  void NewAttentionIcon();
  void NewOverlayIcon();
  void NewToolTip();
  void NewStatus(const QString& status);

 private:
  Tray* tray_;
  QString iconName_;
  IconPixmapList pixmaps_;
};

// ---------------------------------------------------------------- single instance
class AppAdaptor : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "io.github.gliterykitten.SweetCandy")
 public:
  AppAdaptor(QObject* obj, Tray* tray) : QDBusAbstractAdaptor(obj), tray_(tray) {}
 public slots:
  void Activate() { emit tray_->showRequested(); }

 private:
  Tray* tray_;
};

// ---------------------------------------------------------------- Tray
Tray::Tray(QObject* parent) : QObject(parent) {}

bool Tray::start() {
  QDBusConnection bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) return false;
  qDBusRegisterMetaType<IconPixmap>();
  qDBusRegisterMetaType<IconPixmapList>();
  qDBusRegisterMetaType<ToolTip>();
  qDBusRegisterMetaType<MenuLayout>();
  qDBusRegisterMetaType<MenuItemProps>();
  qDBusRegisterMetaType<MenuItemPropsList>();
  qDBusRegisterMetaType<MenuItemKeys>();
  qDBusRegisterMetaType<MenuItemKeysList>();
  qDBusRegisterMetaType<MenuEvent>();
  qDBusRegisterMetaType<MenuEventList>();
  // The adaptors name these by their typedefs.
  qRegisterMetaType<IconPixmapList>("IconPixmapList");
  qRegisterMetaType<MenuItemPropsList>("MenuItemPropsList");
  qRegisterMetaType<MenuItemKeysList>("MenuItemKeysList");
  qRegisterMetaType<MenuEventList>("MenuEventList");

  auto* app = new QObject(this);
  new AppAdaptor(app, this);
  bus.registerObject(kInstancePath, app, QDBusConnection::ExportAdaptors);
  bus.registerService(kInstanceService);

  auto* item = new QObject(this);
  new ItemAdaptor(item, this);
  auto* menu = new QObject(this);
  menu_ = new MenuAdaptor(menu, this);
  bus.registerObject(QStringLiteral("/StatusNotifierItem"), item, QDBusConnection::ExportAdaptors);
  bus.registerObject(QStringLiteral("/MenuBar"), menu, QDBusConnection::ExportAdaptors);
  service_ = QStringLiteral("org.kde.StatusNotifierItem-%1-1").arg(QCoreApplication::applicationPid());
  bus.registerService(service_);

  // A bar can start (or restart) after SweetCandy: register whenever a watcher appears.
  watcher_ = new QDBusServiceWatcher(kWatcher, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
  connect(watcher_, &QDBusServiceWatcher::serviceOwnerChanged, this,
          [this](const QString&, const QString&, const QString& newOwner) {
            if (newOwner.isEmpty()) {
              shown_ = false;
              emit shownChanged();
            } else {
              registerWithWatcher();
            }
          });
  if (bus.interface()->isServiceRegistered(kWatcher)) registerWithWatcher();
  return true;
}

void Tray::registerWithWatcher() {
  QDBusMessage m = QDBusMessage::createMethodCall(kWatcher, QStringLiteral("/StatusNotifierWatcher"), kWatcher,
                                                  QStringLiteral("RegisterStatusNotifierItem"));
  m << service_;
  auto* call = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m), this);
  connect(call, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
    shown_ = !w->isError();
    emit shownChanged();
    w->deleteLater();
  });
}

void Tray::setAutostart(bool on) {
  if (on == autostart_) return;
  autostart_ = on;
  if (menu_) menu_->changed();
}

bool Tray::activateRunningInstance() {
  QDBusConnection bus = QDBusConnection::sessionBus();
  if (!bus.isConnected() || !bus.interface()->isServiceRegistered(kInstanceService)) return false;
  QDBusMessage m = QDBusMessage::createMethodCall(kInstanceService, kInstancePath, kInstanceService,
                                                  QStringLiteral("Activate"));
  return bus.call(m, QDBus::Block, 3000).type() == QDBusMessage::ReplyMessage;
}

#include "tray.moc"
