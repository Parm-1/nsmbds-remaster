#pragma once

#include <QImage>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace clear52 {

// Cubic B-spline reconstruction keeps 45-degree runs straight.
// A small unsharp mask on high-curvature opacity samples preserves
// pinholes between letters without stepping the diagonal runs.
inline std::array<float,4> bannerWeights(float t) {
    const float u=1.f-t;
    return {u*u*u/6.f,(4.f-6.f*t*t+3.f*t*t*t)/6.f,
            (4.f-6.f*u*u+3.f*u*u*u)/6.f,t*t*t/6.f};
}

namespace detail {

enum class BannerPalette { Normal, Blue, Flash, Unknown };

inline BannerPalette classifyPulse(const QImage &source) {
    bool blue=false, flash=false, normal=false;
    for(int y=0;y<source.height();++y) {
        const auto row=reinterpret_cast<const QRgb*>(source.constScanLine(y));
        for(int x=0;x<source.width();++x) {
            if(!qAlpha(row[x])) continue;
            switch(row[x]&0xffffff) {
                case 0x003079: blue=true; break;
                case 0xc38200:
                case 0xfbfbfb: flash=true; break;
                case 0x000000:
                case 0xfb2800:
                case 0xfb5100:
                case 0xfb8200:
                case 0xfbaa00:
                case 0xfbd300:
                case 0xfbfb00: normal=true; break;
                default: return BannerPalette::Unknown;
            }
        }
    }
    if(int(blue)+int(flash)+int(normal)!=1) return BannerPalette::Unknown;
    if(blue) return BannerPalette::Blue;
    if(flash) return BannerPalette::Flash;
    return BannerPalette::Normal;
}

inline QImage refine(const QImage &source,BannerPalette palette,bool clippedLeft,bool clippedRight) {
    constexpr int scale=4, maxRows=38;
    std::array<float,3> outline{};
    if(palette==BannerPalette::Blue) outline={0.f,48.f,121.f};
    if(palette==BannerPalette::Flash) outline={195.f,130.f,0.f};
    const bool bevelFace=palette==BannerPalette::Normal;
    const int width=source.width(), height=source.height();
    const int outputWidth=width*scale;
    const auto weights=[] {
        std::array<std::array<float,4>,scale> taps;
        for(int i=0;i<scale;++i) taps[i]=bannerWeights((i+.5f)/scale+.5f-(i>=scale/2));
        return taps;
    }();
    struct Ink {
        float silhouette=0.f, face=0.f;
    };
    std::vector<Ink> horizontal(outputWidth*height);
    std::vector<Ink> native(width);
    std::array<std::array<float,3>,maxRows> rowColor{};
    std::array<bool,maxRows> painted{};
    for(int y=0;y<height;++y) {
        const auto pixels=reinterpret_cast<const QRgb*>(source.constScanLine(y));
        std::array<int,3> color{};
        int count=0;
        for(int x=0;x<width;++x) {
            const QRgb rgb=pixels[x];
            const float alpha=qAlpha(rgb)/255.f;
            // Distinguish the deep outline from the colored face.
            const bool face=bevelFace?std::max({qRed(rgb),qGreen(rgb),qBlue(rgb)})>=80
                                     :palette==BannerPalette::Flash && (rgb&0xffffff)==0xfbfbfb;
            float surrounding=0.f;
            for(int j=-1;j<=1;++j) {
                if(y+j<0 || y+j>=height) continue;
                const auto row=reinterpret_cast<const QRgb*>(source.constScanLine(y+j));
                for(int i=-1;i<=1;++i) {
                    if((x+i<0 && !clippedLeft) || (x+i>=width && !clippedRight)) continue;
                    surrounding+=qAlpha(row[std::clamp(x+i,0,width-1)])/255.f;
                }
            }
            const float opposite=alpha>0.f ? 9.f-surrounding : surrounding;
            const float adjust=std::max(0.f,opposite-4.f) * .15625f;
            native[x]={alpha+(alpha>0.f ? adjust : -adjust),face?alpha:0.f};
            if(face && alpha>.5f) {
                color[0]+=qRed(rgb);
                color[1]+=qGreen(rgb);
                color[2]+=qBlue(rgb);
                ++count;
            }
        }
        if(count) {
            for(int i=0;i<3;++i) rowColor[y][i]=float(color[i])/count;
            painted[y]=true;
        }
        for(int x=0;x<outputWidth;++x) {
            const int center=x/scale-(x%scale<scale/2);
            auto &out=horizontal[y*outputWidth+x];
            for(int i=0;i<4;++i) {
                int sx=center+i-1;
                if((sx<0 && !clippedLeft) || (sx>=width && !clippedRight))
                    continue;
                const auto tap=native[std::clamp(sx,0,width-1)];
                // Only the inner taps use the neighbourhood correction.
                // The clipped screen edge cannot affect samples two pixels in.
                const float opacity=(i==0 || i==3) ? std::clamp(tap.silhouette,0.f,1.f) : tap.silhouette;
                out.silhouette+=opacity*weights[x%scale][i];
                out.face+=tap.face*weights[x%scale][i];
            }
        }
    }

    // Bridge gaps between rows containing pigment. A cropped banner may
    // expose only a short run of color, so extrapolate its first and last
    // observed rows instead of inventing colors for the invisible section.
    int first=0;
    while(first<height && !painted[first]) ++first;
    QImage output(outputWidth,height*scale,QImage::Format_ARGB32_Premultiplied);
    if(output.isNull()) return {};
    if(first==height) {
        // The blue pulse and narrow crops can contain only outline.
        first=0;
        painted[0]=true;
    }
    for(int i=0;i<first;++i) rowColor[i]=rowColor[first];
    for(int previous=first;previous<height;) {
        int next=previous+1;
        while(next<height && !painted[next]) ++next;
        for(int i=previous+1;i<next;++i) {
            const float ratio=next<height?float(i-previous)/(next-previous):0.f;
            for(int c=0;c<3;++c)
                rowColor[i][c]=rowColor[previous][c]*(1.f-ratio)+rowColor[std::min(next,height-1)][c]*ratio;
        }
        previous=next;
    }

    auto coverage=[](float silhouette) {
        const float t=std::clamp((silhouette-.36f)/.28f,0.f,1.f);
        return t*t*(3.f-2.f*t);
    };
    for(int y=0;y<output.height();++y) {
        auto result=reinterpret_cast<QRgb*>(output.scanLine(y));
        const int center=y/scale-(y%scale<scale/2);
        const auto &vertical=weights[y%scale];
        std::array<float,3> tone{};
        // A low-pass filter on pigment alone joins palette bands without
        // softening the outline or filling the holes in letters.
        const float sample=(y+.5f)/scale-.5f;
        const int start=int(std::floor(sample));
        float total=0.f;
        for(int i=-4;i<=5;++i) {
            const float radius=std::abs(start+i-sample)/4.5f;
            const float w=std::max(0.f,1.f-radius*radius);
            const auto &color=rowColor[std::clamp(start+i,0,height-1)];
            for(int c=0;c<3;++c) tone[c]+=color[c]*w*w;
            total+=w*w;
        }
        for(float &c:tone) c/=total;
        for(int x=0;x<outputWidth;++x) {
            float shape=0.f, face=0.f, rise=0.f;
            for(int i=0;i<4;++i) {
                const int j=center+i-1;
                if(j>=0 && j<height) {
                    const auto &tap=horizontal[j*outputWidth+x];
                    shape+=tap.silhouette*vertical[i];
                    face+=tap.face*vertical[i];
                }
                if(j>0 && j<height)
                    rise+=(horizontal[j*outputWidth+x].face-horizontal[(j-1)*outputWidth+x].face)*vertical[i];
            }
            const float alpha=coverage(shape);
            const int alphaByte=int(255.f*alpha+.5f);
            if(face<=.36f || !alphaByte) {
                result[x]=qRgba(int(outline[0]*alpha+.5f),int(outline[1]*alpha+.5f),
                                int(outline[2]*alpha+.5f),alphaByte);
                continue;
            }
            const float fraction=std::min(coverage(face),alpha);
            const float brighten=bevelFace?std::clamp(rise,0.f,1.f)*.19f:0.f;
            const float darken=bevelFace?std::clamp(rise,-1.f,0.f)*.12f:0.f;
            const float value=fraction*(1.f+darken-brighten);
            const float offset=fraction*brighten*255.f+.5f;
            const float edge=alpha-fraction;
            result[x]=qRgba(int(value*tone[0]+edge*outline[0]+offset),
                            int(value*tone[1]+edge*outline[1]+offset),
                            int(value*tone[2]+edge*outline[2]+offset),alphaByte);
        }
    }
    return output;
}
}

inline QImage lettering(const QImage &source,bool clippedLeft=false,bool clippedRight=false) {
    if(source.height()!=31 || source.width()<1 || source.width()>204 ||
       source.format()!=QImage::Format_ARGB32)
        return {};
    return detail::refine(source,detail::BannerPalette::Normal,clippedLeft,clippedRight);
}

inline QImage pulse(const QImage &source) {
    if(source.height()<31 || source.height()>38 || source.width()<204 || source.width()>245 ||
       source.format()!=QImage::Format_ARGB32)
        return {};
    const auto palette=detail::classifyPulse(source);
    if(palette==detail::BannerPalette::Unknown) return {};
    return detail::refine(source,palette,false,false);
}
}
