#pragma once
#include "foreground_tile.h"
#include "haunted.h"
#include "terrain_relief.h"

#include "sky30.h"
#include "points38.h"
#include "ash31.h"
#include "keepstone32.h"
#include <QImage>
#include <QList>
#include <QPoint>
#include <algorithm>
#include <array>
#include <cstdint>

// DS level files reuse tile numbers between banks. Bind each paint pass to
// the oriented 16x16 BG2 pixels, including transparent texels and palette.
class RegionalTerrain {
public:
    enum Material { None, Sand, Snow, Cliff, Coast, Highland, Volcanic, Castle, Tower, Cave, Cap, SkyMushroom, Basalt, KeepStone };
private:
    struct Cell { QPoint world; Material material; int row; };
    QList<Cell> cells;
    sky30::Cache filtered;
    QImage cliffBody;
    QImage lavaBody;
    keep32::Relief keepRelief;
    std::array<terrain::Relief,Castle+1> relief;

public:
    TowerPoints points;
    HauntedHouse house;
    void begin(int area) { cells.clear(); points.begin(); house.begin(area); }

    template<class Reader>
    void loadPack(const Reader &read) {
        static constexpr struct { Material material; const char *name; } strips[]={
            {Sand,"wii-sand"}, {Snow,"wii-snow"}, {Cliff,"wii-cliff"},
            {Coast,"wii-coast"}, {Highland,"wii-highland"},
            {Volcanic,"wii-volcanic"}, {Castle,"wii-castle-stone"}
        };
        static_assert(std::size(strips)==Castle-Sand+1);
        cells.clear();
        filtered.invalidate();
        keepRelief={};
        for(auto strip:strips) {
            auto sheet=read(QString::fromLatin1(strip.name),QSize(96,48));
            relief[strip.material]=terrain::makeRelief(sheet);
            if(strip.material==Castle && sheet.size()==QSize(96,48))
                keepRelief=keep32::load(sheet);
        }
        loadCliff(read("wii-cliff-body",{144,48}));
        lavaBody=ash31::rock(read("wii-volcanic-face",{144,48}));
        house.art=read("wii-haunted",{512,704});
        house.rock=read("wii-haunted-rock",{576,704});
        points.load(read("wii-tower-points",{48,24}));
    }

private:
    void loadCliff(const QImage &sheet) {
        cliffBody={};
        if(sheet.size()!=QSize(144,48)) return;
        // Build a repeating six-tile field in world space. Stagger each
        // pair of courses by two tiles. Pad the edges for smooth scaling.
        QImage field(150,150,QImage::Format_RGB32);
        auto gray=[&](int x,int y) {
            y=(y+144)%144;
            x=(x+144+48*(y/48))%144;
            return qGray(sheet.pixel(x,y%48));
        };
        for(int y=-3;y<147;++y) for(int x=-3;x<147;++x) {
            int sum=0;
            for(int v=-5;v<=5;++v) for(int u=-5;u<=5;++u)
                sum+=gray(x+u,y+v);
            int c=gray(x,y);
            // Center the two strips on their combined mean. Compress
            // bright outcrops so they do not compete with the DS rim.
            int delta=c-sum/121+(c-107)/6;
            int shade=128+std::clamp(delta,-21,19);
            field.setPixel(x+3,y+3,qRgb(shade,shade,shade));
        }
        cliffBody=field.scaled(400,400,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                       .copy(8,8,384,384).convertToFormat(QImage::Format_Grayscale8);
    }

public:
    Material observe(int left,int top,const uint16_t (&ids)[4],ForegroundRow &row,int area) {
        const auto id=ids[0];
        if(id!=1 && (id<0x2000 || id>=0x4000)) return None;
        const auto hash=row.signature(ids);
        points.observe(left,top,hash);
        house.observe(left,top,hash);
        if(!lavaBody.isNull() && ash31::exterior(area) && ash31::terrain(hash)) {
            cells.append({{left,top},Basalt,0});
            return Basalt;
        }
        if(!keepRelief[0][0].isNull()) {
            auto face=keep32::match(area,hash);
            if(face!=keep32::Unmatched) {
                cells.append({{left,top},KeepStone,face});
                return KeepStone;
            }
        }
        // A2DE live material fingerprints. The identity includes all four
        // subtiles. The original camera, flips and palette stay authoritative.
        auto add=[&](Material m,int row) {
            if(!relief[m][row].isNull()) cells.append({{left,top},m,row});
            return m;
        };
        switch(hash) {
        case 0xaa54b6a5682f8b6fULL:
        case 0x120c5779bb9ddc16ULL:
        case 0x1eb8041d013cedefULL:
        case 0xd6b2602ed584e4bdULL:
        case 0x2ebd2c306ca17092ULL:
            return add(Sand,0);
        case 0xfa11af7bb187796aULL:
        case 0xa910e24e74761181ULL:
        case 0xa63439a046a48562ULL:
        case 0xbe0693aa20878ddfULL:
        case 0x2a47e5ef130340beULL:
            return add(Sand,1);
        case 0x373d6614dc085900ULL:
        case 0x76bb0b00800b3ebbULL:
        case 0xee5a01456f4e30deULL:
        case 0x53a2f3c0ff5b8bc4ULL:
        case 0xb38503071824076eULL:
        case 0x8ed73708cf276667ULL:
            return add(Snow,0);
        case 0xe20731a42298d867ULL:
        case 0x25c894f8098125d4ULL:
        case 0xb605759a19c1dca3ULL:
        case 0x4f834cc8d91088b8ULL:
        case 0x7d907bc9a8fdd9a4ULL:
        case 0x2b09f3b984316d6dULL:
        case 0xa8e515ef62831e57ULL:
        case 0x347dac512f51e80cULL:
        case 0xe77620c5b8b2b75aULL:
            return add(Snow,1);
        // Additional World 6 caps, returns, wall panels and corner
        // cutouts. A legacy pack retains the previous selection.
        case 0x1604ef436dc36b92ULL:
        case 0x6c8e37e7752400c4ULL:
        case 0xe833b6e9b6dbb3c5ULL:
            return cliffBody.isNull() ? None : add(Cliff,0);
        case 0x41ff12a9e4e564d8ULL:
        case 0x3d3f2e4be460765eULL:
        case 0xd29f1390e1379e3bULL:
        case 0x28fd91e7a9777f0fULL:
        case 0xe2147b6be137d2e4ULL:
        case 0xfa2e731754e1562eULL:
        case 0xd5d4ab1b984cf0e2ULL:
        case 0xb018c2757005f271ULL:
        case 0x1961c485d7362daaULL:
        case 0xc65602be43ca2feeULL:
        case 0xdf27d94f2c88e9f3ULL:
        case 0xf2b2575ff851311dULL:
        case 0xcd2cbe3975a31988ULL:
        case 0xcecef8276e05ab1dULL:
        case 0x2bbc68f6ba6777aaULL:
        case 0x46f6a8e38e0d3758ULL:
        case 0xff9e76b6ac0e25b9ULL:
        case 0xd268abe1e7805c28ULL:
        case 0xcb7cf57d2e57348eULL:
        case 0x9918cb7fa17be170ULL:
        case 0xfeaebd5857f37d8cULL:
            return cliffBody.isNull() ? None : add(Cliff,1);
        case 0xab7d67929a081a9bULL:
        case 0xa5edc3006f36e35dULL:
        case 0xa672c2567f590742ULL:
        case 0x05d61d79f684aeccULL:
            return add(Cliff,0);
        case 0xf818ecf7437e61d8ULL:
        case 0x28b928ebc3501defULL:
        case 0x4652eeb5660845c3ULL:
        case 0x4512a254a36af74bULL:
        case 0x9322aa9bd9efd5fdULL:
            return add(Cliff,1);
        case 0x56e6e0e02aca46fdULL:
        case 0xae5471b139e9f90aULL:
        case 0xca977f159cf3be3fULL:
        case 0x4f8bc84ccdff0054ULL:
        case 0x77ac1caba1e3828eULL:
            return add(Coast,0);
        case 0x4175d800f641f895ULL:
        case 0x8826850b058033edULL:
        case 0x6f58329411b91843ULL:
        case 0x0c0788b93879f0e5ULL:
        case 0x90364e9172488c61ULL:
        case 0xefc70912dbc9e6a3ULL:
        case 0x990068e55bfa1a10ULL:
        case 0x42a3c87b0a903b8cULL:
            return add(Coast,1);
        case 0x92fb6b885abf2ebdULL:
        case 0x805a0803c62a8712ULL:
        case 0x85e85bd23048e500ULL:
            return add(Castle,0);
        case 0x58724be2d73e6ac8ULL:
        case 0xa4ddfc2b5f96439cULL:
        case 0x7b92eb39acda81c6ULL:
            return add(Castle,1);
        case 0x5db80bdb836cf9f6ULL:
        case 0xd08361ac2babccbdULL:
        case 0x23b232042c69b31eULL:
        case 0x8a3f855f809960cdULL:
        case 0xed65be10fb8c1c5eULL:
        case 0xc7c5e37ae72975a0ULL:
        case 0xe782fafc2c3eb237ULL:
            return add(Highland,0);
        case 0xf661f243064a3e3cULL:
        case 0x47c7c0eb190e858fULL:
        case 0x9b80c1bdb1b1ab01ULL:
        case 0x7764a0be0980f3dbULL:
        case 0x6ee6dd728178cee4ULL:
        case 0xf67fa5a7d28c8012ULL:
        case 0x01317879a991e85dULL:
        case 0xc229b5355258936dULL:
            return add(Highland,1);
        case 0x55c874f6a6865921ULL:
        case 0xfcf01090e55bf932ULL:
        case 0x083573cd698b2a57ULL:
        case 0x65bb88e3e17e1951ULL:
            return add(Volcanic,0);
        case 0x527311ae6f336362ULL:
        case 0x28c410c9c0b931a4ULL:
        case 0x220b6451bb564dd8ULL:
        case 0x7b81d14e5db50939ULL:
        case 0x89c39b4de7bd41a4ULL:
        case 0x2b07b2bb76b21a44ULL:
        case 0x0153d300d579fc98ULL:
        case 0xb9e99f2e8e265d21ULL:
        case 0xd64a0b21b2858f9dULL:
        case 0xc6138c0060baa024ULL:
        case 0x281b2427b2f26adeULL:
        case 0xc0cadcb79e97cb4aULL:
        case 0x5c5b84341367d053ULL:
        case 0x8b29987cec00ddb3ULL:
        case 0x056482ef2e75dc7cULL:
            return Tower;
        case 0x058082c4ec54a2c1ULL:
        case 0x406661a79d81ba6bULL:
        case 0x8b264995b3b38d44ULL:
        case 0xd8c75e0947c22ed7ULL:
        case 0x3bfa1ac496a0b19cULL:
        case 0xd44ad2ecdaa38725ULL:
        case 0x83adfde90642a808ULL:
        case 0xa7712d002884b970ULL:
        case 0xadc4946bed5ba5bcULL:
        case 0x9beafd9e52571a60ULL:
        case 0xf89274433ba0a55bULL:
        case 0x9a588c0ec7ae97d2ULL:
        case 0xd57133c25c220f8aULL:
        case 0x1c63a78f35df4639ULL:
            return Cave;
        case 0x5555ec97043898e0ULL:
        case 0xda114466dbed6f65ULL:
        case 0xdac73d7376ceb267ULL:
        case 0x26c9d45ae1d0dc85ULL:
        case 0xc4538a37c144f7a8ULL:
        case 0x0e4ee1c0184dde48ULL:
        case 0x0bf9803701197ad4ULL:
        case 0x574d208953810ee9ULL:
        case 0x21352ea2b7f0daf3ULL:
        case 0x719b89d26044b4f9ULL:
        case 0xf3304090139e9505ULL:
        case 0x551d6d60a000df5aULL:
        case 0xecef9c9efca8e185ULL:
        case 0x8732e014e1bd3352ULL:
        case 0xc7494b9a01c2b049ULL:
        case 0xeccf29f33dc7b56aULL:
        case 0x67494839a5c85d12ULL:
        case 0x66639439c6c1785aULL:
        case 0x8603dc2f8720a8c5ULL:
        case 0x6e7c967723ef568fULL:
        case 0xa6e47c226feaabf1ULL:
        case 0x38efdff088929345ULL:
        case 0xca1a022f3df4c525ULL:
        case 0x095dd979a809b1fcULL:
        case 0xc5a3e505ab0bf392ULL:
            cells.append({{left,top},SkyMushroom,0});
            return SkyMushroom;
        case 0xffb1af4b6a725351ULL:
        case 0xffaec16a464e0bb1ULL:
            return Cap;
        default: return None;
        }
    }

    void paint(QImage &art,const QImage &layers,QPoint camera,bool illustrated) {
        for(const auto &cell:cells) {
            auto p=cell.world-camera;
            if(cell.material==Basalt) {
                if(illustrated) {
                    // Every 16x16 cell starts on one of six columns and two rows.
                    int phase=1+(cell.world.y()%32)/16*6+(cell.world.x()%96)/16;
                    filtered.apply<0>(art,layers,p,cell.world,phase,[&]{
                        ash31::stone(art,layers,lavaBody,cell.world,p);
                    });
                }
                continue;
            }
            if(cell.material==KeepStone) {
                if(illustrated) {
                    int phase=(cell.world.x()%64)/16;
                    auto face=static_cast<keep32::Face>(cell.row);
                    const auto &grain=keepRelief[face==keep32::Brick][phase];
                    filtered.apply<0>(art,layers,p,cell.world,13+4*face+phase,[&]{
                        keep32::paint(art,layers,grain,p,face);
                    });
                }
                continue;
            }
            if(cell.material==SkyMushroom) {
                if(illustrated) filtered.apply<3>(art,layers,p,cell.world,0,[&]{
                    sky30::paint(art,layers,p);
                });
                continue;
            }
            auto &texture=relief[cell.material][cell.row];
            const int tx=4*(cell.world.x()%64);
            const bool stone=cell.material==Cliff && !cliffBody.isNull();
            const int bx=4*(cell.world.x()%96), by=4*(cell.world.y()%96);
            for(int y=std::max(0,-p.y());y<std::min(16,192-p.y());y++) {
                auto tags=layers.constScanLine(y+p.y());
                for(int j=0;j<4;j++) {
                    auto dst=reinterpret_cast<QRgb*>(art.scanLine(4*(p.y()+y)+j));
                    auto src=texture.constScanLine(4*y+j);
                    auto rock=stone ? cliffBody.constScanLine(by+4*y+j)+bx : nullptr;
                    for(int x=std::max(0,-p.x());x<std::min(16,256-p.x());x++) {
                        if(tags[4*(p.x()+x)+3]!=68) continue;
                        for(int k=0;k<4;k++) {
                            auto &d=dst[4*(p.x()+x)+k];
                            int offset=int(src[tx+4*x+k])-128;
                            // Keep relief on the turf, let the original blue
                            // checks supply the pattern below it.
                            if(cell.material==Highland && qBlue(d)>qGreen(d))
                                offset/=5;
                            if(rock) {
                                // Keep the Wii top relief only along the pale
                                // ledge. The body carries through tile joins.
                                int lip=cell.row==0 ? std::clamp(36-4*y-j,0,16) : 0;
                                // The DS places its recessed walls and deep
                                // joints in a darker band than exposed rock.
                                int gain=std::clamp(qGreen(d)-73,15,38);
                                int grain=(int(rock[4*x+k])-128)*gain/48;
                                offset=offset*3/4;
                                offset=(lip*offset+(16-lip)*grain)/16;
                            }
                            d=terrain::shade(d,offset);
                        }
                    }
                }
            }
        }
    }
};
