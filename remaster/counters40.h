#pragma once
#include "counter_digits40.h"
#include <QImage>
#include <QPainter>
#include <array>
#include <cstdint>

// Read only the visible DS artwork. Neither the timer nor the number of
// collected coins is inferred from RAM, a previous frame or elapsed time.
class CourseCounters {
    struct Strip {
        bool visible=false;
        int key=-1;
        QImage art;
    } coins,clock;
    std::array<QRgb,256*16> under;
    unsigned rows=0;
    // Old OBJ ink needs the polygon layer only when it sits between
    // the sprite and the saved 2D background. 1 = normal, 2 = blend.
    std::array<unsigned char,256*16> polygon{};
    unsigned pending=0, touching=0;
    bool supported=true;
    QImage overlay;
    unsigned captured=0, exposed=0;

    // Include silhouette, outline, shadows and pigment. The RGB of a
    // transparent sprite pixel belongs to the scrolling scene, so skip it.
    static uint64_t patch(const QImage &src,int x,int y,int w,int h) {
        uint64_t key=14695981039346656037ULL;
        for(int j=y;j<y+h;j++) {
            auto p=src.constScanLine(j)+4*x;
            for(int i=0;i<w;i++,p+=4) {
                unsigned ink=p[3]==16 ? (p[0]<<16)|(p[1]<<8)|p[2] : 0x1000000;
                key=(key^ink)*1099511628211ULL;
            }
        }
        return key;
    }
    static int digit(const QImage &src,int x) {
        constexpr uint64_t shapes[]={
            0xafd4b590acbdc8edULL,0x675f4a512bf7d4d2ULL,0x037d76acf8badeb4ULL,
            0xd64d920f73966bbbULL,0x11b504986e2956a8ULL,0x394dd352bf1f424bULL,
            0xdbd95e101a67bd18ULL,0x4107946a34198cbbULL,0x91aa271a62118bedULL,
            0x68eb501d9898e75aULL};
        auto key=patch(src,x,3,8,12);
        for(int i=0;i<10;i++) if(key==shapes[i]) return i;
        return -1;
    }

    static void emblem(QPainter &p,bool time) {
        const QColor white(251,251,251);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        if(time) {
            p.drawEllipse(QPointF(210.5,8.5),6.5,6.5);
            p.setBrush(white);
            p.drawEllipse(QPointF(210.5,8.5),5.3,5.3);
            p.setPen(QPen(Qt::black,1.12,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            const QPointF hands[]={{210.5,5.45},{210.5,8.5},{212.65,8.5}};
            p.drawPolyline(hands,3);
            return;
        }
        // Use the six original coin swatches and the DS left-hand glint.
        const QColor gold(251,251,0), bronze(162,154,32),edge(211,195,40),gleam(251,251,203);
        p.drawEllipse(QRectF(15,2,11,14));
        QLinearGradient rim(16,5,25,11);
        rim.setColorAt(0,gleam); rim.setColorAt(.23,gold);
        rim.setColorAt(.67,edge); rim.setColorAt(1,bronze);
        p.setBrush(rim);
        p.drawEllipse(QRectF(16.05,3.05,8.9,11.9));
        p.setBrush(gold);
        p.drawEllipse(QRectF(16.3,3.35,7.35,10.45));
        p.setBrush(bronze);
        p.drawRoundedRect(QRectF(18.42,5.3,3.14,7.05),.75,.75);
        p.setBrush(edge);
        p.drawRoundedRect(QRectF(19.24,6.03,2.32,6.32),.56,.56);
        p.setBrush(gleam);
        p.drawRoundedRect(QRectF(19.24,6.03,1.25,5.88),.46,.46);
        p.setPen(QPen(white,.74,Qt::SolidLine,Qt::RoundCap));
        p.drawArc(QRectF(16.59,3.7,7.06,10.16),108*16,64*16);
        for(int pass=0;pass<2;pass++) {
            p.setPen(QPen(pass?white:QColor(Qt::black),pass?2.0:4.1,Qt::SolidLine,Qt::RoundCap));
            p.drawLine(QPointF(31.45,6.38),QPointF(37.55,12.62));
            p.drawLine(QPointF(31.45,12.62),QPointF(37.55,6.38));
        }
    }
    static void render(Strip &strip,bool time,int left,int width,int key) {
        if(strip.key==key) return;
        strip.key=key;
        strip.art=QImage(width*4,64,QImage::Format_ARGB32_Premultiplied);
        strip.art.fill(0);
        QPainter p(&strip.art);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(4,4);
        p.translate(-left,0);
        emblem(p,time);
        QPainterPath all;
        all.setFillRule(Qt::WindingFill);
        for(int i=time?2:1;i>=0;i--,key/=10) {
            int x=(time?218:42)+8*i;
            int n=key%10;
            // Black enclosed counters cannot reveal a moving background
            // between the two inner edges of the outline.
            if(n==0 || n==8) p.fillRect(QRectF(x+3,5.25,2,7.5),Qt::black);
            if(n==6 || n==9) p.fillRect(QRectF(x+3,n==6?9:5,2,4),Qt::black);
            all.addPath(numerals40::digit(n).translated(x,4));
        }
        p.strokePath(all,QPen(Qt::black,2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.fillPath(all,QColor(251,251,251));
    }
    void prepareStrip(QImage &input,const QImage &src,bool time) {
        const int left=time?204:15, end=time?242:58;
        if(time) {
            if(patch(src,204,2,13,13)!=0xe32bc674e5888d40ULL) return;
        } else if(patch(src,15,2,11,14)!=0xe54719921b1f7aacULL ||
                  patch(src,29,3,13,12)!=0x91c66736f9816adcULL) return;
        int value=0;
        for(int x=time?218:42;x<end;x+=8) {
            int d=digit(src,x);
            if(d<0) return;
            value=value*10+d;
        }
        // A second sprite may enter a gap between the icon and digits.
        // Never clear an unmatched OBJ or compose over an unknown layer.
        for(int y=2;y<16;y++) for(int x=left;x<end;x++) {
            int tag=src.constScanLine(y)[4*x+3];
            if(tag==66 || tag==68 || tag==72) continue;
            if(tag!=16 || !under[y*256+x]) return;
            bool numeral=x>=(time?218:42) && y>=3 && y<15;
            bool icon=time ? x<217 && y<15 : x<26 || (x>=29 && x<42 && y>=3 && y<15);
            if(!numeral && !icon) return;
        }
        Strip &strip=time?clock:coins;
        render(strip,time,left,end-left,value);
        for(int y=2;y<16;y++) {
            auto out=reinterpret_cast<QRgb*>(input.scanLine(y));
            auto tags=src.constScanLine(y);
            for(int x=left;x<end;x++) if(tags[4*x+3]==16) out[x]=under[256*y+x];
        }
        strip.visible=true;
    }
public:
    void observe(int l,int t,int r,int b) {
        if(t>=17 || b<1) return;
        if(l<59 && r>=14) pending|=1;
        if(l<243 && r>=203) pending|=2;
    }
    void begin() {
        rows=0; coins.visible=clock.visible=false;
        touching=pending; pending=exposed=captured=0;
        supported=true;
    }
    void keepAbove(QRect item) {
        // The counter must draw after foreground items that reach its
        // strip, even when no 3D polygon touches the counter.
        if (item.intersects(QRect(15,2,43,14))) touching|=1;
        if (item.intersects(QRect(204,2,38,14))) touching|=2;
    }
    bool needsSource() const { return touching && supported && rows==0xffff; }
    void supply(unsigned texture) { captured=texture; }
    int visibleStrips() const { return (coins.visible ? 1 : 0) | (clock.visible ? 2 : 0); }
    unsigned source() const { return exposed; }
    const QImage &ink() const { return overlay; }
    void capture(unsigned line,const uint32_t *stack,unsigned shift=0,unsigned blend=0) {
        if(line>=16) return;
        // The raw strip is aligned to unscrolled BG0. Leave displaced
        // lines and special brightness effects on the usual compositor.
        if(shift || ((blend&1) && (blend&0x80))) supported=false;
        rows|=1u<<line;
        for(int start:{15,204}) for(int x=start;x<(start==15?58:242);x++) {
            auto &color=under[line*256+x];
            auto &mode=polygon[line*256+x];
            mode=0;
            color=0;
            if((stack[x]>>24)!=16) continue;
            unsigned raw=stack[x+256];
            if((raw>>24)==64) {
                raw=stack[x+512];
                mode=(blend & ((raw>>24)<<8)) ? 2 : 1;
            }
            int layer=raw>>24;
            if(layer!=2 && layer!=4 && layer!=8 && layer!=32) continue;
            auto expand=[](int c){return (c<<2)|(c>>4);};
            color=qRgb(expand(raw&63),expand((raw>>8)&63),expand((raw>>16)&63));
        }
    }
    void prepare(QImage &input,const QImage &src) {
        if(rows!=0xffff) return;
        prepareStrip(input,src,false);
        prepareStrip(input,src,true);
    }
    void paint(QImage &art,QImage *reference=nullptr) {
        if(!coins.visible && !clock.visible) return;
        QPainter p(&art);
        auto draw=[&](const Strip &strip,int left,unsigned bit) {
            if(!strip.visible) return;
            if(!reference || !captured || !(touching&bit)) {
                p.drawImage(left*4,0,strip.art);
                return;
            }
            if(!exposed) {
                if(overlay.isNull()) overlay=QImage(1024,64,QImage::Format_ARGB32_Premultiplied);
                overlay.fill(0);
                exposed=captured;
            }
            QPainter ink(&overlay);
            ink.drawImage(left*4,0,strip.art);
            // These private scene tags apply only to exact matched OBJ ink.
            for(int y=2;y<16;y++) {
                auto row=reference->scanLine(y);
                for(int x=left;x<left+strip.art.width()/4;x++) {
                    auto mode=polygon[256*y+x];
                    if(mode) row[4*x+3]=159+mode;
                }
            }
        };
        draw(coins,15,1);
        draw(clock,204,2);
    }
};
