// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy — the drawing of the live microphone bar.
//
// Paints what Controller::scope() holds (real samples from the engine): a
// scrolling voice envelope ("wave") or spectrum bands ("spectrum"). Repaints
// only when the controller says the data changed, which stops once the mic
// is quiet and the view has come to rest. A QQuickPaintedItem, so it works
// with both the GPU and the software renderer.
#pragma once

#include <QColor>
#include <QImage>
#include <QPointer>
#include <QQuickPaintedItem>

class Controller;

class MicVisualizer : public QQuickPaintedItem {
  Q_OBJECT
  Q_PROPERTY(QObject* source READ source WRITE setSource NOTIFY sourceChanged)
  Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)  // "wave" | "spectrum"
  Q_PROPERTY(QColor colorOld READ colorOld WRITE setColorOld NOTIFY colorsChanged)
  Q_PROPERTY(QColor colorNew READ colorNew WRITE setColorNew NOTIFY colorsChanged)
  Q_PROPERTY(QColor restColor READ restColor WRITE setRestColor NOTIFY colorsChanged)
  Q_PROPERTY(bool dimmed READ dimmed WRITE setDimmed NOTIFY colorsChanged)

 public:
  explicit MicVisualizer(QQuickItem* parent = nullptr);
  void paint(QPainter* p) override;

  QObject* source() const;
  void setSource(QObject* s);
  QString mode() const { return mode_; }
  void setMode(const QString& m);
  QColor colorOld() const { return colorOld_; }
  void setColorOld(const QColor& c) { colorOld_ = c; emit colorsChanged(); update(); }
  QColor colorNew() const { return colorNew_; }
  void setColorNew(const QColor& c) { colorNew_ = c; emit colorsChanged(); update(); }
  QColor restColor() const { return restColor_; }
  void setRestColor(const QColor& c) { restColor_ = c; emit colorsChanged(); update(); }
  bool dimmed() const { return dimmed_; }
  void setDimmed(bool d) { if (d != dimmed_) { dimmed_ = d; emit colorsChanged(); update(); } }

 signals:
  void sourceChanged();
  void modeChanged();
  void colorsChanged();

 private:
  QPointer<Controller> src_;
  QString mode_ = QStringLiteral("wave");
  QColor colorOld_{0xde, 0xc6, 0xf4}, colorNew_{0xf0, 0x8c, 0xb3}, restColor_{0xec, 0xd0, 0xdd};
  bool dimmed_ = false;
  QImage wave_;  // reused buffer for the wave view, in device pixels
};
