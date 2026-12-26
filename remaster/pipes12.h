#pragma once

#include <QImage>
#include <QRegion>
#include <QVector>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>

// The A2DE grassland and pipe room use distinct texture allocations.
// Match the observed material so other objects keep their native shading.
class PipeSurfaces {
public:
    static constexpr unsigned char sampleTag = 224;
    static constexpr unsigned char skyTag = 208;

    // Regrade the local Wii material before the core applies its light and
    // rounded collar. The source has a nearly white, narrow reflection and
    // very dark edges. Widen the reflection and leave room for the core's
    // additional highlight so they read as one band across both pages.
    static void gradeWiiMaterial(QImage &sheet) {
        if (sheet.size() != QSize(96, 96) || sheet.format() != QImage::Format_RGBA8888)
            return;
        const QImage source = sheet;
        constexpr std::array<int, 5> weights{1, 4, 6, 4, 1};
        // Smooth corrections to the Wii grade in 8-bit RGB, measured
        // against the 1-1 DS reflection. Each knot spans four DS texels.
        // The deep left edge, cream highlight and right shoulder have
        // different color errors. A global tint would move all three.
        struct RGB { int r,g,b; };
        constexpr RGB collar[]={{-22,-35,-9},{-65,-57,-58},{61,15,88},
            {36,-2,66},{32,18,51},{21,55,0},{-2,14,-10},{-14,-8,-6},{-8,-6,-4}};
        constexpr RGB stem[]={{-27,-53,-4},{-33,-45,-25},{33,6,24},
            {62,9,85},{-15,4,-25},{7,9,-4},{-5,-9,-4},{-8,-12,-4},{-3,-4,-4}};
        auto curve=[](const RGB *knots,float x,int RGB::*channel) {
            const int i=int(x);
            const float t=x-i, u=1-t;
            auto value=[&](int n) {return knots[std::clamp(n,0,8)].*channel;};
            return (u*u*u*value(i-1)+(4-6*t*t+3*t*t*t)*value(i)
                   +(4-6*u*u+3*u*u*u)*value(i+1)+t*t*t*value(i+2))/6;
        };
        for (int y = 0; y < sheet.height(); ++y) {
            const auto *input = source.constScanLine(y);
            auto *output = sheet.scanLine(y);
            // A soft band follows the upper roll of the collar. The lower
            // half of the sheet is the stem and gets the same grade throughout.
            const int crown = std::max(0, 9 - std::abs(y - 5));
            for (int x = 0; x < sheet.width(); ++x) {
                // Broaden the lit side toward the DS highlight and preserve
                // both outside edges. Interpolate before the soft band pass.
                // Hundredths of a texel, peaking at 10 at two thirds.
                const int shift = (x * (95-x) * x) / 127;
                const int base = x - shift / 100;
                const int mix = shift % 100;
                int r = 0, g = 0, b = 0;
                for (int tap = 0; tap < int(weights.size()); ++tap) {
                    const int column = base + (tap - 2) * 3;
                    const auto *a = input + 4 * std::clamp(column, 0, 95);
                    const auto *b0 = input + 4 * std::clamp(column-1, 0, 95);
                    auto sample=[&](int c) {
                        return weights[tap] * (((100-mix)*a[c] + mix*b0[c] + 50) / 100);
                    };
                    r += sample(0);
                    g += sample(1);
                    b += sample(2);
                }
                auto *pixel = output + 4 * x;
                // Warmer yellow-green midtones on the rim, with room for
                // the shader's white specular and dark collar underside.
                const bool rim = y < 48;
                // The stem occupies the inner 30 texels. Taper the
                // correction at the molded bevels to retain their lighting.
                const float u=(x+.5f)/96;
                const float knot=rim ? 8*u : (1+30*u)/4;
                const float amount=rim ? std::clamp(std::min(y,47-y)/7.f,0.f,1.f) : 1.f;
                // Keep the narrow top roll below the brightness of
                // the reflection. Ease into the lit face over the crown.
                const float roll=rim ? 1.f-.26f*std::max(0.f,1.f-y/17.f) : 1.f;
                auto grade=[&](int base,int RGB::*channel) {
                    float delta=amount*curve(rim?collar:stem,knot,channel);
                    return std::clamp(int((base+delta)*roll+.5f),0,255);
                };
                pixel[0] = grade(4+((rim?79:72)*r+(rim?17:8)*g+800)/1600+crown/2,&RGB::r);
                pixel[1] = grade(23+((rim?94:90)*g+800)/1600+crown,&RGB::g);
                pixel[2] = grade(4+((rim?83:76)*b+(rim?5:1)*g+800)/1600+crown*2/3,&RGB::b);
            }
        }
    }

    void observe(unsigned texture, unsigned palette, unsigned attributes,
                 int left, int top, int right, int bottom) {
        if ((area != 1 && area != 3 && area != 6) || left >= right || top >= bottom)
            return;
        const QRect box(left, top, right-left, bottom-top);
        if (matches(area, texture, palette, attributes)) {
            pipes += box;
            if(area==1 && (texture==0x30906776 || texture==0x309067b6))
                collars+=box;
        } else {
            // Inflate the bounds to cover half-open edge samples and the
            // subsequent polygon coverage filter.
            blockers.append(box.adjusted(-1, -1, 1, 1));
        }
    }

    void begin(int nextArea) {
        visible = std::exchange(pipes, {});
        rims=std::exchange(collars,{});
        if(nextArea!=area) rims={};
        if (nextArea != area)
            visible = {};
        area = nextArea;
        if (!visible.isEmpty()) {
            for (const QRect &bounds : blockers) {
                if (visible.intersects(bounds))
                    visible -= bounds;
            }
        }
        blockers.clear();
    }

    bool contains(int x, int y) const { return visible.contains(QPoint(x, y)); }
    bool rimTop(int x,int y) const {
        return rims.contains(QPoint(x,y)) && !rims.contains(QPoint(x,y-1));
    }
    bool hasSurfaces() const { return !visible.isEmpty(); }

private:
    static bool matches(int area, unsigned texture, unsigned palette, unsigned attributes) {
        if (attributes != 0x001f0080)
            return false;
        if (area == 6) {
            // Only the vertical pipes. The side exit has a different axis.
            return palette == 0xc5b && (texture == 0x309067d6 || texture == 0x30906816 ||
                                        texture == 0x30906616 || texture == 0x30906636);
        }
        if (area == 3) {
            // Ceiling pipe in the bonus room.
            return palette == 0xc57 && (texture == 0x309065f6 || texture == 0x30906616 ||
                                        texture == 0x309067b6 || texture == 0x309067f6);
        }
        if (palette != 0xbf4)
            return false;
        switch (texture) {
        case 0x30906756: // Pipe body, left
        case 0x30906796: // Pipe body, right
        case 0x30906776: // Pipe rim, left
        case 0x309067b6: // Pipe rim, right
            return true;
        default:
            return false;
        }
    }

    int area = 0;
    QRegion pipes, visible, collars, rims;
    QVector<QRect> blockers;
};

// Resolve the quantized horizontal cylinder bands inside a proven pipe
// surface. Vertical filtering would round off the thin edge of the rim.
inline constexpr char pipeSurfaceShader[] = R"GLSL(
bool pipeSurfaceTag(float tag) {
    return abs(tag-224./255.)<.5/255. || abs(tag-208./255.)<.5/255.;
}

bool pipeSample(ivec2 at, vec3 c) {
    ivec2 cell=ivec2(at.x/scale,191-at.y/scale);
    vec4 behind=texelFetch(nativeScene,cell,0);
    return pipeSurfaceTag(behind.a) &&
           any(greaterThan(abs(behind.rgb-c),vec3(.5/255.)));
}

vec3 pipeSurface(vec2 q, ivec2 at, vec3 c) {
    int radius=max(1,3*scale/4);
    ivec2 left=at-ivec2(radius,0),right=at+ivec2(radius,0);
    if (left.x<0 || right.x>=size.x)
        return c;
    vec3 a=readAt(left),b=readAt(right);
    if (!pipeSample(left,a) || !pipeSample(right,b))
        return c;
    float fracX=(fract(q.x)-.5)/float(2*radius);
    return mix(c,mix(a,b,.5+fracX),.62);
}
)GLSL";
