#include "koopa71.h"
#include "goomba70.h"
#include <cmath>
#include "actors.h"
#include "model.h"
#include <xbrz/xbrz.h>
#include <QPainter>
#include <QFileInfo>
#include <QImageReader>
#include <algorithm>
#include <utility>

namespace {
constexpr unsigned stomp = 16;
// The six-row flattened pose fits above the first walk pose (rows 13-31).
// Keep two guard rows for texture filtering without growing the UV fields.
constexpr unsigned stompOffset = 24;
}

bool ActorPack::load(const QString &directory, QString &error, bool wiiAnimations, bool wiiKoopas) {
    liveMeshes = !qEnvironmentVariableIsSet("SINGLEDECK_BAKED_ACTORS");
    shellsReady=revivalReady=mushroomStride=turtleStride=false;
    std::fill_n(strides,128,Stride{});
    const bool fullWalk=wiiAnimations && QFileInfo::exists(directory+"/wii-walk/kuribo.png");
    const bool fullTurtle=wiiAnimations && QFileInfo::exists(directory+"/grounded/koopa-walk-green-0.obj");
    const QString base=directory+"/grounded/koopa";
    QString rhythmBase=directory+"/grounded/refined/koopa";
#ifdef SINGLEDECK_NATIVE
    // Private generated overlay. Preserve the reference pack verbatim.
    QString compact = directory+"/grounded/compact/koopa";
    if(QFileInfo::exists(compact+"-rhythm-green-0.obj")) rhythmBase=compact;
#endif
    auto detailFile=[&](unsigned color,unsigned frame) {
        const QString suffix=frame<48 ? QString::number(frame) : "turn-"+QString::number(frame-48);
        return (rhythm?rhythmBase:base)+(rhythm?"-rhythm-":"-stride-")+(color?"red-":"green-")+suffix+".obj";
    };
    detailedWalk=!wiiAnimations && !wiiKoopas &&
                 qEnvironmentVariableIntValue("SINGLEDECK_DS_KOOPA")!=1;
    rhythm=detailedWalk && !qEnvironmentVariableIsSet("SINGLEDECK_CLASSIC_STRIDE");
    auto completeBeat=[&]() {
        for(unsigned i=0;i<110;++i)
            if (!QFileInfo::exists(detailFile(i/55,i%55))) return false;
        return true;
    };
#ifdef SINGLEDECK_NATIVE
    if (rhythm) {
        const QString prior = rhythmBase;
        if (qEnvironmentVariableIsSet("SINGLEDECK_KOOPA_MOTION")) {
            rhythmBase = qEnvironmentVariable("SINGLEDECK_KOOPA_MOTION") + "/koopa";
        } else {
            rhythmBase = directory + "/grounded/native10/koopa";
            if (!completeBeat())
                rhythmBase = directory + "/grounded/native08/koopa";
        }
        if (!completeBeat())
            rhythmBase = prior;
    }
#endif
    if (rhythm && !completeBeat()) {
        rhythmBase=base;
        rhythm=completeBeat();
    }
    for(unsigned i=0;!rhythm && detailedWalk && i<102;++i)
        detailedWalk=QFileInfo::exists(detailFile(i/51,i%51));
    if(detailedWalk) atlas=QImage(2048,rhythm?3072:2816,QImage::Format_RGBA8888_Premultiplied);
    if(fullWalk || fullTurtle) atlas=QImage(2048,4096,QImage::Format_RGBA8888_Premultiplied);
    atlas.fill(0);
    atlasIdentity = atlas.cacheKey();
    // A complete DS-timed Wii set is optional. Old packs keep the
    // enhanced cartridge cels and both explicit legacy modes still work.
    const bool fittedWalk=detailedWalk || (!wiiAnimations && !wiiKoopas &&
                      QFileInfo::exists(base+"-ds-green-0.obj"));
    nativeKoopa = !(fittedWalk || wiiAnimations || wiiKoopas) ||
                  qEnvironmentVariableIntValue("SINGLEDECK_DS_KOOPA")==1;
    koopaRevision.fill(0);
    map.fill(0);
    QPainter painter(&atlas);
    smoothWalk = true;
    for (int i=0; i<8; ++i)
        smoothWalk &= QFileInfo::exists(directory + "/kuribo-" + QString::number(i) + "-half.obj");
    for (unsigned i = 0; i <= stomp+2; ++i) {
        // Reproject the leading walk pose in the last two free atlas
        // cells below the Koopa recovery poses. DS tiles select the yaw.
        const bool pivot = i>stomp;
        if (!pivot && (i&1) && !smoothWalk) continue;
        const unsigned key = pivot ? 0 : i/2;
        auto name = i == stomp ? QStringLiteral("compressed") : QString::number(key);
        if (!pivot && (i&1)) name += "-half";
        auto &pose=poses[pivot ? turnBase+i-stomp-1 : i];
        const QVector3D camera = i==stomp+1 ? QVector3D(.606f,.28f,.89f)
                               : i==stomp+2 ? QVector3D(.129f,.28f,1.069f)
                               : i==stomp ? QVector3D(.40f,.28f,1.f)
                               : goomba70::walkCamera();
        QImage projection;
        if (!renderModel(directory + "/kuribo-" + name + ".obj", directory + "/kuribo.png",
                         256, 256, projection, error, liveMeshes && i!=stomp ? &pose.mesh : nullptr, camera))
            return false;
        // One shared skin per source PNG, regardless of pose count.
        if (liveMeshes && i && i!=stomp)
            pose.mesh.texture=poses[0].mesh.texture;
        // Fit the opaque silhouette to the measured DS footprint. In particular,
        // the source damage clip is taller than the six-row stomp sprite.
        constexpr int left[] = {7,7,8,7,7,7,6,6,5};
        constexpr int width[] = {17,17,16,16,16,17,16,17,22};
        constexpr int height[] = {18,18,19,19,18,19,19,19,6};
        // Midpoints use the same DS footprint as their controlling sprite.
        int w=width[key], h=height[key], x0=left[key], y0=32-h;
#ifdef SINGLEDECK_NATIVE
        // Integer DS bounds shift by a whole texel between adjacent cels.
        // Hold the walk canvas fixed as the Wii feet and face animate.
        // Cel zero also moves the source OAM left by one. Undo that
        // offset in local space so horizontal mirroring reverses it too.
        if(i<stomp) { w=17; h=19; x0=key==0 ? 8 : 7; y0=13; }
#endif
        QRect ink;
        for (int y=0; y<projection.height(); ++y)
            for (int x=0; x<projection.width(); ++x)
                if (qAlpha(projection.pixel(x,y)) >= 128)
                    ink |= QRect(x,y,1,1);
        if (ink.isEmpty()) {
            error = "Actor pose has no opaque pixels.";
            return false;
        }
        auto fitted = projection.copy(ink).scaled(w*8, h*8,
                                                  Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const int atlasY = i==stomp ? y0-stompOffset : 32*(i/4)+y0;
        pose.target=pivot ? QRect(1024+256*(i-stomp-1)+8*x0,768+8*y0,w*8,h*8)
                          : QRect(256*(i%4)+8*x0,8*atlasY,w*8,h*8);
        for(auto &v:pose.mesh.vertices) {
            v.x=(v.x-ink.x())*pose.target.width()/ink.width();
            v.y=(v.y-ink.y())*pose.target.height()/ink.height();
        }
        painter.drawImage(pose.target.topLeft(), fitted);
        auto small = fitted.scaled(w,h,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                               .convertToFormat(QImage::Format_ARGB32);
        for (int y=0; y<h; ++y)
            for (int x=0; x<w; ++x) {
                QRgb c = small.pixel(x,y);
                // Reserve any cell with visible subpixels, even if its center
                // is clear. The direct shader will restore transparent samples.
                if (!qAlpha(c)) continue;
                uint16_t rgb = 0x8000 | (qRed(c)>>3) |
                    ((qGreen(c)>>3)<<5) | ((qBlue(c)>>3)<<10);
                covered[i][y+y0][x+x0] = rgb;
                if (qAlpha(c) >= 128)
                    native[i][y+y0][x+x0] = rgb;
            }
    }
    mushroomStride=fullWalk && loadStride(directory,false,painter);
    if (nativeKoopa) {
        qInfo("Using native DS Koopa poses");
        return true;
    }
    // Cache one depth-tested Wii mesh per actual DS pose. The walk and
    // pivot are indexed by the live tile, including its holds and flips.
    const QString walkBase=fittedWalk ? base+"-ds" : base;
    auto prefix=[&](unsigned pose){return walkBase+(pose<koopaPhases?"-green-":"-red-");};
    bool fullTurn=true;
    for(unsigned pose=0;pose<koopaPoses;++pose) {
        const unsigned phase=pose%koopaPhases;
        if(!detailedWalk && phase>=16 && !QFileInfo::exists(prefix(pose)+"turn-"+QString::number(phase-16)+".obj"))
            fullTurn=false;
    }
    if(fittedWalk && !fullTurn) {
        qWarning("Incomplete DS-timed Wii turns, using DS Koopas.");
        nativeKoopa=true;
        return true;
    }
    static_assert(turtleBase+stepCount+beatCount<=turnBase);
    const unsigned count=koopaPoses+(detailedWalk?stepCount:0)+(rhythm?beatCount:0);
    for(unsigned index=0;index<count;++index) {
        const bool extra=index>=koopaPoses;
        const unsigned step=extra ? index-koopaPoses : 0;
        const unsigned pose=extra ? stepBase+step : index;
        const unsigned phase=extra ? step%16 : index%koopaPhases;
        // Older packs have just two turn angles. Hold their frontal
        // mesh on the beat instead of dropping back to the DS sprite.
        const auto suffix=phase>=16 && fullTurn ? "turn-"+QString::number(phase-16)
                                                : QString::number(std::min(phase,17u));
        const unsigned tick=extra ? 1+step/32 : 0;
        const auto mesh=step>=stepCount
            ? detailFile((step-stepCount)/7,48+(step-stepCount)%7)
            : detailedWalk
            ? detailFile(extra ? (step/16)%2 : index/koopaPhases,
                         phase<16 ? 3*phase+tick : 48+phase-16)
            : prefix(pose)+suffix+".obj";
        QImage frame;
        QString reason;
        auto &live=poses[extra ? turtleBase+step : koopaBase+pose];
        live.target=QRect(koopaOrigin(pose),QSize(128,256));
        if(!renderModel(mesh,base+".png",128,256,frame,reason,liveMeshes ? &live.mesh : nullptr)) {
            qWarning().noquote()<<"Using the original DS Koopa poses."<<reason;
            nativeKoopa=true;
            return true;
        }
        if(liveMeshes && pose)
            live.mesh.texture=poses[koopaBase].mesh.texture;
        painter.drawImage(koopaOrigin(pose),frame);
        const auto mask=frame.scaled(16,32,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        for(int y=0;y<32;++y) for(int x=0;x<16;++x)
            if(qAlpha(mask.pixel(x,y))) koopaMask[pose][y][x]=0x8000;
    }
    qInfo("Wii Koopa meshes loaded (%d walk and %d turn poses per color)",detailedWalk?48:16,rhythm?7:fullTurn?3:2);
    // The last atlas row holds green and red shells in two half-height
    // cells per angle. Older packs leave the native OBJ path untouched.
    turtleStride=fullTurtle && loadStride(directory,true,painter);
    const auto shell=directory+"/grounded/shell";
    if(!QFileInfo::exists(shell+".png")) return true;
    constexpr unsigned angles[shellAngles]={0,3,8,13};
    static_assert(koopaPoses<=shellFrame && shellFrame+shellAngles<=48);
    for(unsigned id=0;id<2*shellAngles;++id) {
        auto &live=poses[shellBase+id];
        auto mesh=shell+(id<shellAngles?"-green-":"-red-")+QString::number(angles[id%shellAngles])+".obj";
        live.target=QRect(koopaOrigin(shellFrame+id%shellAngles)+QPoint(0,id/shellAngles*128),QSize(128,128));
        QImage frame;
        QString reason;
        if(!renderModel(mesh,shell+".png",128,128,frame,reason,liveMeshes ? &live.mesh : nullptr)) {
            qWarning().noquote()<<"Using DS shells."<<reason;
            return true;
        }
        if(liveMeshes && id) live.mesh.texture=poses[shellBase].mesh.texture;
        painter.drawImage(live.target.topLeft(),frame);
        const auto small=frame.scaled(16,16,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        // Fit the underside to the same contact plane as an upright
        // shell. The projected crown varies by fractions of a DS row.
        int top=0;
        for(;top<128;++top) {
            int x=0;
            while(x<128 && !qAlpha(frame.pixel(x,top))) ++x;
            if(x<128) break;
        }
        int trim=top<128 ? top : 0;
        shellTrim[id]=float(trim);
        auto cropped=frame.copy(0,trim,128,128).scaled(16,16,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        for(int y=0;y<16;++y) for(int x=0;x<16;++x) {
            shellMask[id][y][x]=qAlpha(small.pixel(x,y)) ? 0x8000 : 0;
            flippedMask[id][y][x]=qAlpha(cropped.pixel(x,y)) ? 0x8000 : 0;
        }
    }
    shellsReady=true;
    qInfo("Wii shell meshes loaded");
    // The Goomba atlas occupies the left 1024 columns of the upper square.
    // Keep each emerging Koopa whole even when the DS splits it into OBJs.
    const auto revival=base+"-revival-";
    if(!(wiiAnimations || fittedWalk) || !QFileInfo::exists(revival+"green-0.obj")) return true;
    for(unsigned id=0;id<revivalCount;++id) {
        auto &live=poses[revivalBase+id];
        const auto mesh=revival+(id<6?"green-":"red-")+QString::number(id%6)+".obj";
        live.target=QRect(1024+(id%4)*256,(id/4)*256,256,256);
        QImage frame;
        QString reason;
        if(!renderModel(mesh,base+".png",256,256,frame,reason,liveMeshes ? &live.mesh : nullptr)) {
            qWarning().noquote()<<"Using DS recovery poses."<<reason;
            return true;
        }
        if(liveMeshes) live.mesh.texture=poses[koopaBase].mesh.texture;
        painter.drawImage(live.target.topLeft(),frame);
        const auto small=frame.scaled(32,32,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        for(int y=0;y<32;++y) for(int x=0;x<32;++x)
            revivalMask[id][y][x]=qAlpha(small.pixel(x,y)) ? 0x8000 : 0;
    }
    revivalReady=true;
    qInfo("Wii Koopa recovery meshes loaded");
    return true;
}

void ActorPack::underlay(unsigned line, unsigned x, uint32_t color) {
    if (!layered || line>=192 || x>=256) return;
    auto p = map.scanLine(line+192)+4*x;
    for (unsigned i=0; i<3; ++i) {
        unsigned channel = (color>>(8*i))&63;
        p[i] = (channel<<2) | (channel>>4);
    }
    p[3] = 255;
}

void ActorPack::coverage(unsigned line, unsigned x, uint32_t color,
                         unsigned brightness, unsigned foreground3D) {
    if (!maskOnly || line>=192 || x>=256) return;
    auto cell = map.scanLine(line)+4*x;
    if (!(cell[3]&128)) return;
    auto behind = map.scanLine(line+192)+4*x;
    const unsigned mode = brightness>>14;
    const int amount = std::min(16u,brightness&31);
    // Match the core's integer master-brightness arithmetic before comparing
    // the final hardware pixel with its no-polygon background.
    for (unsigned i=0; i<3; ++i) {
        int c = (color>>(8*i))&63;
        if (mode==1) c += ((63-c)*amount)>>4;
        if (mode==2) c -= (c*amount+15)>>4;
        behind[i] = (c<<2) | (c>>4);
    }
    behind[3] = foreground3D ? 128 : 255;
    cell[2] = mode==1 ? 16+amount : mode==2 ? 16-amount : 16;
}

// Match a raised shell to the player's torso. Ordinary rolling shells
// have their low edge at the player's sole. Reject ambiguous collisions.
int ActorPack::heldIndex(float x,float foot,bool tall) const {
    int match=-1;
    for (int i=0;i<shellFeet.size();++i) {
        auto p=shellFeet[i];
        float dy=foot-p.y();
        if (std::abs(x-p.x())>(tall?11.f:7.f) || dy<3.5f || dy>(tall?25.f:15.f)) continue;
        for (int j=0;j<shellFeet.size();++j)
            if (j!=i && std::abs(shellFeet[j].x()-x)<20 && std::abs(shellFeet[j].y()-foot)<20)
                return -1; // a nearby collision can eject two shells at once
        if (match>=0) return -1;
        match=i;
    }
    return match;
}

int ActorPack::interaction(float x,float y,float facing,int form,int previous,int* scroll) const {
    *scroll=spawn.scroll;
    if(!spawn.loadedArea || spawn.underWipe(0,192)) return 0;
    if(form<0) return spawn.loadedArea==1 && spawn.scroll>=3882 && spawn.scroll<=3950;
    if(spawn.loadedArea==1) {
        // Verified end-of-course camera lock and turn around the pole.
        if(spawn.scroll>=3882 && spawn.scroll<=3888 && x>=90 && x<=100 &&
           y<=163 && (previous==2 || (x<=96 && facing>.55f && spawn.scroll>=3882)))
            return 2;
        if((previous==2 || previous==3) && spawn.scroll>=3888 &&
           spawn.scroll<=3950 && y<171 && x>=81 && x<=100) return 3;
    }
    return heldIndex(x,y,form!=0)>=0 ? 1 : 0;
}

// Paint on verified grass only, before the GPU composites character pixels.
// A shadow stays on the surface and disappears when the actor leaves it.
void ActorPack::groundContacts() {
    if(!maskOnly || !spawn.area) return;
    const auto& spot=spawn.spot;
    int held=-1;
    if(spot.action==1 && spot.radius>0) {
        bool tall=spot.radius>8;
        held=heldIndex(spot.bodyX,spot.bodyY,tall);
        if (held>=0) {
            // Preserve the winning DS shell sample and move only its visible
            // atlas lookup. Keep its gameplay position and underlay intact.
            auto p=shellFeet[held];
            float cx=spot.bodyX+spot.facing*(tall?12.8f:10.2f);
            float cy=spot.bodyY-spawn.lift-(tall?16.2f:9.5f);
            // Do not relocate into a HUD strip, live object, or clipped cell.
            // The shell may use the rotating 32x32 OBJ even while carried.
            bool clear=visible && spawn.area==1 && cx>=11 && cy>=11 && cx<=245 && cy<=181;
            int covered=0;
            // A held shell uses the affine DS path in the 1-1 pickup.
            // Accept only a complete, frontmost winning silhouette. Avoid
            // pushing an occluded source sample through a foreground layer.
            for(int j=p.y()-18;clear && j<p.y()+2;++j) {
                if(j<0 || j>=192) { clear=false; break; }
                const auto line=map.constScanLine(j);
                const auto ownership=map.constScanLine(j+192);
                for(int i=p.x()-10;i<p.x()+10;++i) {
                    if(i<0 || i>=256) { clear=false; break; }
                    const auto q=line+4*i;
                    bool affine=(q[3]&224)==160 && i-(q[0]&31)==p.x()-16 && j-(q[1]&31)==p.y()-24;
                    bool regular=q[3]>=232 && q[3]<=235 && !(q[1]&32) &&
                        i-q[0]==p.x()-8 && j-(q[1]&15)==p.y()-16;
                    if(!affine && !regular) continue;
                    if(ownership[4*i+3]!=255) { clear=false; break; }
                    ++covered;
                }
            }
            // The carried item stays in front as a walking enemy touches
            // it. Other shell sprites, HUD strips and pipe rims veto a move.
            for(int j=int(cy)-10;clear && j<=int(cy)+10;++j) {
                auto row=spawn.layerImage().constScanLine(j);
                for(int i=int(cx)-10;i<=int(cx)+10;++i) {
                    auto tag=row[4*i+3];
                    if ((tag!=66 && tag!=68 && tag!=72) ||
                        spawn.pipeAt(i,j)) {
                        clear=false; break;
                    }
                }
            }
            clear=clear && covered>=100;
            if(clear) spawn.carriedShell={float(p.x()-8),float(p.y()-16),cx-8,cy-8};
        }
    }
    if(spawn.contactLight) {
        if(spawn.spot.radius>0)
            spawn.contact(spawn.spot.x,spawn.spot.sole-spawn.lift,spawn.spot.radius,true);
        else if(!spot.action && !spawn.caster.isEmpty())
            spawn.contact(spawn.shadowX,spawn.caster.bottom(),8);
        for(int i=0;i<shellFeet.size();++i) {
            const auto p=shellFeet[i];
            if(i!=held) spawn.contact(p.x(),p.y(),7,true);
        }
        for(const auto &p:koopaFeet) if(p.y()>0) spawn.contact(p.x(),p.y(),6.5f,true);
        for(const auto &w:current) if(w.ticks) spawn.contact(w.x+16,w.y+32,8,true);
        for(const auto &w:strides) if(w.ticks && !w.family) spawn.contact(w.x+16,w.y+32,8,true);
        return;
    }
    if (spawn.area!=1) return;
    const auto &layers=spawn.layerImage();
    auto contact=[&](int x,int y,int radius) {
        if (y<1 || y>=191 || x<0 || x>=256) return;
        auto grass=[&](int column) {
            auto c=layers.constScanLine(y)+4*column;
            return c[0]==105 && c[1]==227 && c[2]==0 && c[3]==68;
        };
        if (!grass(x)) return;
        for(int dy=0;dy<7;++dy) {
            auto row=reinterpret_cast<QRgb*>(spawn.art.scanLine(4*y+dy));
            for(int u=std::max(0,4*(x-radius));u<std::min(1024,4*(x+radius));++u) {
                if(!grass(u/4) || layers.constScanLine(y+dy/4)[(u/4)*4+3]!=68)continue;
                float dx=(u+.5f-4*x)/(4*radius);
                float f=std::max(0.f,1.f-dx*dx-(dy+.5f)*(dy+.5f)/49.f);
                float shade=1.f-.41f*f*f;
                QRgb c=row[u];
                row[u]=qRgb(qRed(c)*shade,qGreen(c)*shade,qBlue(c)*shade);
            }
        }
    };
    if(spawn.lift>0 && spawn.player.height()<=32) {
        int sole=spawn.player.bottom()-2;
        for(int y=sole-3;y<=sole+1;++y) contact(spawn.player.center().x(),y,8);
    }
    for(const auto &sole:koopaFeet) if(sole.y()>0) contact(sole.x(),sole.y(),6);
    for(const auto &w:current) if(w.ticks) contact(w.x+16,w.y+32,8);
    for(const auto &w:strides) if(w.ticks && !w.family) contact(w.x+16,w.y+32,8);
}

void ActorPack::beginFrame() {
    matrixCount=0;
    koopaFeet.fill(QPoint{});
    shellFeet.clear();
    std::copy_n(strides,128,lastStrides);
    std::fill_n(strides,128,Stride{});
    std::copy_n(current,128,previous);
    std::fill_n(current,128,Walk{});
    for(auto &pose:poses) pose.active=false;
    if (visible) map.fill(0);
    visible = false;
}

// A sprite is reported once per scanline. Advance only once per emulated
// frame, following the closest matching walk sprite if OAM gets reordered.
unsigned ActorPack::walkPose(unsigned slot, int x, int y, unsigned pose) {
    if (!smoothWalk || slot>=128) return 2*pose;
    auto &now = current[slot];
    if (!now.ticks || now.pose!=pose || now.x!=x || now.y!=y) {
        now = {x,y,pose,1,false};
        Walk *best = nullptr;
        int nearest = 13;
        for (auto &old : previous) {
            if (!old.ticks || old.claimed || old.pose!=pose) continue;
            int distance = std::abs(old.x-x)+std::abs(old.y-y);
            if (distance<nearest) { nearest=distance; best=&old; }
        }
        if (best) {
            best->claimed = true;
            now.ticks = std::min(4u,best->ticks+1);
        }
    }
    // A held source pose stops here. Never loop ahead during a freeze.
    return 2*pose + (now.ticks>=3);
}

// Mini Goombas use the regular 32px walk and pivot images with a signed
// 8.8 inverse scale. Rotating defeats and unsupported transforms stay native.
void ActorPack::miniRow(unsigned line,int x,const uint16_t *attr,const uint8_t *vram,
                        unsigned mask,unsigned disp,const uint16_t *colors,const int16_t *matrix,uint16_t *out) {
    if(!maskOnly || !spawn.sharedCourse() || !line || line>=192 || !colors || !matrix ||
       (attr[0]&0xff00)!=0x2100 || attr[1]>>14!=2 ||
       (disp!=0xc8211f3d && disp!=0xc821173d) || spawn.underWipe(attr[0]&255) ||
       (matrix[0]!=481 && matrix[0]!=-482) || matrix[1] || matrix[2] || matrix[3]!=481) return;
    const unsigned y=(line-(attr[0]&255))&255;
    if(y>=32) return;
    const unsigned key=goombaFrames.lookup(attr,vram,mask,disp,colors);
    if(key==8 || key>=GoombaFrames::unknown) return;
    const bool reverse=matrix[0]<0, pivot=key>8;
    const unsigned pose=pivot ? stomp+key-8 : key*2;
    // Reserve only source cells touched by the subpixel footprint. The
    // center of destination cell 16 corresponds to source coordinate 16.
    auto source=[](int i,int scale){return (8192+(2*i-33)*scale)>>9;};
    int top=std::max(0,source(y,481)),bottom=std::min(31,source(y+1,481));
    out[64]=2;
    if(top>bottom) return;
    for(int i=0;i<32;++i) {
        if(unsigned(x+i)>=256) continue;
        int a=source(i,matrix[0]),b=source(i+1,matrix[0]);
        bool hit=false;
        for(int v=top;v<=bottom && !hit;v++)
            for(int u=std::max(0,std::min(a,b));u<=std::min(31,std::max(a,b));u++)
                if(covered[pose][v][u]) { hit=true;break; }
        if(!hit) continue;
        out[i]=0x8000;
        poses[pivot?turnBase+key-9:pose].active=true;
        visible=true;
        auto p=map.scanLine(line)+4*(x+i);
        p[0]=i|(reverse<<5)|((pose%4)<<6);
        p[1]=y|((pose/4)%4<<6);
        p[2]=16;
        p[3]=pivot ? 159 : 158;
    }
}

void ActorPack::row(unsigned line, unsigned slot, int x, const uint16_t *attr, const uint8_t *vram,
                    unsigned mask, unsigned disp, uint16_t *out) {
    if (!line || line >= 192 || (attr[0]&0xff00) != 0x2000 || !(disp&16)) return;
    if (spawn.underWipe(attr[0]&255)) return;
    // A2DE 8bpp 1D OBJ. Slots, priorities and tile addresses change during play.
    const unsigned key=goombaFrames.lookup(attr,vram,mask,disp);
    if(key>=GoombaFrames::unknown) return;

    unsigned y = (line-(attr[0]&255))&255;
    if (y>=32) return;
    bool flipX = attr[1]&0x1000, flipY = attr[1]&0x2000;
    if(key>8 && !maskOnly) return;
    if(mushroomStride && maskOnly && key<8 && slot<128)
        return strideRow(slot,x,attr[0]&255,y,key,0,flipX,flipY,out);
    // The pivot skips walkPose, but its feet stay planted on the same grass.
    if (key>8 && slot<128) current[slot]={x,int(attr[0]&255),key,1,false};
    unsigned pose = key>=8 ? stomp+(key-8) : walkPose(slot,x,int(attr[0]&255),key);
    if (flipY) y = 31-y;
    out[64] = maskOnly ? 2 : 1;
    auto dest = map.scanLine(line);
    for (int i=0; i<32; ++i) {
        int u = flipX ? 31-i : i;
        uint16_t c = out[i] = (layered ? covered : native)[pose][y][u];
        if (!c || unsigned(x+i)>=256) continue;
        poses[key>8 ? turnBase+key-9 : pose].active=true;
        visible = true;
        auto p = dest+4*(x+i);
        p[0] = u | (flipX<<5) | ((pose%4)<<6);
        const unsigned row = pose==stomp ? y-stompOffset : y+64*(pose/4);
        p[1] = row | (flipY<<5);
        p[2] = c&255;
        p[3] = key>8 ? 156+(key-9) : maskOnly ? 128 : c>>8;
    }
}

void ActorPack::prepareKoopa(unsigned pose, const uint8_t *vram, unsigned base,
                             unsigned mask, const uint16_t *palette) {
    auto &frame = nativeKoopas[pose];
    if (koopaRevision[pose] &&
        std::equal(frame.palette.begin(),frame.palette.end(),palette))
        return;

    constexpr int guard=2, sourceW=16+2*guard, sourceH=32+2*guard, factor=6;
    QImage sprite(sourceW,sourceH,QImage::Format_ARGB32);
    sprite.fill(0);
    for (unsigned y=0; y<32; ++y) for (unsigned x=0; x<16; ++x) {
        // 8bpp, 1D OBJ tile layout. A zero byte is transparent.
        unsigned offset=((y/8)*2+x/8)*64+(y%8)*8+x%8;
        unsigned index=vram[(base+offset)&mask];
        if (!index) continue;
        unsigned rgb=palette[index];
        auto expand=[](unsigned c) { return (c<<3)|(c>>3); };
        sprite.setPixel(x+guard,y+guard,qRgb(expand(rgb&31),expand((rgb>>5)&31),expand((rgb>>10)&31)));
    }
    QImage upscaled(sourceW*factor,sourceH*factor,QImage::Format_ARGB32);
    xbrz::scale(factor,reinterpret_cast<const uint32_t *>(sprite.constBits()),
                reinterpret_cast<uint32_t *>(upscaled.bits()),sourceW,sourceH,
                xbrz::ColorFormat::ARGB_UNBUFFERED);
    auto image=upscaled.copy(guard*factor,guard*factor,16*factor,32*factor)
                       .convertToFormat(QImage::Format_RGBA8888_Premultiplied)
                       .scaled(128,256,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    koopa71::refine(image);
    const QPoint origin=koopaOrigin(pose);
    for (int y=0; y<256; ++y)
        std::copy_n(image.constScanLine(y),128*4,atlas.scanLine(origin.y()+y)+origin.x()*4);
    // Reserve any native cell touched by the filtered silhouette.
    auto small=image.scaled(16,32,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    for (unsigned y=0; y<32; ++y) for (unsigned x=0; x<16; ++x)
        frame.mask[y][x]=qAlpha(small.pixel(x,y))?0x8000:0;
    std::copy_n(palette,frame.palette.size(),frame.palette.begin());
    ++koopaRevision[pose];
}

// 16x32 regular 8bpp walking sprites. The two extended palettes share
// indices. Shells use a separate 16x16 OBJ.
// Lock the extra poses to the cartridge's three-tick holds. A change of
// cel, facing or color resets the subdivision even after a music break.
// Track by position because DS objects can change OAM slots each frame.
unsigned ActorPack::koopaStep(unsigned slot,int x,int y,unsigned pose,bool flip) {
    auto &now=strides[slot];
    const unsigned family=flip ? 4 : 3;
    const unsigned phase=pose%koopaPhases;
    const bool music=rhythm && phase>=16;
    if(!now.ticks || now.pose!=pose || now.family!=family || now.x!=x || now.y!=y) {
        now={x,y,pose,family,1,0,false};
        Stride *best=nullptr;
        int nearest=13;
        for(auto &old:lastStrides) {
            if(!old.ticks || old.claimed) continue;
            // The frontal tiles clear HFlip even for a right-facing
            // actor. Keep its approach direction through the gesture.
            if(old.family!=family && !(music && (old.family==3 || old.family==4))) continue;
            if(old.pose!=pose && !(music && old.pose/koopaPhases==pose/koopaPhases &&
                old.pose%koopaPhases>=16 && std::abs(int(old.pose)-int(pose))==1)) continue;
            int dy=std::abs(old.y-y);
            int d=std::abs(old.x-x)+std::min(dy,256-dy);
            // Match by position across OAM reordering. When two actors
            // are equally close, continue the one already on this slot.
            bool closer = d<nearest;
#ifdef SINGLEDECK_NATIVE
            closer |= best && d==nearest && &old==&lastStrides[slot];
#endif
            if(closer) { nearest=d; best=&old; }
        }
        if(best) {
            best->claimed=true;
            if(best->pose==pose) now.ticks=std::min(7u,best->ticks+1);
        }
        if(music) {
            now.musicFlip=phase==16 || !best ? flip : best->musicFlip;
            // Two ticks to turn, two to face forward, six on the accent.
            // Follow actual tile transitions, including the way back out.
            if(phase==18) {
                constexpr unsigned accent[]={4,5,6,6,5,4,4};
                now.frame=accent[now.ticks-1];
            } else {
                const unsigned start=2*(phase-16);
                if(best && best->pose==pose)
                    now.frame=now.ticks==2 ? (best->frame^1u) : best->frame;
                else now.frame=start+unsigned(best && best->pose>pose);
            }
        } else if(best) now.frame=std::min(2u,best->frame+1);
    }
    return now.frame;
}

void ActorPack::koopaRow(unsigned line,unsigned slot,int x,const uint16_t *attr,const uint8_t *vram,
                         unsigned mask,unsigned disp,const uint16_t *colors,uint16_t *out) {
    if (spawn.underWipe(attr[0]&255)) return;
    unsigned palette=attr[2]>>12;
    const bool shared=spawn.sharedCourse();
    if(shared) {
        if(!colors || (disp!=0xc8211f3d && disp!=0xc821173d)) return;
    } else if(spawn.loadedArea!=1 && spawn.loadedArea!=4 && spawn.loadedArea!=6 && spawn.loadedArea!=7) return;
    if((nativeKoopa && !colors) || !maskOnly || !line || line>=192 || !(disp&16) ||
       (attr[0]&0xff00)!=0xa000 || (palette!=2 && palette!=3)) return;
    constexpr uint64_t frames[]={
        0x4835ba80c0f748d8ULL,0x46ee63363b817185ULL,0xd48c0dd829108209ULL,0xaed7447a160ee5d1ULL,
        0xd0f7299d21bdd658ULL,0x4a563199a346297eULL,0x19744a8070c49e4fULL,0x3133426cef09d6f2ULL,
        0x4bd99b8ec0fce0d7ULL,0x32d3bc05a83b8939ULL,0x854990e576629dedULL,0x13375bfe45141666ULL,
        0xa1f53cd3290ad83eULL,0x54aaafdc21ba4390ULL,0xe35ffe1ae6357871ULL,0xfcdea07a5ddf3c33ULL,
        0xecc44982ebb5db18ULL,0xf3396b3b981d9094ULL,0x952dd30d0d43871aULL
    };
    static_assert(std::size(frames)==koopaPhases);
    unsigned base=(attr[2]&1023)<<(5+((disp>>20)&3));
    uint64_t hash=14695981039346656037ULL;
    for(unsigned i=0;i<512;i++) hash=(hash^vram[(base+i)&mask])*1099511628211ULL;
    auto match=std::find(std::begin(frames),std::end(frames),hash);
    if(match==std::end(frames)) return;
    // The same indexed walk tiles serve both shell colors. Verify the
    // effective extended OBJ palette before selecting a Wii mesh in a
    // shared room. Leave alternate palettes to the DS.
    if(shared) {
        uint64_t tint=14695981039346656037ULL;
        for(unsigned i=0;i<256;i++) {
            tint=(tint^(colors[i]&255))*1099511628211ULL;
            tint=(tint^(colors[i]>>8))*1099511628211ULL;
        }
        if(tint!=(palette==2 ? 0xac2cb237074f82baULL : 0x240301a7ab021d1cULL)) return;
    }
    unsigned phase=match-frames;
    unsigned y=(line-(attr[0]&255))&255;
    if(y>=32) return;
    bool flipX=attr[1]&0x1000,flipY=attr[1]&0x2000;
    if(!flipY && slot<koopaFeet.size()) koopaFeet[slot]={x+8,int(attr[0]&255)+32};
    if(turtleStride && phase<16 && slot<128)
        return strideRow(slot,x,attr[0]&255,y,phase,palette-1,flipX,flipY,out);
    const unsigned pose=phase+koopaPhases*(palette-2);
    if(nativeKoopa) prepareKoopa(pose,vram,base,mask,colors);
    unsigned tick=0;
    const bool music=!nativeKoopa && rhythm && phase>=16 && slot<128;
    if(!nativeKoopa && detailedWalk && (phase<16 || music) && slot<128)
        tick=koopaStep(slot,x,attr[0]&255,pose,flipX);
    if(music) flipX=strides[slot].musicFlip;
    const unsigned step=music ? stepCount+7*(palette-2)+tick :
                         tick ? (tick-1)*32+(palette-2)*16+phase : 0;
    const unsigned frame=(music || tick) ? stepBase+step : pose;
    if(flipY) y=31-y;
    out[64]=2;
    for(int i=0;i<16;i++) {
        int u=flipX?15-i:i;
        out[i]=nativeKoopa ? nativeKoopas[pose].mask[y][u] : koopaMask[frame][y][u];
        if(!out[i] || unsigned(x+i)>=256) continue;
        if(!nativeKoopa) poses[(music || tick) ? turtleBase+step : koopaBase+pose].active=true;
        visible=true;
        auto p=map.scanLine(line)+4*(x+i);
        p[0]=u|(flipX<<5)|(music ? 128|((tick&4)<<4) : pose&64);
        p[1]=y|(flipY<<5)|((tick&3)<<6);
        p[2]=16;
        p[3]=192|(pose&63);
    }
}

namespace {
uint64_t shellTile(const uint16_t *attr,const uint8_t *vram,unsigned mask,unsigned disp) {
    const unsigned base=(attr[2]&1023)<<(5+((disp>>20)&3));
    uint64_t hash=14695981039346656037ULL;
    for(unsigned i=0;i<256;++i) hash=(hash^vram[(base+i)&mask])*1099511628211ULL;
    return hash;
}
bool shellTint(unsigned palette,const uint16_t *colors) {
    uint64_t tint=14695981039346656037ULL;
    for(unsigned i=0;i<256;++i) {
        tint=(tint^(colors[i]&255))*1099511628211ULL;
        tint=(tint^(colors[i]>>8))*1099511628211ULL;
    }
    return tint==(palette==2 ? 0xac2cb237074f82baULL : 0x240301a7ab021d1cULL);
}
}

// The DS selects four views with three tiles and the horizontal flip bit.
// Match those beats directly so stops, rebounds and freezes need no clock.
void ActorPack::shellRow(unsigned line,int x,const uint16_t *attr,const uint8_t *vram,
                         unsigned mask,unsigned disp,const uint16_t *colors,uint16_t *out) {
    if(!shellsReady || !maskOnly || !colors || !line || line>=192 ||
       (attr[0]&0xff00)!=0x2000 || (disp!=0xc8211f3d && disp!=0xc821173d) ||
       spawn.underWipe(attr[0]&255,16)) return;
    if(!spawn.sharedCourse() && spawn.loadedArea!=1 && spawn.loadedArea!=4 &&
       spawn.loadedArea!=6 && spawn.loadedArea!=7) return;
    const unsigned palette=attr[2]>>12;
    if(palette!=2 && palette!=3) return;
    const auto hash=shellTile(attr,vram,mask,disp);
    unsigned phase;
    switch(hash) {
    case 0x142dbc1bf13c9379ULL: phase=0;break;
    case 0x189db101a1f61665ULL: phase=(attr[1]&0x1000)?1:3;break;
    case 0xe7c1703f834ff757ULL: phase=2;break;
    default:return;
    }
    if(!shellTint(palette,colors)) return;
    unsigned y=(line-(attr[0]&255))&255;
    if(y>=16) return;
    if(y==8) shellFeet.append(QPoint(x+8,int(line)+8));
    const bool flipY=attr[1]&0x2000;
    const unsigned id=phase+shellAngles*(palette-2);
    out[64]=2;
    if(flipY) y=15-y;
    const auto &maskRows=flipY ? flippedMask[id] : shellMask[id];
    for(int i=0;i<16;++i) {
        out[i]=maskRows[y][i];
        if(!out[i] || unsigned(x+i)>=256) continue;
        poses[shellBase+id].active=true;
        visible=true;
        auto p=map.scanLine(line)+4*(x+i);
        p[0]=i;
        p[1]=y|((palette-2)<<4)|(flipY<<5);
        p[2]=16;
        p[3]=192|(shellFrame+phase);
    }
}

// A resting Koopa switches to a double-size affine OBJ before emerging.
// Map tags 160..191 index the observed inverse transforms for this frame.
void ActorPack::affineShell(unsigned line,int x,const uint16_t *attr,const uint8_t *vram,
                            unsigned mask,unsigned disp,const uint16_t *colors,const int16_t *matrix,uint16_t *out) {
    if(!shellsReady || !maskOnly || !colors || !matrix || !line || line>=192 ||
       (attr[0]&0xff00)!=0x2300 || (attr[1]>>14)!=1 ||
       (disp!=0xc8211f3d && disp!=0xc821173d) || spawn.underWipe(attr[0]&255)) return;
    if(!spawn.sharedCourse() && spawn.loadedArea!=1 && spawn.loadedArea!=4 &&
       spawn.loadedArea!=6 && spawn.loadedArea!=7) return;
    const unsigned palette=attr[2]>>12;
    if((palette!=2 && palette!=3) || shellTile(attr,vram,mask,disp)!=0x189db101a1f61665ULL ||
       !shellTint(palette,colors)) return;
    const int y=(line-(attr[0]&255))&255;
    if(y>=32) return;
    QVector4D m(matrix[0],matrix[1],matrix[2],matrix[3]);
    m/=256.f;
    // Keep scaled and sheared effects native. The shaking shell is a
    // near-orthogonal rotation, potentially reflected for facing.
    if(std::abs(m.x()*m.x()+m.y()*m.y()-1)>.04f ||
       std::abs(m.z()*m.z()+m.w()*m.w()-1)>.04f ||
       std::abs(m.x()*m.z()+m.y()*m.w())>.04f) return;
    int key=0;
    while(key<matrixCount && shellMatrices[key]!=m) ++key;
    if(key==int(shellMatrices.size())) return;
    if(key==matrixCount) shellMatrices[matrixCount++]=m;
    if(y==16) shellFeet.append(QPoint(x+16,int(line)+8));
    const unsigned id=3+shellAngles*(palette-2);
    // The double-size OBJ pivots at 16.5. At its foot (24), an
    // inverted matrix therefore samples row 1, not row 0. Ease the
    // crown correction in as the shell turns over. Match actorAt.
    const float inverted=std::max(0.f,-m.w());
    const float drop=std::max(0.f,shellTrim[id]/8.f-1.f)*inverted*inverted;
    const float dy=y-16.f-drop;
    out[64]=2;
    for(int i=0;i<32;++i) {
        if(unsigned(x+i)>=256) continue;
        // Cover the rotated cell footprint. The shader takes the exact
        // subpixel sample, including the half-texel filter fringe.
        const float u=8.5f+(i-16)*m.x()+dy*m.y();
        const float v=8.5f+(i-16)*m.z()+dy*m.w();
        const float du=.5f*(std::abs(m.x())+std::abs(m.y()))+.0625f;
        const float dv=.5f*(std::abs(m.z())+std::abs(m.w()))+.0625f;
        bool ink=false;
        for(int j=std::max(0,int(std::floor(v-dv)));!ink && j<=std::min(15,int(std::floor(v+dv)));++j)
            for(int k=std::max(0,int(std::floor(u-du)));k<=std::min(15,int(std::floor(u+du)));++k)
                if(shellMask[id][j][k]) {ink=true;break;}
        if(!ink) continue;
        out[i]=0x8000;
        poses[shellBase+id].active=true;
        visible=true;
        auto p=map.scanLine(line)+4*(x+i);
        p[0]=i;
        p[1]=y|((palette-2)<<6);
        p[2]=16;
        p[3]=160+key;
    }
}

// One pose spans up to four regular 8bpp objects. Each tile identifies its
// own part of a shared canvas. Overlaps sample the same model coordinates.
void ActorPack::revivalRow(unsigned line,int x,unsigned width,unsigned height,const uint16_t *attr,
                           const uint8_t *vram,unsigned mask,unsigned disp,const uint16_t *colors,uint16_t *out) {
    if(!revivalReady || !maskOnly || !colors || !line || line>=192 ||
       (attr[0]&0x3f00)!=0x2000 || (attr[1]&0x2000) ||
       (disp!=0xc8211f3d && disp!=0xc821173d)) return;
    if(!spawn.sharedCourse() && spawn.loadedArea!=1 && spawn.loadedArea!=4 &&
       spawn.loadedArea!=6 && spawn.loadedArea!=7) return;
    const unsigned palette=attr[2]>>12;
    if((palette!=2 && palette!=3) || width>32 || height>32 || width*height>512) return;
    // Offsets and local flips are for a right-facing actor. The game
    // mirrors both placement and tiles when the actor faces left.
    struct Part { uint64_t hash; unsigned w,h,phase,u,v; bool flip; };
    static constexpr Part parts[]={
        {0xca1bb11b51eb76cbULL,8,16,0,1,16,true},
        {0xcdaeb7af74b9e97bULL,16,16,0,9,16,true},
        {0xd0b24eabfdd9b559ULL,32,16,1,0,16,true},
        {0x7582066fcc1f3a0bULL,32,16,2,0,16,true},
        {0x03c93d1cb8d1e630ULL,8,16,3,4,4,true},
        {0xcf2fb72320d73eb3ULL,16,16,3,12,4,true},
        {0x49e8984fc1af39bfULL,8,8,3,4,20,true},
        {0xe35b649b173c639fULL,16,8,3,12,20,true},
        {0xb8b95a194168e4d0ULL,8,32,4,5,0,true},
        {0xa4c748581b128179ULL,16,32,4,13,0,true},
        {0x4fae39a9fd387cabULL,16,16,5,10,0,true},
        {0x8445bf02377b8655ULL,16,16,5,8,9,true},
        {0xb52a1fa5dd080c74ULL,16,8,5,8,25,true}
    };
    const unsigned base=(attr[2]&1023)<<(5+((disp>>20)&3));
    uint64_t hash=14695981039346656037ULL;
    for(unsigned i=0;i<width*height;++i) hash=(hash^vram[(base+i)&mask])*1099511628211ULL;
    for(const auto &part:parts) {
        if(hash!=part.hash || width!=part.w || height!=part.h) continue;
        const unsigned top=attr[0]&255;
        const unsigned row=(line-top)&255;
        if(row>=height || spawn.underWipe((top-part.v)&255) || !shellTint(palette,colors)) return;
        const bool mirror=bool(attr[1]&0x1000)!=part.flip;
        const unsigned id=part.phase+6*(palette-2);
        const unsigned y=part.v+row;
        out[64]=2;
        if(y>=32) return; // Last 16x8 shoe tile includes an empty padding row.
        for(unsigned i=0;i<width;++i) {
            const unsigned u=part.u+(mirror ? width-1-i : i);
            out[i]=revivalMask[id][y][u];
            if(!out[i] || unsigned(x+int(i))>=256) continue;
            poses[revivalBase+id].active=true;
            visible=true;
            auto p=map.scanLine(line)+4*(x+int(i));
            p[0]=u|(mirror<<5);
            p[1]=y;
            p[2]=16;
            p[3]=144+id;
        }
        return;
    }
}

// Each original Wii tick has a depth-tested pose. Map addresses share
// the high bits of the two local coordinates for a 4-bit frame suffix.
bool ActorPack::loadStride(const QString &dir,bool turtle,QPainter &painter) {
    const unsigned count=turtle ? 80 : 180;
    const unsigned start=turtle ? turtleBase : mushroomBase;
    const QString base=dir+(turtle ? "/grounded/koopa" : "/wii-walk/kuribo");
    const int w=turtle?96:128,h=turtle?192:128;
    const int cols=turtle?21:16;
    for(unsigned i=0;i<count;++i) {
        auto name=turtle ? base+(i<40?"-walk-green-":"-walk-red-")+QString::number(i%40)
                         : base+"-"+QString::number(i);
        auto &pose=poses[start+i];
        pose.target=QRect(int(i%cols)*w,(turtle?3328:1792)+int(i/cols)*h,w,h);
        QImage frame;
        QString reason;
        if(!renderModel(name+".obj",base+".png",w,h,frame,reason,liveMeshes?&pose.mesh:nullptr)) {
            qWarning().noquote()<<"Using legacy stride."<<reason;
            return false;
        }
        if(liveMeshes && (turtle || i))
            pose.mesh.texture=poses[turtle?koopaBase:mushroomBase].mesh.texture;
        painter.drawImage(pose.target.topLeft(),frame);
        const auto coverage=frame.scaled(turtle?16:22,turtle?32:20,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        for(int y=0;y<coverage.height();++y) for(int x=0;x<coverage.width();++x)
            if(qAlpha(coverage.pixel(x,y))) strideMask[start+i-mushroomBase][y+(turtle?0:12)][x+(turtle?0:5)]=0x8000;
    }
    qInfo("Wii %s walk loaded: %u poses",turtle?"Koopa":"Goomba",count);
    return true;
}

void ActorPack::strideRow(unsigned slot,int x,unsigned top,unsigned row,unsigned key,
                          unsigned family,bool flipX,bool flipY,uint16_t *out) {
    const bool turtle=family!=0;
    const unsigned duration=turtle?40:180, cels=turtle?16:8, hold=turtle?3:4;
    auto &track=strides[slot];
    if(!track.ticks || track.x!=x || track.y!=int(top) || track.pose!=key || track.family!=family) {
        track={x,int(top),key,family,1,turtle?key*40/16:key*60/8,false};
        int nearest=13;
        Stride *prev=nullptr;
        for(auto &s:lastStrides) {
            if(s.claimed || !s.ticks || s.family!=family) continue;
            // Both shell colors resume on DS cel 14, then return to 12
            // in the same slot. Allow camera motion within the usual radius.
            const bool resume=turtle && s.pose==14 && key==12 &&
                              &s==lastStrides+slot;
            if(!resume && s.pose!=key && (s.pose+1)%cels!=key) continue;
            const int dy=std::abs(int(top)-s.y);
            const int d=std::abs(x-s.x)+std::min(dy,256-dy);
            if(d<nearest) {nearest=d;prev=&s;}
        }
        if(prev) {
            prev->claimed=true;
            if(prev->pose==key) track.ticks=std::min(prev->ticks+1,hold+1);
            // Animate through normal DS cel holds, stop on an extended hold.
            track.frame=(prev->frame+(track.ticks<=hold))%duration;
        }
    }
    const unsigned id=track.frame+(family==2?40:0);
    const unsigned pose=(turtle?turtleBase:mushroomBase)+id;
    const int width=turtle?16:32;
    const unsigned v=flipY?31-row:row;
    out[64]=2;
    for(int i=0;i<width;++i) {
        int u=flipX?width-1-i:i;
        out[i]=strideMask[pose-mushroomBase][v][u];
        if(!out[i] || unsigned(x+i)>=256) continue;
        poses[pose].active=true;
        visible=true;
        auto p=map.scanLine((top+row)&255)+4*(x+i);
        p[0]=u|(flipX<<5)|((id&3)<<6);
        p[1]=v|(flipY<<5)|(((id>>2)&3)<<6);
        p[2]=16;
        p[3]=(turtle?240:129)+(id>>4);
    }
}
