#pragma once
#include "reserve_pose.h"
#include <cstring>

// Cache the native input separately from the scaled badge. Neither a
// display resize nor a different pack changes the lower LCD observation.
class ReserveSample {
  QImage src;

  bool unchanged(const QImage &lcd) const {
    if(src.isNull() || lcd.format()!=QImage::Format_RGB32 ||
       lcd.width()<248 || lcd.height()<184) return false;
    for(int y=0;y<64;++y)
      if(std::memcmp(src.constScanLine(y),lcd.constScanLine(120+y)+184*4,64*4))
        return false;
    return true;
  }

public:
  QImage icon;
  QRect ink;
  ReservePose pose{std::nullopt,1.,0};

  bool update(const QImage &lcd) {
    if(unchanged(lcd)) return false;
    auto next=lcd.copy(184,120,64,64).convertToFormat(QImage::Format_RGB32);
    if(next==src && !icon.isNull()) return false;
    src=std::move(next);
    ink={};
    // Remove only the paper connected to the rim. The flower's face
    // and mushroom spots can share the exact background color.
    auto radius=[](int x,int y){int u=2*x-63,v=2*y-63;return u*u+v*v;};
    std::array<int,4096> queue;
    std::array<bool,4096> outside{};
    int count=0;
    auto seed=[&](int i) {
      const auto c=src.pixel(i%64,i/64);
      if (!outside[i] && radius(i%64,i/64)<=53*53 &&
          qRed(c)==qGreen(c) && qRed(c)==qBlue(c) && qRed(c)==235) {
        outside[i]=true;
        queue[count++]=i;
      }
    };
    for(int y=5;y<59;++y)for(int x=5;x<59;++x)
      if(radius(x,y)>50*50) seed(y*64+x);
    for(int j=0;j<count;++j) {
      int i=queue[j];
      seed(i-1);seed(i+1);seed(i-64);seed(i+64);
    }
    icon=QImage(64,64,QImage::Format_ARGB32);
    icon.fill(Qt::transparent);

    int red=0,yellow=0,green=0;
    quint64 signature=14695981039346656037ULL;
    for(int y=5;y<59;++y) for(int x=5;x<59;++x) {
      const auto c=src.pixel(x,y);
      if(radius(x,y)>53*53) continue;
      signature=(signature^(c&0xffffff))*1099511628211ULL;
      if(outside[y*64+x] || (!count && c==src.pixel(32,8))) continue;
      ink |= QRect(x,y,1,1);
      icon.setPixel(x,y,c);
      int r=qRed(c),g=qGreen(c),b=qBlue(c);
      if(y<40 && r>g+70) ++red;
      if(y<40 && r>170 && g>140 && b<80) ++yellow;
      if(y>=36 && g>r+35 && b<92) ++green;
    }
    pose=ReservePose::resolve(signature,ink,red>=55 && yellow>=50 && green>=50);
    return true;
  }
};
