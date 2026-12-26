#pragma once

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <cstring>
#include <cstdint>

// The green star rooms share one repeating BG1, visible behind BG2 and OBJ.
// Find its phase on the captured plane so camera motion and occlusion never
// move the decoration relative to the original checks.
namespace starWall {
// A2DE rooms with the star set. This only selects candidates. The live
// BG1 repeat and each foreground signature are validated independently.
inline bool room(int id) {
    switch(id) {
    case 143:  case 2143: case 3142: case 4132: // A04_3, C04_3, D04_2, E03_2
    case 5112: case 6153: case 7142: case 7182: // F01_2, G05_3, H04_2, H08_2
        return true;
    default:
        return false;
    }
}

inline bool locate(const QImage &plane,QPoint &origin) {
    if(plane.size()!=QSize(256,192) || plane.format()!=QImage::Format_RGB32) return false;
    constexpr auto rim=qRgb(65,195,121);
    for(int y=0;y<64;++y) {
        auto line=reinterpret_cast<const QRgb*>(plane.constScanLine(y));
        for(int x=0;x<64;++x) {
            if(line[x]!=rim || line[x+1]!=rim || line[x+30]!=rim) continue;
            // Fingerprint one complete period including both bevels.
            uint64_t hash=14695981039346656037ULL;
            for(int j=y;j<y+64;++j) {
                auto src=reinterpret_cast<const QRgb*>(plane.constScanLine(j));
                for(int i=x;i<x+64;++i)
                    hash=(hash^(src[i]&0xffffff))*1099511628211ULL;
            }
            if(hash!=0xb4248c4377df19edULL) return false;
            for(int j=0;j<192;++j) {
                auto row=plane.constScanLine(j);
                if(j<64 ? std::memcmp(row,row+64*4,192*4)
                        : std::memcmp(row,plane.constScanLine(j-64),256*4)) return false;
            }
            origin={x,y};
            return true;
        }
    }
    return false;
}

inline QPainterPath motif() {
    // Trace the broad shoulders and low feet of the DS five-point motif.
    QPainterPath star;
    star.moveTo(15.23,1.72);
    star.quadTo(16,0.15,16.77,1.72);
    star.lineTo(20.64,9.49);
    star.quadTo(20.98,10.2,21.77,10.26);
    star.lineTo(30.12,10.96);
    star.quadTo(31.86,11.11,30.64,12.42);
    star.lineTo(24.32,19.25);
    star.quadTo(23.83,19.78,23.99,20.54);
    star.lineTo(25.92,29.98);
    star.quadTo(26.24,31.58,24.79,30.76);
    star.lineTo(16.72,26.2);
    star.quadTo(16,25.8,15.28,26.2);
    star.lineTo(7.21,30.76);
    star.quadTo(5.76,31.58,6.08,29.98);
    star.lineTo(8.01,20.54);
    star.quadTo(8.17,19.78,7.68,19.25);
    star.lineTo(1.36,12.42);
    star.quadTo(0.14,11.11,1.88,10.96);
    star.lineTo(10.23,10.26);
    star.quadTo(11.02,10.2,11.36,9.49);
    star.closeSubpath();
    return star;
}

inline QImage wallpaper() {
    QImage tile(256,256,QImage::Format_RGB32);
    tile.fill(qRgb(65,186,121));
    QPainter p(&tile);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(4,4);
    const auto star=motif();
    for(int i:{0,32}) {
        p.save();
        p.translate(i,i);
        QLinearGradient rim(0,0,32,32);
        rim.setColorAt(0,qRgb(65,199,124));
        rim.setColorAt(.46,qRgb(65,188,120));
        rim.setColorAt(.54,qRgb(65,161,106));
        rim.setColorAt(1,qRgb(65,149,102));
        p.setPen(Qt::NoPen);
        p.setBrush(rim);
        p.drawRoundedRect(QRectF(0,0,32,32),1.5,1.5);
        QLinearGradient panel(0,2,0,30);
        panel.setColorAt(0,qRgb(65,176,116));
        panel.setColorAt(1,qRgb(65,164,110));
        p.setBrush(panel);
        p.drawRoundedRect(QRectF(1.65,1.65,28.7,28.7),.85,.85);
        p.translate(32-2*i,0);
        p.fillPath(star.translated(0,.55),QColor(59,174,112));
        QLinearGradient face(16,1,16,31);
        face.setColorAt(0,qRgb(91,213,138));
        face.setColorAt(.55,qRgb(81,203,129));
        face.setColorAt(1,qRgb(74,195,124));
        p.fillPath(star,face);
        p.restore();
    }
    return tile;
}

inline void paint(QImage &art,const QImage &layers,const QImage &plane) {
    QPoint origin;
    if(art.size()!=QSize(1024,768) || art.format()!=QImage::Format_RGB32 ||
       layers.size()!=QSize(256,192) || layers.format()!=QImage::Format_RGBA8888 ||
       !locate(plane,origin)) return;
    static const QImage tile=wallpaper();
    if(tile.isNull()) return;
    for(int y=0;y<192;++y) {
        auto tags=layers.constScanLine(y);
        auto above=y ? layers.constScanLine(y-1) : tags;
        auto below=y<191 ? layers.constScanLine(y+1) : tags;
        auto src=reinterpret_cast<const QRgb*>(plane.constScanLine(y));
        const uchar *rows[4];
        uchar *out[4];
        for(int j=0;j<4;++j) {
            rows[j]=tile.constScanLine(4*((y-origin.y())&63)+j);
            out[j]=art.scanLine(4*y+j);
        }
        for(int x=0;x<256;++x) {
            // Retain the scaler's coverage along the edges of other layers.
            int i=4*x;
            if(tags[i+3]!=66 || above[i+3]!=66 || below[i+3]!=66 ||
               (x && tags[i-1]!=66) || (x<255 && tags[i+7]!=66) ||
               qRgb(tags[i],tags[i+1],tags[i+2])!=src[x]) continue;
            int u=16*((x-origin.x())&63);
            for(int j=0;j<4;++j) std::memcpy(out[j]+16*x,rows[j]+u,16);
        }
    }
}
}
