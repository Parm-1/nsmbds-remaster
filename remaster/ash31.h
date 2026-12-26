#pragma once
#include "winter28.h"
#include <cstdint>
#include <QPoint>

namespace ash31 {
// Native BG1 stops relative to a measured palette transition. Tracking
// the transition keeps short parallax shifts from displacing the horizon.
using winter28::Stop;
inline constexpr Stop forest[] = {
    {-1,0x791861},{0,0x791859},{2,0x821859},{4,0x821851},{5,0x8a1851},
    {9,0x921849},{10,0x921049},{12,0x9a1049},{14,0x9a1041},{16,0xa21041},
    {19,0xa21038},{20,0xaa1038},{23,0xb21030},{24,0xb20830},{27,0xba0830},
    {28,0xba0828},{30,0xc30828},{33,0xc30820},{34,0xcb0820},{37,0xd30818},
    {41,0xdb0010},{44,0xe30010},{46,0xe30008},{48,0xeb0008},{50,0xeb0000},
    {51,0xf30000}
};
inline constexpr Stop dusk[] = {
    {-1,0x301041},{0,0x301038},{2,0x381038},{5,0x411038},{7,0x491038},
    {10,0x511038},{13,0x591038},{15,0x611030},{18,0x691030},{21,0x711030},
    {23,0x791030},{26,0x821030},{29,0x8a1030},{31,0x921028},{34,0x9a1028},
    {37,0xa21028},{39,0xaa1028},{42,0xb21028},{46,0xba1028},{48,0xba1020},
    {50,0xc31020},{56,0xcb1020}
};
inline constexpr Stop sulphur[] = {
    {-1,0x9aaa49},{0,0xa2aa49},{2,0xa2aa51},{10,0xa2b249},{12,0xa2b251},
    {13,0xaab251},{18,0xb2b251},{24,0xbab259},{28,0xbaba51},{32,0xc3ba59},
    {37,0xcbba59}
};
inline bool exterior(int area) {
    return area>=7111 && area<=7181 && area%10==1;
}
inline void sky(int area,QImage &art,const QImage &layers) {
    switch(area) {
    case 7111: case 7121: winter28::smooth(art,layers,forest); break;
    case 7131: case 7141: winter28::smooth(art,layers,dusk); break;
    case 7171: case 7181: winter28::smooth(art,layers,sulphur); break;
    }
}

// Use the interior of the six adjoining Wii columns. Reflect vertically
// so the pale lip and scorched underside cannot form stripes down a wall.
inline QImage rock(const QImage &sheet) {
    if(sheet.size()!=QSize(144,48)) return {};
    for(int y=0;y<48;++y) for(int x=0;x<144;++x)
        if(qAlpha(sheet.pixel(x,y))!=255) return {};
    auto light=[&](int x,int y){
        int v=(y+48)%48;
        return qGray(sheet.pixel((x+144)%144,9+std::min(v,47-v)));
    };
    QImage tile(150,54,QImage::Format_RGB32);
    for(int y=-3;y<=50;++y) for(int x=-3;x<=146;++x) {
        int sum=0;
        for(int j=-5;j<=5;++j) for(int i=-5;i<=5;++i) sum+=light(x+i,y+j);
        int value=128+std::clamp(light(x,y)-(sum+60)/121,-32,32);
        tile.setPixel(x+3,y+3,qRgb(value,value,value));
    }
    return tile.scaled(400,144,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
               .copy(8,8,384,128).convertToFormat(QImage::Format_Grayscale8);
}

inline void stone(QImage &art,const QImage &layers,const QImage &field,QPoint world,QPoint p) {
    int bx=4*(world.x()%96),by=4*(world.y()%32);
    for(int y=std::max(0,-p.y());y<std::min(16,192-p.y());++y) {
        auto tags=layers.constScanLine(y+p.y());
        for(int j=0;j<4;++j) {
            auto dst=reinterpret_cast<QRgb*>(art.scanLine(4*(p.y()+y)+j));
            auto tex=field.constScanLine(by+4*y+j)+bx;
            for(int x=std::max(0,-p.x());x<std::min(16,256-p.x());++x) {
                if(tags[4*(p.x()+x)+3]!=68) continue;
                for(int k=0;k<4;++k) {
                    auto &d=dst[4*(p.x()+x)+k];
                    int l=qGray(d);
                    // Leave the DS highlights intact on pale ledge edges.
                    int gain=std::clamp(std::min(l,240-l),10,56);
                    int v=(int(tex[4*x+k])-128)*gain/78;
                    auto shift=[v](int c){return std::clamp(c+v,0,255);};
                    d=qRgb(shift(qRed(d)),shift(qGreen(d)),shift(qBlue(d)));
                }
            }
        }
    }
}

// Oriented A2DE ground tiles, including the different DS rock palettes.
inline bool terrain(uint64_t hash) {
    switch(hash) {
    case 0xf123632b5a1684e9ULL:
    case 0x3b3595d4daf71544ULL:
    case 0x28b928ebc3501defULL:
    case 0x1668192d9b75f280ULL:
    case 0xf53b309ee95eee65ULL:
    case 0x28ba2df81eb40e95ULL:
    case 0x9322aa9bd9efd5fdULL:
    case 0xd5ee0561e0cbe900ULL:
    case 0xff4ee50a583f8477ULL:
    case 0x1eeb0a405cdaca2dULL:
    case 0x4accd31fbf288f50ULL:
    case 0x4512a254a36af74bULL:
    case 0x3186fd1a468dfb62ULL:
    case 0x47ba1a6f19edee2bULL:
    case 0x69550464218292deULL:
    case 0x4652eeb5660845c3ULL:
    case 0x985c1cf8c8e8afd3ULL:
    case 0xe1a2180bd9818c60ULL:
    case 0xd97c6545224caf2cULL:
    case 0x691888e7e7e613a0ULL:
    case 0x33f3cc0bd46914d1ULL:
    case 0xeed1e4f09cdce1daULL:
    case 0xb397808a72b4362cULL:
    case 0xfdd95792cac3c0c6ULL:
    case 0x61b83241a12434c7ULL:
    case 0xe9c88a680f97b7ceULL:
    case 0xfbeae965306bf433ULL:
    case 0x4dc3cdb76483d1a3ULL:
    case 0x41ff12a9e4e564d8ULL:
    case 0x1e01ffa2ac116fafULL:
    case 0x9951b7cf700ddfb5ULL:
    case 0xfcd5c7695a18a9a1ULL:
    case 0xf818ecf7437e61d8ULL:
    case 0x5a438516587245cdULL:
    case 0xd4e8596dddc5480dULL:
    case 0x769efcbd40814ebfULL:
    case 0xe87e2ac2922930c4ULL:
    case 0xbce83b6ed50bd86eULL:
    case 0x475ac20fdfe05a46ULL:
    case 0xfb930f2d7c270c44ULL:
    case 0xb77b28ed32554acbULL:
    case 0xb21221e570256a1dULL:
    case 0xed6159f113c08f05ULL:
    case 0xe59040f92425d39aULL:
    case 0x6e1e48f0111021a8ULL:
    case 0xa131c49f9834d918ULL:
    case 0x6f13b0b16b449b93ULL:
    case 0x15c23bbd41d293e8ULL:
    case 0x959fbbaffb859698ULL:
    case 0xdb88c61a377ea89bULL:
    case 0x260b76e4928c3b2aULL:
    case 0x20d032315a73462cULL:
    case 0xbb71e50b50ad6744ULL:
    case 0xf44fa6af68cbcb7aULL:
    case 0x20d7ea30e5d263d3ULL:
    case 0xd4cb90116a619543ULL:
    case 0x822dcd01361629d8ULL:
    case 0x49dc741d31a8d5c6ULL:
    case 0x65bb88e3e17e1951ULL:
    case 0x90a0aaf762407e24ULL:
    case 0xad28c61bb8cd58c1ULL:
    case 0x92ee0f9dd108a5dbULL:
    case 0x05d61d79f684aeccULL:
    case 0xfec09208cb1150c0ULL:
    case 0x55c874f6a6865921ULL:
    case 0xb14ad1bc171006faULL:
    case 0xefd763886ed82b16ULL:
    case 0x8afdf366ad68578aULL:
    case 0xab7d67929a081a9bULL:
    case 0x81d4a7a6937a3f8fULL:
    case 0xfcf01090e55bf932ULL:
    case 0xd7d5834b9d606c99ULL:
    case 0x7ddc75e0bdc0541bULL:
    case 0x1916037e7fb6a07eULL:
    case 0xa5edc3006f36e35dULL:
    case 0xee58410f6f7b518eULL:
    case 0x083573cd698b2a57ULL:
    case 0x475635bf75257960ULL:
    case 0x6a41ef39a1a32c40ULL:
    case 0xef220307c1bd1fddULL:
    case 0xa672c2567f590742ULL:
    case 0x51bdb040aa81938dULL:
    case 0x06377e9528667ad7ULL:
    case 0xffcdbccb1d139572ULL:
    case 0xebf0b9f94f02792fULL:
    case 0x9e35db055bac6a9cULL:
    case 0xd0378cb532121b5fULL:
    case 0xf20ca71ec21e9caeULL:
    case 0x0c36284e6312e95aULL:
    case 0xf1cedd92017c22c4ULL:
    case 0xbd0be33a697b8db6ULL:
    case 0xac2b97a814278dabULL:
    case 0x0cb225891f165832ULL:
    case 0x917a36a349cc385cULL:
    case 0x85ece4826676d8f0ULL:
    case 0x53e293bc8f73760bULL:
    case 0x32ed667c03c59f88ULL:
    case 0xef9da5facb160846ULL:
    case 0xc65602be43ca2feeULL:
    case 0x5dc8fc3ead03ac2aULL:
    case 0xbee1638be42f3aa9ULL:
    case 0x7fad439a90d622ebULL:
    case 0x42730e841bf50efeULL:
    case 0x0bb586222c802f7dULL:
    case 0x42690cc8880cc83dULL:
    case 0x8d58f8f0a9193f49ULL:
    case 0x2b2943bd3958437cULL:
    case 0x98a503339937ff93ULL:
        return true;
    default: return false;
    }
}
}
