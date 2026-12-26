// SPDX-License-Identifier: GPL-3.0-or-later
// Pictures for the window's background: "image://pattern/<name>/<rrggbb>/<rrggbb>"
// is one tile of a pattern in two colours, "image://pattern/glow/<rrggbb>" the
// soft light in the top right corner (the part of it inside the window, at the
// size asked for, so it is never scaled while drawing). QML keeps the result.
#pragma once

#include <QBuffer>
#include <QHash>
#include <QImageReader>
#include <QPainter>
#include <QQuickImageProvider>

class PatternProvider : public QQuickImageProvider {
 public:
  PatternProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
  QImage requestImage(const QString& id, QSize* size, const QSize& requested) override {
    const auto w = id.split('/');
    if (w.value(0) == QLatin1String("glow")) {
      QImage img(requested.isValid() ? requested : QSize(520, 420), QImage::Format_ARGB32_Premultiplied);
      img.fill(Qt::transparent);
      const double r = img.height();
      QRadialGradient g(QPointF(img.width() * 420.0 / 520, 0), r);
      for (int i = 0; i <= 8; ++i) {
        QColor c("#" + w.value(1));
        const float t = 1 - float(i) / 8;
        c.setAlphaF(0.55F * t * t * (3 - 2 * t));
        g.setColorAt(i / 8.0, c);
      }
      QPainter p(&img);
      p.fillRect(img.rect(), g);
      if (size) *size = img.size();
      return img;
    }
    const QString a = "#" + w.value(1), b = "#" + w.value(2), heart = "M0 7C-9 0-7-7-3-7Q-1-7 0-4.500 1-7 3-7C7-7 9 0 0 7z";
    static const QHash<QString, QString> tiles = {
        {"hearts", "<g fill='A'><path transform='translate(16 18)' d='H'/><path transform='translate(48 50) scale(.75)' d='H'/></g>"},
        {"dots", "<g fill='A'><circle cx='16' cy='16' r='5'/><circle cx='48' cy='48' r='5'/></g>"},
        {"gingham", "<g fill='A' fill-opacity='.5'><path d='M0 0h32v64H0z'/><path d='M0 0h64v32H0z'/></g>"},
        {"stripes", "<path fill='A' fill-opacity='.7' d='M0 32 32 0h32L0 64zM64 32v32H32z'/>"},
        {"candies", "<g transform='translate(20 20) rotate(-25)'><path fill='B' d='M-6 0-13-5v10zM6 0l7-5v10z'/><circle r='7' fill='A'/></g><g transform='translate(50 50) rotate(30) scale(.7)'><path fill='A' d='M-6 0-13-5v10zM6 0l7-5v10z'/><circle r='7' fill='B'/></g>"}};
    QByteArray svg = ("<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64' viewBox='0 0 64 64'>" + tiles.value(w.value(0)).replace("'A'", "'" + a + "'").replace("'B'", "'" + b + "'").replace("'H'", "'" + heart + "'") + "</svg>").toUtf8();
    QBuffer buf(&svg);
    QImageReader r(&buf, "svg");
    const QImage img = r.read();
    if (size) *size = img.size();
    return img;
  }
};
