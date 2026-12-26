#pragma once
#include <QImage>
#include <algorithm>
#include <cmath>

namespace hill85 {
// A03_1 has two 96-wide domes and two 80-wide domes on a 512-pixel
// repeat. Values are in DS pixels measured on the unobscured BG3 plane.
inline float ramp(float x) {
    x=std::clamp(x,0.f,1.f);
    return x*x*(3-2*x);
}
inline QRgb mix(QRgb a,QRgb b,float t) {
    auto c=[t](int u,int v){return std::clamp(qRound(u+t*(v-u)),0,255);};
    return qRgb(c(qRed(a),qRed(b)),c(qGreen(a),qGreen(b)),c(qBlue(a),qBlue(b)));
}
inline QImage dome(int radius) {
    bool big=radius==48;
    QImage out(radius*8,(192-(big?32:80))*4,QImage::Format_ARGB32);
    for(int j=0;j<out.height();j++) {
        auto *row=reinterpret_cast<QRgb*>(out.scanLine(j));
        float y=(j+.5f)/4;
        for(int i=0;i<radius*4;i++) {
            float x=(i+.5f)/4;
            float dist=std::hypot(x,std::min(y-radius,0.f));
            float alpha=ramp((radius-dist)*2.5f+.5f);
            float spot=0;
            auto oval=[&](float cx,float cy,float a,float b,float cs,float sn) {
                float u=x-cx,v=y-cy;
                float d=std::hypot((u*cs+v*sn)/a,(v*cs-u*sn)/b);
                spot=std::max(spot,ramp(.5f+(1-d)*std::min(a,b)*.86f));
            };
            if(y<radius) {
                if(big) {
                    oval(10.35f,4.91f,7.17f,2.65f,.973f,.231f);
                    oval(0,14.68f,9.35f,6.77f,1,0);
                    oval(29,14.72f,9.07f,3.07f,.741f,.671f);
                    oval(21.54f,29.77f,10.29f,8.23f,.909f,.416f);
                } else {
                    oval(8.07f,3.36f,6.3f,2.18f,.974f,.228f);
                    oval(0,11.69f,7.88f,5.7f,1,0);
                    oval(24.18f,11.88f,7.61f,2.56f,.723f,.691f);
                    oval(17.66f,24.43f,8.76f,6.94f,.899f,.438f);
                }
            }
            if(y>=radius-13) {
                int n=qRound(y/radius);
                bool first=n==1;
                oval(0,n*radius+(first?(big?1.24f:.67f):.1f),big?13.f:10.55f,
                     first?(big?10.87f:9.19f):(big?12.19f:10.12f),1,0);
                oval(big?40.6f:33.55f,n*radius+(first?(big?1.23f:.59f):.2f),
                     big?6.09f:5.05f,first?(big?10.64f:8.93f):(big?11.84f:9.76f),1,0);
                oval(big?23.69f:19.55f,(int(y/radius)+.5f)*radius,
                     big?10.62f:9.01f,big?12.02f:10.08f,1,0);
            }
            // The cylindrical body has constant shading down its length.
            // The dome brightens toward the crown and rolls off at the rim.
            float u=x/radius,v=dist/radius;
            float shade=.82f*u*u+.18f*v*v;
            float rim=ramp((v-.84f)/.17f);
            float light=ramp((radius-y)/radius)*ramp((1-v)*6);
            QRgb body=big?qRgb(40,qRound(214-96*shade-12*rim+25*light),qRound(167-9*shade-4*rim)):
                          qRgb(46,qRound(213-75*shade-9*rim+14*light),qRound(196-10*shade-5*rim));
            QRgb ink=big?qRgb(qRound(243-113*shade+20*light),qRound(244-110*shade+17*light),qRound(170-14*shade)):
                         qRgb(qRound(227-92*shade+16*light),qRound(243-98*shade+12*light),qRound(188-8*shade));
            QRgb c=mix(body,ink,spot);
            row[radius*4-1-i]=row[radius*4+i]=(c&0xffffffu)|(unsigned(qRound(alpha*255))<<24);
        }
    }
    return out;
}
inline QImage sheet() {
    QImage out(512*4,160*4,QImage::Format_ARGB32);
    out.fill(0);
    const QImage big=dome(48),small=dome(40);
    auto stamp=[&](const QImage &piece,int cx,int top){
        for(int j=0;j<out.height()-top*4;j++) {
            auto *dst=reinterpret_cast<QRgb*>(out.scanLine(top*4+j))+cx*4-piece.width()/2;
            auto *src=reinterpret_cast<const QRgb*>(piece.constScanLine(j));
            for(int i=0;i<piece.width();i++) {
                int a=qAlpha(src[i]);
                if(a) dst[i]=qAlpha(dst[i])?mix(dst[i],src[i],a/255.f):src[i];
            }
        }
    };
    stamp(small,240,48);stamp(small,408,64);
    stamp(big,64,0);stamp(big,296,0);
    return out;
}
inline bool paint(QImage &art,const QImage &layers,const QImage &near,
                  const QImage &far,int camera,const QImage *distant=nullptr,int phase=0,const QImage &sky={}) {
    // Match both the crown and the base of the actual BG3 plane. At
    // the level exit the foreground camera can pan past the backdrop stop.
    auto matches=[&](int offset) {
        for(int x=0;x<256;x++) {
            int c=(x+offset)&511;
            bool crown=(c>=57 && c<71)||(c>=289 && c<303);
            bool base=(c>=16 && c<112)||(c>=200 && c<344)||(c>=368 && c<448);
            if(crown!=(near.pixel(x,32)!=far.pixel(x,32)) ||
               base!=(near.pixel(x,144)!=far.pixel(x,144))) return false;
        }
        return true;
    };
    int shift=std::clamp(camera,0,3956)/4;
    if(!matches(shift)) {
        // Every view spans at least one base transition.
        int x=1;
        auto solid=[&](int i){return near.pixel(i,144)!=far.pixel(i,144);};
        while(x<256 && solid(x)==solid(0)) ++x;
        if(x==256) return false;
        shift=-1;
        for(int edge:{16,112,200,344,368,448}) {
            int candidate=(edge+512-x)&511;
            if(matches(candidate)) {shift=candidate;break;}
        }
        if(shift<0) return false;
    }
    static const QImage strip=sheet();
    for(int y=sky.isNull()?32:0;y<192;y++) {
        auto tags=layers.constScanLine(y);
        for(int x=0;x<256;x++) {
            int tag=tags[4*x+3];
            if(tag!=66 && tag!=72) continue;
            int col=((x+shift)&511)*4;
            int bg=((x+phase)&255)*4;
            for(int dy=0;dy<4;dy++) {
                const QRgb *cloud=y*4<sky.height() ?
                    reinterpret_cast<const QRgb*>(sky.constScanLine(y*4+dy))+4*x : nullptr;
                auto *d=reinterpret_cast<QRgb*>(art.scanLine(4*y+dy))+4*x;
                if(y<32) {
                    std::copy_n(cloud,4,d);
                    continue;
                }
                const auto *s=reinterpret_cast<const QRgb*>(strip.constScanLine((y-32)*4+dy))+col;
                const QRgb *under=distant && y>=80 ?
                    reinterpret_cast<const QRgb*>(distant->constScanLine((y-80)*4+dy))+bg : cloud;
                for(int dx=0;dx<4;dx++) {
                    int a=qAlpha(s[dx]);
                    if(a==255) d[dx]=s[dx];
                    else if(under) d[dx]=a?mix(under[dx],s[dx],a/255.f):under[dx];
                    else if(a || tag==72) d[dx]=mix(far.pixel(x,y),s[dx],a/255.f);
                }
            }
        }
    }
    return true;
}
}
