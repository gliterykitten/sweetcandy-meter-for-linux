// SPDX-License-Identifier: GPL-3.0-or-later
// The ornament around a card: double, stitched, pearls, lace, ribbon or glow
// (Customize > Frames). Drawn once into four strips along the edges, so the
// middle of a card costs no memory, and cards of the same size share them.
#pragma once
#include <QColor>
#include <QQuickItem>

class QPainter;

class FrameItem : public QQuickItem {
  Q_OBJECT
  Q_PROPERTY(QString kind MEMBER kind_ NOTIFY changed)
  Q_PROPERTY(QColor color MEMBER color_ NOTIFY changed)
  Q_PROPERTY(QColor fill MEMBER fill_ NOTIFY changed)       // inside of pearls and scallops
  Q_PROPERTY(qreal thickness MEMBER thickness_ NOTIFY changed)
  Q_PROPERTY(qreal radius MEMBER radius_ NOTIFY changed)
 public:
  explicit FrameItem(QQuickItem* parent = nullptr);
  /// Draws what lies inside `part` of a frame around `whole`.
  void paint(QPainter* p, const QSizeF& whole, const QRectF& part) const;
 signals:
  void changed();
 protected:
  QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
  void geometryChange(const QRectF& now, const QRectF& before) override;
  void itemChange(ItemChange change, const ItemChangeData& data) override;
 private:
  QString kind_;
  QColor color_, fill_;
  qreal thickness_ = 1, radius_ = 12;
};
