// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — system tray icon (StatusNotifierItem + dbusmenu over D-Bus) and
// the single-instance "show the window" call.
//
// StatusNotifierItem is what waybar's tray, KDE Plasma, and GNOME's
// AppIndicator extension show. The icon registers with the
// org.kde.StatusNotifierWatcher whenever one appears (a bar started after
// SweetCandy still gets the icon). Without any tray the window can still be
// brought back: starting SweetCandy again calls Activate on the running one.
#pragma once

#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QObject>
#include <QVariantMap>

class QDBusServiceWatcher;

class Tray : public QObject {
  Q_OBJECT
 public:
  explicit Tray(QObject* parent = nullptr);
  /// Starts the icon. Returns false when there is no session bus.
  bool start();
  /// True once a tray host (bar) has accepted the icon.
  bool shown() const { return shown_; }
  /// The "Start with System" check mark.
  void setAutostart(bool on);

  /// Asks the running SweetCandy to show its window. True if one answered.
  static bool activateRunningInstance();

 signals:
  void showRequested();
  void hideRequested();
  void quitRequested();
  void autostartToggled(bool on);
  void shownChanged();

 private:
  void registerWithWatcher();
  bool shown_ = false;
  bool autostart_ = false;
  QString service_;
  QDBusServiceWatcher* watcher_ = nullptr;
  friend class MenuAdaptor;
  friend class ItemAdaptor;
  class MenuAdaptor* menu_ = nullptr;
};
