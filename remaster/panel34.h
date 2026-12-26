#pragma once

#include <xbrz/xbrz.h>
#include "reserve_sample.h"
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <array>

// The GPU path delivers the live lower LCD at native size. Keep its geometry
// native for detection and input. Reconstruct each enlarged crop separately
// so score digits and the reserve cannot sample pixels from each other.
class PanelArt {
  struct Crop {
    QImage previous, enlarged, result;
  };
  std::array<Crop, 3> crops;

  QImage badge;
  ReserveSample sample;
  qint64 modelKey=0;

public:
  const QImage &reserve(const QImage &lcd, int side, const PowerArt *art=nullptr) {
    const bool changed=sample.update(lcd);
    const auto &pose=sample.pose;
    const QImage *model=art && pose.kind ? &art->badge(*pose.kind) : nullptr;
    const qint64 key=model ? model->cacheKey() : 0;
    if(!changed && badge.width()==side && modelKey==key) return badge;
    modelKey=key;
    badge=QImage(side,side,QImage::Format_ARGB32_Premultiplied);
    badge.fill(Qt::transparent);
    const auto &ink=sample.ink;
    const auto &icon=sample.icon;
    const bool full=!ink.isEmpty() && !(ink.top()==29 && ink.height()==7 && ink.width()>=44);
    QPainter p(&badge);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(side/100.,side/100.);
    const QRectF disc(4,4,92,92);
    QLinearGradient tint(0,0,0,100);
    tint.setColorAt(0,QColor(225,252,255,full?61:32));
    tint.setColorAt(.5,QColor(23,61,92,full?46:22));
    tint.setColorAt(1,QColor(20,116,137,full?69:39));
    p.setBrush(tint);
    p.setPen(QPen(QColor(13,45,65,full?125:79),7));
    p.drawEllipse(disc);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255,255,255,full?226:160),3.5));
    p.drawEllipse(disc);
    p.setPen(QPen(QColor(255,255,255,full?215:165),5,Qt::SolidLine,Qt::RoundCap));
    p.drawArc(QRectF(13,13,74,74),112*16,29*16);
    if(pose.rise || (pose.kind==PowerArt::Shell && pose.scale>1.)) {
      QPainterPath aperture;
      aperture.addEllipse(QRectF(7,7,86,86));
      p.setClipPath(aperture);
    }
    if(model && !model->isNull()) {
      const int d=std::max(1,qRound(side*.78*pose.scale));
      const int rise=qRound(pose.rise*side/64.);
      p.resetTransform();
      p.setRenderHint(QPainter::SmoothPixmapTransform);
      const QRect target((side-d)/2,(side-d)/2-rise,d,d);
      // Area sampling keeps the tiny arrival frames legible.
      if(pose.scale<1. && d<model->width()/2)
        p.drawImage(target.topLeft(),model->scaled(d,d,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
      else p.drawImage(target,*model);
    } else if(pose.rise) {
      // The native cutout is already translated and clipped.
      p.setRenderHint(QPainter::SmoothPixmapTransform);
      p.drawImage(QRectF(0,0,100,100),icon);
    } else if(full) {
      const auto box=ink.adjusted(-1,-1,1,1);
      auto cut=icon.copy(box);
      QImage big(cut.size()*3,QImage::Format_ARGB32);
      xbrz::scale(3,reinterpret_cast<const uint32_t*>(cut.constBits()),
                  reinterpret_cast<uint32_t*>(big.bits()),cut.width(),cut.height(),
                  xbrz::ColorFormat::ARGB_UNBUFFERED);
      const int limit=std::max(1,qRound(side*.72*pose.scale));
      const QSize size=big.size().scaled(limit,limit,Qt::KeepAspectRatio);
      p.resetTransform();
      p.drawImage(QPoint((side-size.width())/2,(side-size.height())/2),
                  big.scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
    }
    return badge;
  }

  const QImage &render(int slot, const QImage &lcd, QRect rect, QSize pixels) {
    auto &crop = crops[slot];
    QImage src = lcd.copy(rect).convertToFormat(QImage::Format_RGB32);
    if (src != crop.previous) {
      crop.previous = std::move(src);
      auto &in = crop.previous;
      const QSize size = in.size() * 3;
      if (crop.enlarged.size() != size)
        crop.enlarged = QImage(size, QImage::Format_RGB32);
      xbrz::scale(3, reinterpret_cast<const uint32_t *>(in.constBits()),
                  reinterpret_cast<uint32_t *>(crop.enlarged.bits()),
                  in.width(), in.height(), xbrz::ColorFormat::ARGB_UNBUFFERED);
      // The tiny, regularly spaced progress ticks are straight lines.
      // Preserve their coverage before area reduction. Copy the live
      // pixels, including any marker that crosses the ruler.
      if (rect == QRect(0, 0, 256, 98)) {
        for (int y = 82; y < 86; ++y)
          for (int j = 0; j < 3; ++j) {
            auto row = reinterpret_cast<QRgb *>(crop.enlarged.scanLine(y * 3 + j));
            for (int x = 24; x < 224; ++x)
              std::fill_n(row + 3 * x, 3, in.pixel(x, y));
          }
      }
      crop.result = {};
    }
    if (crop.result.size() != pixels)
      crop.result = crop.enlarged.scaled(pixels, Qt::IgnoreAspectRatio,
                                         Qt::SmoothTransformation);
    return crop.result;
  }
};
