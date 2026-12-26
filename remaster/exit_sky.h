#pragma once
#include "cloud88.h"
#include "foliage_edge.h"

// A02 exit. Two transparent banks travel together over a slower sky.
// Keep the whole repeat in each atlas so a wrap never crops a crown.
struct ExitSky {
    QImage sky,clouds,ridge;

    void load(const QImage &banks,const QImage &hills) {
        if(banks.isNull()) { *this={}; return; }
        sky=QImage(1024,136*4,QImage::Format_RGB32);
        clouds=QImage(1024,224,QImage::Format_ARGB32_Premultiplied);
        clouds.fill(Qt::transparent);
        // DS ramp starts at row 64. Fit the channel slopes to the
        // original two-row palette steps, sampling at 4x resolution.
        for(int i=0;i<sky.height();++i) {
            double t=std::clamp((i+.5)/4.-64.,0.,61.);
            std::fill_n(reinterpret_cast<QRgb*>(sky.scanLine(i)),1024,
                        qRgb(qRound(24+3.72*t),qRound(146+1.74*t),251));
        }
        // The ridge moves independently of the clouds. Bake the same
        // sky ramp behind its curved coverage to erase the DS outline.
        ridge={};
        if(!hills.isNull()) {
            ridge=sky.copy(0,72*4,1024,64*4);
            QPainter painter(&ridge);
            painter.drawImage(0,0,hills);
        }
        QPainter back(&sky),front(&clouds);
        // Integrated RGB above clear sky, in native pixel units. The
        // far atlas starts at the small left cloud of the lower group.
        using Bank=Cloud88;
        back.drawImage(120*4,0,Bank::shape(banks,0,80,20,4,64809,42751));
        auto wide=Bank::shape(banks,2,96,22,0,77932,51647);
        for(int x:{-24,232}) back.drawImage(x*4,13*4,wide);
        back.drawImage(0,38*4,Bank::shape(banks,1,48,13,0,11312,8112));
        back.drawImage(64*4,30*4,Bank::shape(banks,0,80,22,0,34927,24816));
        back.drawImage(120*4,46*4,Bank::shape(banks,2,48,13,0,11312,8112));
        front.drawImage(96*4,0,Bank::shape(banks,1,134,32,14,200237,123602));
        front.drawImage(0,29*4,Bank::shape(banks,2,134,27,0,337000,205000));
    }

    static int edge(const QImage &plane,int y,int threshold,int width) {
        auto lit=[&](int x){return qRed(plane.pixel(x&255,y))>threshold;};
        for(int x=0;x<256;++x) if(lit(x) && !lit(x+255)) {
            int n=1;
            while(n<=width && lit(x+n)) ++n;
            if(n==width) return x;
        }
        return -1;
    }

    static bool matchesRidge(const QImage &far,int shift) {
        // Two disjoint silhouettes, checked across the circular seam.
        for(int x=0;x<256;++x) {
            int u=(x+shift)&255;
            bool hill=(u>=60 && u<68) || (u>=140 && u<180);
            if(hill!=(qBlue(far.pixel(x,80))!=251)) return false;
        }
        return true;
    }

    bool paint(QImage &art,const QImage &layers,const QImage &near,const QImage &far,int shift,const QRect &underlay={}) const {
        if(sky.isNull()) return false;
        // Scan the planes before sprites and HUD. Only the near clouds
        // exceed 140 red. Both pairs must agree on their separation.
        int f=edge(far,8,24,80),n=edge(near,2,140,125);
        if(f<0 || n<0 || edge(far,52,24,48)!=f || edge(near,40,140,125)!=((n+163)&255)) return false;
        const bool hills=!ridge.isNull() && matchesRidge(far,shift);
        QRegion clip(underlay);
        for(int y=0;y<(hills?136:121);++y) {
            auto row=layers.constScanLine(y);
            int start=-1;
            for(int x=0;x<=256;++x) {
                bool open=x<256 && (row[4*x+2]==251 || (hills && y>=72)) &&
                    (row[4*x+3]==66 || (y<56 && row[4*x+3]==72));
                if(open && start<0) start=x;
                if(!open && start>=0) {
                    clip+=QRect(start*4,y*4,(x-start)*4,4);
                    start=-1;
                }
            }
        }
        if(clip.isEmpty()) return false;
        QPainter p(&art);
        p.setClipRegion(clip);
        for(int dx:{-256,0}) p.drawImage((((f-120+256)&255)+dx)*4,0,sky);
        if(hills) for(int dx:{0,256}) p.drawImage((dx-shift)*4,72*4,ridge);
        for(int dx:{-256,0}) p.drawImage((((n-97+256)&255)+dx)*4,0,clouds);
        p.end();
        if(hills) foliage::paint(art,layers,near,far,ridge,shift);
        return true;
    }
};
