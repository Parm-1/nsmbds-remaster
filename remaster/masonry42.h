#pragma once
#include <QImage>
#include <array>
#include <algorithm>
#include <cmath>

namespace masonry42 {
// The Wii block_anime strip is four separate tiles. Its three courses
// have different heights and the center course starts with a half brick.
inline QImage bake(const QImage &source) {
    if(source.size()!=QSize(24,96)) return {};
    const auto src=source.convertToFormat(QImage::Format_ARGB32);
    QImage out(64,256,QImage::Format_RGB32);
    auto smooth=[](double x) {
        x=std::clamp(x,0.,1.);
        return x*x*(3.-2.*x);
    };
    for(int pose=0;pose<4;++pose) for(int j=0;j<64;++j) for(int i=0;i<64;++i) {
        const double x=(i+.5)*24/64, y=(j+.5)*24/64;
        const int top=y<8?0:y<17?8:17, bottom=top==0?6:top==8?15:23;
        const int left=top==8?(x<6?0:x<18?6:18):(x<12?0:12);
        const int right=top==8?(x<6?6:x<18?18:24):left+12;
        // Recover a continuous rounded bevel from the position of the
        // one-texel glint. Keep texture sampling inside this brick.
        const double l=x-left-.66,r=right-x-.81,t=y-top,b=bottom-y+.26;
        const double u=std::min(l,r), v=std::min(t,b);
        const double dx=std::max(.86-u,0.),dy=std::max(.86-v,0.);
        const double coverage=smooth((.86-std::hypot(dx,dy)+.26)/.52);
        auto sample=[&](double sx,double sy) {
            sx=std::clamp(sx-.5,0.,23.);
            sy=std::clamp(sy-.5,0.,23.);
            const int px=int(sx),py=int(sy);
            // The four transparent source corners would expose the old
            // block underneath. Continue the adjacent mortar through them.
            auto pixel=[&](int a,int b){
                a=std::min(23,a);
                b=std::min(23,b);
                if((a==0 || a==23) && (b==0 || b==23))
                    return src.pixel(a,24*pose+6);
                return src.pixel(a,24*pose+b);
            };
            return std::array<QRgb,4>{pixel(px,py),pixel(px+1,py),pixel(px,py+1),pixel(px+1,py+1)};
        };
        const double sx=std::clamp(x,left+1.5,right-1.5);
        const double sy=std::clamp(y,top+1.5,bottom-.5);
        const auto face=sample(sx,sy),glint=sample(sx,top+.5);
        const auto joint=sample(x,bottom+.5);
        const auto native=sample(x,y);
        const double shine=smooth((1.06-t-.4*dx)/.58)*smooth((u+.14)/.7);
        const double relief=1+.13*smooth(1-l)-.21*smooth(1-r)-.24*smooth(1-b)
                             +.045*(1.-2*t/(bottom-top));
        auto channel=[&](int shift) {
            auto bilinear=[&](const auto &p,double a,double b){
                double fx=std::max(0.,a-.5),fy=std::max(0.,b-.5);
                fx-=int(fx);fy-=int(fy);
                auto c=[&](int k){return double((p[k]>>shift)&255);};
                return (c(0)*(1-fx)+c(1)*fx)*(1-fy)+(c(2)*(1-fx)+c(3)*fx)*fy;
            };
            const double field=bilinear(face,sx,sy)*relief;
            const double lit=field+(bilinear(glint,sx,top+.5)-field)*shine;
            const double grout=.82*bilinear(joint,x,bottom+.5)+.18*bilinear(native,x,y);
            return std::clamp(qRound(grout+(lit-grout)*coverage),0,255);
        };
        out.setPixel(i,64*pose+j,qRgb(channel(16),channel(8),channel(0)));
    }
    return out;
}
}

namespace masonry42 {
// Rebuild the DS courses in tile coordinates. Only the joint geometry is
// shared between poses. Light, shadow and hue come from this live BG2 tile.
inline QImage nativeFace(const QImage &tile) {
    QImage out(64,64,QImage::Format_RGB32);
    auto ramp=[](double x) {
        x=std::clamp(x,0.,1.);
        return x*x*(3-2*x);
    };
    for(int shift:{16,8,0}) {
        auto at=[&](int x,int y){return double((tile.pixel(x,y)>>shift)&255);};
        auto sample=[&](double x,double y){
            x=std::clamp(x-.5,0.,15.); y=std::clamp(y-.5,0.,15.);
            int a=int(x),b=int(y),c=std::min(a+1,15),d=std::min(b+1,15);
            return (at(a,b)*(1-x+a)+at(c,b)*(x-a))*(1-y+b)
                  +(at(a,d)*(1-x+a)+at(c,d)*(x-a))*(y-b);
        };
        double target=0,sum=0;
        for(int y=0;y<16;y++) for(int x=0;x<16;x++) target+=at(x,y)*16;
        for(int j=0;j<64;++j) for(int i=0;i<64;++i) {
            double x=(i+.5)/4,y=(j+.5)/4;
            int top=y<5.5?1:y<10.5?6:11;
            int left=top==6?(x<5.5?1:x<10.5?6:11):(x<7.5?1:8);
            int end=top==6?left+4:left==1?7:15;
            double l=x-left+.13,r=end-x+.13,t=y-top+.13,b=top+4-y+.13;
            double dx=std::max(0.,.75-std::min(l,r)),dy=std::max(0.,.75-std::min(t,b));
            double cover=ramp((.75-std::hypot(dx,dy)+.21)/.42);
            double u=std::clamp(x,left+1.5,end-.5),v=std::clamp(y,top+1.5,top+3.5);
            double flat=sample(u,v);
            double shine=ramp((1.02-t-.38*dx)/.48);
            double side=ramp((.97-l-.34*dy)/.55);
            double body=flat*(1+.045*(2-t)-.25*ramp(1-r)-.25*ramp(1-b));
            body+=(sample(left+.5,v)-body)*side;
            body+=(sample(std::clamp(x,left+.5,end-.5),top+.5)-body)*shine;
            double grout=sample(x,y);
            if((y>5 && y<6) || (y>10 && y<11)) grout=sample(x,top+(y<top?-.5:4.5));
            else if(x<left || x>end) grout=sample(x<left?left-.5:end+.5,y);
            if(x>=1 && x<15 && y>=1 && y<15) grout*=.78;
            int value=std::clamp(qRound(grout+(body-grout)*cover),0,255);
            sum+=value;
            QRgb &p=reinterpret_cast<QRgb*>(out.scanLine(j))[i];
            p=(shift==16?0xff000000u:p)|(unsigned(value)<<shift);
        }
        // Match the mean independently per pose and channel without
        // lifting dark mortar or tinting the animated highlight.
        double gain=sum>0?target/sum:1.;
        for(int j=0;j<64;++j) for(int i=0;i<64;++i) {
            QRgb &p=reinterpret_cast<QRgb*>(out.scanLine(j))[i];
            double value=((p>>shift)&255)*gain;
#ifdef SINGLEDECK_NATIVE
            // Reduce relief without shifting the palette of each DS pose.
            value=.88*value+.12*target/4096.;
#endif
            unsigned c=std::min(255,qRound(value));
            p=(p&~(255u<<shift))|(c<<shift);
        }
    }
    return out;
}
}
