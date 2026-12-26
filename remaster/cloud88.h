#pragma once
#include <QPainter>
#include <algorithm>
#include <cmath>

// A03_1 sky. The uppermost cloud belongs to the near plane. The other
// two bands wrap independently in the far plane above the hills.
struct Cloud88 {
    QImage upper,middle,lower;
    static constexpr QRgb blue=qRgb(24,146,251);

    // Match the integrated increase over clear sky on each DS footprint.
    // The top cloud is clipped by the screen, so measure its visible part.
    static QImage shape(const QImage &banks,int index,int w,int h,int clip,int red,int green) {
        auto tile=banks.copy(0,index*112,384,112).scaled(4*w,4*h,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        tile=tile.copy(0,4*clip,tile.width(),tile.height()-4*clip);
        // A gentle contrast curve keeps the lit crowns distinct from
        // the cyan undersides before normalizing the cloud's total light.
        auto relief=[](QRgb p){
            return qAlpha(p) ? std::clamp(1.+.81*(double(qRed(p))/qAlpha(p)-.78),.5,1.25) : 0.;
        };
        double sr=0,sg=0;
        for(int y=0;y<tile.height();y++) {
            auto row=reinterpret_cast<const QRgb*>(tile.constScanLine(y));
            for(int x=0;x<tile.width();x++) {
                auto p=row[x];
                sr+=relief(p)*std::max(0.,qRed(p)-24.*qAlpha(p)/255);
                sg+=relief(p)*std::max(0.,qGreen(p)-146.*qAlpha(p)/255);
            }
        }
        // Increase opacity when the DS cyan needs more green headroom.
        // Keep the sky blue channel constant across translucent contours.
        for(int y=0;y<tile.height();y++) {
            auto row=reinterpret_cast<QRgb*>(tile.scanLine(y));
            for(int x=0;x<tile.width();x++) {
                auto p=row[x];
                double a=qAlpha(p)/255.;
                double r=relief(p)*std::max(0.,qRed(p)-24*a)*16*red/std::max(sr,1.);
                double g=relief(p)*std::max(0.,qGreen(p)-146*a)*16*green/std::max(sg,1.);
                int alpha=std::clamp(int(std::ceil(255*std::max(r/231,g/109))),0,255);
                row[x]=qRgba(std::min(alpha,qRound(r+24.*alpha/255)),
                             std::min(alpha,qRound(g+146.*alpha/255)),qRound(251.*alpha/255),alpha);
            }
        }
        return tile;
    }
    void load(const QImage &banks) {
        if(banks.isNull()) { *this={}; return; }
        upper=shape(banks,1,126,30,13,184496,113752);
        middle=QImage(1024,192,QImage::Format_ARGB32_Premultiplied);
        lower=QImage(1024,112,QImage::Format_ARGB32_Premultiplied);
        middle.fill(blue); lower.fill(blue);
        QPainter mid(&middle),low(&lower);
        mid.drawImage(0,16,shape(banks,0,80,20,0,63962,42599));
        mid.drawImage(112*4,80,shape(banks,2,96,22,0,77412,51508));
        low.drawImage(0,16,shape(banks,1,48,13,0,11304,8112));
        low.drawImage(64*4,8,shape(banks,0,80,22,0,34503,24592));
        low.drawImage(168*4,48,shape(banks,2,48,13,0,11304,8112));
    }
    QImage frame(const QImage &near,const QImage &far) const {
        if(upper.isNull()) return {};
        // Recover whole-pixel scroll from two distinctive scanlines.
        auto anchor=[&](int y,int width) {
            auto ink=[&](int x){return qRed(far.pixel(x&255,y))!=24;};
            for(int x=0;x<256;x++) if(ink(x) && !ink(x+255)) {
                int n=1;
                while(n<=width && ink(x+n)) ++n;
                if(n==width) return x;
            }
            return -1;
        };
        int m=anchor(16,80),l=anchor(60,48);
        if(m<0 || l<0 || anchor(32,96)!=((m+112)&255) ||
           anchor(68,48)!=((l+168)&255)) return {};
        QImage out(1024,304,QImage::Format_RGB32);
        QPainter p(&out);
        for(int offset:{-256,0}) {
            p.drawImage((m+offset)*4,0,middle);
            p.drawImage((l+offset)*4,192,lower);
        }
        // This band spans more than a screen. An exposed right edge
        // locates a cloud entering at the left, even with its crown hidden.
        auto visible=[&](int i){return near.pixel(i,4)!=far.pixel(i,4);};
        for(int i=0;i<256;) {
            if(!visible(i)) {++i;continue;}
            int left=i;
            while(i<256 && visible(i)) ++i;
            if((left && i<256 && i-left!=126) || i-left>126) return {};
            p.drawImage(4*(left?left:i-126),0,upper);
        }
        p.end();
        return out;
    }
};
