#pragma once
#include "hill85.h"

namespace far86 {
using hill85::mix;
using hill85::ramp;

// The lower BG1 band repeats once across the display. The topmost crown
// is twelve pixels wide, even when it wraps across the screen edge.
inline int phase(const QImage &far) {
    int start=-1,count=0;
    for(int x=0;x<256;x++) {
        if(qBlue(far.pixel(x,80))==251) continue;
        count++;
        if(qBlue(far.pixel((x+255)&255,80))==251) {
            if(start>=0) return -1;
            start=x;
        }
    }
    if(count!=12 || start<0) return -1;
    int offset=(450-start)&255;
    for(int x=0;x<256;x++) {
        int c=(x+offset)&255;
        if(((c>=58 && c<70)||(c>=179 && c<221))!=(qBlue(far.pixel(x,88))!=251))return -1;
    }
    return offset;
}

inline QRgb hill(QRgb back,float x,float y,float r) {
    x=std::abs(x);
    if(x>=r || y<0) return back;
    float dist=std::hypot(x,std::min(y-r,0.f));
    if(dist>=r+.6f) return back;
    float u=x*32/r,v=y*32/r;
    float spot=0;
    auto oval=[&](float cx,float cy,float a,float b,float cs=1,float sn=0) {
        float h=u-cx,k=v-cy;
        float z=std::hypot((h*cs+k*sn)/a,(k*cs-h*sn)/b);
        spot=std::max(spot,ramp(.5f+(1-z)*std::min(a,b)*.64f));
    };
    if(v<26.5f) {
        oval(6,2.96f,4.44f,1.85f,.97f,.243f);
        oval(0,9.55f,5.97f,4.56f);
        oval(19,9.52f,6.12f,2.23f,.735f,.678f);
        oval(13.95f,19.75f,6.91f,5.49f,.917f,.4f);
    }
    if(v>=23) {
        float row=32*qRound(v/32);
        oval(0,row+.54f,8,7.32f);
        oval(26.38f,row+.5f,4.16f,7.19f);
        if(v>=32) oval(15.35f,row+(v<row?-16:16),7.17f,7.98f);
    }
    float shade=(.86f*x*x+.14f*dist*dist)/(r*r);
    float light=ramp(1-y/r);
    bool big=r==32;
    QRgb body=big?qRgb(39,qRound(209-68*shade+15*light),qRound(237-20*shade+6*light)):
                  qRgb(82,qRound(214-40*shade+9*light),qRound(251-5*shade));
    QRgb ink=big?qRgb(qRound(149-62*shade+6*light),qRound(225-84*shade+6*light),qRound(219-8*shade)):
                 qRgb(qRound(139-33*shade),qRound(236-53*shade+6*light),243);
    return mix(back,mix(body,ink,spot),ramp(.5f+(r-dist)*.92f));
}

inline QImage build(const QImage &far,int shift) {
    QImage out(1024,448,QImage::Format_RGB32);
    QImage native(256,112,QImage::Format_RGB32);
    for(int y=0;y<112;y++)for(int x=0;x<256;x++)
        native.setPixel(x,y,far.pixel((x+256-shift)&255,y+80));
    auto softened=native.scaled(1024,448,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    for(int j=0;j<448;j++) {
        auto *p=reinterpret_cast<QRgb*>(out.scanLine(j));
        float y=80+(j+.5f)/4;
        for(int i=0;i<1024;i++) {
            float x=(i+.5f)/4;
            QRgb raw=softened.pixel(i,j);
            // Use the live cloud shapes where they overlap the two rows.
            // The pale blue range behind them is baked into this same layer.
            float t=std::clamp((y-88)/48,0.f,1.f);
            QRgb sky=mix(qRgb(24,146,251),qRgb(200,234,251),t);
            bool gap=(x>=136 && x<168)||(x>=232 && x<248);
            if(y>=120 && gap) sky=mix(sky,raw,ramp((y-120)/4));
            QRgb c=hill(sky,x-112,y-104,24);
            c=hill(c,(x>232?x-256:x)-16,y-112,24);
            c=hill(c,x-64,y-88,32);
            c=hill(c,x-200,y-80,32);
            if(y>=135 && !gap) {
                bool big=(x>=32 && x<96)||(x>=168 && x<232);
                // The two large domes continue below the small ones.
                // Keep the painted foam and mist at the foot of each.
                float mask=big?ramp((y-169)/4)*ramp((qRed(raw)-148)/38.f):
                               ramp((y-135)/3)*ramp((qRed(raw)-139)/30.f);
                c=mix(c,raw,mask);
            }
            p[i]=c;
        }
    }
    return out;
}
}
