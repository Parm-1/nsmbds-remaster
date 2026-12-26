#pragma once

#include "power65.h"
#include "counter_digits40.h"
#include "clear52.h"
#include "clear_smooth52.h"
#include <QImage>
#include <QPainter>
#include <array>
#include <bitset>
#include <cstdint>
#include <vector>

// Replace a complete floating score after identifying its original shape and
// palette. The live game still chooses the value, position and lifetime.
class FloatingScores {
    enum class Top { TwoWhite, ThreeWhite, SplitWhite };
    struct Shape {
        int value, width, height;
        uint64_t signature;
        Top top;
    };
    static constexpr std::array<Shape,5> shapes{{
        {100,11,8,0x97c273cbadcc3645ULL,Top::TwoWhite},
        {200,12,8,0x92611fe83b663d08ULL,Top::ThreeWhite},
        {1000,15,11,0xdde965c080dd516bULL,Top::TwoWhite},
        {400,12,8,0x3a3592e42f675f28ULL,Top::SplitWhite},
        {2000,16,11,0x79f83b8632ceb5a6ULL,Top::ThreeWhite}
    }};
    struct Match { QPoint position; unsigned shape; };

    std::array<QRgb,256*192> under;
    std::array<QImage,shapes.size()> images;
    std::bitset<192> lines;
    std::vector<Match> visible;
    std::array<unsigned char,256*192> polygon{};
    std::bitset<192> aligned;
    bool located=false;
    unsigned captured=0, exposed=0;
    QImage overlay;
    QRect inkBox, itemBox;
    QRect banner;
    bool lastStrip=false;
    int bannerKey=0;
    std::bitset<256*38> pole;
    std::array<QImage,clear52::variants> banners;
    QImage bannerImage;

    void prepareBanner(QImage &input,const QImage &layers) {
        if(!captured || banner.isEmpty()) return;
        const int width=banner.width();
        const bool left=!banner.x() && width<204;
        const bool right=banner.right()==255 && width<204;
        auto &image=banners[bannerKey];
        if(image.isNull()) {
            QImage source(banner.size(),QImage::Format_ARGB32);
            if(source.isNull()) return;
            source.fill(Qt::transparent);
            for(int y=0;y<banner.height();++y) {
                const auto src=layers.constScanLine(banner.y()+y)+4*banner.x();
                auto dst=reinterpret_cast<QRgb*>(source.scanLine(y));
                for(int i=0;i<width;++i)
                    if(src[4*i+3]==16) dst[i]=qRgb(src[4*i],src[4*i+1],src[4*i+2]);
            }
            image=bannerKey>clear52::whole ? clear52::pulse(source) :
                                             clear52::lettering(source,left,right);
        }
        if(image.isNull()) return;
        bannerImage=image;
        for(int y=banner.y();y<=banner.bottom();++y) {
            auto dst=reinterpret_cast<QRgb*>(input.scanLine(y));
            const auto src=layers.constScanLine(y);
            for(int x=banner.x();x<=banner.right();++x)
                if(src[4*x+3]==16) dst[x]=under[y*256+x];
        }
    }

    static bool isBackground(unsigned layer) {
        return layer==66 || layer==68 || layer==72;
    }
    static bool isWhite(const uchar *p) {
        return p[3]==16 && p[0]==251 && p[1]==251 && p[2]==251;
    }
    static bool isBlack(const uchar *p) {
        return p[3]==16 && p[0]==0 && p[1]==0 && p[2]==0;
    }

    bool matches(const QImage &layers,int x,int y,const Shape &shape) const {
        const int end=x+shape.width;
        if(x==0 || end>=256 || y<=0 || y+shape.height>=192) return false;
        if(y<16 && (x<58 || end>204)) return false;
        for(int i=x;i<end;++i)
            if(layers.constScanLine(y-1)[i*4+3]==16 ||
               layers.constScanLine(y+shape.height)[i*4+3]==16) return false;

        uint64_t signature=14695981039346656037ULL;
        for(int j=y;j<y+shape.height;++j) {
            const auto row=layers.constScanLine(j);
            if(row[(x-1)*4+3]==16 || row[end*4+3]==16) return false;
            for(int i=x;i<end;++i) {
                const auto p=row+i*4;
                unsigned ink=0x1000000;
                if(p[3]==16) {
                    if(!under[j*256+i]) return false;
                    ink=(unsigned(p[0])<<16)|(unsigned(p[1])<<8)|p[2];
                } else if(!isBackground(p[3])) return false;
                signature=(signature^ink)*1099511628211ULL;
            }
        }
        return signature==shape.signature;
    }

    static QImage render(const Shape &shape) {
        const bool gold=shape.value>=1000;
        const auto digits=QString::number(shape.value);
        QImage art(shape.width*4,shape.height*4,QImage::Format_ARGB32_Premultiplied);
        art.fill(Qt::transparent);
        QPainter painter(&art);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(4,4);

        QPainterPath face;
        face.setFillRule(Qt::WindingFill);
        double x=.22;
        for(const auto digit:digits) {
            const int value=digit.digitValue();
            const auto path=numerals40::digit(value);
            const auto bounds=path.boundingRect();
            double width=value==1?1.9:2.8;
            QTransform scale;
            scale.translate(x,.18);
            scale.scale(width/bounds.width(),(shape.height-1.50)/bounds.height());
            scale.translate(-bounds.x(),-bounds.y());
            face.addPath(scale.map(path));
            x+=value==1?3.:4.;
        }

        QPen shadow(Qt::black,1.38,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);
        // Close each counter's dark backing before painting the light face.
        for(int i=1;i<digits.size();++i) {
            double offset=digits[0]==QChar('1')?3.:4.;
            painter.fillRect(QRectF(offset+.92+(i-1)*4,1.3,1.7,shape.height-2.4),Qt::black);
        }
        auto displaced=face.translated(.26,.45);
        painter.strokePath(displaced,shadow);
        painter.fillPath(displaced,Qt::black);
        if(gold) {
            QLinearGradient glow(0,.4,0,shape.height-1.);
            glow.setColorAt(0,QColor(251,251,251));
            glow.setColorAt(.34,QColor(251,251,195));
            glow.setColorAt(.66,QColor(243,243,162));
            glow.setColorAt(1,QColor(227,211,97));
            painter.fillPath(face,glow);
        } else painter.fillPath(face,QColor(251,251,251));
        return art;
    }

    // The observed 1000-point award rises to y=-2 and holds there.
    // Check the surviving rows against suffixes of the complete DS OBJ.
    void clipped(const QImage &layers) {
        if (!lines.all()) return;
        constexpr unsigned shapeIndex = 2;
        constexpr auto shape = shapes[shapeIndex];
        constexpr uint64_t signatures[] = {
            shape.signature, 0x4aed8e8cd25afa5aULL, 0x5d5f3056d6e2b2c5ULL
        };
        const auto top = layers.constScanLine(0);
        for (int x=58; x+shape.width<=204; ++x) {
            const auto first = top+4*x;
            // Both observed top rows start white-white-black, or
            // black-gold-black once the top two rows are out of view.
            if (!isBlack(first+8)) continue;
            const bool whiteTop = isWhite(first) && isWhite(first+4);
            const bool goldTop = isBlack(first) && first[7]==16 &&
                                 first[4]==251 && first[5]==251 && first[6]==195;
            if (!whiteTop && !goldTop) continue;
            const int end = x+shape.width;
            for (int crop=whiteTop?0:2; crop<(whiteTop?2:3); ++crop) {
                const int rows = shape.height-crop;
                const auto bottom = layers.constScanLine(rows);
                bool valid = true;
                for (int i=x; i<end; ++i)
                    if (bottom[4*i+3]==16) valid = false;
                uint64_t signature = 14695981039346656037ULL;
                for (int y=0; y<rows && valid; ++y) {
                    const auto row = layers.constScanLine(y);
                    if (row[4*(x-1)+3]==16 || row[4*end+3]==16) {
                        valid = false;
                        break;
                    }
                    for (int i=x; i<end; ++i) {
                        const auto p = row+4*i;
                        unsigned ink = 0x1000000;
                        if (p[3]==16 && under[y*256+i])
                            ink = (unsigned(p[0])<<16)|(unsigned(p[1])<<8)|p[2];
                        else if (!isBackground(p[3])) {
                            valid = false;
                            break;
                        }
                        signature = (signature^ink)*1099511628211ULL;
                    }
                }
                if (valid && signature==signatures[crop]) {
                    visible.push_back({QPoint(x,-crop),shapeIndex});
                    x=end-1;
                    break;
                }
            }
        }
    }

    QRect bounds(const Match &match) const {
        const auto &shape=shapes[match.shape];
        return QRect(match.position,QSize(shape.width,shape.height)).intersected(QRect(0,0,256,192));
    }
public:
    void begin() {
        lastStrip=banner.width()==14 && banner.x()==0 && !bannerImage.isNull();
        banner={};
        bannerImage={};
        lines.reset();
        aligned.reset();
        itemBox={};
        captured=exposed=0;
        located=false;
        visible.clear();
    }

    void capture(unsigned line,const uint32_t *stack,unsigned shift=1,unsigned blend=0) {
        if(line>=192) return;
        lines.set(line);
        // A v1 callback lacks the scroll and blending registers. Its
        // scores stay on the original background composition path.
        aligned.set(line,!shift && !((blend&1) && (blend&0x80)));
        auto row=under.data()+line*256;
        for(int x=0;x<256;++x) {
            row[x]=0;
            if(stack[x]>>24!=16) continue;
            unsigned raw=stack[x+256];
            auto &mode=polygon[line*256+x];
            mode=0;
            if((raw>>24)==64) {
                raw=stack[x+512];
                mode=(blend&((raw>>24)<<8)) ? 2 : 1;
            }
            const unsigned layer=raw>>24;
            if(layer!=2 && layer!=4 && layer!=8 && layer!=32) continue;
            auto expand=[](int c){return (c<<2)|(c>>4);};
            if(line>=37 && line<=74) pole.set((line-37)*256+x,layer==4);
            row[x]=qRgb(expand(raw&63),expand((raw>>8)&63),expand((raw>>16)&63));
        }
    }

    // VBlank can identify ink before the current polygon buffer is
    // recycled. Reuse those exact matches in the subsequent scene pass.
    void locate(const QImage &layers) {
        if(located || !lines.all()) return;
        located=true;
        if(aligned.test(0)) clipped(layers);
        for(int y=1;y<184;++y) {
            const auto row=layers.constScanLine(y);
            for(int x=1;x<245;++x) {
                const auto p=row+4*x;
                if(!isWhite(p)) continue;
                Top top;
                if(isWhite(p+4) && isBlack(p+8)) {
                    top=Top::TwoWhite;
                } else if(isWhite(p+8) && isBlack(p+12)) {
                    if(isWhite(p+4)) top=Top::ThreeWhite;
                    else if(isBlack(p+4)) top=Top::SplitWhite;
                    else continue;
                } else continue;
                const auto bottom=layers.constScanLine(y+7)+4*x;
                for(unsigned i=0;i<shapes.size();++i) {
                    const auto &shape=shapes[i];
                    if(shape.top!=top) continue;
                    if(shape.height==8 && top!=Top::SplitWhite && !isBlack(bottom+4)) continue;
                    if(!matches(layers,x,y,shape)) continue;
                    visible.push_back({QPoint(x,y),i});
                    x+=shape.width-1;
                    break;
                }
            }
        }
    }

    QRect requested(const QImage &layers) {
        if(!aligned.any()) return {};
        locate(layers);
        QRect box;
        for(const auto &match:visible) {
            auto r=bounds(match);
            for(int y=r.top();y<=r.bottom();++y)
                if(!aligned.test(y)) return {};
            box|=r;
        }
        // A banner can only be removed when the live polygon copy is
        // available. Native or partial stacks keep the original sprite.
        if(lines.all()) {
            banner=clear52::recognize(layers,under,aligned,lastStrip,bannerKey);
            box|=banner;
        }
        return box;
    }

    QRect requestItems(QRect r) {
        if(r.isEmpty() || !lines.all())return {};
        for(int y=r.top();y<=r.bottom();++y)if(!aligned.test(y))return {};
        return itemBox=r;
    }
    bool itemsReady() const { return captured && !itemBox.isEmpty(); }
    QRect inkBounds() const { return inkBox; }
    void supply(unsigned texture) { captured=texture; }
    unsigned source() const { return exposed; }
    const QImage &ink() const { return overlay; }

    void prepare(QImage &input,const QImage &layers,const QImage *actors=nullptr) {
        locate(layers);
        // A masked Mini Goomba has already lost coverage beneath the native
        // digits. Removing that ink would expose scenery through its face.
        // Keep this award intact in both the erase and overlay passes.
        if(actors) visible.erase(std::remove_if(visible.begin(),visible.end(),[&](const Match &match) {
            const auto r=bounds(match);
            for(int y=r.top();y<=r.bottom();++y) {
                const auto pose=actors->constScanLine(y);
                const auto src=layers.constScanLine(y);
                for(int x=r.left();x<=r.right();++x) {
                    const auto tag=pose[4*x+3];
                    if((tag==158 || tag==159) && src[4*x+3]==16) return true;
                }
            }
            return false;
        }),visible.end());
        prepareBanner(input,layers);
        for(const auto &match:visible) {
            const auto r=bounds(match);
            auto &image=images[match.shape];
            if(image.isNull()) image=render(shapes[match.shape]);
            for(int y=r.top();y<=r.bottom();++y) {
                auto dst=reinterpret_cast<QRgb*>(input.scanLine(y));
                const auto src=layers.constScanLine(y);
                for(int x=r.left();x<=r.right();++x)
                    if(src[4*x+3]==16) dst[x]=under[y*256+x];
            }
        }
    }

    // Restore foreground ownership solely for the finish-material pass.
    // Otherwise black DS edges remain visible where the sign covers the pole.
    QImage finishLayers(const QImage &layers) const {
        if(bannerImage.isNull()) return layers;
        QImage out=layers.copy();
        for(int y=banner.y();y<=banner.bottom();++y) {
            auto row=out.scanLine(y);
            for(int x=banner.x();x<=banner.right();++x)
                if(row[4*x+3]==16 && pole[(y-37)*256+x]) {
                    const auto rgb=under[256*y+x];
                    row[4*x]=qRed(rgb);
                    row[4*x+1]=qGreen(rgb);
                    row[4*x+2]=qBlue(rgb);
                    row[4*x+3]=68;
                }
        }
        return out;
    }

    void paint(QImage &art,const QImage &layers,QImage &reference,const PowerItems &items) {
        if(visible.empty() && bannerImage.isNull() && !itemsReady()) return;
        if(captured) {
            // Include one native pixel of transparent border for bilinear
            // samples. Keep the fixed HUD in its separately clamped strip.
            inkBox=bannerImage.isNull() ? itemBox : itemBox.united(banner);
            for(const auto &match:visible) inkBox|=bounds(match);
            inkBox=inkBox.adjusted(-1,-1,1,1).intersected(QRect(0,0,256,192));
            if(overlay.size()!=inkBox.size()*4)
                overlay=QImage(inkBox.size()*4,QImage::Format_ARGB32_Premultiplied);
            if(!overlay.isNull()) {
                overlay.fill(0);
                exposed=captured;
            }
        }
        QPainter painter(exposed ? &overlay : &art);
        if(exposed) painter.translate(-inkBox.topLeft()*4);
        if(exposed && itemsReady()) {
            // Original foreground items hid the 3D taps completely. Put
            // those taps back before compositing the new alpha silhouette.
            for(const auto &s:items.samples) {
                if(!items.items[s.index].front || !itemBox.contains(s.x,s.y))continue;
                const auto mode=polygon[s.y*256+s.x];
                if(mode) reference.scanLine(s.y)[4*s.x+3]=159+mode;
            }
            items.paint(painter,layers,true);
        }
        if(!bannerImage.isNull()) {
            painter.drawImage(banner.topLeft()*4,bannerImage);
            if(exposed) for(int y=banner.y();y<=banner.bottom();++y) {
                auto dst=reference.scanLine(y);
                const auto src=layers.constScanLine(y);
                for(int x=banner.x();x<=banner.right();++x) {
                    const auto mode=polygon[y*256+x];
                    if(mode && src[4*x+3]==16) dst[4*x+3]=159+mode;
                }
            }
        }
        for(const auto &match:visible) {
            painter.drawImage(match.position*4,images[match.shape]);
            if(!exposed) continue;
            const auto r=bounds(match);
            for(int y=r.top();y<=r.bottom();++y) {
                auto dst=reference.scanLine(y);
                auto src=layers.constScanLine(y);
                for(int x=r.left();x<=r.right();++x) {
                    auto mode=polygon[y*256+x];
                    if(mode && src[4*x+3]==16) dst[4*x+3]=159+mode;
                }
            }
        }
    }
};
