#pragma once
#include <QHash>
#include <QImage>
#include <QPainter>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <utility>
#include <xbrz/xbrz.h>

// Process the live 16x16 BG2 coin. Nintendo DS controls tile selection,
// palette and removal. The filter only changes the displayed pixels.
struct CoinTiles {
    struct Cell { QPoint location; uint32_t key; };
    QList<Cell> cells;
    bool glow=false;
    static constexpr uint32_t edgePose=0x37216ee6u;
    void load(const QImage &sheet) {
        frames.clear();
        for(int pose=0;pose<4;pose++) {
            auto &face=goldFrames[pose];
            face=sheet.size()==QSize(96,384) ? sheet.copy(0,96*pose,96,96) : QImage{};
            goldCoverage[pose].reset();
            if(!face.isNull()) {
                // One mask cell covers four by four scene texels. Rasterize
                // with the same Qt sampling rule used by paintFaces.
                QImage mask(64,64,QImage::Format_ARGB32_Premultiplied);
                mask.fill(0);
                QPainter p(&mask);
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.drawImage(mask.rect(),face);
                p.end();
                for(int y=0;y<64;++y) for(int x=0;x<64;++x)
                    if(qAlpha(mask.pixel(x,y))) goldCoverage[pose].set(16*(y/4)+x/4);
            }
        }
#ifdef SINGLEDECK_NATIVE
        for(int pose=0;pose<4;++pose)
            for(int step=0;step<3;++step)
                nativeSpin[pose][step]=tween(goldFrames[pose],goldFrames[nextPose[pose]],(step+1)*.25f);
        nativePose=-1;
        spinStep=3;
        spinObserved=false;
#endif
    }
    void begin() {
        cells.clear();
        visible.clear();
        glowLayers={};
#ifdef SINGLEDECK_NATIVE
        restored={};
        if(!spinObserved) {
            nativePose=-1;
            spinStep=3;
        }
        spinObserved=false;
#endif
    }

#ifdef SINGLEDECK_NATIVE
    const QRegion &restoredCells() const { return restored; }
#endif

    void observe(int left, int top, const uint16_t (&ids)[4],
                 const uint8_t *vram, unsigned mask, unsigned base,
                 const uint16_t *palette) {
        // Slot zero is shared by course tile palettes. Check the complete
        // 2x2 metatile and require the coin's transparent gold silhouette.
        if (ids[0]!=0x000e || ids[1]!=0x000f || ids[2]!=0x0010 || ids[3]!=0x0011)
            return;
        std::array<QRgb,256> colors{};
        uint32_t hash=2166136261u;
        unsigned ink=0, gold=0;
        for (int y=0;y<16;++y) for (int x=0;x<16;++x) {
            const auto tile=ids[(y/8)*2+x/8];
            const auto index=vram[(base+64*tile+8*(y&7)+(x&7))&mask];
            const auto value=index?qFromLittleEndian<quint16>(palette+index)&32767u:0u;
            hash=(hash^(value+(index?32768u:0u)))*16777619u;
            if (!index) continue;
            const auto expand=[](unsigned c) { return (c<<3)|(c>>3); };
            const int r=expand(value&31), g=expand((value>>5)&31), b=expand(value>>10);
            colors[y*16+x]=qRgb(r,g,b);
            ++ink;
            gold+=(r>=g && r>=144 && g>=81 && g>b+32);
        }
        // Edge-on gold has 51 qualifying samples out of 64. Do not
        // relax the palette heuristic for unrelated cells.
        if (hash!=edgePose && (ink<12 || ink>204 || gold*10<ink*8)) return;
        if (!frames.contains(hash)) {
            // Eight or fewer native phases are expected. A small limit
            // also bounds memory if course assets change at runtime.
            if (frames.size()>=32) {
                if (!cells.isEmpty()) return;
                frames.clear();
            }
            Frame frame;
            frame.colors=colors;
            QImage source(20,20,QImage::Format_ARGB32);
            source.fill(0);
            for(int y=0;y<16;++y)
                std::copy_n(colors.begin()+y*16,16,reinterpret_cast<QRgb *>(source.scanLine(y+2))+2);
            QImage expanded(120,120,QImage::Format_ARGB32);
            xbrz::scale(6,reinterpret_cast<const uint32_t *>(source.constBits()),
                        reinterpret_cast<uint32_t *>(expanded.bits()),20,20,xbrz::ColorFormat::ARGB_UNBUFFERED);
            frame.art=expanded.copy(12,12,96,96).convertToFormat(QImage::Format_ARGB32_Premultiplied);
            frames.insert(hash,std::move(frame));
        }
        if (cells.size()<256)
            cells.append({QPoint(left,top),hash});
    }

    void prepare(QImage &input,const QImage &layers,const QImage &background,QPoint camera,bool illustrated) {
        if(glow && !cells.isEmpty()) glowLayers=layers;
#ifdef SINGLEDECK_NATIVE
        // Each room updates its gold tile pages together. Recover the spin
        // from the current draw, including after a cut or missing snapshot.
        int latest=illustrated && !cells.isEmpty() ? goldPose(cells.front().key) : -1;
        for(const Cell &cell:cells)
            if(goldPose(cell.key)!=latest) latest=-1;
        if(latest!=nativePose) {
            spinStart=nativePose;
            spinStep=nativePose>=0 && nextPose[nativePose]==latest ? 0 : 3;
            nativePose=latest;
        } else if(spinStep<3) {
            ++spinStep;
        }
        spinObserved=true;
#endif
        for (const Cell &cell:cells) {
            if(cell.key==edgePose && (!illustrated || goldFrames[3].isNull())) continue;
            const Frame &frame=frames.constFind(cell.key).value();
            const QRect box(cell.location-camera,QSize(16,16));
            const QRect visibleBox=box.intersected(layers.rect());
            QRegion allowed;
            bool any=false;
            for(int y=visibleBox.top();y<=visibleBox.bottom();++y) {
                const auto *row=layers.constScanLine(y);
                const auto *under=reinterpret_cast<const QRgb *>(background.constScanLine(y));
                auto *out=reinterpret_cast<QRgb *>(input.scanLine(y));
                for(int x=visibleBox.left();x<=visibleBox.right();++x) {
                    const uchar *p=row+4*x;
                    const auto native=frame.colors[(y-box.y())*16+x-box.x()];
                    if (native && p[3]==68 && qRgb(p[0],p[1],p[2])==native) {
                        out[x]=under[x];
#ifdef SINGLEDECK_NATIVE
                        if(illustrated) restored+=QRect(x,y,1,1);
#endif
                        any=true;
                        allowed+=QRect(x*4,y*4,4,4);
                    } else if (!native && (p[3]==66 || p[3]==72)) {
                        // Let the smoothed outline meet the backdrop.
                        allowed+=QRect(x*4,y*4,4,4);
                    }
                }
            }
            if (any)
                visible.append({QRect(box.topLeft()*4,box.size()*4),std::move(allowed),cell.key});
        }
    }

    void paint(QImage &art,bool illustrated,QImage *caveBackdrop=nullptr) const {
        if (visible.isEmpty()) return;
        if (glow && !glowLayers.isNull()) paintGlow(art,illustrated,caveBackdrop);
        // The cave pass normally replaces BG1/BG3 with filtered scenery.
        // After glow, mark only actual rim coverage for the cave shader
        // in the temporary display copy. Never edit native tags or OBJ masks.
        if(illustrated && caveBackdrop && caveBackdrop->format()==QImage::Format_RGBA8888) {
            for(const auto &coin:visible) {
                const int pose=goldPose(coin.key);
                if(pose<0 || goldFrames[pose].isNull()) continue;
                const QPoint origin=coin.box.topLeft()/4;
                const QRect bounds=QRect(origin,QSize(16,16)).intersected(caveBackdrop->rect());
                for(int y=bounds.top();y<=bounds.bottom();y++) {
                    auto *row=caveBackdrop->scanLine(y);
                    for(int x=bounds.left();x<=bounds.right();x++) {
                        auto &tag=row[4*x+3];
                        if((tag==66 || tag==72) &&
                           goldCoverage[pose][16*(y-origin.y())+x-origin.x()] &&
                           coin.clip.contains(QPoint(4*x,4*y))) tag=254;
                    }
                }
            }
        }
        QPainter painter(&art);
        paintFaces(painter,illustrated,!caveBackdrop);
    }

private:
    struct Frame { std::array<QRgb,256> colors; QImage art; };
    struct Overlay { QRect box; QRegion clip; uint32_t key; };
    QImage goldFrames[4];
    std::bitset<256> goldCoverage[4];
    static int goldPose(uint32_t key) {
        switch(key) {
        case 0x14d71c9c: return 0;
        case 0x317903eb: return 1;
        case 0x39e60e05: return 2;
        case edgePose: return 3;
        default: return -1;
        }
    }
    QHash<uint32_t,Frame> frames;
    QList<Overlay> visible;
    QImage glowLayers;

#ifdef SINGLEDECK_NATIVE
    static constexpr int nextPose[4]={1,3,0,2};
    QImage nativeSpin[4][3];
    QRegion restored;
    int nativePose=-1,spinStart=-1,spinStep=3;
    bool spinObserved=false;

    static QImage tween(const QImage &first,const QImage &second,float amount) {
        if(first.isNull() || second.isNull()) return {};
        const auto a=first.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const auto b=second.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QImage result(a.size(),QImage::Format_ARGB32_Premultiplied);
        const int width=a.width();
        for(int y=0;y<a.height();++y) {
            const auto *from=reinterpret_cast<const QRgb *>(a.constScanLine(y));
            const auto *to=reinterpret_cast<const QRgb *>(b.constScanLine(y));
            auto *dst=reinterpret_cast<QRgb *>(result.scanLine(y));
            auto span=[&](const QRgb *row) {
                int left=0,right=width-1;
                while(left<width && qAlpha(row[left])<128) ++left;
                while(right>=left && qAlpha(row[right])<128) --right;
                return std::pair(left,right);
            };
            auto [leftA,rightA]=span(from);
            auto [leftB,rightB]=span(to);
            // Degenerate top/bottom rows can contain only soft coverage.
            // Blend those samples in place instead of stretching a sliver.
            if(rightA<=leftA || rightB<=leftB) {
                leftA=leftB=0;
                rightA=rightB=width-1;
            }
            const float left=leftA+(leftB-leftA)*amount;
            const float right=rightA+(rightB-rightA)*amount;
            // Align both silhouettes before interpolating. A crossfade in
            // place makes the two different widths look like double edges.
            auto sample=[&](const QRgb *row,float x,int shift) {
                int i=std::floor(x);
                float f=x-i;
                auto channel=[&](int at) { return at>=0 && at<width ? (row[at]>>shift)&255u : 0u; };
                return channel(i)*(1-f)+channel(i+1)*f;
            };
            for(int x=0;x<width;++x) {
                const float u=(x-left)/(right-left);
                const float xa=leftA+u*(rightA-leftA),xb=leftB+u*(rightB-leftB);
                QRgb c=0;
                for(int shift:{0,8,16,24}) {
                    float value=sample(from,xa,shift)*(1-amount)+sample(to,xb,shift)*amount;
                    c|=unsigned(qRound(value))<<shift;
                }
                dst[x]=c;
            }
        }
        return result;
    }
#endif

    void paintFaces(QPainter &painter,bool illustrated,[[maybe_unused]] bool smoothSpin=true) const {
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        for(const auto &coin:visible) {
            painter.setClipRegion(coin.clip);
            // A complete, oriented BG2 image and palette identify each pose.
            // Keep the game's own hold times and the per-pixel visibility clip.
            const int pose=illustrated ? goldPose(coin.key) : -1;
#ifdef SINGLEDECK_NATIVE
            if(smoothSpin && pose>=0 && pose==nativePose && spinStep<3 &&
               !nativeSpin[spinStart][spinStep].isNull()) {
                painter.drawImage(coin.box,nativeSpin[spinStart][spinStep]);
                continue;
            }
#endif
            const QImage &face = pose>=0 && !goldFrames[pose].isNull()
                                ? goldFrames[pose] : frames.constFind(coin.key).value().art;
            painter.drawImage(coin.box,face);
        }
    }

    // Add a bounded fraction of each channel's remaining headroom.
    static int lit(int channel,int light,int tint) {
        return channel+((255-channel)*light*tint+32512)/65025;
    }

    void paintGlow(QImage &art,bool illustrated,QImage *caveBackdrop) const {
        constexpr int radius=2, padding=radius+1;
        constexpr int falloff[5][5]={
            {0,1,3,1,0}, {1,8,16,8,1}, {3,16,29,16,3},
            {1,8,16,8,1}, {0,1,3,1,0}
        };
        QRect bounds;
        for(const auto &coin:visible) {
            const QRect box(coin.box.topLeft()/4,QSize(16,16));
            bounds |= box.adjusted(-padding,-padding,padding,padding);
        }
        bounds &= glowLayers.rect();
        QImage field(bounds.size(),QImage::Format_ARGB32_Premultiplied);
        field.fill(0);
        bool hasLight=false;
        for(const auto &coin:visible) {
            const QPoint origin=coin.box.topLeft()/4;
            const auto &colors=frames.constFind(coin.key).value().colors;
            const auto ink=[&](int x,int y) {
                return x>=0 && x<16 && y>=0 && y<16 ? colors[y*16+x] : QRgb(0);
            };
            const QRect onScreen=QRect(origin,QSize(16,16)).intersected(glowLayers.rect());
            for(int y=onScreen.top();y<=onScreen.bottom();++y) {
                const auto *row=glowLayers.constScanLine(y);
                for(int x=onScreen.left();x<=onScreen.right();++x) {
                    const auto p=row+4*x;
                    const int u=x-origin.x(), v=y-origin.y();
                    const auto native=ink(u,v);
                    const int strength=std::clamp(qGreen(native)-144,0,80);
                    // Start at a match from the visible BG2 rim, including
                    // pale highlights. Discard hidden and interior samples.
                    if(!strength || qRed(native)<195 || p[3]!=68 || qRgb(p[0],p[1],p[2])!=native ||
                       (ink(u-1,v) && ink(u+1,v) && ink(u,v-1) && ink(u,v+1))) continue;
                    hasLight=true;
                    for(int dy=-radius;dy<=radius;++dy) {
                        if(y+dy<bounds.top() || y+dy>bounds.bottom()) continue;
                        auto *dst=reinterpret_cast<QRgb *>(field.scanLine(y+dy-bounds.y()));
                        for(int dx=-radius;dx<=radius;++dx) {
                            if(x+dx<bounds.left() || x+dx>bounds.right()) continue;
                            auto &pixel=dst[x+dx-bounds.x()];
                            const int light=falloff[dy+radius][dx+radius]*strength/80;
                            pixel=std::max(pixel,qRgba(0,0,0,light));
                        }
                    }
                }
            }
        }
        if(!hasLight) return;

        auto isBackdrop=[&](int x,int y) {
            if(!glowLayers.rect().contains(x,y)) return true;
            // GL resolves the BG0 placeholder (0x40) later. Light only BG1
            // and BG3 behind it, leaving native BG2 and OBJ coverage intact.
            const auto tag=glowLayers.constScanLine(y)[4*x+3];
            return tag==66 || tag==72;
        };
        if(caveBackdrop && caveBackdrop->size()==glowLayers.size() &&
           caveBackdrop->format()==QImage::Format_RGBA8888) {
            // The cave shader filters this backdrop before resolving 3D.
            // It still needs the original layer tag in the fourth byte.
            for(int y=0;y<field.height();++y) {
                const auto *src=reinterpret_cast<const QRgb *>(field.constScanLine(y));
                const int dy=y+bounds.y();
                auto *dst=caveBackdrop->scanLine(dy)+4*bounds.x();
                for(int x=0;x<field.width();++x,dst+=4) {
                    const int light=qAlpha(src[x]);
                    if(!light || !isBackdrop(x+bounds.x(),dy)) continue;
                    dst[0]=lit(dst[0],light,255);
                    dst[1]=lit(dst[1],light,158);
                    dst[2]=lit(dst[2],light,46);
                }
            }
        }

        const auto smooth=field.scaled(bounds.size()*4,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        QImage faces(smooth.size(),QImage::Format_ARGB32_Premultiplied);
        faces.fill(0);
        {
            QPainter mask(&faces);
            mask.translate(-bounds.topLeft()*4);
            paintFaces(mask,illustrated,!caveBackdrop);
        }
        for(int y=0;y<smooth.height();++y) {
            const auto *src=reinterpret_cast<const QRgb *>(smooth.constScanLine(y));
            const auto *face=reinterpret_cast<const QRgb *>(faces.constScanLine(y));
            const auto *above=reinterpret_cast<const QRgb *>(faces.constScanLine(std::max(0,y-1)));
            const auto *below=reinterpret_cast<const QRgb *>(faces.constScanLine(std::min(y+1,faces.height()-1)));
            const int dy=bounds.y()+y/4;
            const int edgeY=dy+(y%4==3)-(y%4==0);
            auto *dst=reinterpret_cast<QRgb *>(art.scanLine(4*bounds.y()+y))+4*bounds.x();
            for(int x=0;x<smooth.width();++x) {
                const int light=qAlpha(src[x]);
                if(!light) continue;
                const int dx=bounds.x()+x/4;
                const int edgeX=dx+(x%4==3)-(x%4==0);
                if(!isBackdrop(dx,dy) || !isBackdrop(edgeX,dy) ||
                   !isBackdrop(dx,edgeY) || !isBackdrop(edgeX,edgeY)) continue;
                // Keep the face and neighboring art samples intact when GL
                // resamples the scene texture around a fractional outline.
                const int left=std::max(0,x-1), right=std::min(x+1,faces.width()-1);
                if(qAlpha(face[left]|face[x]|face[right]|above[left]|above[x]|above[right]|
                          below[left]|below[x]|below[right])) continue;
                const auto color=dst[x];
                dst[x]=qRgb(lit(qRed(color),light,255),lit(qGreen(color),light,158),lit(qBlue(color),light,46));
            }
        }
    }
};
