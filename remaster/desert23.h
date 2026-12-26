#pragma once

#include <QImage>
#include <algorithm>
#include <cmath>

namespace desert23 {

// Only the five measured World 2 exterior entries. BG1 carries the sky
// and far pyramids. BG3 holds the near masonry and dune silhouettes.
inline bool exterior(int area) {
    return area==1111 || area==1121 || area==1141 || area==1151 || area==1171;
}

inline QRgb blend(QRgb a, QRgb b, int t) {
    auto channel=[=](int l,int r){ return (l*(256-t)+r*t+128)>>8; };
    return qRgb(channel(qRed(a),qRed(b)),channel(qGreen(a),qGreen(b)),channel(qBlue(a),qBlue(b)));
}

inline void paint(QImage &art,const QImage &layers) {
    if(layers.size()!=QSize(256,192) || layers.format()!=QImage::Format_RGBA8888 ||
       art.size()!=QSize(1024,768) || art.format()!=QImage::Format_RGB32) return;
    auto pixel=[&](int x,int y){return layers.constScanLine(y)+x*4;};
    auto rgb=[](const uchar *p){return qRgb(p[0],p[1],p[2]);};
    // Smooth quantized gradients in low-contrast runs only. Form a small
    // source grid so no subpixel reconstruction ever reads back its output.
    QImage light(256,192,QImage::Format_RGB32);
    for(int y=0;y<192;++y) {
        auto row=reinterpret_cast<QRgb*>(light.scanLine(y));
        for(int x=0;x<256;++x) {
            const auto p=pixel(x,y);
            row[x]=rgb(p);
            if((p[3]!=66 && p[3]!=72) || y<3 || y>188) continue;
            int r=0,g=0,b=0,n=0;
            for(int j=-3;j<=3;++j) {
                const auto q=pixel(x,y+j);
                if(q[3]!=p[3] || std::abs(q[0]-p[0])>16 || std::abs(q[1]-p[1])>16 ||
                   std::abs(q[2]-p[2])>16) continue;
                int w=4-std::abs(j);
                r+=w*q[0];g+=w*q[1];b+=w*q[2];n+=w;
            }
            if(n>=12) row[x]=qRgb((r+n/2)/n,(g+n/2)/n,(b+n/2)/n);
        }
    }
    for(int y=1;y<191;++y) {
        const auto src=pixel(0,y);
        auto mid=reinterpret_cast<const QRgb*>(light.constScanLine(y));
        for(int j=0;j<4;++j) {
            auto out=reinterpret_cast<QRgb*>(art.scanLine(4*y+j));
            auto other=reinterpret_cast<const QRgb*>(light.constScanLine(y+(j<2?-1:1)));
            for(int x=1;x<255;++x) {
                const auto p=src+4*x;
                if(p[3]!=66 && p[3]!=72) continue;
                auto q=pixel(x,y+(j<2?-1:1));
                if(q[3]!=p[3]) continue;
                // Keep a tighter vertical profile on horizontal mortar.
                int t=(j==0 || j==3) ? 96 : 32;
                if(p[3]==72 && std::abs(q[1]-p[1])>=17) t=t==96?62:4;
                QRgb center=blend(mid[x],other[x],t);
                for(int side:{-1,1}) {
                    if(p[side*4+3]!=p[3] || q[side*4+3]!=p[3]) continue;
                    QRgb next=blend(mid[x+side],other[x+side],t);
                    out[4*x+(side<0?0:3)]=blend(center,next,96);
                    out[4*x+(side<0?1:2)]=blend(center,next,32);
                }
            }
        }
    }

    // Fit each visible stretch of the stepped pyramid outline to its
    // own local slope. Reject flat dune rows, gaps and other layer pairs.
    auto edge=[&](int x,int y,int side) {
        if(x<2 || x>253) return false;
        const auto stone=pixel(x,y);
        return stone[3]==72 && stone[0]>=154 && stone[1]>=65 && stone[1]-stone[2]>=40 &&
               pixel(x+side,y)[3]==72 && pixel(x-side,y)[3]==66 &&
               pixel(x-2*side,y)[3]==66;
    };
    for(int y=5;y<187;++y) for(int x=2;x<=253;++x) {
        if(pixel(x,y)[3]!=72) continue;
        for(int side:{-1,1}) {
            if(!edge(x,y,side)) continue;
            int sum=0,sy=0,syy=0,moment=0,n=0;
            for(int j=-5;j<=5;++j) {
                int at=x-j*side;
                int dx=0;
                bool found=false;
                for(int d:{0,1,-1,2,-2}) if(edge(at+d,y+j,side)) {dx=at+d-x;found=true;break;}
                if(!found) continue;
                ++n;sy+=j;syy+=j*j;
                sum+=dx;moment+=j*dx;
            }
            // A foreground post may clip one end of the fitting window.
            if(n<7) continue;
            float slope=float(n*moment-sy*sum)/(n*syy-sy*sy);
            if(-side*slope<.62f || -side*slope>1.3f) continue;
            float center=x+(side<0?1.f:0.f)+std::clamp((sum-slope*sy)/n,-1.45f,1.45f);
            for(int j=0;j<4;++j) {
                int line=y*4+j;
                auto dst=reinterpret_cast<QRgb*>(art.scanLine(line));
                float pos=center+slope*((j+.5f)*.25f-.5f);
                int left=x+(side>0?-2:-1);
                for(int i=left*4;i<(left+4)*4;++i) {
                    float dist=side*((i+.5f)*.25f-pos);
                    int t=std::clamp(qRound(128+640*dist),0,256);
                    auto sky=rgb(pixel(i/4==x-2*side?x-2*side:x-side,y));
                    auto stone=rgb(pixel(i/4==x+side?x+side:x,y));
                    auto c=blend(sky,stone,t);
                    // Retain the next brick's own highlight away from the rim.
                    if(i/4==x+side || i/4==x-2*side)
                        c=blend(c,dst[i],std::clamp(qRound((std::abs(dist)-.55f)*280),0,256));
                    dst[i]=c;
                }
            }
        }
    }
}
}
