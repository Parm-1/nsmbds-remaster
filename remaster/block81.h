#pragma once
#include <QImage>
#include <algorithm>
#include <array>
#include <cmath>
namespace block81 {
inline double smooth(double t) {
    t=std::clamp(t,0.,1.);
    return t*t*(3-2*t);
}
inline QRgb mix(QRgb a,QRgb b,double f) {
    auto v=[&](int x,int y){return qRound(x+(y-x)*f);};
    return qRgba(v(qRed(a),qRed(b)),v(qGreen(a),qGreen(b)),v(qBlue(a),qBlue(b)),qAlpha(a));
}
// Amber stairs use the Wii grain and the DS light direction. Bake each
// join mask once. Bit order runs left to right, then top to bottom.
inline std::array<QImage,16> stairs(const QImage &tile) {
    std::array<QImage,16> result;
    if(tile.size()!=QSize(24,24)) return result;
    auto grain=tile.convertToFormat(QImage::Format_ARGB32)
                   .scaled(64,64,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    QImage solid(64,64,QImage::Format_ARGB32_Premultiplied);
    for(int y=0;y<64;++y) for(int x=0;x<64;++x) {
        const double dx=(x-31.5)/4,dy=(y-31.5)/4;
        double u=std::abs(dx),v=std::abs(dy);
        const double inset=8.-std::max(u,v);
        // The DS puts the darkest edge at the bottom and right. Preserve
        // the Wii diagonal bands but center each plane on its DS mean.
        const int side=v>u ? (dy<0?0:2) : (dx<0?3:1);
        constexpr QRgb colors[]={0xffb6903e,0xff845b2e,0xff845b2e,0xffa9813b};
        constexpr int green[]={171,133,98,132};
        int value=qGreen(grain.pixel(x,y));
        auto shade=[](QRgb c,double delta) {
            auto lit=[&](int v,double scale) {return std::clamp(qRound(v+delta*scale),0,255);};
            return qRgb(lit(qRed(c),.94),lit(qGreen(c),1.),lit(qBlue(c),.53));
        };
        auto bevel=shade(colors[side],(value-green[side])*.62+10*(inset-1.5));
        // Keep the glint just inside the top and left of the raised panel.
        const double panel=smooth((inset-2.63)/.55);
        double light=(1.-smooth((inset-3.16)/.69))*smooth((1.-std::min(dx,dy))/3.);
        auto center=shade(qRgb(202,166,72),(value-189)*.87);
        center=mix(center,qRgb(245,218,143),.76*light);
        solid.setPixel(x,y,mix(bevel,center,panel));
    }
    for(int mask=0;mask<16;++mask) {
        auto &image=result[mask];
        image=solid;
        for(int k=0;k<4;++k) {
            if(mask & (1<<k)) continue;
            for(int j=0;j<5;++j) for(int i=0;i<5;++i) {
                int x=(k&1)?63-i:i, y=(k&2)?63-j:j;
                double a=smooth(5.-std::hypot(4.-i,4.-j));
                image.setPixel(x,y,qPremultiply((solid.pixel(x,y)&0xffffffu)|(unsigned(qRound(a*255))<<24)));
            }
        }
    }
    return result;
}

// Reconstruct the four planes of the pipe-room metal tile at scene resolution.
// The DS face 0xaef34b63 has a thin glint on both upper diagonals and a
// square cap. Sample the Wii tile inside each plane to avoid a second ridge.
inline QImage steel(const QImage &tile) {
    if(tile.size()!=QSize(24,24)) return {};
    // Rim and inner tones from the DS tile, clockwise from the lit face.
    constexpr QRgb rim[]={0xff6171aa,0xff303882,0xff282869,0xff51599a};
    constexpr QRgb face[]={0xff8282ba,0xff414992,0xff283079,0xff6171aa};
    constexpr QRgb peak[]={0xffc3c3cb,0xff6171aa,0xff303882,0xff8282ba};
    const auto source=tile.scaled(64,64,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    QImage out(64,64,QImage::Format_RGB32);
    for(int y=0;y<64;++y) for(int x=0;x<64;++x) {
        const double dx=(x-31.5)/4, dy=(y-31.5)/4;
        const double u=std::abs(dx), v=std::abs(dy);
        const double inset=8.-std::max(u,v);
        const double diagonal=std::abs(u-v);
        int side=v>u ? (dy<0 ? 0 : 2) : (dx<0 ? 3 : 1);
        // Pull the sample clear of the source tile's quantized diagonal,
        // leaving its broad reflection and fine local variation intact.
        const int reach=std::max(0,int(4*std::max(u,v))-5);
        const int sx=v>u ? std::clamp(x,31-reach,32+reach) : x;
        const int sy=v>u ? y : std::clamp(y,31-reach,32+reach);
        const QRgb wii=source.pixel(sx,sy);
        QRgb tone=mix(face[side],peak[side],smooth((inset-1)/6.));
        // Compensate each Wii face before blending. The bright upper
        // triangle is cooler than the DS silver, the lower one less blue.
        constexpr int balance[4][3]={{-30,-33,-43},{-18,-12,-13},{-5,-1,34},{-20,-21,-26}};
        auto channel=[&](int value,int index) {
            return std::clamp(value+balance[side][index],0,255);
        };
        tone=mix(tone,qRgb(channel(qRed(wii),0),channel(qGreen(wii),1),channel(qBlue(wii),2)),.23);
        tone=mix(rim[side],tone,smooth((inset-.55)/.85));
        // Fade the diagonal reflection into the outer frame at each corner.
        double line=(1.-smooth((diagonal-.12)/.68))*smooth((inset-.8)/3.4);
        tone=mix(tone,dy<0?qRgb(251,251,247):qRgb(155,157,192),line);
        const double cap=smooth((inset-6.76)/.42);
        out.setPixel(x,y,mix(tone,qRgb(249,249,248),cap));
    }
    return out;
}

// Top-left reflection on the native red metal. Keep the Wii bolt heads,
// outside bevel and transparent corners independent of the reflection.
inline void spent(QImage &image) {
    if(image.size()!=QSize(120,120)) return;
    for(int y=0;y<120;y++) for(int x=0;x<120;x++){
        auto p=image.pixel(x,y);
        double body=smooth((std::min({x,y,119-x,119-y})-8.)/5.)*
            smooth((std::hypot(std::min(x,119-x)-15.,std::min(y,119-y)-15.)-5.)/3.);
        double t=1.-smooth((x+y-32.)/124.);
        QRgb c=mix(p,mix(qRgb(171,27,12),qRgb(212,78,26),t),body);
        double lip=smooth((x-11.)/6)*smooth((109.-x)/6)*smooth((y-3.)/2)*smooth((11.-y)/3);
        c=mix(c,qRgb(247,157,57),lip*.94);
        image.setPixel(x,y,c);
    }
}
// The Wii strip clips the moving glyph on the sides. The DS wraps it
// through the inner panel. Sample the frontal Wii mark periodically, so
// the width of the white ink stays steady over all sixteen phases.
inline void questions(QImage &image,bool blue) {
    if(image.size()!=QSize(120,1920)) return;
    const auto front=image.copy(0,0,120,120);
    auto ink=[&](int x,int y) {
        if(y<14 || y>=106) return 0.;
        x=12+(x-12+192)%96;
        auto p=front.pixel(x,y);
        return blue?smooth((qRed(p)-105.)/130.):smooth((qBlue(p)-93.)/143.);
    };
    for(int y=0;y<120;y++) for(int x=0;x<120;x++){
        auto p=front.pixel(x,y);
        double f=1.-smooth((x+y-30.)/117.);
        QRgb body=blue?mix(qRgb(23,138,222),qRgb(77,178,243),f):
                        mix(qRgb(194,146,20),qRgb(220,174,28),f);
        int edge=std::min({x,y,119-x,119-y});
        double face=smooth((edge-8.)/3);
        double bolt=smooth((std::hypot(std::min(x,119-x)-15.,std::min(y,119-y)-15.)-5.)/2.);
        face*=bolt;
        // Use the clean rim of the frontal pose for every phase.
        double top=smooth((x-11.)/6)*smooth((109.-x)/6)*smooth((y-3.)/2)*smooth((11.-y)/3);
        auto rim=mix(p,blue?qRgb(211,238,250):qRgb(255,236,146),top*.85);
        auto plate=mix(rim,body,face);
        double window=smooth((std::min(x,119-x)-11.)/1.4)*bolt;
        for(int n=0;n<16;n++){
            int u=x+n*6;
            double shadow=.65*ink(u-4,y-5)+.35*ink(u-5,y-6);
            auto c=mix(plate,blue?qRgb(13,74,135):qRgb(130,67,10),shadow*window*smooth((110.-y)/3));
            c=mix(c,blue?qRgb(244,247,252):qRgb(251,251,251),ink(u,y)*window);
            image.setPixel(x,n*120+y,c);
        }
    }
}
}
