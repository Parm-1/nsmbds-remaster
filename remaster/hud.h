#pragma once

#include "layout.h"
#include "panel34.h"
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

inline void paintHud(QPainter &p, const QImage &bottom, Scene mode, QRect area,
                     QRect &touchRect, QRect &item, bool reserveEnabled = true,
                     PanelArt *art = nullptr) {
  touchRect = {};
  item = {};
  if (bottom.isNull() || area.width() < 64 || area.isEmpty() ||
      (mode != Level && mode != Map))
    return;

  const int width = area.width() - 4;
  const int padding = std::clamp(width / 23, 6, 18);
  const int content = width - 2 * padding;
  const int gap = std::clamp(width / 26, 6, 16);
  const int fontSize = std::clamp(width / 13, 11, 24);
  const int mapHeight = (content * 3 + 2) / 4;
  const int courseHeight = (content * 98 + 128) / 256;
  const int scoreHeight = (content * 92 + 87) / 174;
  const int itemSize = std::clamp(content / 3, 36, 116);
  const int reserveHeight = itemSize + 2 * gap;
  const int mapHintHeight = fontSize + 10;
  const int bodyHeight = mode == Map
      ? mapHeight + gap + mapHintHeight
      : courseHeight + scoreHeight + 2 * gap + reserveHeight;
  const int cardHeight = bodyHeight + 2 * padding;
  const QRect card(area.x() + 2,
                   area.y() + std::max(0, (area.height() - cardHeight) / 2),
                   width, cardHeight);
  const int x = card.x() + padding;
  int y = card.y() + padding;

  const QColor charcoal("#111d28");
  const QColor sky("#5c94a7");
  const QColor cream("#fff3d9");
  const QColor gold("#ffd47a");

  p.save();
  p.setClipRect(area, Qt::IntersectClip);
  p.setRenderHint(QPainter::Antialiasing);

  p.setPen(Qt::NoPen);
  p.setBrush(QColor(4, 10, 18, 154));
  p.drawRoundedRect(QRectF(card).translated(0, 3), 14, 14);

  QLinearGradient body(card.topLeft(), card.bottomLeft());
  body.setColorAt(0, QColor("#3c7188"));
  body.setColorAt(.18, QColor("#2b5369"));
  body.setColorAt(1, QColor("#1b374b"));
  p.setPen(QPen(charcoal, 2));
  p.setBrush(body);
  p.drawRoundedRect(QRectF(card).adjusted(0, 0, 0, -1), 13, 13);
  p.setPen(QPen(sky, 1));
  p.setBrush(Qt::NoBrush);
  p.drawRoundedRect(QRectF(card).adjusted(2, 2, -2, -3), 11, 11);

  auto label = [&](QRect bounds, const QString &value, QColor color,
                   QFont::Weight weight, int size, Qt::Alignment align) {
    if (bounds.isEmpty()) return;
    QFont font = p.font();
    font.setPixelSize(size);
    font.setWeight(weight);
    p.setFont(font);
    // Fit the same useful labels on the narrowest supported side panel.
    QFontMetrics metrics(font);
    p.setPen(color);
    p.drawText(bounds, align, metrics.elidedText(value, Qt::ElideRight, bounds.width()));
  };
  int slot = 0;
  auto feed = [&](QRect target, QRect source, bool round, QColor frame) {
    const qreal sx = bottom.width() / 256.0;
    const qreal sy = bottom.height() / 192.0;
    const QRectF sample(source.x() * sx, source.y() * sy,
                        source.width() * sx, source.height() * sy);
    p.save();
    if (round) {
      QPainterPath mask;
      mask.addEllipse(target);
      p.setClipPath(mask, Qt::IntersectClip);
    }
    const QSize pixels = target.size() * p.device()->devicePixelRatioF();
    if (art && bottom.size() == QSize(256, 192) && pixels.width() > source.width())
      p.drawImage(target, art->render(slot, bottom, source, pixels));
    else
      p.drawImage(QRectF(target), bottom, sample);
    ++slot;
    p.restore();

    // Keep every map pixel visible for direct touch. The border is outside
    // the sampled rectangle, so the drawn map and touchRect share an edge.
    p.setPen(QPen(frame, 2));
    p.setBrush(Qt::NoBrush);
    if (round)
      p.drawEllipse(QRectF(target).adjusted(-1, -1, 1, 1));
    else
      p.drawRect(QRectF(target).adjusted(-1, -1, 1, 1));
  };

  if (mode == Map) {
    touchRect = {x, y, content, mapHeight};
    feed(touchRect, {0, 0, 256, 192}, false, charcoal);
    label({x, y + mapHeight + gap, content, mapHintHeight},
          QStringLiteral("Tap a world"), cream, QFont::DemiBold,
          fontSize, Qt::AlignCenter);
  } else {
    feed({x, y, content, courseHeight}, {0, 0, 256, 98}, false, charcoal);
    y += courseHeight + gap;
    feed({x, y, content, scoreHeight}, {0, 100, 174, 92}, false, charcoal);
    y += scoreHeight + gap;

    const QRect reserve(x, y, content, reserveHeight);
    const QRect circle(reserve.x() + gap, reserve.y() + gap, itemSize, itemSize);
    QLinearGradient plate(reserve.topLeft(), reserve.bottomLeft());
    plate.setColorAt(0, reserveEnabled ? QColor("#25536d") : QColor("#304958"));
    plate.setColorAt(1, QColor("#173649"));
    p.setBrush(plate);
    p.setPen(QPen(charcoal, 2));
    p.drawRoundedRect(QRectF(reserve).adjusted(1, 1, -1, -1), 10, 10);
    // The native ring spans x=184..247 and y=120..183.
    feed(circle, art ? QRect(184, 120, 64, 64) : QRect(183, 116, 70, 70),
         true, reserveEnabled ? gold : sky);

    const int labelX = circle.right() + 1 + gap;
    const int labelWidth = reserve.right() + 1 - gap - labelX;
    const int headingHeight = fontSize + 4;
    const int actionSize = std::max(9, fontSize - 2);
    const int labelHeight = headingHeight + actionSize + 4;
    const int labelY = reserve.y() + (reserve.height() - labelHeight) / 2;
    const auto left = Qt::AlignVCenter | Qt::AlignLeft;
    label({labelX, labelY, labelWidth, headingHeight}, QStringLiteral("Reserve"),
          cream, QFont::Bold, fontSize, left);
    QString action = QStringLiteral("View only");
    if (reserveEnabled) {
      QFont font = p.font();
      font.setPixelSize(actionSize);
      font.setWeight(QFont::DemiBold);
      action = QFontMetrics(font).horizontalAdvance(QStringLiteral("RT / Space")) <= labelWidth
          ? QStringLiteral("RT / Space") : QStringLiteral("RT");
      item = reserve.intersected(area);
    }
    label({labelX, labelY + headingHeight, labelWidth, actionSize + 4}, action,
          reserveEnabled ? gold : cream, QFont::DemiBold, actionSize, left);
  }
  p.restore();
}
