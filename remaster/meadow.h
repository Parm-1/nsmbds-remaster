#pragma once
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

// Foreground plates for grassland plants. Bake once in 4x scene
// coordinates, so clipping a plant at the camera edge cannot change it.
namespace meadow {
enum class Plant { Native, Bloom, Bush, TallBush, Tulip, Snowcap, Hedge, Mushrooms, Fence, Count };
// Only inspect visible DS decoration pixels. Ignore actors, terrain
// and the sky between leaves, even at partially clipped screen edges.
inline bool matches(const QImage &layers,const QRect &r,Plant kind) {
    bool seen=false;
    for(int y=r.top();y<=r.bottom();++y) {
        auto c=layers.constScanLine(y)+4*r.x();
        for(int x=r.left();x<=r.right();++x,c+=4) {
            if(c[3]!=68) continue;
            seen=true;
            int red=c[0], green=c[1], blue=c[2];
            if(kind==Plant::Fence) {
                const auto color=qRgb(red,green,blue);
                if(color==qRgb(219,162,113) || color==qRgb(203,146,105) ||
                   color==qRgb(178,130,97) || color==qRgb(138,97,97) ||
                   color==qRgb(162,121,97)) continue;
                return false;
            }
            if(kind==Plant::Mushrooms) {
                switch((red<<16)|(green<<8)|blue) {
                case 0x007900: case 0x009200: case 0x00a200: case 0x00ba00:
                case 0x8a5108: case 0x8a7910: case 0x9a8a18: case 0xaa6908:
                case 0xaa6951: case 0xaaa220: case 0xbab228: case 0xc38208:
                case 0xcbc359: case 0xe39a00: case 0xf3c318: case 0xfbe330:
                    continue;
                default: return false;
                }
            }
            if(kind!=Plant::Bush && kind!=Plant::TallBush && kind!=Plant::Hedge) {
                if((red==0 && blue==0 && green>=121) ||
                   (red==65 && green==251 && blue==65)) continue;
                if(kind==Plant::Tulip && red==0 && blue>=235 && green>=121) continue;
                if(kind==Plant::Snowcap && red>=89 && green>=154 && blue>=219) continue;
                if(kind==Plant::Bloom && ((red>=211 && blue>=195 && green<=195) ||
                   (red==251 && green>=203 && blue<=130))) continue;
            } else if(green>=97 && green>red && red<=178 && blue<=73) continue;
            return false;
        }
    }
    return seen;
}

// Follow the DS pickets, including the split grain on the left and
// the narrow post on the right. One 32px section repeats at tile seams.
inline QImage fence() {
    QImage image(384,384,QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(12,12);
    const QColor edge(138,97,97),grain(178,130,97),wood(219,162,113);
    QLinearGradient rail(0,18,0,23);
    rail.setColorAt(0,grain);
    rail.setColorAt(.77,QColor(162,121,97));
    rail.setColorAt(1,edge);
    p.fillRect(QRectF(0,18.3,32,4.8),rail);
    auto plank=[&](double x,double w,double top,double slope,double foot,bool reverse) {
        p.save();
        p.translate(x,top);
        const double h=32-top;
        QPainterPath face;
        face.moveTo(0,std::max(0.,-slope)+.45);
        face.quadTo(0,std::max(0.,-slope),.48,std::max(0.,-slope));
        if(reverse) face.cubicTo(2.,-slope,3.3,0,w-.45,0);
        else face.cubicTo(w*.75,0,w-.68,slope*.69,w-.45,slope);
        face.quadTo(w,std::max(0.,slope),w,std::max(0.,slope)+.55);
        face.lineTo(w,h-10.6);
        face.quadTo(w,h-9.7,w-foot*.63,h-9.1);
        face.lineTo(w-foot*.63,h);
        face.lineTo(foot,h);
        face.lineTo(foot,h-9.2);
        face.quadTo(0,h-9.9,0,h-10.6);
        face.closeSubpath();
        p.fillPath(face.translated(.97,.24),edge);
        QLinearGradient oak(0,0,0,h);
        oak.setColorAt(0,grain);
        oak.setColorAt(.085,wood);
        oak.setColorAt(.54,QColor(208,149,105));
        oak.setColorAt(.60,QColor(203,146,105));
        oak.setColorAt(.73,wood);
        oak.setColorAt(.89,QColor(211,154,105));
        oak.setColorAt(1,grain);
        p.fillPath(face,oak);
        p.setClipPath(face);
        QLinearGradient bevel(0,0,w,0);
        bevel.setColorAt(0,QColor(249,195,154,185));
        bevel.setColorAt(.19,QColor(230,167,126,0));
        bevel.setColorAt(.83,QColor(168,105,73,0));
        bevel.setColorAt(1,QColor(125,74,70,138));
        p.fillRect(QRectF(0,0,w,h),bevel);
        if(reverse) {p.translate(w,0);p.scale(-1,1);}
        p.scale(w/6.5,1);
        auto line=[&](double y,double dip,double width) {
            QPainterPath arc;
            arc.moveTo(-.55,y);
            arc.cubicTo(1.8,y+.25,2.9,y+dip,6.9,y+dip-.42);
            p.setPen(QPen(QColor(245,190,133,96),width+.24,Qt::SolidLine,Qt::RoundCap));
            p.drawPath(arc.translated(0,.36));
            p.setPen(QPen(QColor(151,102,83,188),width,Qt::SolidLine,Qt::RoundCap));
            p.drawPath(arc);
        };
        QPainterPath knot;
        knot.moveTo(reverse ? 1.5 : 2.15,1.32);
        knot.cubicTo(.34,3.85,2.64,4.6,2.12,6.03);
        if(reverse) knot.quadTo(2.52,7.42,4.61,9.15);
        else knot.cubicTo(2.52,7.42,4.85,h-12.4,6.9,h-12.54);
        p.setPen(QPen(QColor(177,121,89,200),.91,Qt::SolidLine,Qt::RoundCap));
        p.drawPath(knot);
        line(h-13.6,4.17,.92);
        line(h-10.8,4.32,.79);
        if(w<5) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(176,115,82,137));
            p.drawEllipse(QRectF(2.1,h-5.7,1.35,3.4));
        }
        p.restore();
    };
    plank(1.22,6.97,10.08,-2.23,2.45,true);
    plank(10.04,6.62,10.09,1.41,.92,false);
    plank(18.01,6.90,10.06,2.62,.91,false);
    plank(26.92,4.04,12.03,1.82,.58,false);
    p.end();
    return image.scaled(128,128,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
}

// Low grassland mushrooms are a 32x16 decoration. Keep the rose cap
// behind both ochre caps and let the stems disappear into the turf.
inline QImage mushrooms() {
    QImage image(384,192,QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    QPainter p(&image);
    p.scale(12,12);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    // Stagger the blades and tuck the roots in at platform corners.
    QPainterPath turf;
    turf.moveTo(1.7,16);
    turf.quadTo(1.4,14.2,.35,13.35);
    turf.quadTo(2.1,13.2,3.15,14.5);
    turf.quadTo(3.7,13.3,5.2,13.7);
    turf.quadTo(7.6,12.15,10.2,13.3);
    turf.quadTo(12.5,13.9,13.3,15);
    turf.quadTo(14,13.2,17,13.55);
    turf.quadTo(19.4,11.9,21,13.1);
    turf.quadTo(23.8,12.9,24.8,14.4);
    turf.quadTo(27.2,12.5,28.9,13.95);
    turf.quadTo(30.1,12.95,31.5,13);
    turf.quadTo(30.2,14.65,30.1,16);
    QLinearGradient green(0,12.5,0,16);
    green.setColorAt(0,QColor(1,187,3));
    green.setColorAt(1,QColor(0,109,0));
    p.fillPath(turf,green);
    auto blade=[&](double x,double tip,double y) {
        QPainterPath shape;
        shape.moveTo(x-1.6,16);
        shape.quadTo(x-1.6,14.1,tip,y);
        shape.quadTo(x+1.7,13.8,x+1.6,16);
        p.fillPath(shape,green);
    };
    blade(4.6,3.5,13.3);
    blade(6.8,7.6,12.7);
    blade(12.4,11,13.1);
    blade(18.1,20.4,12.8);
    blade(22.3,21.7,13.35);
    blade(27.8,26.7,12.9);
    auto cap=[&](double x,double y,double width,double height,bool back) {
        p.save();
        p.translate(x,y);
        QLinearGradient stem(-1.45,0,1.45,0);
        stem.setColorAt(0,QColor(117,107,14));
        stem.setColorAt(.36,QColor(204,193,55));
        stem.setColorAt(1,QColor(125,103,11));
        QPainterPath stalk;
        stalk.moveTo(-1.35,-2);
        stalk.cubicTo(-1.6,.4,-.45,1.4,-1.38,5);
        stalk.lineTo(1.48,5);
        stalk.cubicTo(1.84,2,.97,1.2,1.42,-2);
        p.fillPath(stalk,stem);
        QLinearGradient shade(0,-.4,0,2);
        shade.setColorAt(0,QColor(70,37,2,158));
        shade.setColorAt(1,Qt::transparent);
        p.fillPath(stalk,shade);
        p.scale(width/16,height/8);
        QPainterPath dome;
        dome.moveTo(-7.75,-1.96);
        dome.cubicTo(-5.1,-3.63,-3.7,-8,0,-8);
        dome.cubicTo(3.4,-8,4.5,-4.2,7.49,-2.36);
        dome.cubicTo(8.7,-1.48,7.5,-.45,5.55,-.19);
        dome.cubicTo(2.93,.19,-3.69,.2,-6.7,-.29);
        dome.quadTo(-8.7,-.7,-7.75,-1.96);
        QRadialGradient amber(-1.75,-4.6,8.4);
        amber.setColorAt(0,back ? QColor(201,136,96) : QColor(237,181,18));
        amber.setColorAt(.43,back ? QColor(172,104,74) : QColor(196,137,5));
        amber.setColorAt(1,back ? QColor(121,66,46) : QColor(119,73,7));
        p.fillPath(dome,amber);
        QLinearGradient rim(0,-2.8,0,.2);
        rim.setColorAt(0,QColor(109,56,1,0));
        rim.setColorAt(1,QColor(98,52,3,150));
        p.fillPath(dome,rim);
        if(!back) {
            auto glint=[&](double x,double y,double radius,double tilt) {
                p.save();
                p.translate(x,y);
                p.rotate(tilt);
                QRadialGradient shine(0,0,radius);
                shine.setColorAt(0,QColor(255,241,88,246));
                shine.setColorAt(.51,QColor(255,222,46,185));
                shine.setColorAt(1,QColor(255,199,29,0));
                p.scale(1,.61);
                p.setBrush(shine);
                p.drawEllipse(QPointF(0,0),radius,radius);
                p.restore();
            };
            glint(-1.91,-4.55,2.42,-43);
            glint(.95,-3.7,1.35,-12);
        }
        p.restore();
    };
    cap(15.2,13,10.6,6,true);
    cap(8.75,11.95,16.1,7.95,false);
    cap(24.88,12.95,14.0,7.8,false);
    p.end();
    return image.scaled(128,64,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
}

inline QImage flowers(Plant kind,bool alternate=false) {
    QImage image(384,384,QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(12,12);
    // Give the flower heads space beside a running player. Scale around
    // the roots so the stems still meet the top of the bank.
    const double size=kind==Plant::Snowcap ? .94 : .90;
    p.translate(16*(1-size),32*(1-size));
    p.scale(size,size);
    // Match the occupied DS columns. The palette guard stops drawing
    // as soon as the last native column scrolls out of the viewport.
    if(kind==Plant::Bloom) {
        p.translate(alternate ? 1.42 : 1.13,0);
        p.scale(alternate ? .918 : .942,1);
    } else if(kind==Plant::Tulip) {
        p.translate(.84,0);
        p.scale(.97,1);
    }
    auto stem=[&](QPointF start,QPointF a,QPointF b,QPointF end) {
        QPainterPath path(start);
        path.cubicTo(a,b,end);
        p.setPen(QPen(QColor(0,127,4),1.55,Qt::SolidLine,Qt::RoundCap));
        p.drawPath(path);
    };
    p.setPen(Qt::NoPen);
    auto leaf=[&](QPointF origin,QPointF tip,double width,bool lit) {
        p.save();
        p.translate(origin);
        QLineF axis(origin,tip);
        p.rotate(-axis.angle());
        p.scale(axis.length(),tip.x()<origin.x() ? -width : width);
        QPainterPath path;
        path.cubicTo(.2,-.78,.61,-.93,1,0);
        path.cubicTo(.57,-.22,.4,.57,0,0);
        QLinearGradient green(.1,-.55,.33,.24);
        green.setColorAt(0,lit ? QColor(18,239,28) : QColor(2,201,4));
        green.setColorAt(.65,lit ? QColor(1,181,0) : QColor(0,144,1));
        green.setColorAt(1,QColor(0,103,10));
        p.fillPath(path,green);
        QPainterPath curl;
        curl.moveTo(.01,-.01);
        curl.cubicTo(.19,-.45,.5,-.77,.94,-.09);
        curl.cubicTo(.47,-.5,.51,.03,.01,-.01);
        QLinearGradient gloss(.08,0,.88,0);
        gloss.setColorAt(0,QColor(9,165,2,0));
        gloss.setColorAt(.59,lit ? QColor(87,255,68,223) : QColor(0,234,0,170));
        gloss.setColorAt(1,QColor(49,236,22,0));
        p.fillPath(curl,gloss);
        p.restore();
    };
    if(kind==Plant::Tulip) {
        stem({16,32},{16,24},{16,18},{11,14});
        stem({16,27},{16,23},{19,21},{23,18});
        leaf({16,31},{2.7,27.4},4.9,false);
        leaf({16,31},{2.2,22.2},6.4,false);
        leaf({16,30},{30,24.1},7.2,false);
        leaf({15,20},{10.3,18.8},2.4,false);
        leaf({18,22},{23,23.6},2.5,false);
        auto cup=[&](QPointF center,double angle,double size,bool right) {
            p.save();
            p.translate(center);
            p.rotate(angle);
            p.scale(size,size);
            // Two overlapping rims curl around a bright central tongue.
            QPainterPath bowl;
            bowl.moveTo(-5.83,-6.85);
            bowl.quadTo(-3.32,-6.55,-2.93,-4.7);
            bowl.quadTo(-2.32,-7.64,.84,-9.06);
            bowl.quadTo(2.93,-6.5,2.67,-4.45);
            bowl.quadTo(4.75,-5.67,5.56,-7.52);
            bowl.cubicTo(7.53,.03,5.41,5.97,.46,6.26);
            bowl.cubicTo(-5.29,6.31,-7.22,1.17,-5.83,-6.85);
            QLinearGradient blue(-2,-6,2,5);
            blue.setColorAt(0,QColor(0,199,251));
            blue.setColorAt(.45,QColor(0,152,241));
            blue.setColorAt(1,QColor(0,99,218));
            p.fillPath(bowl,blue);
            p.setClipPath(bowl);
            auto fold=[&](QPainterPath path,double x,double y,bool lit) {
                QRadialGradient glaze(x,y,lit ? 9 : 7.5);
                glaze.setColorAt(0,lit ? QColor(0,255,255) : QColor(0,214,251));
                glaze.setColorAt(.54,lit ? QColor(0,200,251) : QColor(0,149,246));
                glaze.setColorAt(1,QColor(0,113,231));
                p.fillPath(path,glaze);
            };
            QPainterPath rear;
            rear.moveTo(6,-8);
            rear.cubicTo(1.4,-6,4.3,.8,-3,4.6);
            rear.lineTo(7,6);
            rear.lineTo(7,-8);
            fold(rear,4.9,-4.4,right);
            QPainterPath front;
            front.moveTo(-6,-7.4);
            front.cubicTo(-1,-6.4,-4,2.97,4.8,4.18);
            front.lineTo(0,8);
            front.lineTo(-8,5);
            front.lineTo(-8,-7);
            fold(front,-4.9,-3.7,!right);
            QPainterPath lip;
            lip.moveTo(.86,-9.22);
            lip.cubicTo(-4.98,-6.18,-2.35,1.39,.01,2.53);
            lip.cubicTo(2.96,1.33,4.46,-4.57,.86,-9.22);
            fold(lip,-.85,-4.6,true);
            QPainterPath streak;
            streak.moveTo(.32,-8.05);
            streak.cubicTo(-2.06,-6.92,-2.38,-2.17,-.22,.97);
            streak.quadTo(-.9,-4.33,.32,-8.05);
            p.fillPath(streak,QColor(47,255,255,175));
            p.restore();
        };
        cup({9.1,13.32},alternate ? -35 : -43,.98,false);
        cup({22,15.8},alternate ? 41 : 32,.87,true);
    } else if(kind==Plant::Snowcap) {
        // Five cool white heads tucked between overlapping tiers of foliage.
        auto head=[&](double x,double y,double radius,double tilt) {
            p.save();
            p.translate(x,y);
            p.rotate(alternate ? -tilt+21 : tilt);
            p.scale(radius,radius);
            p.setPen(Qt::NoPen);
            // The DS tufts are only a few pixels across. Group overlapping
            // lobes around an off-centre fold instead of outlining each one.
            QPainterPath bud;
            bud.moveTo(-.15,1.06);
            bud.cubicTo(-.57,1.02,-.96,.78,-.91,.39);
            bud.cubicTo(-1.22,.12,-1.08,-.43,-.77,-.53);
            bud.quadTo(-.74,-1.09,-.25,-.87);
            bud.quadTo(.13,-1.26,.42,-.85);
            bud.quadTo(.97,-.92,.9,-.33);
            bud.quadTo(1.23,.05,.88,.35);
            bud.quadTo(.78,.95,.35,.86);
            bud.quadTo(.17,1.15,-.15,1.06);
            QLinearGradient pearl(-.29,-.84,.39,.9);
            pearl.setColorAt(0,QColor(221,253,255));
            pearl.setColorAt(.37,QColor(157,208,240));
            pearl.setColorAt(1,QColor(59,126,207));
            p.fillPath(bud,pearl);
            p.setClipPath(bud);
            p.translate(-.14,-.2);
            for(int j=0;j<5;++j) {
                p.rotate(72);
                QPainterPath petal;
                petal.moveTo(0,0);
                petal.cubicTo(-.57,-.24,-.45,-.85,-.02,-.89);
                petal.cubicTo(.42,-.93,.58,-.3,0,0);
                QLinearGradient petalLight(0,0,.22,-.91);
                petalLight.setColorAt(0,QColor(120,193,239,164));
                petalLight.setColorAt(.71,QColor(235,255,255,j>=2 ? 202 : 127));
                petalLight.setColorAt(1,QColor(205,237,251,16));
                p.fillPath(petal,petalLight);
            }
            p.setBrush(QColor(234,255,253,230));
            p.drawEllipse(QPointF(0,0),.18,.15);
            p.restore();
        };
        QLinearGradient bed(0,18,0,32);
        bed.setColorAt(0,QColor(0,220,0));
        bed.setColorAt(1,QColor(0,132,0));
        p.setBrush(bed);
        p.drawRoundedRect(QRectF(1,21,30,15),3,3);
        for(int i:{6,16,26}) {
            leaf({double(i),32},{double(i-5),18},9,false);
            leaf({double(i),32},{double(i+5),19},9,true);
        }
        leaf({0,22},{19,18},7,false);
        leaf({31,24},{13,19},6,false);
        head(13,alternate ? 16.6 : 17.8,3.05,13);
        head(7.4,16.42,3.79,-17);
        head(28.1,alternate ? 18.9 : 17.6,3.54,22);
        leaf({1,29},{15,21},8,true);
        leaf({14,28},{30,22},9,true);
        leaf({31,30},{17,22},8,false);
        head(6.5,24.9,3.18,-24);
        head(21.6,alternate ? 22.5 : 23.8,3.08,9);
        leaf({0,32},{10,28},7,true);
        leaf({8,32},{20,26},7,false);
        leaf({17,32},{30,29},7,true);
    } else {
        stem({15.8,32},{16,24},{13,22},{8,15});
        stem({16.6,32},{15,22},{15,18},{21.5,9});
        p.setPen(Qt::NoPen);
        leaf({13.6,23.8},{5.05,21.7},3.25,false);
        leaf({16,25.6},{21.35,18.6},3.7,false);
        leaf({15.7,26.3},{5.8,29.4},6.5,true);
        leaf({16.2,26.1},{27.4,29.25},7.1,true);
        leaf({16.1,31.3},{9.6,31.5},3.1,false);
        leaf({16,32},{21.8,28.9},2.9,false);

        // Each bloom leans away from the fork. In the DS pair the long,
        // light-facing petal swaps sides with the shorter one in shadow.
        auto bloom=[&](double x,double y,bool high) {
            p.save();
            p.translate(x,y);
            p.rotate(high ? (alternate ? -4 : -15) : (alternate ? -6 : 5));
            p.scale(high ? 1.05 : .93,high ? 1.07 : .992);
            auto petal=[&](double angle,double length,double width,double bend,
                           QColor tip,QColor mid,QColor root,double light) {
                p.save();
                p.rotate(angle);
                p.scale(length,width);
                QPainterPath lobe;
                lobe.moveTo(-.06,-.05);
                lobe.cubicTo(.24,-.32+bend,.48,-.57+bend,.78,-.45);
                lobe.cubicTo(.96,-.38,1.04,-.16,.99,.09);
                lobe.cubicTo(.97,.42,.75,.57,.51,.46+bend);
                lobe.cubicTo(.26,.38+bend,.12,.18,0,.08);
                QLinearGradient silk(.07,.16,.85,-.28);
                silk.setColorAt(0,root);
                silk.setColorAt(.45,mid);
                silk.setColorAt(.86,tip);
                silk.setColorAt(1,mid);
                p.fillPath(lobe,silk);
                p.setClipPath(lobe);
                // The reflected band follows the curl across the petal.
                QPainterPath fold;
                fold.moveTo(.04,-.02);
                fold.cubicTo(.32,-.08+bend,.54,-.44,.94,-.23);
                fold.cubicTo(.74,-.19,.68,.15+bend,.33,.1);
                fold.quadTo(.2,.01,.04,-.02);
                QLinearGradient sheen(.25,0,.92,0);
                sheen.setColorAt(0,QColor(255,208,225,0));
                sheen.setColorAt(.58,QColor(255,233,233,int(light)));
                sheen.setColorAt(1,QColor(255,215,224,0));
                p.fillPath(fold,sheen);
                p.restore();
            };
            petal(35,high?7.9:7.5,high?5.65:5.9,.1,
                  {229,125,202},{211,85,185},{172,52,148},72);
            petal(136,high?8.65:9.1,high?5.75:6.45,-.05,
                  {248,164,211},{237,132,204},{201,71,164},105);
            petal(-49,high?8.05:7.4,high?5.65:5.55,.08,
                  {253,165,214},{235,128,202},{204,69,165},122);
            petal(-147,high?8.1:8.5,high?5.9:6.1,-.09,
                  {255,193,215},{246,150,208},{230,93,170},185);
            p.rotate(high ? 41 : 24);
            p.setBrush(QColor(171,46,125,98));
            p.drawEllipse(QPointF(.37,.23),1.52,2.13);
            QLinearGradient gold(-1.3,-.83,1.32,.64);
            gold.setColorAt(0,QColor(255,250,147));
            gold.setColorAt(.5,QColor(255,225,24));
            gold.setColorAt(1,QColor(243,145,1));
            p.setBrush(gold);
            p.drawEllipse(QPointF(0,0),1.27,1.94);
            p.setBrush(QColor(255,255,203,205));
            p.drawEllipse(QPointF(-.53,-.66),.42,.73);
            p.restore();
        };
        bloom(8.35,alternate ? 13.7 : 14.5,false);
        bloom(alternate ? 22.2 : 21.4,alternate ? 9.38 : 9.26,true);
    }
    p.end();
    return image.scaled(128,128,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
}

inline QImage bush(const QImage& source,bool tall) {
    if(source.size()!=QSize(128,128)) return {};
    QImage leaf=source.convertToFormat(QImage::Format_ARGB32);
    for(int y=0;y<128;++y) {
        auto row=reinterpret_cast<QRgb*>(leaf.scanLine(y));
        for(int x=0;x<128;++x) {
            QRgb c=row[x];
            if(!qAlpha(c)) continue;
            // Preserve the Wii leaf relief while matching the DS lime
            // highlights and deeper green undersides. The Wii original
            // is a blue-green plant lit from above.
            float g=std::clamp((tall ? 194.f : 190.f)+1.45f*(qGreen(c)-147),85.f,252.f);
            float high=std::clamp((qGreen(c)-172)/41.f,0.f,1.f);
            row[x]=qRgba(qRound((tall ? 19 : 14)+.27*(g-85)+77*high*high),qRound(g),
                         qRound(30-.154*(g-85)+40*high*high),qAlpha(c));
        }
    }
    QImage image(128,128,QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    QPainter p(&image);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if(tall)
        p.drawImage(QRectF(0,16,128,124),leaf,QRectF(0,11,128,113));
    else
        p.drawImage(QRectF(0,33,128,105),leaf,QRectF(1,11,126,113));
    p.end();
    return image;
}

// The six-tile hedge rises in three lobes. The opening camera reveals
// only its right half. Compose the full shape before viewport clipping.
inline QImage hedge(const QImage &tall) {
    if(tall.isNull()) return {};
    QImage image(384,192,QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    QPainter p(&image);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.save();
    p.translate(183,0);
    p.scale(-1,1);
    p.drawImage(QRect(0,69,169,132),tall);
    p.restore();
    p.drawImage(QRect(197,55,164,146),tall);
    p.drawImage(QRect(83,8,202,194),tall);
    p.end();
    return image;
}

// Let each shrub reach its own shared edge without adding another
// crown between the course objects. Keep the outer edges anchored.
inline QImage joinedBush(const QImage &bush,bool left,bool right) {
    if(bush.isNull()) return {};
    QImage out(bush.size(),QImage::Format_ARGB32_Premultiplied);
    out.fill(0);
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const int w=out.width(),h=out.height();
    const bool second=left && !right && w==128;
    const int inset=w==128 ? 12 : 40;
    const int x=left ? -inset : 0;
    const int width=w+(left+right)*inset;
    if(second) { p.translate(w,0); p.scale(-1,1); }
    const int y=second ? 4 : 0;
    p.drawImage(QRect(second ? 0 : x,y,width,h-y),bush);
    p.end();
    return out;
}
}
