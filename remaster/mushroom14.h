#pragma once
#include <cstring>
#include <cstdint>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QPainterPath>
#include <array>
#include <algorithm>
#include <cmath>

// The stationary caps are painted into BG2. Moving platforms are polygons.
// A complete tile and palette identify each shape, even if a player or
// another sprite obscures it. End caps and stems use the captured underlay.
class MushroomCaps {
    struct Cell { QPoint world; int kind; };
    QList<Cell> cells;
    static constexpr uint64_t keys[]={
        0xffb1af4b6a725351ULL,0xffaec16a464e0bb1ULL, // red and green centers
        0x5555ec97043898e0ULL,0x551d6d60a000df5aULL, // red ends
        0x095dd979a809b1fcULL,0xc5a3e505ab0bf392ULL, // green ends
        0xdac73d7376ceb267ULL,0xda114466dbed6f65ULL, // narrow stem
        0x6b75cac628a22e4cULL,0x8732e014e1bd3352ULL, // split neck
        0x394058cda7d85e45ULL,0xecef9c9efca8e185ULL, // split stem
        0x0bf9803701197ad4ULL,0x66639439c6c1785aULL, // wide neck
        0xf3304090139e9505ULL,0x38efdff088929345ULL  // wide stem
    };
    QImage surfaces[std::size(keys)];
    bool joined[6]{};
    QRgb capMean[6]{};

    static QRgb mix(QRgb a, QRgb b, float t) {
        t=std::clamp(t,0.f,1.f);
        auto lerp=[t](int x,int y){return qRound(x+(y-x)*t);};
        return qRgb(lerp(qRed(a),qRed(b)),lerp(qGreen(a),qGreen(b)),lerp(qBlue(a),qBlue(b)));
    }

    // Sample the live cap's cross section. Its two staggered rows of spots
    // wrap horizontally, with the lower row foreshortened at the underside.
    static QImage smooth(const std::array<QRgb,256> &tile) {
        QImage out(64,64,QImage::Format_RGB32);
        for(int j=0;j<64;++j) {
            const float y=(j+.5f)/4;
            auto sample=[&](int i,int lo,int hi){
                float f=std::clamp(y-.5f,float(lo),float(hi));
                int a=int(f),b=std::min(a+1,hi);
                return mix(tile[16*a+i],tile[16*b+i],f-a);
            };
            QRgb base=y<9.5f ? sample(0,0,9) : sample(8,9,15);
            QRgb upper=sample(8,1,7), lower=sample(0,10,15);
            auto pixels=reinterpret_cast<QRgb*>(out.scanLine(j));
            for(int i=0;i<64;++i) {
                float x=(i+.5f)/4;
                auto ellipse=[](float u,float v){
                    return std::clamp(.5f+(1-u*u-v*v)*5.f,0.f,1.f);
                };
                float front=ellipse((x-8)/5.35f,(y-4.5f)/3.65f);
                float rim=ellipse(std::min(x,16-x)/5.15f,(y-13.8f)/3.65f);
                pixels[i]=mix(mix(base,upper,front),lower,rim);
            }
        }
        return out;
    }
    static QImage sculpt(const std::array<QRgb,256> &tile,int kind) {
        // The curved ends have a broad shoulder and a much tighter return
        // at the underside. Mirror their outline, never their lighting.
        QImage out(64,64,QImage::Format_ARGB32);
        const bool cap=kind<6;
        out.fill(Qt::transparent);
        if(cap) {
            QPainter painter(&out);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.scale(4,4);
            if(kind&1) { painter.translate(16,0); painter.scale(-1,1); }
            QPainterPath path;
            path.moveTo(16,0);
            path.cubicTo(10,0,2,5.7,2,11);
            path.cubicTo(2,13.4,3.2,15,5,16);
            path.lineTo(16,16);
            path.closeSubpath();
            painter.fillPath(path,Qt::white);
        }
        for(int j=0;j<64;j++) for(int i=0;i<64;i++) {
            const float x=(i+.5f)/4,y=(j+.5f)/4;
            float total=0,ink=0,r=0,g=0,b=0;
            for(int dy=-2;dy<=2;dy++) for(int dx=-2;dx<=2;dx++) {
                int u=i/4+dx,v=j/4+dy;
                float sx=u+.5f-x,sy=v+.5f-y;
                float w=std::exp(-(cap?1.25f:.79f)*sx*sx-1.55f*sy*sy);
                total+=w;
                QRgb c=tile[16*std::clamp(v,0,15)+std::clamp(u,0,15)];
                if(!c) continue;
                ink+=w;
                r+=w*qRed(c);g+=w*qGreen(c);b+=w*qBlue(c);
            }
            if(ink<.00001f) continue;
            int alpha=cap?qAlpha(out.pixel(i,j)):
                qRound(255*std::clamp((ink/total-.5f)*4+.5f,0.f,1.f));
            out.setPixel(i,j,qRgba(qRound(r/ink),qRound(g/ink),qRound(b/ink),alpha));
        }
        if(cap) {
            // Reconstruct the foreshortened spot as the cap turns away.
            // Its lower edge picks up the same warm light as the DS tile.
            auto sample=[&](int x,int y){return tile[y*16+((kind&1)?15-x:x)];};
            for(int j=0;j<36;j++) for(int i=0;i<64;i++) {
                float x=(i+.5f)/4,y=(j+.5f)/4;
                float u=x-11.25f,v=y-4.59f;
                float a=(.864f*u-.504f*v)/4.12f,b=(.504f*u+.864f*v)/2.38f;
                float d=std::sqrt(a*a+b*b);
                if(d>2.1f) continue;
                int col=(kind&1)?63-i:i;
                auto c=out.pixel(col,j);
                if(!qAlpha(c)) continue;
                auto ink=mix(sample(12,1),sample(11,5),.55f+b*.62f);
                auto edge=mix(sample(7,4),sample(14,8),std::clamp((x+y-14.f)/5.f,0.f,1.f));
                auto ground=mix(c,edge,std::min((2.1f-d)*2.f,(9.f-y)*.48f));
                auto spot=mix(ground,ink,.5f+(1.f-d)*5.f);
                out.setPixel(col,j,(spot&0xffffffu)|(c&0xff000000u));
            }
        }
        return out;
    }
    void join(int kind) {
        if(joined[kind]) return;
        auto &cap=surfaces[kind];
        const auto &center=surfaces[(kind-2)/2];
        if(center.isNull() || cap.isNull()) return;
        for(int j=0;j<64;j++) for(int i=0;i<24;i++) {
            int x=(kind&1)?i:63-i;
            auto c=cap.pixel(x,j);
            // Continue the painted center through the join, including
            // the glint along the lower row of spots.
            float turn=std::clamp((j-28)/13.f,0.f,1.f);
            float s=std::clamp(1.f-i/4.f,0.f,1.f);
            s+=turn*(std::clamp((24.f-i)/11.f,0.f,1.f)-s);
            int src=j<36?0:std::min(31,qRound(i*1.15f));
            auto finish=mix(c,center.pixel(src,j),s*s*(3-2*s));
            cap.setPixel(x,j,(finish&0xffffffu)|(c&0xff000000u));
        }
        // Match the visible tile's mean in each channel. Fade the
        // correction at the join and at the endpoints of the SDR range.
        for(int shift:{0,8,16}) {
            double total=0,weight=0;
            int target=(capMean[kind]>>shift)&255;
            auto response=[&](int x,double v) {
                const int distance=(kind&1)?x:63-x;
                return std::min(1.,distance/12.)*v*(255.-v)/16384.;
            };
            for(int j=0;j<64;j++) for(int i=0;i<64;i++) {
                auto c=cap.pixel(i,j);
                int v=(c>>shift)&255;
                total+=(target-v)*qAlpha(c);
                weight+=response(i,v)*qAlpha(c);
            }
            double delta=std::clamp(total/std::max(1.,weight),-18.,18.);
            for(int j=0;j<64;j++) for(int i=0;i<64;i++) {
                auto c=cap.pixel(i,j);
                int v=(c>>shift)&255;
                unsigned value=std::clamp(qRound(v+delta*response(i,v)),0,255);
                cap.setPixel(i,j,(c&~(255u<<shift))|(value<<shift));
            }
        }
        joined[kind]=true;
    }
public:
    void begin(){cells.clear();}
    void observe(int left,int top,const uint16_t (&ids)[4],const uint8_t *vram,
                 unsigned mask,unsigned base,const uint16_t *palette) {
        if(!((ids[0]|ids[1]|ids[2]|ids[3])&0xf000)) return;
        uint64_t hash=14695981039346656037ULL;
        std::array<QRgb,256> tile{};
        for(int y=0;y<16;++y) for(int x=0;x<16;++x) {
            unsigned id=ids[(y/8)*2+x/8];
            int u=(x&7)^((id&1024)?7:0),v=(y&7)^((id&2048)?7:0);
            auto index=vram[(base+64*(id&1023)+8*v+u)&mask];
            if(!index) {
                hash*=1099511628211ULL;
                continue;
            }
            unsigned color=palette[(id>>12)*256+index]&32767;
            hash=(hash^(32768|color))*1099511628211ULL;
            auto expand=[](unsigned c){return (c<<3)|(c>>3);};
            tile[16*y+x]=qRgb(expand(color&31),expand((color>>5)&31),expand(color>>10));
        }
        const auto match=std::find(std::begin(keys),std::end(keys),hash);
        if(match==std::end(keys)) return;
        int kind=int(match-keys);
        if(surfaces[kind].isNull()) {
            surfaces[kind]=kind<2?smooth(tile):sculpt(tile,kind);
            if(kind>=2 && kind<6) {
                int r=0,g=0,b=0,count=0;
                for(auto c:tile) if(c) {
                    r+=qRed(c);g+=qGreen(c);b+=qBlue(c);count++;
                }
                capMean[kind]=qRgb((r+count/2)/count,(g+count/2)/count,(b+count/2)/count);
            }
        }
        if(kind<2) { join(2+kind*2);join(3+kind*2); }
        else if(kind<6) join(kind);
        cells.append({{left,top},kind});
    }

    void paint(QImage &art,const QImage &layers,QPoint camera,const QImage *under=nullptr) const {
        for(const auto &cell:cells) {
            QPoint p=cell.world-camera;
            auto &surface=surfaces[cell.kind];
            for(int j=std::max(0,-p.y());j<std::min(16,192-p.y());++j) {
                auto tags=layers.constScanLine(j+p.y());
                for(int i=std::max(0,-p.x());i<std::min(16,256-p.x());++i) {
                    const int tag=tags[(p.x()+i)*4+3];
                    if(cell.kind>=2) {
                        if(!under || (tag!=68 && tag!=66 && tag!=72)) continue;
                        const int x=p.x()+i,y=p.y()+j;
                        for(int dy=0;dy<4;dy++) {
                            auto *dst=reinterpret_cast<QRgb*>(art.scanLine(4*y+dy))+4*x;
                            for(int dx=0;dx<4;dx++) {
                                const auto color=surface.pixel(i*4+dx,j*4+dy);
                                int alpha=qAlpha(color);
                                if(!alpha && tag!=68) continue;
                                // Use the pre-BG2 plane where a rounded edge
                                // uncovers scenery. Never sample a sprite.
                                dst[dx]=alpha==255?qRgb(qRed(color),qGreen(color),qBlue(color)):
                                    mix(under->pixel(x,y),color,alpha/255.f);
                            }
                        }
                        continue;
                    }
                    if(tag!=68) continue;
                    for(int k=0;k<4;++k)
                        std::memcpy(art.scanLine((p.y()+j)*4+k)+(p.x()+i)*16,
                                    surface.constScanLine(j*4+k)+i*16,16);
                }
            }
        }
    }
};
