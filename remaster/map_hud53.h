#pragma once
#include "map_art53.h"
#include <QPainter>

// Engine A on the world map and the black course-entry card. Observe
// the stack before the DS compositor discards the covered polygon.
struct MapHud53 {
    enum Kind { Off, Map, Card };
    Kind kind=Off;
    unsigned source=0;
    QImage ink;
    static constexpr QRect boxes[]={{0,0,112,36},{0,160,80,32},{208,144,48,48},{32,48,192,88}};
    void begin() { kind=Off; source=0; rows=0; pending=false; }
    void capture(unsigned y,const uint32_t *p,unsigned shift,unsigned blend) {
        if(rows>192) return;
        if(y!=rows || pending || !p || y>=192 || shift || blend!=0x3e41) return reject();
        if(!y) {
            candidate=p[0]==0x40000000 ? Map : Card;
            teal=0;
            if(frame.isNull()) frame=QImage(256,192,QImage::Format_ARGB32);
        }
        auto line=reinterpret_cast<QRgb*>(frame.scanLine(y));
        const unsigned bg=candidate==Map ? 0x40000000 : 0x20000000;
        for(int x=0;x<256;++x) {
            unsigned c=p[x];
            bool obj=(c>>24)==16;
            if((!obj && c!=bg) || (obj && p[x+256]!=bg) ||
               (candidate==Map && p[x+256+256*obj]!=0x20000000)) return reject();
            if(!obj) { line[x]=0; continue; }
            if(candidate==Map ? !(boxes[0].contains(x,y)||boxes[1].contains(x,y)||boxes[2].contains(x,y))
                              : !boxes[3].contains(x,y)) return reject();
            if(c==0x102a2c00 && (candidate==Card || y<36)) ++teal;
            auto expand=[](unsigned v){v&=63;return (v<<2)|(v>>4);};
            line[x]=qRgb(expand(c),expand(c>>8),expand(c>>16));
        }
        pending=true;
    }
    void confirm(unsigned y,unsigned disp,unsigned bright) {
        if(!pending || y!=rows || bright || disp!=(candidate==Map?0xc821113du:0xc821103du))
            return reject();
        ++rows;
        pending=false;
    }
    Kind prepare() {
        if(rows!=192 || pending || teal<100) return Off;
        if(frame!=previous || cached!=candidate) {
            ink=QImage(1024,768,QImage::Format_ARGB32_Premultiplied);
            ink.fill(0);
            QPainter paint(&ink);
            for(int i=candidate==Map?0:3;i<(candidate==Map?3:4);++i) {
                auto crop=frame.copy(boxes[i]);
                if(crop!=original[i]) {
                    original[i]=crop;
                    smooth[i]=map53::refine(crop);
                }
                paint.drawImage(boxes[i].topLeft()*4,smooth[i]);
            }
            previous=frame.copy();
            cached=candidate;
        }
        if(candidate==Card) kind=Card;
        return candidate;
    }
private:
    void reject(){rows=193;pending=false;}
    Kind candidate=Off,cached=Off;
    unsigned rows=193,teal=0;
    bool pending=false;
    QImage frame,previous,original[4],smooth[4];
};
