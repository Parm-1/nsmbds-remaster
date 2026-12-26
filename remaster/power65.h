#pragma once
#include "power_art.h"
#include <QPainter>
#include <array>
#include <algorithm>

// Items emerge behind BG2, then move in front. Preserve this priority
// change at the original scanline rather than drawing over the block.
struct PowerItems {
    PowerArt art;
    // The Wii out and wait clips share the same fixed, stem-relative camera.
    QImage fireMotion;
#ifdef SINGLEDECK_NATIVE
    std::array<int,52> fireCapRows{};
    void measureFireCaps() {
        if(fireMotion.size()!=QSize(1280,2240)) return;
        for(int frame=0;frame<int(fireCapRows.size());++frame) {
            const int x=160*(frame%8),y=160*(frame/8);
            // Ignore tiny antialias taps when aligning the visible cap.
            for(int row=0;row<144;++row) {
                const auto *line=reinterpret_cast<const QRgb *>(fireMotion.constScanLine(y+row))+x;
                if(std::any_of(line,line+160,[](QRgb c){return qAlpha(c)>=128;})) {
                    fireCapRows[frame]=row;
                    break;
                }
            }
        }
    }
#else
    std::array<int,52> fireRise{};
    bool hasFireRise=false;
    void readFireRise() {
        hasFireRise=false;
        if(fireMotion.size()!=QSize(1280,2240)) return;
        const auto fields=fireMotion.text(QStringLiteral("SingleDeckRise")).split(' ');
        if(fields.size()!=int(fireRise.size())) return;
        for(int i=0;i<fields.size();++i) {
            bool valid=false;
            const int value=fields[i].toInt(&valid);
            if(!valid || value < -128 || value > 128) return;
            fireRise[i]=value;
        }
        hasFireRise=true;
    }
#endif
    // Pulsing items can overlap the coin counter. Match the actual
    // source texel so white spots never claim a counter digit.
    struct ItemMask {
        std::array<uint8_t,1024> tile{};
        unsigned side=0, first=0;
        std::array<uint16_t,3> attributes;
        bool ready=false;
        int a=0,b=0,c=0,d=0;
        bool matches(int x,int y,const QRgb *palette,QRgb color) const {
            // DrawSprite_Rotscale uses signed 8.8 coordinates around
            // the source center, with 8x8 tiles in row-major order.
            if(!ready) return false;
            const unsigned u=side*128+x*a+y*b, v=side*128+x*c+y*d;
            if(u>=side*256 || v>=side*256) return false;
            const unsigned i=tile[(v>>11)*side*8+((v>>8)&7)*8+(u>>11)*64+((u>>8)&7)];
            return i>=first && i<first+16 && palette[i-first]==color;
        }
    };
    QList<ItemMask> masks;
    struct Item {
        PowerArt::Id id;
        QPoint center;
        bool scaled;
        QRect bounds;
        std::array<QRgb,32> palette{};
        int colors=0;
        QRegion exposed;
        QRegion occluded; // extra native-window constraints in artwork coordinates
        bool front=false;
        unsigned slot=0;
        int maskIndex=-1;
        int motion=-1, foot=8, previousFoot=-1;
    };
    QList<Item> items;
    struct Sample { int x,y; unsigned rgb; int index; };
    QList<Sample> samples;
    QRect foreground;
    struct Flower { QPoint center; int frame, baseline; bool claimed=false; };
    QList<Flower> previous;
    void begin() {
        previous.clear();
        for(const auto &it:items) if(it.motion>=0)
            previous.append({it.center,it.motion,it.center.y()+it.foot});
        masks.clear(); items.clear(); samples.clear(); foreground={};
    }
    void itemScale(unsigned line,int x,const uint16_t *attr,const int16_t *matrix) {
        if(items.isEmpty() || !matrix) return;
        auto &it=items.last();
        if(!it.scaled || it.center!=QPoint(x+16,int(line)+16)) return;
        if(it.maskIndex>=0) {
            auto &s=masks[it.maskIndex];
            // The affine callback also runs on subsequent rows and for
            // unrelated OBJs. Bind once to this exact first-row record.
            if(s.ready || !std::equal(s.attributes.begin(),s.attributes.end(),attr)) return;
            s.ready=true;
            s.a=matrix[0]; s.b=matrix[1]; s.c=matrix[2]; s.d=matrix[3];
            return;
        }
        if(it.id!=PowerArt::Fire || matrix[1] || matrix[2] ||
           matrix[3]<160 || matrix[3]>400) return;
        // The DS samples [-8,+8) in signed 8.8. Only the foot moves
        // with the affine box. The Wii clip owns the visible proportions.
        it.foot=1+2047/matrix[3];
        // The pulsing reserve drop alternates between two integer lower
        // edges while its actual position is held. Release on translation.
        if(it.previousFoot>=0 && std::abs(it.center.y()+it.foot-it.previousFoot)==1)
            it.foot=it.previousFoot-it.center.y();
    }
    QRect flowerBox(const Item &it) const {
        return QRect(it.center.x()-10,it.center.y()+it.foot-18,20,20);
    }
    void observe(unsigned slot,int line,int x,unsigned size,const uint16_t *attr,const uint8_t *vram,
                 unsigned mask,unsigned disp,const uint16_t *colors,const int16_t *wide=nullptr) {
        const auto format=attr[0]&0xff00;
        // A 32px double-size OBJ needs its own matrix and can begin
        // above scanline zero. Older cores keep this phase native.
        if((size==32 && format==0x2300) != (wide!=nullptr)) return;
        if(!colors || (line&255)!=(attr[0]&255) || line>=192 ||
           (format!=0x2000 && format!=0x2300) || !(disp&16)) return;
        const unsigned base=(attr[2]&1023)<<(5+((disp>>20)&3));
        uint64_t hash=14695981039346656037ULL;
        for(unsigned i=0;i<size*size;i++) hash=(hash^vram[(base+i)&mask])*1099511628211ULL;
        PowerArt::Id id;
        int side=16,first=0;
        if(size==32 && hash==0xfd5a11ff7bdd57c8ULL) {
            first=160;
            const unsigned cap=colors[172];
            const int r=cap&31,g=(cap>>5)&31,b=(cap>>10)&31;
            if(r>g+5 && r>b+5) id=PowerArt::Super;
            else if(g>r+5 && g>b+5) id=PowerArt::Extra;
            else return;
        } else if(size==16 && hash==0xe6fed500d7952cb5ULL) {id=PowerArt::Star;first=128;}
        else if(size==16 && hash==0x19cc1c4ac2cc9747ULL) {id=PowerArt::Fire;first=112;}
        else if(size==16 && hash==0x07148749deff1ca2ULL) {id=PowerArt::Mini;first=128;side=11;}
        else if(size==16 && hash==0x48910a3031b26c60ULL) {id=PowerArt::Shell;first=176;}
        else return;
        if(art.sprite(id).isNull()) return;
        const bool scaled=format==0x2300;
        const int half=scaled?size:size/2;
        QPoint c(x+half,int(line)+half);
        Item item{id,c,scaled,QRect(c-QPoint(side/2,side/2),QSize(side,side))};
        item.slot=slot;
        for(int i=first;i<first+16;i++) {
            auto chan=[&](int k){int v=(colors[i]>>k)&31;return (v<<3)|(v>>3);};
            item.palette[item.colors++]=qRgb(chan(0),chan(5),chan(10));
        }
        if(id==PowerArt::Shell || (scaled && (id==PowerArt::Mini || wide))) {
            if(!scaled && (attr[1]&0x3000)) return;
            item.maskIndex=masks.size();
            auto &m=masks.emplaceBack();
            m.side=size;
            m.first=first;
            std::copy_n(attr,3,m.attributes.begin());
            m.ready=!scaled || wide;
            for(unsigned i=0;i<size*size;++i) m.tile[i]=vram[(base+i)&mask];
            if(wide) {
                m.a=wide[0]; m.b=wide[1]; m.c=wide[2]; m.d=wide[3];
            } else if(!scaled) m.a=m.d=256;
        }
        if(id==PowerArt::Fire && !fireMotion.isNull()) {
            // Follow the closest instance across OAM slot reordering and
            // camera scroll. Advance once per DS frame, never per repaint.
            Flower *best=nullptr;
            int distance=13;
            for(auto &old:previous) {
                int d=(old.center-c).manhattanLength();
                if(!old.claimed && d<distance) { best=&old; distance=d; }
            }
            if(best) {
                best->claimed=true;
                item.previousFoot=best->baseline;
                item.motion=best->frame==111 ? 52 : best->frame+1;
            }
        }
        items.append(item);
    }
    void capture(int y,const uint32_t *stack,const uint8_t *winners=nullptr) {
        if(items.isEmpty() || y>=192) return;
        for(auto &it:items) {
            const int radius=it.maskIndex>=0 && it.scaled ? int(masks[it.maskIndex].side) : 0;
            const int lo=radius ? -radius : -12, hi=radius ? radius-1 : 12;
            if(y-it.center.y()<lo || y-it.center.y()>hi) continue;
            for(int x=std::max(0,it.center.x()+lo);x<=std::min(255,it.center.x()+hi);++x) {
                if(!it.scaled && !it.bounds.contains(x,y)) continue;
                const int k=(stack[x]>>24)==64?256+x:x;
                if((stack[k]>>24)!=16) continue;
                const auto raw=stack[k];
                // The rising item is behind BG0 (3D). After it clears the
                // block, priority flips and BG0 moves under the item.
                const int below=(k<256 && (stack[x+256]>>24)==64)?x+512:k+256;
                const auto under=stack[below];
                const auto tag=under>>24;
                if(tag!=2 && tag!=4 && tag!=8 && tag!=32) continue;
                auto chan=[&](int shift){int v=(raw>>shift)&63;return (v<<2)|(v>>4);};
                const auto color=qRgb(chan(0),chan(8),chan(16));
                if(it.maskIndex>=0) {
                    // Even an exact white texel can match another OBJ
                    // over the item. Use the compositor's winning slot.
                    if(winners && winners[x]!=it.slot+1) continue;
                    if(!masks[it.maskIndex].matches(x-it.center.x(),y-it.center.y(),it.palette.data(),color)) continue;
                } else if(std::find(it.palette.begin(),it.palette.begin()+it.colors,color)==it.palette.begin()+it.colors)continue;
                if(k<256) it.front=true;
                samples.append({x,y,under,int(&it-items.data())});
                it.exposed+=QRect(x,y,1,1);
            }
        }
    }
    QRect request() {
        for(auto &it:items) {
            if(it.id==PowerArt::Fire && !fireMotion.isNull()) {
                if(it.front && it.motion<52) it.motion=52;
                if(it.motion<0 && !it.exposed.isEmpty())
                    it.motion=std::min(51,it.exposed.boundingRect().height()*3);
            }
            if(!it.front) continue;
            foreground|=it.bounds.united(it.exposed.boundingRect());
            if(it.motion>=0) foreground|=flowerBox(it);
        }
        foreground=foreground.intersected(QRect(0,0,256,192));
        return foreground;
    }
    QRect wideInkBounds() const {
        QRect ink;
        for (const auto &item : items)
            if (item.front && item.maskIndex>=0 && masks[item.maskIndex].side==32)
                ink |= item.exposed.boundingRect();
        return ink;
    }
    void restore(QImage &input,QImage &layers,bool captured) const {
        for(const auto &s:samples) {
            if(items[s.index].front && !captured)continue;
            auto *p=layers.scanLine(s.y)+4*s.x;
            if(p[3]!=16 && p[3]!=80)continue;
            for(int k=0;k<3;k++){int v=(s.rgb>>(8*k))&63;p[k]=(v<<2)|(v>>4);}
            p[3]=64|(s.rgb>>24);
            input.setPixel(s.x,s.y,qRgb(p[0],p[1],p[2]));
        }
    }
    void paint(QPainter &p,const QImage &layers,bool front) const {
        if(samples.isEmpty())return;
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        for(const auto &it:items) {
            if(it.exposed.isEmpty() || it.front!=front)continue;
            QRect box=it.bounds;
            int subRow=0;
            if(it.motion>=0) {
                box=flowerBox(it);
#ifndef SINGLEDECK_NATIVE
                if(!front && it.motion<52 && hasFireRise) {
                    // The last exposed DS row gives the moving block plane.
                    // Use local root motion only while that edge is visible.
                    const QRect ink=it.exposed.boundingRect();
                    int top=4*(ink.bottom()+1-18)+fireRise[it.motion];
                    if(ink.top()==it.bounds.top() && std::abs(top-4*box.y())<=24) {
                        subRow=(top%4+4)%4;
                        box.moveTop((top-subRow)/4);
                    }
                }
#endif
            }
            else if(it.scaled) {
                QRect ink=it.exposed.boundingRect();
                // A stretching flower narrows to 11 columns. Preserve the
                // DS stem baseline across the entire squash/stretch cycle.
                if(it.id==PowerArt::Fire && it.front && ink.width()>=10 && ink.height()>=12) {
                    box=ink;
                } else if(it.maskIndex>=0 && it.front) {
                    // Mini's resting silhouette is only eleven pixels wide.
                    box=ink;
                } else if(ink.width()>=12 && ink.height()>=12) box=ink;
            }
            QRegion clip;
            const auto rect=box.intersected(layers.rect());
            for(int y=rect.top();y<=rect.bottom();++y) {
                int start=-1;
                for(int x=rect.left();x<=rect.right()+1;++x) {
                    int tag=x<=rect.right()?layers.constScanLine(y)[4*x+3]:0;
                    // Once the DS has promoted the item, let the Wii
                    // contour extend over BG2 leaves and platforms. During
                    // emergence the same layer must still hide the item.
                    bool show=tag==66 || tag==72 || (front && tag==68) ||
                              (tag && it.exposed.contains(QPoint(x,y)));
                    if(show && start<0)start=x;
                    if(!show && start>=0){clip+=QRect(start*4,y*4,(x-start)*4,4);start=-1;}
                }
            }
            p.setClipRegion(it.occluded.isEmpty() ? clip : clip.subtracted(it.occluded));
            if(it.motion>=0) {
                QRect cell(160*(it.motion%8),160*(it.motion/8),160,160);
#ifdef SINGLEDECK_NATIVE
                if(!front && it.motion<52) {
                    const int cap=fireCapRows[it.motion];
                    const auto ink=it.exposed.boundingRect();
                    // The block reveals five DS rows every sixteen ticks.
                    // Follow that slope inside the measured one-row interval.
                    // Cap the correction when the Wii head opens, letting the
                    // original squash run through the switch to front priority.
                    if(cap>0 && cap<144 && !it.scaled && ink.top()==it.bounds.top()
                        && ink.height()<=16 && ink.bottom()<191) {
                        const int exposed=ink.height()*4;
                        const qreal rise=std::clamp(1.25*(it.motion-1),
                                                   double(exposed-4),double(exposed));
                        const qreal end=std::clamp((it.motion-41)/9.,0.,1.);
                        const qreal plane=4*(ink.bottom()+1);
                        const qreal stem=plane+(64-rise)*(1-end);
                        const qreal natural=stem-.5*(144-cap);
                        const qreal top=natural-(1-end)*std::clamp(natural-plane+rise,0.,28.);
                        const int pad=std::min(cap,2);
                        cell.adjust(0,cap-pad,0,-16);
                        const qreal start=top-(stem-top)*pad/(144-cap);
                        p.drawImage(QRectF(box.x()*4,start,box.width()*4,stem-start),fireMotion,cell);
                        continue;
                    }
                }
#endif
                p.drawImage(QRect(box.topLeft()*4+QPoint(0,subRow),box.size()*4),fireMotion,cell);
                continue;
            }
            if(it.id==PowerArt::Shell) {
                // The pulse and the unscaled drop share a texture. The
                // original silhouette starts one row below the normal box.
                const auto &shell=art.sprite(it.id);
                if(!it.scaled) box.adjust(0,1,0,0);
                p.drawImage(QRect(box.topLeft()*4,box.size()*4),shell);
                continue;
            }
            // The 128px Wii flower ends at row 117. Anchor its stem at
            // the item baseline, keeping the original scale and priority.
            const int top=it.id==PowerArt::Fire ? 2 : 6;
            p.drawImage(QRect(box.topLeft()*4,box.size()*4),art.sprite(it.id),QRect(6,top,116,116));
        }
        p.restore();
    }
};
