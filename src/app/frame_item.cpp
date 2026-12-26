// SPDX-License-Identifier: GPL-3.0-or-later
#include "frame_item.h"

#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QtMath>
#include <array>
#include <memory>

namespace {
using Strip = std::shared_ptr<QSGTexture>;

struct FrameNode : QSGNode {
  std::array<QSGImageNode*, 4> images{};
  std::array<Strip, 4> strips;      // shared with every frame that looks the same
};

// Used only where nodes are made and deleted: on the render thread.
QHash<QString, std::weak_ptr<QSGTexture>>& drawn() {
  static QHash<QString, std::weak_ptr<QSGTexture>> h;
  return h;
}
}  // namespace

FrameItem::FrameItem(QQuickItem* parent) : QQuickItem(parent) {
  setFlag(ItemHasContents);
  connect(this, &FrameItem::changed, this, &QQuickItem::update);
}

void FrameItem::geometryChange(const QRectF& now, const QRectF& before) {
  QQuickItem::geometryChange(now, before);
  if (now.size() != before.size()) update();
}

void FrameItem::itemChange(ItemChange change, const ItemChangeData& data) {
  QQuickItem::itemChange(change, data);
  if (change == ItemDevicePixelRatioHasChanged) update();
}

QSGNode* FrameItem::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
  auto* node = static_cast<FrameNode*>(old);
  // everything in whole pixels of the screen, so the strips meet exactly
  const qreal dpr = window()->effectiveDevicePixelRatio();
  const int w = qRound(width() * dpr), h = qRound(height() * dpr);
  if (thickness_ <= 0 || kind_.isEmpty() || kind_ == "none" || width() < 8 || height() < 8) {
    delete node;
    return nullptr;
  }
  if (!node) {
    node = new FrameNode;
    for (auto*& i : node->images) {
      i = window()->createImageNode();
      i->setOwnsTexture(false);
      i->setFiltering(QSGTexture::Linear);
      node->appendChildNode(i);
    }
  }
  // the strips above and below hold the corners (and the bow), those at the sides are as thin as the ornament
  const qreal deep = kind_ == "ribbon" ? thickness_ + 1 : 2.6 * thickness_ + 6;
  const int corner = qCeil(qMax(deep, radius_ + 2) * dpr);
  const int top = qMin(h, kind_ == "ribbon" ? qCeil((26 + 5 * thickness_) * dpr) : corner), bottom = qMin(h - top, corner);
  const int side = qMin(w / 2, qCeil(deep * dpr)), mid = h - top - bottom;
  const std::array<QRect, 4> parts = {QRect(0, 0, w, top), QRect(0, h - bottom, w, bottom), QRect(0, top, side, mid), QRect(w - side, top, side, mid)};
  const QString look = QStringLiteral("%1 %2 %3 %4 %5 %6 %7x%8 ").arg(kind_, color_.name(QColor::HexArgb), fill_.name(QColor::HexArgb))
                           .arg(thickness_).arg(radius_).arg(dpr).arg(w).arg(h);
  auto& cache = drawn();
  for (size_t i = 0; i < parts.size(); ++i) {
    const QRect r = parts[i];
    auto* image = node->images[i];
    if (r.isEmpty()) {
      image->setRect(QRectF());
      continue;
    }
    const QString key = look + QString::number(i);
    Strip strip = cache.value(key).lock();
    if (!strip) {
      QImage img(r.size(), QImage::Format_ARGB32_Premultiplied);
      img.fill(Qt::transparent);
      QPainter p(&img);
      p.translate(-r.topLeft());
      p.scale(dpr, dpr);
      paint(&p, QSizeF(w / dpr, h / dpr), QRectF(r.x() / dpr, r.y() / dpr, r.width() / dpr, r.height() / dpr));
      p.end();
      strip = Strip(window()->createTextureFromImage(img));
      cache.removeIf([](const auto& it) { return it.value().expired(); });
      cache.insert(key, strip);
    }
    image->setTexture(strip.get());
    image->setSourceRect(QRectF(QPointF(0, 0), strip->textureSize()));
    image->setRect(QRectF(r.x() / dpr, r.y() / dpr, r.width() / dpr, r.height() / dpr));
    node->strips[i] = strip;
  }
  return node;
}

void FrameItem::paint(QPainter* p, const QSizeF& whole, const QRectF& part) const {
  if (thickness_ <= 0 || kind_ == "none" || whole.width() < 8 || whole.height() < 8) return;
  p->setRenderHint(QPainter::Antialiasing);
  const qreal t = thickness_, r_ = 4 + 2 * t;   // no mark is bigger than r_
  const auto outline = [&](qreal inset) {
    QPainterPath path;
    const QRectF r = QRectF(0, 0, whole.width(), whole.height()).adjusted(inset, inset, -inset, -inset);
    const qreal rad = qMax(0.0, qMin(radius_ - inset, qMin(r.width(), r.height()) / 2));
    path.addRoundedRect(r, rad, rad);
    return path;
  };
  const auto stroke = [&](qreal inset, qreal w, QColor c, QList<qreal> dash = {}) {
    QPen pen(c, w, Qt::SolidLine, dash.isEmpty() ? Qt::SquareCap : Qt::RoundCap, Qt::RoundJoin);
    if (!dash.isEmpty()) pen.setDashPattern(dash);
    p->setBrush(Qt::NoBrush);
    p->setPen(pen);
    p->drawPath(outline(inset));
  };
  const auto faded = [&](qreal a) { QColor c = color_; c.setAlphaF(float(c.alphaF() * a)); return c; };
  // Places n marks evenly along the outline, so none is cut off at the end, and
  // draws those that touch this piece.
  const QRectF here = part.adjusted(-r_, -r_, r_, r_);
  const auto along = [&](qreal inset, qreal step, auto&& draw) {
    const qreal w = whole.width() - 2 * inset, h = whole.height() - 2 * inset;
    if (w <= 0 || h <= 0) return;
    const qreal rad = qMax(0.0, qMin(radius_ - inset, qMin(w, h) / 2)), arc = rad * M_PI / 2;
    const qreal top = w - 2 * rad, side = h - 2 * rad, len = 2 * (top + side) + 4 * arc;
    const int n = qMax(8, qRound(len / step));
    for (int i = 0; i < n; ++i) {
      // clockwise from the top left: each side is an edge, then its corner
      qreal d = len * i / n;
      int k = 0;
      for (; k < 3 && d >= (k % 2 ? side : top) + arc; ++k) d -= (k % 2 ? side : top) + arc;
      const qreal edge = k % 2 ? side : top;
      const qreal turn = d > edge && rad > 0 ? (d - edge) / rad : 0;
      QPointF q(rad + qMin(d, edge) + rad * qSin(turn), rad * (1 - qCos(turn)));   // as if the side lay on top
      if (k == 1) q = QPointF(w - q.y(), q.x());
      else if (k == 2) q = QPointF(w - q.x(), h - q.y());
      else if (k == 3) q = QPointF(q.y(), h - q.x());
      q += QPointF(inset, inset);
      if (here.contains(q)) draw(q);
    }
  };

  if (kind_ == "double") {
    stroke(t / 2, t, color_);
    stroke(t * 2 + 2, qMax(1.0, t * 0.6), faded(0.6));
  } else if (kind_ == "stitched") {
    stroke(t / 2, t, faded(0.45));
    const qreal w = qMax(1.2, t);
    // a whole number of stitches fits the way round
    const qreal len = outline(t + 4).length() / w, unit = len / qMax(4, qRound(len / 7));
    stroke(t + 4, w, color_, {unit * 0.55, unit * 0.45});
  } else if (kind_ == "pearls") {
    stroke(t + 1.5, qMax(0.8, t * 0.5), faded(0.6));
    const qreal r = 1.6 + t * 0.7;
    along(r + 0.5, r * 4.5, [&](QPointF c) {
      p->setPen(QPen(color_, 0.8)); p->setBrush(fill_); p->drawEllipse(c, r, r);
      p->setPen(Qt::NoPen); p->setBrush(faded(0.35)); p->drawEllipse(c + QPointF(r * 0.2, r * 0.25), r * 0.5, r * 0.5);
    });
  } else if (kind_ == "lace") {
    const qreal r = 3 + t;
    p->setPen(Qt::NoPen);
    p->setBrush(faded(0.55));
    along(r, r * 1.9, [&](QPointF c) { p->drawEllipse(c, r - 0.5, r - 0.5); });
    // the band covers the inner halves, which leaves scallops
    QPainterPath inner = outline(r);
    p->setCompositionMode(QPainter::CompositionMode_Clear);
    p->fillPath(inner, Qt::black);
    p->setCompositionMode(QPainter::CompositionMode_SourceOver);
    p->setBrush(fill_);
    along(r * 0.55, r * 1.9, [&](QPointF c) { p->drawEllipse(c, 0.9, 0.9); });
    stroke(r + t * 0.3, qMax(1.0, t * 0.7), color_);
  } else if (kind_ == "ribbon") {
    stroke(t / 2, t, color_);
    // a bow sits on the top left corner
    const qreal s = 7 + t * 1.5;
    p->translate(s * 1.5 + 3, s * 0.85 + 2);
    p->rotate(-14);
    p->setPen(QPen(color_.darker(112), 1));
    for (const int side : {-1, 1}) {
      QPainterPath tail;
      tail.moveTo(0, 0); tail.quadTo(side * s * 0.3, s * 0.7, side * s * 0.95, s * 1.15); tail.lineTo(side * s * 0.45, s * 1.25); tail.quadTo(side * s * 0.05, s * 0.8, 0, 0);
      p->setBrush(color_.lighter(108)); p->drawPath(tail);
      QPainterPath loop;
      loop.moveTo(0, 0); loop.cubicTo(side * s * 0.5, -s * 1.1, side * s * 1.6, -s * 0.9, side * s * 1.35, 0); loop.cubicTo(side * s * 1.6, s * 0.75, side * s * 0.5, s * 0.75, 0, 0);
      p->setBrush(color_); p->drawPath(loop);
    }
    p->setBrush(color_.darker(108));
    p->drawRoundedRect(QRectF(-s * 0.24, -s * 0.3, s * 0.48, s * 0.6), s * 0.18, s * 0.18);
  } else if (kind_ == "glow") {
    for (int i = 4; i >= 1; --i) stroke(t / 2 + 0.5, t + i * 2.2, faded(0.09));
    stroke(t / 2, t, color_);
  } else {
    stroke(t / 2, t, color_);
  }
}
