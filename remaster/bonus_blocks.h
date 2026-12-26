#pragma once

#include "star_wall.h"
#include <QList>
#include <algorithm>
#include <array>

// Solid BG2 checks in the green star rooms. The large recessed star spans
// four independent 16x16 cells. Tiny red ledges use only some subtiles.
class BonusBlocks {
    enum Face { Star, Gold, Red };
    struct Piece { QPoint world, source; Face face; };
    QList<Piece> pieces;

    static QImage makeFace(Face face) {
        const int n=face==Star ? 32 : face==Gold ? 16 : 8;
        QImage image(n*16,n*16,QImage::Format_RGB32);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.scale(16,16);
        const bool large=face==Star, gold=face==Gold;
        auto rect=[&](double inset,double radius,QBrush brush) {
            p.setBrush(brush);
            p.drawRoundedRect(QRectF(inset,inset,n-2*inset,n-2*inset),radius,radius);
        };
        auto slope=[&](QColor light,QColor dark) {
            QLinearGradient g(0,0,n,n);
            g.setColorAt(0,light);
            g.setColorAt(.43,light);
            g.setColorAt(.57,dark);
            g.setColorAt(1,dark);
            return g;
        };
        const QColor deep=large ? QColor(81,24,24) : gold ? QColor(154,65,0) : QColor(138,24,24);
        p.fillRect(0,0,n,n,deep);
        rect(0,.6,slope(large ? QColor(197,44,36) : gold ? QColor(219,131,0) : QColor(186,32,32),deep));
        rect(large ? .92 : .72,large ? 1.25 : .95,
             slope(large ? QColor(220,79,59) : gold ? QColor(251,177,5) : QColor(198,32,29),
                   large ? QColor(151,30,22) : gold ? QColor(193,101,0) : QColor(169,28,25)));
        const double lip=large ? 1.94 : gold ? 1.86 : 1.04;
        QLinearGradient glint(0,0,n*.62,n*.65);
        glint.setColorAt(0,large ? QColor(255,191,130) : gold ? QColor(255,248,66) : QColor(255,189,60));
        glint.setColorAt(.66,large ? QColor(236,141,95) : gold ? QColor(255,220,40) : QColor(247,133,51));
        glint.setColorAt(.88,large ? QColor(212,61,45) : gold ? QColor(254,182,12) : QColor(199,37,32));
        rect(lip,large ? 1.85 : gold ? 1.48 : .93,glint);
        QLinearGradient body(0,lip,0,n-lip);
        body.setColorAt(0,large ? QColor(213,47,38) : gold ? QColor(252,167,1) : QColor(255,48,43));
        body.setColorAt(1,large ? QColor(194,34,27) : gold ? QColor(236,144,0) : QColor(239,34,36));
        rect(lip+(large ? .95 : gold ? 1 : .86),large ? 1.12 : .66,body);
        if(large) {
            p.translate(5.76,5.35);
            p.scale(.64,.68);
            auto path=starWall::motif();
            p.fillPath(path.translated(.35,.7),QColor(222,57,40));
            p.fillPath(path,QColor(129,25,20));
            p.setClipPath(path);
            p.fillPath(path.translated(1.18,1.16),slope(QColor(155,28,21),QColor(171,36,27)));
        }
        p.end();
        // Supersample the clipped inner bevel before storing the 4x face.
        image=image.scaled(n*4,n*4,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        // Match each DS swatch by its area mean after antialiasing.
        // Scale each channel to preserve black and the original bevel ramp.
        const double targets[][3]={{184.343,44.808,34.509},{225.859,144.250,5.109},
                                    {200.922,53.047,35.500}};
        double sum[3]={};
        for(int y=0;y<image.height();++y) {
            auto row=reinterpret_cast<const QRgb*>(image.constScanLine(y));
            for(int x=0;x<image.width();++x) {
                sum[0]+=qRed(row[x]); sum[1]+=qGreen(row[x]); sum[2]+=qBlue(row[x]);
            }
        }
        double gain[3];
        for(int i=0;i<3;++i) gain[i]=targets[face][i]*image.width()*image.height()/sum[i];
        for(int y=0;y<image.height();++y) {
            auto row=reinterpret_cast<QRgb*>(image.scanLine(y));
            for(int x=0;x<image.width();++x) {
                auto c=row[x];
                row[x]=qRgb(std::min(255,qRound(qRed(c)*gain[0])),
                            std::min(255,qRound(qGreen(c)*gain[1])),
                            std::min(255,qRound(qBlue(c)*gain[2])));
            }
        }
        return image;
    }

public:
    void begin() { pieces.clear(); }
    void observe(int x,int y,uint64_t hash) {
        // Oriented RGB555 + coverage signatures, including empty quadrants.
        QPoint pos(x,y);
        int mask=0;
        switch(hash) {
        case 0xdb7de03f1e894eaaULL: pieces.append({pos,{0,0},Star}); return;
        case 0xe9d7827e9cb2e9cdULL: pieces.append({pos,{16,0},Star}); return;
        case 0xe62fe07d671d0f38ULL: pieces.append({pos,{0,16},Star}); return;
        case 0xcb31ec8c301f435dULL: pieces.append({pos,{16,16},Star}); return;
        case 0xcf7ff67d273d14c7ULL: pieces.append({pos,{},Gold}); return;
        case 0x02687cd50ba296bbULL: mask=1; break;
        case 0xb118b4f5101d5f7bULL: mask=2; break;
        case 0x4625093590c9052dULL: mask=3; break;
        case 0x95bf2d72d00feebbULL: mask=4; break;
        case 0x838ecc56f558f2fdULL: mask=5; break;
        case 0x4230ed1e9e91383dULL: mask=6; break;
        case 0xbf2e50abe1329613ULL: mask=7; break;
        case 0xb40358a75a5bf77bULL: mask=8; break;
        case 0x1377d9a67e4cbe3dULL: mask=9; break;
        case 0x1be0632a57befb7dULL: mask=10; break;
        case 0xfc2c1c0f634e3253ULL: mask=11; break;
        case 0x9a56f0f43e192d2dULL: mask=12; break;
        case 0x6c608eb1e45977b3ULL: mask=13; break;
        case 0x1e4b41ab13ef3c73ULL: mask=14; break;
        case 0x70dcb85f53306f75ULL: mask=15; break;
        default: return;
        }
        for(int i=0;i<4;++i) if(mask&(1<<i))
            pieces.append({pos+QPoint(8*(i%2),8*(i/2)),{},Red});
    }

    void paint(QImage &art,const QImage &layers,QPoint camera) const {
        if(pieces.isEmpty() || art.size()!=QSize(1024,768) || art.format()!=QImage::Format_RGB32 ||
           layers.size()!=QSize(256,192) || layers.format()!=QImage::Format_RGBA8888) return;
        static const std::array<QImage,3> faces={makeFace(Star),makeFace(Gold),makeFace(Red)};
        for(const auto &piece:pieces) {
            const auto &face=faces[piece.face];
            const int size=piece.face==Red ? 8 : 16;
            QPoint pos=piece.world-camera;
            for(int y=std::max(0,-pos.y());y<std::min(size,192-pos.y());++y) {
                auto layer=layers.constScanLine(pos.y()+y);
                for(int j=0;j<4;++j) {
                    auto dst=art.scanLine(4*(pos.y()+y)+j);
                    auto src=face.constScanLine(4*(piece.source.y()+y)+j);
                    for(int x=std::max(0,-pos.x());x<std::min(size,256-pos.x());++x) {
                        if(layer[4*(pos.x()+x)+3]!=68) continue;
                        std::memcpy(dst+16*(pos.x()+x),src+16*(piece.source.x()+x),16);
                    }
                }
            }
        }
    }
};
