#pragma once
#include <QImage>
#include <QPoint>
#include <algorithm>
#include <array>

// Reconstruct the aperture and the gallery before the foreground, actors
// and counters are drawn. The two captured planes are cumulative.
namespace cave60 {
// The 1-2 bonus room has a single BG1 rock painting. Unlike the main
// gallery it has no second plane or amber lamps. Preserve black openings
// and apply a small amount of Wii relief only inside the blue facets.
inline void prepareBonus(QImage &out,const QImage &layers,const QImage &plane,
                         const QImage &field,const std::array<QPoint,192> &origin) {
    if(out.isNull()) out=QImage(256,192,QImage::Format_RGBA8888);
    for(int y=0;y<192;++y) {
        auto src=reinterpret_cast<const QRgb*>(plane.constScanLine(y));
        auto above=reinterpret_cast<const QRgb*>(plane.constScanLine(std::max(0,y-1)));
        auto below=reinterpret_cast<const QRgb*>(plane.constScanLine(std::min(191,y+1)));
        auto grain=field.isNull()?nullptr:field.constScanLine((origin[y].y()*2)&511);
        auto tags=layers.constScanLine(y);
        auto dst=out.scanLine(y);
        for(int x=0;x<256;++x,dst+=4) {
            const QRgb c=src[x];
            const int blue=qBlue(c);
            int detail=0;
            if(blue) {
                // Recover a little local contrast before the display filter.
                const int around=qBlue(above[x])+qBlue(below[x])+
                    qBlue(src[std::max(0,x-1)])+qBlue(src[std::min(255,x+1)]);
                const int texture=grain?grain[(origin[y].x()+x)&255]-128:0;
                detail=std::clamp((4*blue-around)/20+texture*std::min(blue,64)/384,-7,7);
            }
            dst[0]=std::clamp(qRed(c)+detail/2,0,255);
            dst[1]=std::clamp(qGreen(c)+detail*3/4,0,255);
            dst[2]=std::clamp(blue+detail,0,255);
            dst[3]=tags[4*x+3];
        }
    }
}

struct Light {
    int blue=0,amber=0,contact=0;
    void add(Light b,int sign) {
        blue+=sign*b.blue;
        amber+=sign*b.amber;
        contact+=sign*b.contact;
    }
};
using Field=std::array<Light,128*96>;
inline void soften(const Field &src,Field &dst,int w,int h,int radius) {
    const int n=2*radius+1;
    for(int y=0;y<h;++y) {
        auto row=src.data()+w*y;
        Light sum;
        for(int dx=-radius;dx<=radius;++dx) sum.add(row[std::max(0,dx)],1);
        for(int x=0;x<w;++x) {
            dst[x*h+y]={(sum.blue+n/2)/n,(sum.amber+n/2)/n,(sum.contact+n/2)/n};
            sum.add(row[std::max(0,x-radius)],-1);
            sum.add(row[std::min(w-1,x+radius+1)],1);
        }
    }
}
inline void prepare(QImage &out,const QImage &layers,const QImage &nearPlane,
                    const QImage &farPlane,const QImage &field,int dx,int dy,bool lamps=false) {
    if(out.isNull()) out=QImage(256,192,QImage::Format_RGBA8888);
    Field light{},scratch;
    for(int y=0;y<192;++y) {
        const auto near=reinterpret_cast<const QRgb*>(nearPlane.constScanLine(y));
        const auto far=reinterpret_cast<const QRgb*>(farPlane.constScanLine(y));
        const auto tag=layers.constScanLine(y);
        for(int x=0;x<256;++x) {
            auto &l=light[(y/2)*128+x/2];
            // Do not let occluded lamps shine through an opaque rock wall.
            if(tag[4*x+3]==66 || (tag[4*x+3]!=72 && near[x]==far[x]))
                l.amber+=std::max(0,qRed(far[x])-qBlue(far[x])-5);
            else l.blue+=std::min(96,qBlue(near[x]));
            if(tag[4*x+3]==68 && tag[4*x+2]>tag[4*x] && tag[4*x+2]<125)
                l.contact+=64;
        }
    }
    for(int radius:{5,3}) {
        soften(light,scratch,128,96,radius);
        soften(scratch,light,96,128,radius);
    }
    for(int y=0;y<192;++y) {
        const auto near=reinterpret_cast<const QRgb*>(nearPlane.constScanLine(y));
        const auto far=reinterpret_cast<const QRgb*>(farPlane.constScanLine(y));
        const auto grain=field.isNull()?nullptr:field.constScanLine(((dy+y)*2)&511);
        auto dst=out.scanLine(y);
        auto layer=layers.constScanLine(y);
        for(int x=0;x<256;++x,dst+=4,layer+=4) {
            const auto &l=light[(y/2)*128+x/2];
            const float glow=std::min(1.f,l.amber/100.f);
            const float shadow=1.f-std::min(.29f,l.contact*.002f);
            const auto c=near[x];
            float r=qRed(c),g=qGreen(c),b=qBlue(c);
            if(layer[3]==72 || (layer[3]!=66 && c!=far[x])) {
                // The almost-black green fill is solid BG3. Keep its
                // occlusion, and tie low-contrast grain to BG3's own scroll.
                float shade=std::clamp(1.f-b/70.f,0.f,1.f);
                float bounce=l.blue*.022f;
                float detail=grain ? (grain[(dx+x)&255]-128)*.14f : 0.f;
                float fill=std::max(0.f,5.f+detail+bounce);
                // The DS shadow floor is nearly black with a trace of green.
                // Preserve faint mineral detail without a constant blue veil.
                r=.94f*r+shade*.54f*fill;
                g=.97f*g+shade*.39f*fill;
                b=.905f*b+shade*.57f*fill;
            } else {
                // Recede the far facets, keeping the amber shafts luminous.
                // Fade the correction through warm lamp pixels. Their red
                // channel already has the amber bounce added below.
                float lamp=std::clamp((r-b-4.f)/24.f,0.f,1.f);
                r=.96f*r+2.f-lamp*5.f;
                g=.96f*g+2.f-lamp;
                b=.935f*b+1.f+lamp*4.5f;
            }
            auto byte=[&](float v){return std::clamp(qRound(v*shadow),0,255);};
            // Diffuse the light field only in the distant gallery.
            // Preserve the core brightness and the near rock's black floor.
            if(lamps && layer[3]==66) {
                const float light=glow*.105f*std::min(1.f,g/48.f);
                r+=light*(255.f-r);
                g+=light*.58f*(255.f-g);
                b+=light*.18f*(255.f-b);
            }
            dst[0]=byte(r+glow*22.f);
            dst[1]=byte(g+glow*13.f);
            dst[2]=byte(b+glow*4.f);
            dst[3]=layer[3];
        }
    }
}
}
