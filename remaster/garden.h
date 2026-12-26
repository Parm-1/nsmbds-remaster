#pragma once
#include <QPainter>
#include <QPainterPath>
#include <QImageReader>
#include <xbrz/xbrz.h>
#include "meadow_layout.h"
#include <utility>
#include <cmath>
#include <algorithm>

// Read-only views of the grassland before the middle and foreground
// backgrounds are drawn. Keep the original game image for GL depth tests.
struct Garden {
    QImage castle, flag;
    QImage planes[2]{{256,192,QImage::Format_RGB32},{256,192,QImage::Format_RGB32}};
    int rows[2]{};
    QRegion exposed, replacedPlants;
    QRect palace;
    using Plant=meadow::Plant;
    QImage plants[int(Plant::Count)];
    meadow::Layout layout;
    QImage alternate[int(Plant::Count)];
    QImage joined[int(Plant::Count)][3];
    struct Visible { QRect box; QImage plate; bool fence=false; };
    QList<Visible> visible;
    void load(const QString &path) {
        auto read=[&](QString name,QSize size) {
            QImageReader reader(path+"/wii-"+name+".png","png");
            QSize n=reader.size();
            if(!n.isValid() || n.width()>2048 || n.height()>2048 || (size.isValid() && n!=size)) return QImage{};
            return reader.read().convertToFormat(QImage::Format_ARGB32);
        };
        castle=read("castle",{});
        prepareCastle();
        flag=read("flag",{64,64});
        for(auto kind:{Plant::Bloom,Plant::Tulip,Plant::Snowcap}) {
            plants[int(kind)]=meadow::flowers(kind);
            alternate[int(kind)]=meadow::flowers(kind,true);
        }
        plants[int(Plant::Mushrooms)]=meadow::mushrooms();
        plants[int(Plant::Fence)]=meadow::fence();
        const auto leaf=read("bush",{128,128});
        plants[int(Plant::Bush)]=meadow::bush(leaf,false);
        plants[int(Plant::TallBush)]=meadow::bush(leaf,true);
        plants[int(Plant::Hedge)]=meadow::hedge(plants[int(Plant::TallBush)]);
        for(auto kind:{Plant::Bush,Plant::TallBush,Plant::Hedge})
            for(int mask=1;mask<=3;++mask)
                joined[int(kind)][mask-1]=meadow::joinedBush(plants[int(kind)],
                    mask&meadow::Decoration::Left,mask&meadow::Decoration::Right);
    }
    void begin() {rows[0]=rows[1]=0;visible.clear();exposed=QRegion();replacedPlants=QRegion();palace={};}
    void capture(unsigned line,unsigned layer,const uint32_t *src) {
        if(line>=192 || layer<2 || layer>3) return;
        auto dst=reinterpret_cast<QRgb*>(planes[layer-2].scanLine(line));
        for(int x=0;x<256;++x) {
            unsigned v=src[x]&0x3f3f3f;
            v=(v<<2)|((v>>4)&0x030303);
            dst[x]=qRgb(v&255,(v>>8)&255,(v>>16)&255);
        }
        ++rows[layer-2];
    }
    void prepare(QImage &input,const QImage &layers,int area,int scroll,int vertical,int far,
                 int drop=0,int stride=256,QPoint origin={}) {
        if(rows[0]!=192 || rows[1]!=192) return;
        const auto *objects=layout.find(area);
        if(!objects) return;
        const QPoint camera(scroll+48,vertical);
        // BG2 fetches floor((origin + pixel * stride) / 256). Invert
        // the half-open tile span so adjacent objects share one edge.
        auto project=[&](QRect box) {
            if(stride==256) return box.translated(-camera);
            auto edge=[&](QPoint at) {
                const QPoint d=at*256-origin;
                return QPoint(int(std::ceil(double(d.x())/stride)),int(std::ceil(double(d.y())/stride)));
            };
            return QRect(edge(box.topLeft()),edge(box.bottomRight()+QPoint(1,1))-QPoint(1,1));
        };
        for(const auto &object:*objects) {
            const QRect r=project(object.box);
            if(!r.intersects(input.rect())) continue;
            // Choose the pose in course space. Adjacent flower pairs lean
            // differently and stay in the same pose as the camera crosses them.
            const int index=int(object.kind);
            const bool vary=(object.box.x()/32)%2 && !alternate[index].isNull();
            const auto &plate=object.neighbors ? joined[index][object.neighbors-1] :
                              vary ? alternate[index] : plants[index];
            const QRect clip=r.intersected(layers.rect());
            // The hedge has three empty DS columns at its left end and
            // six at its right. A joined branch can still be visible there.
            // Require its neighbor's live palette, and never mask a
            // conflicting foreground pixel in the otherwise empty margin.
            auto joinedEdge=[&] {
                if(object.kind!=Plant::Hedge || !object.neighbors) return false;
                const bool right=r.left()<0;
                if(clip.width()>(right?6:3)) return false;
                for(int y=clip.top();y<=clip.bottom();++y)
                    for(int x=clip.left();x<=clip.right();++x)
                        if(layers.constScanLine(y)[4*x+3]==68) return false;
                const int edge=right?r.right()+1:r.left();
                for(const auto &other:*objects) {
                    const QRect next=project(other.box);
                    if(!other.shrub() || next.bottom()!=r.bottom() ||
                       (right?next.left():next.right()+1)!=edge) continue;
                    return meadow::matches(layers,next.intersected(layers.rect()),other.kind);
                }
                return false;
            };
            if(!plate.isNull() && (meadow::matches(layers,clip,object.kind) || joinedEdge())) {
                replacedPlants+=r;
                visible.append({r,plate,area==1 && object.kind==Plant::Fence && object.box.y()==25*16});
            } else if(area==1) {
                // Only 1-1 has a pre-existing isolated DS sprite pass.
                visible.append({r,{}});
            }
        }
        if(area==1 && !castle.isNull() && (vertical==304 || stride<256) && far<181)
            palace=QRect(40-far,73+drop,106,89);
        if(!palace.isEmpty()) observeWind(far); else wind=-1;
        if(visible.isEmpty() && palace.isEmpty()) return;
        for(int y=0;y<192;++y) {
            auto dst=reinterpret_cast<QRgb*>(input.scanLine(y));
            const auto *row=layers.constScanLine(y);
            const auto *back=reinterpret_cast<const QRgb*>(planes[0].constScanLine(y));
            const auto *sky=reinterpret_cast<const QRgb*>(planes[1].constScanLine(y));
            int start=-1;
            for(int x=0;x<=256;x++) {
                int tag=x<256?row[4*x+3]:0;
                bool plant=false;
                if(tag==68) for(const auto &p:std::as_const(visible))
                    if(p.box.contains(x,y)) {plant=true;break;}
                if(plant) dst[x]=back[x];
                bool free=plant || tag==66 || tag==72;
                if(free && !palace.isEmpty()) {
                    const int world=x+far;
                    if(palace.contains(x,y) || (world>=24 && world<180 && y>=150+drop && y<176+drop))
                        dst[x]=sky[x];
                }
                if(free && start<0) start=x;
                if(!free && start>=0) {exposed+=QRect(start*4,y*4,(x-start)*4,4);start=-1;}
            }
        }
    }
    // The two outside DS pennants use the same four poses, seven ticks
    // apart. Lock to their live source frame, including after a rewind.
    int wind=-1;
    void observeWind(int far) {
        int next=wind<0?0:(wind+1)%28;
        for(int pole : {59,131}) {
            int x=pole-far;
            if(x<6 || x>=256) continue;
            auto red=[&](int dx,int y){
                QRgb c=planes[0].pixel(x+dx,y+palace.y()-73);
                return qRed(c)>qGreen(c)+40 && qBlue(c)<160;
            };
            if(!red(-3,121)) continue;
            int pose=red(-5,120)?3:red(-2,120)?2:red(-4,120)?0:1;
            if(pole==131) pose=(pose+3)%4;
            if(next/7!=pose) next=pose*7;
            break;
        }
        wind=next;
    }
    void prepareCastle() {
        if(castle.isNull())return;
        // The Wii view omits the inner right tower. Reflect its counterpart
        // across the outer towers' midpoint, feathering into the main roof.
        const QImage source=castle;
        for(int y=0;y<castle.height();++y) {
            auto line=reinterpret_cast<QRgb*>(castle.scanLine(y));
            const auto src=reinterpret_cast<const QRgb*>(source.constScanLine(y));
            for(int x=0;x<castle.width();++x) {
                const float u=424.f*x/castle.width();
                const int mx=qRound(421.f*castle.width()/424)-x;
                QRgb c=src[x];
                if(u>307 && u<369 && mx>=0) {
                    float t=std::min({1.f,(u-307)/18,(369-u)/9});
                    auto mix=[&](int a,int b){return qRound(a+(b-a)*t);};
                    QRgb m=src[mx];
                    if(qAlpha(m)) c=qRgba(mix(qRed(c),qRed(m)),mix(qGreen(c),qGreen(m)),
                        mix(qBlue(c),qBlue(m)),mix(qAlpha(c),qAlpha(m)));
                }
                // Share the cool air color of the original distant masonry.
                int r=qRed(c),g=qGreen(c),b=qBlue(c);
                float stone=std::clamp((g-r+96)/88.f,0.f,1.f);
                line[x]=qRgba(qRound(r*(.89f-.20f*stone)+25),
                              qRound(g*.78f+38),qRound(b*.73f+59),qAlpha(c));
            }
        }
        // The DS inner turrets each have two pairs of recessed windows.
        // Reuse the Wii stone surround, with glass from the main tower.
        if(castle.size()==QSize(519,451)) {
            // The Wii cut ends the left foundation just above the DS
            // lawn at the outer corner. Continue its lowest stone course
            // far enough to overlap the hill, preserving the side edge.
            const QImage foundation=castle.copy(0,420,54,9);
            for(int y=429;y<447;++y) {
                auto *row=reinterpret_cast<QRgb*>(castle.scanLine(y));
                const auto *stone=reinterpret_cast<const QRgb*>(foundation.constScanLine((y-429)/2));
                for(int x=0;x<foundation.width();++x)
                    if(qAlpha(stone[x])>qAlpha(row[x])) row[x]=stone[x];
            }
            const QImage stone=castle.copy(56,382,76,24);
            QImage window=castle.copy(82,336,33,35);
            {
                QPainter pane(&window);
                pane.drawImage(QRect(10,11,13,15),castle,QRect(265,119,9,8));
            }
            QPainter masonry(&castle);
            masonry.drawImage(QRect(458,332,36,42),stone);
            masonry.setRenderHint(QPainter::SmoothPixmapTransform);
            for(int x:{94,421}) {
                masonry.drawImage(QRect(x-38,337,76,36),stone);
                for(int row:{339,374}) for(int dx:{-27,3})
                    masonry.drawImage(QRect(x+dx,row,24,22),window);
            }
        }
    }
    void pennant(QPainter &p,QPoint tip,int w,int h,int stagger) const {
        const qreal angle=(wind+stagger)*6.28318530718/28;
        const int pole=h+8;
        p.setPen(QPen(QColor(96,76,76),1.6));
        p.drawLine(tip,tip-QPoint(0,pole));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(251,209,114));
        p.drawEllipse(QPointF(tip-QPoint(0,pole)),1.6,1.6);
        // A fixed hoist with a travelling wave whose amplitude grows
        // towards the free end. The horizontal projection shortens in folds.
        const int width=qRound(w*(.94+.06*std::cos(angle)));
        for(int i=0;i<width;++i) {
            double t=double(i)/width;
            double dy=h*t*(.22*std::sin(angle-t*4.7)+.06*std::sin(angle*2-t*7));
            p.drawImage(QRectF(tip.x()-i-1,tip.y()-pole+1+dy,1,h),
                        flag,QRectF(64.-64.*(i+1)/width,0,64./width,64));
        }
    }
    void paintLawn(QPainter &p) const {
        const int far=40-palace.x();
        if(far>=180) return;
        p.save();
        p.scale(4,4);
        p.translate(-far,palace.y()-73);
        p.setRenderHint(QPainter::Antialiasing);
        // Trace the unoccluded BG2 crest and the two edges of its road.
        QPainterPath edge;
        edge.moveTo(24,164.5);
        edge.cubicTo(43,156.5,68,152.7,95,152.25);
        edge.cubicTo(125,152.3,154,157,180,169.2);
        edge.lineTo(180,176);edge.lineTo(24,176);edge.closeSubpath();
        p.setClipPath(edge,Qt::IntersectClip);
        QRadialGradient green(QPointF(96,168),84);
        green.setColorAt(0,QColor(48,235,130));
        green.setColorAt(.65,QColor(44,231,125));
        green.setColorAt(1,QColor(24,205,83));
        p.fillRect(QRect(24,150,156,26),green);
        QLinearGradient crest(0,152,0,165);
        crest.setColorAt(0,QColor(14,194,76,156));
        crest.setColorAt(1,QColor(14,194,76,0));
        p.fillRect(QRect(24,150,156,26),crest);
        QPainterPath path;
        path.moveTo(89,152);
        path.cubicTo(78,154,70,158,73,162.2);
        path.cubicTo(76,166,97,161.9,97,167.5);
        path.cubicTo(97,170.4,85,172,73,176);
        path.lineTo(100,176);
        path.cubicTo(106,173,110,168,105.5,165);
        path.cubicTo(101,161,85,163,82.5,161);
        path.cubicTo(78,158.4,86,154,96,152);
        path.closeSubpath();
        QLinearGradient sand(0,152,0,173);
        sand.setColorAt(0,QColor(162,203,97));
        sand.setColorAt(.48,QColor(219,219,121));
        sand.setColorAt(.8,QColor(251,227,130));
        p.fillPath(path,sand);
        p.translate(95,152);
        p.scale(1,.15);
        QRadialGradient shade(QPointF(0,0),52);
        shade.setColorAt(0,QColor(13,69,63,62));
        shade.setColorAt(1,Qt::transparent);
        p.fillRect(QRect(-53,0,106,54),shade);
        p.restore();
    }
    void paint(QImage &art,const QImage &layers,float phase=0) const {
        if(exposed.isEmpty()) return;
        QPainter p(&art);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setClipRegion(exposed);
        if(!palace.isEmpty()) {
            p.save();
            p.translate(-phase,0);
            const QPoint origin=palace.topLeft()*4;
#ifdef SINGLEDECK_NATIVE
            // Keep the source removal mask fixed. Fit the Wii facade and
            // pennants to the DS eaves and spire around the lawn crest.
            p.save();
            const QPoint anchor=origin+QPoint(222,317);
            p.translate(anchor);
            p.scale(.91,.915);
            p.translate(-anchor);
#endif
            p.drawImage(QRect(origin,palace.size()*4),castle);
            // The DS keep has a bare gold finial. Only the side towers fly flags.
            p.setRenderHint(QPainter::Antialiasing);
            const QPoint tip=origin+QPoint(222,3);
            p.setPen(QPen(QColor(185,132,67),3.2,Qt::SolidLine,Qt::RoundCap));
            const QPointF peak=tip-QPoint(0,23);
            p.drawLine(QPointF(tip),peak);
            p.setPen(Qt::NoPen);
            // The last native pole texel is lighter than the shaft.
            QRadialGradient cap(peak-QPointF(.7,.9),3.9);
            cap.setColorAt(0,QColor(255,235,167));
            cap.setColorAt(.56,QColor(235,189,110));
            cap.setColorAt(1,QColor(166,115,62));
            p.setBrush(cap);
            p.drawEllipse(peak,2.85,2.85);
            p.setBrush(QColor(248,198,105));
            p.drawEllipse(QPointF(tip),3.5,3.5);
            if(!flag.isNull()) {
                pennant(p,origin+QPoint(40,174),31,16,0);
                pennant(p,origin+QPoint(77,187),25,13,5);
                pennant(p,origin+QPoint(344,187),25,13,10);
                pennant(p,origin+QPoint(381,174),31,16,7);
            }
#ifdef SINGLEDECK_NATIVE
            p.restore();
#endif
            paintLawn(p);
            p.restore();
        }
        // Transparent guard pixels isolate rails, leaves and petals from
        // the panorama. Crop before upscaling to keep edge costs low.
        for(const auto &plant:visible) {
            const QRect &box=plant.box;
            const QRect r=box.intersected(layers.rect());
            if(!plant.plate.isNull()) {
#ifdef SINGLEDECK_NATIVE
                // Only trim an unsupported end on the elevated 1-1 fence.
                // The base row must be on screen and show actual terrain.
                if(plant.fence && box.bottom()+1<layers.height() &&
                   box.bottom()>=0 && box.width()==32) {
                    auto base=layers.constScanLine(box.bottom()+1);
                    int left=r.left(),right=r.right();
                    auto sky=[&](int u){ return base[u*4+3]==66 || base[u*4+3]==72; };
                    while(left<=right && sky(left)) ++left;
                    while(right>=left && sky(right)) --right;
                    if(right>=left && (left>r.left() || right<r.right())) {
                        p.save();
                        p.setClipRect(QRect(left*4,box.y()*4,(right-left+1)*4,box.height()*4),Qt::IntersectClip);
                        p.drawImage(QRect(box.topLeft()*4,box.size()*4),plant.plate);
                        p.restore();
                        continue;
                    }
                }
#endif
                p.drawImage(QRect(box.topLeft()*4,box.size()*4),plant.plate);
                continue;
            }
            QImage foliage(r.size()+QSize(4,4),QImage::Format_ARGB32);
            foliage.fill(0);
            for(int y=r.top();y<=r.bottom();y++) for(int x=r.left();x<=r.right();x++) {
                const auto *c=layers.constScanLine(y)+4*x;
                if(c[3]==68) foliage.setPixel(x-r.x()+2,y-r.y()+2,qRgb(c[0],c[1],c[2]));
            }
            QImage large(foliage.size()*6,QImage::Format_ARGB32);
            xbrz::scale(6,reinterpret_cast<const uint32_t*>(foliage.constBits()),
                        reinterpret_cast<uint32_t*>(large.bits()),foliage.width(),foliage.height(),
                        xbrz::ColorFormat::ARGB_UNBUFFERED);
            p.drawImage(QRect(r.topLeft()*4,r.size()*4),large.convertToFormat(QImage::Format_ARGB32_Premultiplied),
                        large.rect().adjusted(12,12,-12,-12));
        }
    }
};
