#pragma once
#include <QImage>
#include <array>
#include <algorithm>

// One identity per item across world sprites and the reserve. Keep the
// original pack images intact. Grade the badge and world independently.
class PowerArt {
public:
  enum Id { Super, Extra, Mini, Fire, Star, Shell, Count };

  template<class Reader>
  void load(Reader read, const QString &directory) {
    const auto loadItem = [&](Id id, const char *name) {
      sprites[id]=read(QStringLiteral("wii-power-")+name,QSize(128,128));
    };
    loadItem(Super,"super");
    loadItem(Extra,"1up");
    loadItem(Mini,"mini");
    loadItem(Fire,"fire");
    loadItem(Star,"star");
    loadShell(directory);
    badges[Fire]=sprites[Fire];
    for(auto id : {Super,Mini}) {
      badges[id]=mushroomTint(sprites[id],id);
      sprites[id]=worldMushroom(sprites[id],id);
    }
  }

  const QImage &sprite(Id id) const { return sprites[id]; }
  const QImage &badge(Id id) const { return badges[id]; }

private:
  std::array<QImage,Count> sprites, badges;

  void loadShell(const QString &directory);
  static QImage worldMushroom(const QImage &source, Id kind);

  // Grade each local mushroom once against the corresponding DS icon. The
  // neutral spots and transparent silhouette keep their original values.

  static QImage mushroomTint(const QImage &source, Id kind) {
    QImage out=source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for(int y=0;y<out.height();++y) {
      auto row=reinterpret_cast<QRgb*>(out.scanLine(y));
      for(int x=0;x<out.width();++x) {
        const QRgb pixel=qUnpremultiply(row[x]);
        const int r=qRed(pixel), g=qGreen(pixel), b=qBlue(pixel);
        if(kind==Mini) {
          // Lift the blue cap while keeping the pale spots neutral.
          const qreal blue=std::clamp((b-r)/120.,0.,1.);
          const qreal skin=std::clamp((r-b)/75.,0.,1.);
          row[x]=qPremultiply(qRgba(r-qRound(9*skin),
                                    std::clamp(g+qRound(18*blue-14*skin),0,255),
                                    std::min(255,b+qRound(24*blue+5*skin)),qAlpha(pixel)));
          continue;
        }
        if(r<=b) continue;
        const qreal warm=std::min(1.,(r-b)/80.);
        const qreal face=std::clamp((g-b)/40.,0.,1.);
        row[x]=qPremultiply(qRgba(std::min(255,r+qRound(warm*(13+5*face))),
                                  std::min(255,g+qRound(warm*(6+15*face))),
                                  std::min(255,b+qRound(warm*9*face)),qAlpha(pixel)));
      }
    }
    return out;
  }
};
