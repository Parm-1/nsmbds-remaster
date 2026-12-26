#pragma once
#include <QPainter>
#ifdef SINGLEDECK_NATIVE
#include "rows.h"
#endif
#include "hills43.h"
#include <xbrz/xbrz.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

// A01_1 daytime parallax. DS text scroll registers are whole texels.
// Recover only the fractional position inside the observed register cell.
struct Panorama61 {
    QImage hills,banks,ridge;
    // Grade once, before either repeat is filtered into the scenery.
    // Work in straight RGB so translucent edges keep their original alpha.
    void gradeDaylight() {
        for(auto image:{&banks,&hills}) {
            for(int y=0;y<image->height();++y) {
                auto row=reinterpret_cast<QRgb*>(image->scanLine(y));
                for(int x=0;x<image->width();++x) {
                    if(!qAlpha(row[x])) continue;
                    QRgb c=qUnpremultiply(row[x]);
                    int r=qRed(c),g=qGreen(c),b=qBlue(c);
                    if(image==&banks) {
                        // Bring the cloud base back toward the DS cyan.
                        // Keep the highlights and contrast of the Wii lobes.
                        g+=(255-g)*4/9;
                        r+=(255-r)/12;
                    } else {
                        // Blue separates the gold and peach materials in
                        // the Wii plate. Ease across their antialiased join.
                        int peach=std::clamp(b-55,0,40);
                        r+=(255-r)/6;
                        g=std::max(0,g-14+peach/4);
                        b=std::min(255,b+peach/4);
                    }
                    row[x]=qPremultiply(qRgba(r,g,b,qAlpha(c)));
                }
            }
        }
    }
    int reg[4]{};
    float wind[3]{};
    int bankHalf[3]{};
    int previous=0;
    float camera=0, velocity=0;
    bool moving=false;
    bool valid=false;
    int skyOrigin=0;
    // For the 1-1 vertical pan only. The register rows select source
    // texels, while the quarter-texel offsets place the two finished plates.
    struct Climb {
        int nearRows=0,farRows=0,nearPixels=0,farPixels=0;
        explicit operator bool() const { return nearRows!=0; }
    } climb;
#ifdef SINGLEDECK_NATIVE
    void followHeight(int y,int nearY) {
        const int rise=304-y;
        if(rise<=0 || rise>128) return;
        // BG3 advances 13/64 and BG1 advances 3/32. Both references
        // round down in *world* coordinates. Require both live registers.
        const int near=(13*rise+63)/64,far=(3*rise+31)/32;
        if(nearY!=288-near || skyOrigin!=288-far) return;
        climb={near,far,(13*rise+8)/16,(3*rise+4)/8};
    }
#endif
    void scan(unsigned y,unsigned x,unsigned origin,[[maybe_unused]] bool climbing=false) {
        if(!y) {skyOrigin=origin;climb={};}
#ifdef SINGLEDECK_NATIVE
        // Per-line BG1 wind changes at source rows 9, 56 and 89.
        // On a climb row 60 can still belong to the middle band.
        if(climbing && skyOrigin>=276 && skyOrigin<288 && y>unsigned(288-skyOrigin))
            y-=288-skyOrigin;
        if(y==0 || y==23 || y==60)
            bankHalf[y==0 ? 0 : y==23 ? 1 : 2]=(x>>8)&1;
#endif
        if(y==0) reg[0]=x&255;
        if(y==23) reg[1]=x&255;
        if(y==60) reg[2]=x&255;
        if(y==110) reg[3]=x&255;
    }
    // Only the illustrated background gets an estimated subpixel camera.
    // The terrain, native camera and visibility tests keep the original
    // coordinates. Intersect both independently quantized parallax bands
    // with the current camera pixel before using a motion prediction.
    void advance(int scroll,int nearX) {
        float lo=0,hi=1;
        auto constrain=[&](int cell,float rate) {
            float delta=std::remainder(scroll*rate-cell,256.f);
            lo=std::max(lo,-delta/rate);
            hi=std::min(hi,(1.f-delta)/rate);
        };
        constrain(nearX,13.f/64);
        constrain(reg[3],3.f/32);
        const int step=scroll-previous;
        const bool connected=valid && std::abs(step)<=8 && lo<hi;
        const float last=camera;
        if(lo>=hi) camera=scroll;
        else {
            const float middle=scroll+.5f*(lo+hi);
            float target=middle;
            if(connected && moving) {
                // Let measured acceleration pull the predictor towards
                // the center. Hold a stopped camera instead of coasting.
                target=step ? .68f*(last+velocity)+.32f*middle : last;
            }
            // Keep the reprojected float inside its cell even near the end
            // of the course, where rounding can otherwise cross a boundary.
            constexpr float inset=1.f/1024;
            camera=std::clamp(target,scroll+lo+inset,scroll+hi-inset);
        }
        const float travel=connected ? camera-last : 0.f;
        velocity=connected && moving ? .55f*velocity+.45f*travel : travel;
        moving=connected;

        for(int i=0;i<3;++i) {
            float speed=(3-i)/8.f;
            float estimate=wind[i]+travel*3.f/32.f+speed;
            float residual=std::remainder(estimate-reg[i],256.f);
            if(!connected || residual < -.5f || residual>1.5f)
                residual=.5f;
            wind[i]=reg[i]+std::clamp(residual,0.f,.999f);
        }
        valid=lo<hi;
        previous=scroll;
    }
    void clouds(QImage &art,const QImage &layers,const QImage &cloud,const QRect &underlay={},int drop=0) const {
        if(cloud.isNull()) return;
        // Clip pixel by pixel. A passing object must not toggle the
        // entire cloud between a DS sprite and a different Wii contour.
        QRegion sky;
        for(int y=0;y<81+drop;++y) {
            auto tag=layers.constScanLine(y);
            int start=-1;
            for(int x=0;x<=256;++x) {
                bool skyPixel=x<256 && tag[4*x+3]==66 && tag[4*x+2]==251;
                if(skyPixel && start<0) start=x;
                if(!skyPixel && start>=0) {
                    sky+=QRect(start*4,y*4,(x-start)*4,4);
                    start=-1;
                }
            }
        }
        drawBanks(art,cloud,sky,drop);
        // Keep the original clip spans. Merging the cap rectangle into
        // them changes Qt's interpolation rounding elsewhere on the row.
        if(!underlay.isEmpty()) drawBanks(art,cloud,QRegion(underlay));
    }
    void drawBanks(QImage &art,const QImage &cloud,const QRegion &sky,int drop=0) const {
        QPainter p(&art);
        p.setClipRegion(sky);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.scale(4,4);
        p.setPen(Qt::NoPen);
        p.fillRect(QRect(0,0,256,81+drop),QColor(24,146,251));
        // Preserve each DS wind band and horizontal span, leaving enough
        // height for the crowns. The distant banks fade into the sky.
        struct Cloud { int x,y,w,h,band,shape; };
        constexpr Cloud spans[]={{56,-17,96,24,0,1},{152,12,80,21,1,0},{8,26,96,23,1,2},
            {208,53,48,11,2,1},{106,53,69,17,2,0},{32,61,48,11,2,2},{160,69,48,11,2,1}};
        for(auto c:spans) for(int wrap:{-256,0,256}) {
            const float offset=climb ? climb.farPixels*.25f : float(drop);
            QRectF box(c.x+wrap-wind[c.band],c.y+offset,c.w,c.h);
            if(box.right()<=0 || box.left()>=256) continue;
            p.setOpacity(c.band==2 ? .27 : .99);
#ifdef SINGLEDECK_NATIVE
            // Bind the alternate silhouettes to the ninth bit of the DS wind
            // register. A cloud which crosses the wrap keeps its own profile.
            if(!banks.isNull() && ((bankHalf[c.band]+wrap/256)&1)) {
                const int shape=(c.shape+(c.band==1 ? 1 : 2))%3;
                box.setTop(box.top()+(c.shape==1 ? -1.5 : 1.75));
                p.save();
                p.translate(box.right(),box.top());
                p.scale(-1,1);
                p.drawImage(QRectF(QPointF{},box.size()),banks,QRectF(0,shape*112,384,112));
                p.restore();
                continue;
            }
#endif
            if(banks.isNull()) p.drawImage(box,cloud,QRectF(9,17,238,86));
            else p.drawImage(box,banks,QRectF(0,c.shape*112,384,112));
        }
    }
    static float fraction(float value,int reported) {
        float f=std::remainder(value-reported,256.f);
        return f>=-.3f && f<1.31f ? std::clamp(f,0.f,1.f) : 0.f;
    }
    // Only reuse a shifted plate if every overlapping native texel agrees.
    // The two sides need fresh guard texels for contour and sprite filters.
    struct Plate {
        QImage previous,output;
        int origin=0;
        static constexpr int top=90;
        static QImage render(const QImage &src,bool front,int origin,const QImage &hills) {
            QImage plate(src.width()*4,768,front?QImage::Format_ARGB32_Premultiplied:QImage::Format_RGB32);
            {
                QPainter painter(&plate);
                painter.setCompositionMode(QPainter::CompositionMode_Source);
                painter.setRenderHint(QPainter::SmoothPixmapTransform);
                painter.setClipRect(QRect(0,top*4,plate.width(),(192-top)*4));
                painter.drawImage(plate.rect(),src);
            }
            if(front) {
                // Only opaque interiors take extra leaf and stripe detail.
                QImage detail(plate.size(),QImage::Format_ARGB32);
                xbrz::scale(4,reinterpret_cast<const uint32_t*>(src.constBits()),
                            reinterpret_cast<uint32_t*>(detail.bits()),src.width(),192,
                            xbrz::ColorFormat::ARGB_UNBUFFERED,{},top,192);
                for(int y=top*4;y<768;++y) {
                    auto dst=reinterpret_cast<QRgb*>(plate.scanLine(y));
                    auto row=reinterpret_cast<const QRgb*>(detail.constScanLine(y));
                    for(int x=0;x<plate.width();++x) {
                        auto a=dst[x],b=row[x];
#ifdef SINGLEDECK_NATIVE
                        // Follow the DS canopy silhouette through partial
                        // coverage too. The plate stores premultiplied color.
                        if(qAlpha(b) && qGreen(b)>qRed(b)+55 && qGreen(b)>qBlue(b)+20 &&
                           (qAlpha(a)!=255 || qAlpha(b)!=255)) {
                            QRgb leaf=qPremultiply(b);
                            auto mix=[](int x,int y){ return (3*x+5*y+4)/8; };
                            dst[x]=qRgba(mix(qRed(a),qRed(leaf)),mix(qGreen(a),qGreen(leaf)),
                                         mix(qBlue(a),qBlue(leaf)),mix(qAlpha(a),qAlpha(leaf)));
                            continue;
                        }
#endif
                        if(a==b || qAlpha(a)!=255 || qAlpha(b)!=255) continue;
                        int weight=qGreen(b)>qRed(b)+20 ? 6 : 3;
                        auto blend=[&](int l,int r) {return (l*(8-weight)+r*weight+4)/8;};
                        dst[x]=qRgb(blend(qRed(a),qRed(b)),blend(qGreen(a),qGreen(b)),blend(qBlue(a),qBlue(b)));
                    }
                }
            }
            if(front && !hills.isNull()) {
                QPainter p(&plate);
                p.setCompositionMode(QPainter::CompositionMode_DestinationOver);
                // The first 256 columns belong to the castle.
                for(int base=std::max(256,origin/256*256);base<origin+src.width();base+=256)
                    p.drawImage((base-origin)*4,96*4,hills);
            } else if(!front && !hills.isNull()) {
                // BG1 wraps at 256 texels, including the two cache margins.
                QPainter p(&plate);
                const int phase=origin&255;
                p.drawImage(-phase*4,96*4,hills);
                if(phase+src.width()>256) p.drawImage((256-phase)*4,96*4,hills);
            } else hills43::paint(plate,src,front);
            return plate;
        }
        const QImage &update(const QImage &src,int x,bool front,const QImage &hills={}) {
            int delta=x-origin;
            int from=std::max(0,delta),to=std::max(0,-delta);
            int width=256-std::abs(delta);
            bool reuse=!previous.isNull() && width>=248;
            for(int y=top-2;reuse && y<192;++y)
                reuse=!std::memcmp(previous.constScanLine(y)+4*from,src.constScanLine(y)+4*to,4*width);
            if(reuse && delta==0) return output;
            if(!reuse) output=render(src,front,x,hills);
            else {
                constexpr int guard=4;
                int span=guard+std::abs(delta),crop=span+guard;
                auto left=render(src.copy(0,0,crop,192),front,x,hills);
                auto right=render(src.copy(256-crop,0,crop,192),front,x+256-crop,hills);
                for(int y=top*4;y<768;++y) {
                    auto row=output.scanLine(y);
                    std::memmove(row+16*to,row+16*from,16*width);
                    std::memcpy(row,left.constScanLine(y),16*span);
                    std::memcpy(row+16*(256-span),right.constScanLine(y)+16*guard,16*span);
                }
            }
            previous=src.copy();
            origin=x;
            return output;
        }
    } foreground,background;
    // Reconstruct the two unobstructed ridges independently. Match the
    // DS sampling planes before placing the castle, plants and coins.
    float ridges(QImage &art,const QImage &layers,const QImage &nearPlane,
                 const QImage &farPlane,int nearX,QRect palace,const QRegion &replacedPlants,bool atmosphere=false,int drop=0,int skyDrop=0) {
        const float nx=4*fraction(camera*13.f/64,nearX);
        const float fx=4*fraction(camera*3.f/32,reg[3]);
        constexpr int top=90,end=192;
        QImage front(256,192,QImage::Format_ARGB32_Premultiplied);
        front.fill(0);
        for(int y=top+climb.nearRows;y<end;++y) {
            auto n=reinterpret_cast<const QRgb*>(nearPlane.constScanLine(y));
            auto f=reinterpret_cast<const QRgb*>(farPlane.constScanLine(y));
            auto dst=reinterpret_cast<QRgb*>(front.scanLine(y-climb.nearRows));
            for(int x=0;x<256;++x) {
                if(n[x]==f[x]) continue;
                // Keep two native texels under the painted lawn on each
                // side so its antialiased fringe always lands on grass.
                if(!palace.isEmpty() && (palace.contains(x,y) ||
                   (y>=150+drop && y<174+drop && x+nearX>=26 && x+nearX<178))) continue;
                // Keep the original leaf line in front of the smooth domes.
                if(!hills.isNull() && nearX+x>=272 && hills43::band(n[x])>=2) continue;
                dst[x]=n[x];
            }
        }
        // The filtered edge can reveal part of the last texel. Extend
        // the observed row instead of sampling transparent padding.
        if(climb)
            std::memcpy(front.scanLine(end-climb.nearRows),
                        front.constScanLine(end-climb.nearRows-1),256*4);
        const auto &near=foreground.update(front,nearX,true,hills);
        // Keep the cached ridge in BG1 coordinates even while the
        // opening camera reveals fewer rows at the bottom of the LCD.
        QImage aligned;
        if(skyDrop) {
            aligned=farPlane.copy(0,skyDrop,256,192);
        }
        const auto &far=background.update(skyDrop ? aligned : farPlane,reg[3],false,ridge);
        // A translated 1:1 QPainter blit rounds to whole pixels. Filter
        // contiguous rows explicitly so even slow camera steps stay visible.
        auto shift=[](QRgb *dst,const QRgb *row,float phase) {
            const int offset=int(phase);
            const unsigned t=qRound((phase-offset)*256);
            const int count=1023-offset;
            row+=offset;
            for(int i=0;i<count;++i) {
                const unsigned a=row[i],b=row[i+1];
                auto blend=[&](unsigned l,unsigned r) {
                    constexpr unsigned mask=0x00ff00ff;
                    return ((((l&mask)*(256-t)+(r&mask)*t+0x00800080)>>8)&mask);
                };
                dst[i]=blend(a,b)|(blend(a>>8,b>>8)<<8);
            }
            std::fill(dst+count,dst+1024,row[count]);
        };
        auto *pixels=art.bits();
        int stride=art.bytesPerLine();
        const int farOffset=climb ? climb.farPixels : skyDrop*4;
        const int firstRow=94*4+farOffset;
        auto renderRows=[&](int begin,int stop) {
        alignas(16) QRgb frontRow[1024],backRow[1024];
        for(int y=begin;y<stop;++y) {
            auto tags=layers.constScanLine(y/4);
            auto dst=reinterpret_cast<QRgb*>(pixels+y*stride);
            if(y-climb.nearPixels<top*4) std::fill_n(frontRow,1024,0);
            else shift(frontRow,reinterpret_cast<const QRgb*>(near.constScanLine(y-climb.nearPixels)),nx);
            shift(backRow,reinterpret_cast<const QRgb*>(far.constScanLine(y-farOffset)),fx);
            for(int i=0;i<1024;i+=4) {
                int tag=tags[i+3];
                // New contours uncover parts of the original decoration.
                // Fill those holes with the same moving ridges as their neighbors.
                if(tag!=66 && tag!=72 && !(tag==68 && replacedPlants.contains(QPoint(i/4,y/4)))) continue;
                for(int x=i;x<i+4;++x) {
                    QRgb a=frontRow[x],b=backRow[x];
                    if(qAlpha(a)==255){dst[x]=a;continue;}
                    // Only the independently scrolling distant ridge picks
                    // up sky light. Blend before the nearer silhouette.
                    if(atmosphere && qBlue(b)<250 && qRed(b)>145) {
                        int air=std::clamp((250-qBlue(b))*2,0,36);
                        auto tint=[&](int c,int sky){return (c*(256-air)+sky*air+128)>>8;};
                        b=qRgb(tint(qRed(b),180),tint(qGreen(b),222),tint(qBlue(b),251));
                    }
                    if(!a){dst[x]=b;continue;}
                    int t=255-qAlpha(a);
                    auto over=[&](int u,int v){return std::min(255,u+(t*v+127)/255);};
                    dst[x]=qRgb(over(qRed(a),qRed(b)),over(qGreen(a),qGreen(b)),over(qBlue(a),qBlue(b)));
                }
            }
        }
        };
#ifdef SINGLEDECK_NATIVE
        sd::drawRows(firstRow,end*4,renderRows);
#else
        renderRows(firstRow,end*4);
#endif
        return nx;
    }
};
