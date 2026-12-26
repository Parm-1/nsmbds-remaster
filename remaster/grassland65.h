#pragma once

#include "terrain9.h"
#include <vector>
#include "wii_soil.h"

#if defined(__x86_64__) && defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace grassland {
enum Material : unsigned char { Other, Turf, Soil, Seam };

inline bool earth(const uchar *rgba) {
    if (isWiiSoilCell(rgba)) return true;
    if (rgba[3] != 68) return false;
    // Darker soil in side walls and the undersides of the amber wave.
    constexpr unsigned colors[] = {
        0x9a5110, 0xaa2818, 0xaa5118, 0xaa5920, 0xba6110, 0xba6920,
        0xcb8220, 0xd33820, 0xe34120
    };
    const unsigned color = unsigned(rgba[0]) << 16 | unsigned(rgba[1]) << 8 | rgba[2];
    return std::binary_search(std::begin(colors), std::end(colors), color);
}

inline int wrap(int v, int period) {
    return (v % period + period) % period;
}

// Two adjacent pixels, four 16-bit BGRA channels per pixel. Intermediate
// values stay within signed 16 bits, including the 64x weighted bilinear sum.
inline void shadePair(QRgb *dst, const uchar *cell, const uchar *neighbor,
                      int delta, Material material, bool soften, int wy,
                      bool right, int firstDetail, int secondDetail,
                      int firstCoverage, int secondCoverage) {
#if defined(__x86_64__) && defined(__SSE2__)
    const auto splat = [](int value) { return _mm_set1_epi16(value); };
    const auto pair = [](int a, int b, int c, int d) {
        return _mm_setr_epi16(a,b,c,d,a,b,c,d);
    };
    auto base = _mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<const __m128i *>(dst)),
                                  _mm_setzero_si128());
    if(soften) {
        const auto rgb = [&](const uchar *p) { return pair(p[2],p[1],p[0],0); };
        const auto col = [&](int a,int b) { return _mm_setr_epi16(a,a,a,a,b,b,b,b); };
        const auto xw=right ? col(1,3) : col(3,1);
        const auto x0=_mm_sub_epi16(splat(8),xw);
        const auto horizontal = [&](const uchar *p) {
            return _mm_add_epi16(_mm_mullo_epi16(rgb(p),x0),_mm_mullo_epi16(rgb(p+delta),xw));
        };
        auto interp = _mm_add_epi16(_mm_mullo_epi16(horizontal(cell),splat(8-wy)),
                                    _mm_mullo_epi16(horizontal(neighbor),splat(wy)));
        interp = _mm_srli_epi16(_mm_add_epi16(interp,splat(32)),6);
        const int w=material==Turf?6:2;
        base=_mm_srli_epi16(_mm_add_epi16(splat(4),_mm_add_epi16(
            _mm_mullo_epi16(base,splat(8-w)),_mm_mullo_epi16(interp,splat(w)))),3);
    }
    // BGRA. Mixing green into red pushed the recessed turf toward
    // yellow. Preserve its native chroma and leave the Wii grain separate.
    // Apply the same fixed corrections on the scalar path below.
    auto graded=_mm_add_epi16(base,material==Turf ? pair(-2,-3,-5,0)
                                                  : pair(5,5,15,0));
    const auto detail = _mm_setr_epi16(firstDetail,firstDetail,firstDetail,0,
                                      secondDetail,secondDetail,secondDetail,0);
    const auto coverage=_mm_setr_epi16(firstCoverage,firstCoverage,firstCoverage,0,
                                      secondCoverage,secondCoverage,secondCoverage,0);
    graded = _mm_add_epi16(graded,material==Turf ?
        _mm_and_si128(detail,pair(0,-1,-1,0)) : detail);
    auto blend = _mm_add_epi16(_mm_mullo_epi16(graded,coverage),
                              _mm_mullo_epi16(base,_mm_sub_epi16(splat(8),coverage)));
    // Negative results saturate to zero after rounding, matching the scalar grade.
    blend = _mm_srai_epi16(_mm_add_epi16(blend,splat(4)),3);
    blend = _mm_or_si128(_mm_packus_epi16(blend,blend),_mm_set1_epi32(0xff000000u));
    _mm_storel_epi64(reinterpret_cast<__m128i *>(dst),blend);
#else
    for(int i=0;i<2;++i) {
        const QRgb base=dst[i];
        int r=qRed(base),g=qGreen(base),b=qBlue(base);
        if(soften) {
            const int wx=right ? 1+2*i : 3-2*i;
            const int w=material==Turf?6:2;
            const auto filter=[&](int channel,int orig) {
                const int a=(8-wx)*cell[channel]+wx*cell[delta+channel];
                const int b=(8-wx)*neighbor[channel]+wx*neighbor[delta+channel];
                return ((8-w)*orig+w*(((8-wy)*a+wy*b+32)/64)+4)/8;
            };
            r=filter(0,r);g=filter(1,g);b=filter(2,b);
        }
        const int coverage=i?secondCoverage:firstCoverage;
        const int detail=i?secondDetail:firstDetail;
        const auto blend=[&](int a,int grade,int grain) {
            return std::clamp((a*(8-coverage)+(grade+grain)*coverage+4)/8,0,255);
        };
        if(material==Turf)
            dst[i]=qRgb(blend(r,r-5,detail),blend(g,g-3,detail),blend(b,b-2,0));
        else
            dst[i]=qRgb(blend(r,r+15,detail),blend(g,g+5,detail),blend(b,b+5,detail));
    }
#endif
}

// The DS turf lip and layered earth already describe the surface geometry.
// Grade that shape and add restrained detail from the Wii texture. Its baked
// grass edge and earth bands have different spacing from the DS foreground.
enum class Surface { Bank, TurfOnly };

template<Surface surface=Surface::Bank>
inline void paint(QImage &art, const QImage &sheet, const QImage &layers,
                  int scroll, int vertical) {
    constexpr int width = 256, height = 192, scale = 4, period = 64;
    if (sheet.size() != QSize(256,128)) return;

    std::array<std::array<Material,width>,height> ground{};
    std::array<int,height> first, last;
    for (int y = 0; y < height; ++y) {
        first[y] = width;
        last[y] = -1;
        const auto *line = layers.constScanLine(y);
        auto &row = ground[y];
        for (int x = 0; x < width; ++x) {
            const auto *cell = line + 4*x;
            if (isTerrain9Green(cell) && (cell[0] >= 105 || (y > 0 && ground[y-1][x] == Turf)))
                row[x] = Turf;
            // A one-cell olive ramp joins the two materials. It is
            // neither grass nor soil and used to bypass seam filtering.
            else if (surface==Surface::TurfOnly)
                continue;
            else if (cell[3]==68 && cell[0]==121 && cell[1]==138 && !cell[2] &&
                     y>0 && ground[y-1][x]==Turf && y+1<height &&
                     earth(layers.constScanLine(y+1)+4*x))
                row[x] = Seam;
            else if (earth(cell))
                row[x] = Soil;
            else
                continue;
            first[y] = std::min(first[y],x);
            last[y] = x;
        }
    }
    const int offsetX = scale * wrap(scroll, period);
    const int offsetY = scale * wrap(vertical, period/scale);
    // The upper part of the strip is grass across all source columns.
    // Compute the lighting detail once per source row and reuse it at each repeat.
    const auto *turfRow = reinterpret_cast<const QRgb *>(sheet.constScanLine(8));
    std::array<signed char,256> turfDetail;
    for(int x=0;x<256;++x)
        turfDetail[x]=(2*qGreen(turfRow[x])-qGreen(turfRow[(x-5)&255])-
                      qGreen(turfRow[(x+5)&255]))/6;
    std::array<std::array<signed char,256>,period> detailRows;
    std::array<bool,period> computed{};
    // Quadratic B-spline at the four subpixel centers. Reflect the
    // weights around the center of each DS cell. Keep RGB in separate
    // 20-bit lanes through both passes (255*64*64 + 2048 < 2^20).
    constexpr int kernel[4][3]={{24,39,1},{13,47,4},{4,47,13},{1,39,24}};
    constexpr quint64 rounding=2048ull*((1ull<<40)+(1ull<<20)+1);
    const auto lanes=[](const uchar *p) {
        return (quint64(p[0])<<40) | (quint64(p[1])<<20) | p[2];
    };
    std::array<quint64,width> column{};
    for (int y=0; y<height; ++y) {
        if(last[y]<first[y]) continue;
        const auto &row=ground[y];
        const auto &above=ground[std::max(0,y-1)];
        const auto &below=ground[std::min(height-1,y+1)];
        const auto *line=layers.constScanLine(y);
        for(int j=0;j<scale;++j) {
            const int dstY=scale*y+j;
            const int texY=(dstY+offsetY)&(period-1);
            auto &soilDetail=detailRows[texY];
            if(surface==Surface::Bank && !computed[texY]) {
                computed[texY]=true;
                const auto *current=reinterpret_cast<const QRgb *>(sheet.constScanLine(period+texY));
                const auto *earlier=reinterpret_cast<const QRgb *>(sheet.constScanLine(period+wrap(texY-4,period)));
                const auto *later=reinterpret_cast<const QRgb *>(sheet.constScanLine(period+wrap(texY+4,period)));
                // Remove the low-frequency strata before sampling Wii grain.
                for(int x=0;x<256;++x)
                    soilDetail[x]=std::clamp((2*qGray(current[x])-qGray(earlier[x])-qGray(later[x]))/6,-8,8);
            }
            const int ny=std::clamp(y+(j<2?-1:1),0,height-1);
            const auto *neighbor=layers.constScanLine(ny);
            const auto &next=ground[ny];
            const int wy=std::abs(2*j+1-scale);
            // Fold missing outer taps into the center. Preserve the
            // original coverage filter on halves facing other materials.
            const auto *up=layers.constScanLine(std::max(0,y-1));
            const auto *down=layers.constScanLine(std::min(height-1,y+1));
            const auto &ky=kernel[j];
            for(int x=first[y];x<=last[y];++x) {
                if(row[x]!=Turf || next[x]!=Turf) continue;
                column[x]=ky[0]*lanes((above[x]==Turf?up:line)+4*x)
                         +ky[1]*lanes(line+4*x)
                         +ky[2]*lanes((below[x]==Turf?down:line)+4*x);
            }
            auto *dst=reinterpret_cast<QRgb *>(art.scanLine(dstY));
            for(int x=first[y];x<=last[y];++x) {
                const auto material=row[x];
                if(material==Other || material==Seam) continue;
                const auto &detail=material==Turf?turfDetail:soilDetail;
                const int sample=(scale*x+offsetX)&255;
                const int left=std::max(0,x-1),right=std::min(width-1,x+1);
                const bool leftEdge=row[left]==Other,rightEdge=row[right]==Other;
                const int yCoverage=std::min(above[x]==Other?2*j+1:8,below[x]==Other?7-2*j:8);
                const auto coverage=[&](int i) {
                    return std::min(yCoverage,std::min(leftEdge?2*i+1:8,rightEdge?7-2*i:8));
                };
                const bool blendLeft=row[left]==material && next[x]==material && next[left]==material;
                const bool blendRight=row[right]==material && next[x]==material && next[right]==material;
                const bool smooth=material==Turf && y!=ny && next[x]==Turf;
                if(smooth) {
                    const auto l=column[blendLeft?left:x], r=column[blendRight?right:x];
                    for(int i=blendLeft?0:2;i<(blendRight?4:2);++i) {
                        const auto &w=kernel[i];
                        const quint64 c=w[0]*l+w[1]*column[x]+w[2]*r+rounding;
                        dst[scale*x+i]=qRgb((c>>52)&255,(c>>32)&255,(c>>12)&255);
                    }
                }
                shadePair(dst+scale*x,line+4*x,neighbor+4*x,4*(left-x),material,
                    blendLeft && !smooth,wy,false,detail[sample],detail[sample+1],coverage(0),coverage(1));
                shadePair(dst+scale*x+2,line+4*x,neighbor+4*x,4*(right-x),material,
                    blendRight && !smooth,wy,true,detail[sample+2],detail[sample+3],coverage(2),coverage(3));
            }
        }
    }
    if constexpr(surface==Surface::TurfOnly) return;
    // v70. Reuse this frame's verified ground cells. Queue only the
    // 2x2 patches that straddle the turf/soil seam so every tap reads
    // unfiltered art without copying the entire 1024x768 image.
    struct Patch { int x,y; QRgb pixels[4]; };
    std::vector<Patch> patches;
    patches.reserve(1536);
    for (int y = 0; y < height; ++y) {
        for (int x = first[y]; x <= last[y]; ++x) {
            const auto center = ground[y][x];
            if (center == grassland::Other) continue;
            for (int j : {0,2}) for (int i : {0,2}) {
                const int dx = i ? 1 : -1, dy = j ? 1 : -1;
                if(x+dx<0 || x+dx>=width || y+dy<0 || y+dy>=height) continue;
                const auto across = ground[y][x+dx];
                const auto below = ground[y+dy][x];
                const auto corner = ground[y+dy][x+dx];
                if (across == grassland::Other || below == grassland::Other ||
                    corner == grassland::Other) continue;
                if (across == center && below == center && corner == center) continue;
                auto &patch=patches.emplace_back();
                patch.x=scale*x+i;
                patch.y=scale*y+j;
                for (int v = scale*y+j; v < scale*y+j+2; ++v) {
                    // Adjacent taps avoid a second contour two texels
                    // away. Every tap belongs to the four cells checked
                    // above, including the bottom row of a flat bank.
                    for (int u=patch.x; u<patch.x+2; ++u) {
                        constexpr int weights[]={1,3,4,3,1};
                        unsigned rb=0,g=0;
                        for(int dy=-2;dy<=2;++dy) {
                            const auto *src=reinterpret_cast<const QRgb*>(art.constScanLine(v+dy));
                            for(int dx=-2;dx<=2;++dx) {
                                const int w=weights[dy+2]*weights[dx+2];
                                rb+=(src[u+dx]&0xff00ffu)*w;
                                g+=qGreen(src[u+dx])*w;
                            }
                        }
                        patch.pixels[2*(v-patch.y)+u-patch.x]=
                            qRgb(((rb>>16)+72)/144,(g+72)/144,((rb&65535)+72)/144);
                    }
                }
            }
        }
    }
    for(const auto &patch:patches) {
        for(int j=0;j<2;++j) {
            auto dst=reinterpret_cast<QRgb*>(art.scanLine(patch.y+j))+patch.x;
            std::copy_n(patch.pixels+2*j,2,dst);
        }
    }
#ifdef SINGLEDECK_NATIVE
    // Replace the horizontal orange stripe under each scallop with a
    // short falloff into the local lit sand. Never sample across a bank.
    for(int x=0;x<width;++x) for(int y=1;y<height-3;++y) {
        if(ground[y-1][x]!=Turf || (ground[y][x]!=Seam && ground[y][x]!=Soil)) continue;
        int end=y;
        while(end<height && end<y+8 && (ground[end][x]==Seam || ground[end][x]==Soil)) ++end;
        if(end-y<3) continue;
        for(int i=0;i<4;++i) {
            int u=x*4+i;
            int base=y*4;
            // Locate the actual filtered edge within the transition cell.
            auto sand=[](QRgb c){return qRed(c)>qGreen(c)+10 && qRed(c)>130;};
            while(base<4*y+5 && !sand(art.pixel(u,base))) ++base;
            if(base>=4*y+5) continue;
            // Fixed DS sunlit sand avoids stretching isolated texture
            // flecks down an entire column. Fade into the original grain.
            const auto source=qRgb(252,196,95);
            for(int j=0;j<20 && base+j<end*4;++j) {
                auto &pixel=reinterpret_cast<QRgb*>(art.scanLine(base+j))[u];
                if(!sand(pixel) || qGreen(pixel)<95) break;
                float z=(j+.5f)/20.f;
                float shadow=(1-z)*(1-z);
                float mix=.86f*std::min(1.f,(j+.25f)/3.f)*(1-z*z);
                auto blend=[&](int a,int b,float depth) {
                    return qRound(a+mix*(b*(1-depth*shadow)-a));
                };
                pixel=qRgb(blend(qRed(pixel),qRed(source),.14f),
                           blend(qGreen(pixel),qGreen(source),.34f),
                           blend(qBlue(pixel),qBlue(source),.62f));
            }
        }
        y=end-1;
    }
#endif
}

// A01_1 has two 32-by-16 ramps on the bank before the first pipe.
// The original edge advances by one row every two columns. Reconstruct
// its half-row pitch at artwork resolution after the sky has been
// composed. Read colors from this column only, never across a sprite.
struct RampLip {
    int y, index;
    bool rising;
    // Offset from the native row in half artwork texels.
    int edge(int tap) const { return 4*(index&1)-(rising ? tap : 3-tap); }
    int coverage(int tap,int row) const {
        return std::clamp(4*row+4-2*edge(tap)+1,0,4);
    }
};

inline RampLip rampLip(const QImage &layers,int x,int worldX,int vertical) {
    const bool rising=worldX>=51*16 && worldX<53*16;
    if(!rising && (worldX<59*16 || worldX>=61*16)) return {};
    const int i=rising ? worldX-51*16 : 61*16-1-worldX;
    const int y=30*16-vertical-(i+1)/2;
    if(y<1 || y>=191) return {};
    const int tag=layers.constScanLine(y-1)[4*x+3];
    const auto *lip=layers.constScanLine(y)+4*x;
    if((tag!=66 && tag!=72) || lip[3]!=68 || lip[2]!=0 ||
       !((lip[0]==105 && lip[1]==227) || (lip[0]==138 && lip[1]==235) ||
         (lip[0]==154 && lip[1]==243))) return {};
    return {y,i,rising};
}

inline void slopeEdges(QImage &art,const QImage &layers,int scroll,int vertical) {
    const int camera=scroll+48;
    for(int start : {51*16,59*16}) {
        const int first=std::max(start,camera),end=std::min(start+32,camera+256);
        for(int u=first;u<end;++u) {
            const int x=u-camera;
            const auto lip=rampLip(layers,x,u,vertical);
            const int y=lip.y;
            if(!y) continue;
            const auto *back=reinterpret_cast<const QRgb*>(art.constScanLine(4*y-1));
            const auto *turf=reinterpret_cast<const QRgb*>(art.constScanLine(4*y+1));
            for(int j=0;j<4;++j) {
                const int col=4*x+j;
                // Position in half artwork texels relative to the native
                // boundary. Coverage integrates the diagonal across a tap.
                const QRgb sky=back[col],grass=turf[col];
                for(int v=-2;v<=1;++v) {
                    const int weight=lip.coverage(j,v);
                    if(v<0 && !weight) continue;
                    const auto mix=[&](int a,int b){return (a*(4-weight)+b*weight+2)/4;};
                    auto *out=reinterpret_cast<QRgb*>(art.scanLine(4*y+v));
                    out[col]=qRgb(mix(qRed(sky),qRed(grass)),mix(qGreen(sky),qGreen(grass)),
                                   mix(qBlue(sky),qBlue(grass)));
                }
            }
        }
    }
}
}
