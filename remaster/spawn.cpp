#include "spawn.h"
#include "masonry42.h"
#include "block81.h"
#ifdef SINGLEDECK_NATIVE
#include "cave_light.h"
#include "cave_blocks.h"
#else
#include "cave58.h"
#include "cave60.h"
#include "mineral60.h"
#endif
#include "hills43.h"
#include "torch32.h"
#include "air17.h"
#include "star_wall.h"
#include "desert23.h"
#include "forest27.h"
#include "winter28.h"
#include "sky14.h"
#include "far86.h"
#include "tower_back15.h"
#include "grassland65.h"
#include <QtEndian>
#include <QSemaphore>
#include <QThread>
#include <memory>
#include <xbrz/xbrz.h>
#include <algorithm>
#include <QPainter>
#include <QSet>
#include <QImageReader>

// Match the block shader's layer order. Share the calibrated stationary
// art for the gold and spent faces without exposing the source atlases.
QByteArray Spawn::blockFaceLayers() const {
    if(flyingFace.size()!=QSize(120,120) || question.size()!=QSize(120,1920) ||
       used.size()!=QSize(120,120)) return {};
    QByteArray bytes;
    bytes.reserve(3*120*120*4);
    for(const auto &image:{flyingFace,question.copy(0,0,120,120),used}) {
        auto rgba=image.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        if(rgba.isNull()) return {};
        bytes.append(reinterpret_cast<const char*>(rgba.constBits()),rgba.sizeInBytes());
    }
    return bytes;
}

void Spawn::load(const QString &path) {
    auto read=[&](QString file,QSize expected) {
        QImageReader reader(path+"/"+file+".png","png");
        if(reader.size()!=expected) return QImage{};
        return reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    };
    powers.art.load(read,path);
    powers.fireMotion=read("wii-fire-motion",{1280,2240});
#ifdef SINGLEDECK_NATIVE
    powers.measureFireCaps();
    terrain.loadCave(read("wii-cave-tiles",{1024,256}));
    terrain.loadMeadow(read("wii-meadow-tiles",{1024,256}));
#else
    powers.readFireRise();
#endif
    scenePool.setMaxThreadCount(std::clamp(QThread::idealThreadCount()-2,0,2));
    garden.load(path);
    coinTiles.load(read("wii-gold",{96,384}));
    regional.loadPack(read);
    tower.load(read("wii-tower",{144,48}));
    cloud=read("cloud",{256,128});
    panorama.hills=read("wii-hills",{1024,384});
    panorama.ridge=read("wii-ridge",{1024,384});
    panorama.banks=read("wii-banks",{384,336});
    panorama.gradeDaylight();
    skyClouds.load(panorama.banks);
    exitSky.load(panorama.banks,read("wii-exit-hills",{1024,256}));
    wii=read("wii-grass",{96,48});
    if(!wii.isNull()) {
        // Scale the repeating dirt separately so the turf cannot bleed
        // into its first scanline at each vertical wrap.
        QImage sheet(256,128,QImage::Format_ARGB32_Premultiplied);
        QPainter paint(&sheet);
        paint.setRenderHint(QPainter::SmoothPixmapTransform);
        for(int row=0;row<2;++row)
            paint.drawImage(QRect(0,row*64,256,64),wii.copy(0,row*24,96,24));
        paint.end();
        wii=std::move(sheet);
#ifdef SINGLEDECK_NATIVE
        if(!terrain.hasMeadow()) meadowSurface.load(wii);
#endif
    }
    brick=masonry42::bake(read("wii-brick-anim",{24,96}));
    // Scale each GX tile independently. An adjacent animation frame must
    // never contribute to the outer row of a moving question block.
    auto upscale=[](const QImage &src) {
        if(src.isNull()) return QImage{};
        QImage out(src.size()*5,QImage::Format_ARGB32);
        for(int y=0;y<src.height();y+=24)
            xbrz::scale(5,reinterpret_cast<const uint32_t*>(src.constScanLine(y)),
                       reinterpret_cast<uint32_t*>(out.scanLine(y*5)),24,24,
                       xbrz::ColorFormat::ARGB_UNBUFFERED);
        return out;
    };
    caveUsed=upscale(read("wii-cave-used",{24,24}));
    steps=block81::stairs(read("wii-step",{24,24}));
    steel=block81::steel(read("wii-steel",{24,24}));
    caveQuestion=upscale(read("wii-cave-question",{24,384}));
    caveBrick=masonry42::bake(read("wii-cave-brick",{24,96}));
    caveRock=read("wii-cave-rock",{96,48});
#ifndef SINGLEDECK_NATIVE
    caveInterior=cave58::interior(caveRock);
    caveRelief=cave58::relief(caveInterior);
#endif
    if(!caveRock.isNull())
        caveRock=caveRock.scaled(256,128,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    question=upscale(read("wii-question",{24,384}));
    used=upscale(read("wii-used",{24,24}));
    // Use the native highlight, amber bevel and red spent-block palette.
    // The compressed source atlas has alpha 254 even in solid interiors.
    auto grade=[](QImage &im, QColor shadow, QColor mid, QColor light, bool white) {
        for(int y=0;y<im.height();++y) for(int x=0;x<im.width();++x) {
            QColor c=im.pixelColor(x,y);
            if(!c.alpha()) continue;
            int v=qGray(c.rgb());
            if(!white) v=v<63?55+std::max(0,v-42)*6:181+(v-63)*3/4;
            QColor a=v<186?shadow:mid,b=v<186?mid:light;
            float f=v<186?std::clamp((v-55)/131.f,0.f,1.f):std::min(1.f,(v-186)/60.f);
            auto mix=[&](int lo,int hi){return qRound(lo+(hi-lo)*f);};
            QColor result(mix(a.red(),b.red()),mix(a.green(),b.green()),mix(a.blue(),b.blue()));
            if(white && c.blue()>180 && v>220) result=QColor(251,251,251);
            result.setAlpha(c.alpha()>=250?255:c.alpha());
            im.setPixelColor(x,y,result);
        }
    };
    // The flying cube has a fixed white mark, a crimson body and a
    // berry-colored bevel. Its rotation comes from the DS mesh.
    flyingFace=question.isNull()?QImage{}:question.copy(0,0,120,120);
    grade(flyingFace,{98,0,41},{222,24,41},{255,139,148},true);
    // Keep the DS glint on the raised top lip. Restrict the accent to
    // the lit part of the Wii bevel, clear of the rivets and glyph.
    if(!flyingFace.isNull()) {
        QPainter p(&flyingFace);
        p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
        QLinearGradient lip(17,0,102,0);
        lip.setColorAt(0,QColor(255,245,244,215));
        lip.setColorAt(.18,QColor(255,245,244,215));
        lip.setColorAt(.24,QColor(255,154,161,175));
        lip.setColorAt(1,QColor(255,154,161,50));
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(lip);
        p.drawRoundedRect(QRectF(17,5,85,5),2,2);
    }
    flyingFace=flyingFace.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
    grade(question,{97,40,0},{219,178,24},{251,235,138},true);
    grade(used,{73,16,16},{195,48,16},{243,154,56},false);
    block81::spent(used);
    block81::questions(question,false);
    block81::questions(caveQuestion,true);
#ifdef SINGLEDECK_NATIVE
    sd::loadCaveBlocks(path,blueBrick,blueQuestion,blueUsed);
#endif
    for(int y=0;y<cloud.height();++y) for(int x=0;x<cloud.width();++x) {
        auto c=cloud.pixelColor(x,y);
        c.setRgb(c.red()*195/255,c.green()*251/255,c.blue()*251/255,c.alpha());
        cloud.setPixelColor(x,y,c);
    }
}

// The GL renderer prepares the next polygon batch after the current LCD
// scanout. Match both player materials and decline mixed/ambiguous batches.
void Spawn::polygon(unsigned texture,unsigned palette,unsigned attr,int l,int t,int r,int b) {
    if(attr==0x0e1f0081 && texture==0x45173fc0 && palette==0xd7e &&
       l==0 && r==256 && t>=0 && t<b && b<=192)
        pendingWipe=std::min(pendingWipe,t);
    counters.observe(l,t,r,b);
    facade.observe(texture,palette,attr,l,t,r,b);
    pipeSurfaces.observe(texture,palette,attr,l,t,r,b);
    // Track the known player materials separately for contact shading.
    // Other polygons (including pipe rims) invalidate the lift heuristic.
    if(attr==0x011f0081) {
        unsigned part=0;
        if(texture==0x11a37d00) part=palette==0xf40 ? 1 : palette==0xf60 ? 4 : 0;
        if(texture==0x11b37e00) part=palette==0xf80 ? 2 : palette==0xfa0 ? 8 : 0;
        if(part) {
            // The arm swing changes the body bounds even in idle poses.
            // Accumulate only polygons touching the lowest projected row.
            const QRect edge(QPoint(l,b),QPoint(r,b));
            if(next.lowest.isEmpty() || b>next.lowest.bottom()) next.lowest=edge;
            else if(b==next.lowest.bottom()) next.lowest|=edge;
            next.contactParts|=part;
            next.body |= QRect(QPoint(l,t),QPoint(r,b));
        }
    }
    if(attr!=0x011f0081) { next.other=true; return; }
    if(texture==0x11a37d00 && palette==0xf40) next.parts|=1;
    else if(texture==0x11b37e00 && palette==0xf80) next.parts|=2;
    else if(!((texture==0x551f0000 && palette==0xf1a) ||
              (texture==0x551f0010 && palette==0xf26) ||
              (texture==0x551f0020 && palette==0xf33))) next.other=true;
    next.bounds |= QRect(QPoint(l,t),QPoint(r,b));
}

void Spawn::begin(const uint8_t *ram,size_t size) {
    beginCourse(courseIndex.area(ram,size));
}
void Spawn::beginCourse(int current) {
    caveBackdropReady=false;
    garden.begin();
    powers.begin();
    counters.begin();
    scores.begin();
    grassMaterial.begin();
    mushrooms.begin();
    tower.begin();
    coinTiles.begin();
    rocks.clear();
#ifdef SINGLEDECK_NATIVE
    meadowSurface.begin();
    terrain.begin();
    useMeadow=false;
#endif
    loadedArea=current;
    // Course identification and support for its LCD layout are independent.
    if(loadedArea>7 && loadedArea!=171 && !shared(loadedArea)) loadedArea=0;
    regional.begin(loadedArea);
    bonusBlocks.begin();
    skySteps.begin();
    facade.begin(loadedArea);
    pipeSurfaces.begin(loadedArea);
    wipeTop=pendingWipe;
    pendingWipe=192;
    onBottom=false;
    movers.clear();
    movingBlocksDrawn=0;
    previous.clear();
    if(loadedArea && loadedArea==area) previous.swap(blocks);
    else phase=-1;
    blocks.clear();
    tileFeed=false;
    lift=0;
    turfDepth=0;
    player=next.bounds.adjusted(-2,-4,2,2);
    playerValid=next.parts==3 && !next.other && player.width()<=30 && player.height()<=38;
    if(playerValid) {
        // The contact plane is row 176. Keep a constant correction throughout
        // the walk cycle, then taper it off during takeoff and landing.
        lift=2.f*std::clamp((next.bounds.bottom()-164)/10.f,0.f,1.f);
    }
    caster=(next.contactParts==3 || next.contactParts==12) && next.body.width()<=30 && next.body.height()<=38 ?
           next.body : QRect();
    // A broad footprint tracks both planted shoes. A single raised
    // stride can leave just one toe down, so retain body centering there.
    shadowX=caster.center().x();
    if(!caster.isEmpty() && next.lowest.width()>=9 && next.lowest.width()<=14)
        shadowX=.5f*(next.lowest.left()+next.lowest.right());
    spot=next.spot;
    carriedShell={};
    rimCount=0;
    next={};
    stepRows=0;
    rows=0; area=0;
    opacity=0;
}

void Spawn::scan(unsigned line,unsigned disp,unsigned br,const uint16_t *cnt,
                 const uint16_t *x,const uint16_t *y,const uint8_t *layer,const uint32_t *rgb,
                 const int32_t *rx,const int32_t *ry) {
    if(line>=192 || (disp!=0xc8211f3d && disp!=0xc821173d) || br || cnt[2]!=45057) return;
    if(!line) {
        scroll=rx[0]/256-48;
        vertical=ry[0]/256;
        distant=loadedArea==4 ? rx[1]>>8 : rx[1]/256;
        caveY=ry[1]>>8;
    }
    if(scroll!=rx[0]/256-48 || vertical!=ry[0]/256) return;
    // BG1 is a text layer. The affine references above belong to BG2/3.
    if(loadedArea==2 || loadedArea==3 || loadedArea==4 || loadedArea==6) bonusOrigin[line]=QPoint(x[1],y[1]+line);
    panorama.scan(line,x[1],y[1],loadedArea==1 && vertical<304);
    if(sceneX!=rx[0] || sceneY!=ry[0]) stepRows=0;
    ++rows;
    auto dst=reference.scanLine(line);
    for(unsigned i=0;i<256;++i,dst+=4) {
        const auto mode=(rgb[i+512]>>24)&15;
        auto c=rgb[i+(mode<=4?256:0)];
        for(int k=0;k<3;k++) {
            unsigned v=(c>>(8*k))&63;
            dst[k]=(v<<2)|(v>>4);
        }
        dst[3]=layer[i];

    }
}

// xBRZ reads neighbouring source rows but gives each half-open range
// exclusive output rows, including its scratch buffer. Detach on this
// thread before passing the raw spans to workers.
void Spawn::scaleScene(const QImage &input) {
    const auto *src=reinterpret_cast<const uint32_t*>(input.constBits());
    auto *dst=reinterpret_cast<uint32_t*>(art.bits());
    auto scaleRows=[src,dst](int begin,int end) {
        xbrz::scale(4,src,dst,256,192,xbrz::ColorFormat::ARGB_UNBUFFERED,{},begin,end);
    };
    const int workers=scenePool.maxThreadCount();
    if(workers<=0) return scaleRows(0,192);
    const int step=192/(workers+1);
    // The callback may still be unwinding after the last signal. Keep
    // the semaphore alive independently until every callback returns.
    auto done=std::make_shared<QSemaphore>();
    for(int i=0;i<workers;++i) {
        scenePool.start([=] {
            scaleRows(i*step,(i+1)*step);
            done->release();
        });
    }
    scaleRows(workers*step,192);
    done->acquire(workers);
}

void Spawn::finish(const uint8_t *ram,size_t size,bool illustrated,const QImage *actors) {
    finishCourse(courseIndex.area(ram,size),illustrated,actors);
}
void Spawn::finishCourse(int current,bool illustrated,const QImage *actors) {
    if(rows!=192 || !loadedArea || loadedArea!=current) {
        panorama.valid=false;
        return;
    }
    area=loadedArea;
    opacity=1;
    layers=reference.copy();
    const bool bonusCave=area==3 || area==6;
#ifdef SINGLEDECK_NATIVE
    const bool litPlanes=illustrated && wipeTop==192 && garden.rows[0]==192 &&
                         (bonusCave || ((area==4 || area==2) && garden.rows[1]==192));
    caveBackdropReady=litPlanes && area!=2;
#else
    if(illustrated && area==4 && garden.rows[0]==192 && garden.rows[1]==192) {
        cave60::prepare(caveBackdrop,layers,garden.planes[0],garden.planes[1],caveInterior,distant,caveY,glowLight && wipeTop==192);
        caveBackdropReady=true;
    } else if(illustrated && bonusCave && garden.rows[0]==192 && wipeTop==192) {
        cave60::prepareBonus(caveBackdrop,layers,garden.planes[0],caveInterior,bonusOrigin);
        caveBackdropReady=true;
    }
#endif
    // The opening pans BG3 and BG1 independently. At the flag only
    // BG2 zooms, while the background stays at its last scroll position.
    const bool complete=illustrated && area==1 && stepRows==192 &&
                        garden.rows[0]==192 && garden.rows[1]==192;
    const bool opening=complete && openingZoom() && distant==0 && caveY>=254 && caveY<=288 &&
                       panorama.skyOrigin>=259 && panorama.skyOrigin<=288;
    const bool clearZoom=complete && sceneStride>=192 && sceneStride<256 &&
                         scroll>=3946 && scroll<=3956 && distant==803;
#ifdef SINGLEDECK_NATIVE
    if(complete && sceneStride==256)
        panorama.followHeight(vertical,caveY);
#endif
    const int drop=opening ? 288-caveY : panorama.climb.nearRows;
    const int skyDrop=opening ? 288-panorama.skyOrigin : panorama.climb.farRows;
    // Scale every surviving DS sprite with its native pose, including shells,
    // wings and effects. 3D samples and covered Goombas remain separate in GL.
    const bool filterPipes=pipeSurfaces.hasSurfaces();
    for(int y=0;y<192;++y) {
        auto dst=reference.scanLine(y);
        // The curtain can be black over a black background. Its covered
        // rows need the native composite even when RGB equality would
        // otherwise admit the outline of a filtered tile or coin.
        if(y>=wipeTop) {
            for(int x=0;x<256;++x) dst[4*x+3]=0;
            continue;
        }
        const int skyY=y-panorama.climb.farRows;
        const bool meadow=area==1 && (panorama.climb || (!skyDrop && (vertical==304 || clearZoom)));
        for(int x=0;x<256;++x,dst+=4) {
            // Tag only the measured BG1 daytime ramp. The shader uses
            // physical sample positions to remove the two-row stair steps.
            bool sky=meadow && dst[3]==66 && skyY>=82 && skyY<=134 &&
                dst[2]==251 && std::abs(dst[0]-(24+4*(skyY-82)))<=10 &&
                std::abs(dst[1]-(146+2*(skyY-82)))<=9;
            const bool composited=dst[3]==66 || dst[3]==68 || dst[3]==72 || dst[3]==16 || dst[3]==80;
            if(composited && filterPipes && pipeSurfaces.contains(x,y))
                dst[3]=sky?PipeSurfaces::skyTag:PipeSurfaces::sampleTag;
            else
                dst[3]=sky?192:composited?255:0;
        }
    }
    // Only adjust contact with a proven grass surface. For higher
    // platforms, locate the lip under the actor instead of assuming y=176.
    if(area!=1 || vertical!=304 || scroll>=240) {
        lift=0;
        if(area==1 && playerValid) {
            int sole=player.bottom()-2;
            for(int y=std::max(1,sole-3);y<std::min(192,sole+11);++y) {
                int count=0;
                for(int x=std::max(0,player.center().x()-3);x<=std::min(255,player.center().x()+3);++x) {
                    auto c=layers.constScanLine(y)+4*x;
                    if(c[0]==105 && c[1]==227 && c[2]==0 && c[3]==68) ++count;
                }
                if(count>=4) { lift=2.f*std::clamp((sole-y+12)/10.f,0.f,1.f);break; }
            }
        }
    }
    // Small Mario's idle mesh ends above the low point of a running
    // stride. A full two-row correction leaves daylight below both boots.
    if(illustrated && playerValid && player.height()<=32) {
        lift*=.375f;
        // Only the low part of a stride needs more clearance. Keep some
        // compression into the lip and leave the airborne poses alone.
        // The polygon bound is inclusive and can extend past visible ink.
        const int sole=caster.bottom();
        if(area==1 && stepRows==192 && sceneStride==256 && wipeTop==192 &&
           !caster.isEmpty() && caster==player.adjusted(2,4,-2,-2) &&
           sole>=2 && sole<192 && caster.left()>=0 && caster.right()<256 &&
           !spot.action && !powers.foreground.intersects(player)) {
            for(int depth : {3,2}) {
                if(sole<depth) continue;
                const auto *row=layers.constScanLine(sole-depth);
                // The repeating bank has one brighter texel in every
                // 64 columns. Crossing that highlight must not toggle
                // the correction for an otherwise continuous surface.
                int highlights=0;
                bool flat=true;
                for(int x=caster.left();x<=caster.right();++x) {
                    const auto *p=row+4*x;
                    if(p[3]==68 && p[0]==138 && p[1]==235 && p[2]==0 && ++highlights==1)
                        continue;
                    if(p[3]!=68 || p[0]!=105 || p[1]!=227 || p[2]!=0) {
                        flat=false;
                        break;
                    }
                }
                if(flat && caster.width()-highlights>=4) {
                    turfDepth=depth;
                    break;
                }
            }
        }
    }
    // Keep provenance in the reference only. Normalize source alpha for
    // color comparisons, without bringing a polygon into the scaler.
    auto input=reference.convertToFormat(QImage::Format_RGB32);
    if(illustrated) powers.restore(input,layers,scores.itemsReady());
    if(area==1 || (illustrated && shared(area) && wipeTop==192 && stepRows==192 && sceneStride==256))
        garden.prepare(input,layers,area,scroll,vertical,distant,drop,opening?sceneStride:256,{sceneX,sceneY});
    coinTiles.glow=glowLight && illustrated && wipeTop==192;
    if(garden.rows[0]==192)
        coinTiles.prepare(input,layers,garden.planes[0],QPoint(scroll+48,vertical),illustrated);
    if(illustrated) counters.prepare(input,layers);
    if(illustrated && wipeTop==192) scores.prepare(input,layers,actors);
    scaleScene(input);
#ifdef SINGLEDECK_NATIVE
    if(litPlanes) {
        // Coins alternate between a broad silhouette and a narrow edge.
        // Rebuild the revealed part of the background, keeping the original
        // BG2 ownership for the coin clip, material passes and depth tests.
        QImage exposed=layers;
        for(const auto &box:coinTiles.restoredCells()) {
            for(int y=box.top();y<=box.bottom();++y) {
                auto *tags=exposed.scanLine(y);
                auto *near=reinterpret_cast<const QRgb*>(garden.planes[0].constScanLine(y));
                auto *far=bonusCave ? nullptr :
                    reinterpret_cast<const QRgb*>(garden.planes[1].constScanLine(y));
                for(int x=box.left();x<=box.right();++x)
                    tags[4*x+3]=far && near[x]!=far[x] ? 72 : 66;
            }
        }
        if(caveBackdropReady && stepRows==192 && sceneStride==256) {
            terrain.prepare();
            terrain.edges({scroll+48,vertical},[&](int x,int y) {
                auto &tag=exposed.scanLine(y)[4*x+3];
                if(tag==68)
                    tag=!bonusCave && garden.planes[0].pixel(x,y)!=garden.planes[1].pixel(x,y) ? 72 : 66;
            });
        }
        sd::sceneryLight(art,exposed,garden.planes[0],garden.planes[1],area,
                         {distant,caveY},bonusOrigin);
    }
#endif
    if(shared(area)) {
        const bool dusk=illustrated && duskReady();
        air17::polish(art,layers,dusk ? &garden.planes[1] : nullptr);
        if(illustrated && starWall::room(area) && onBottom && wipeTop==192 &&
           garden.rows[0]==192 && stepRows==192 && sceneStride==256) {
            starWall::paint(art,layers,garden.planes[0]);
            bonusBlocks.paint(art,layers,QPoint(scroll+48,vertical));
        }
        if(illustrated) winter28::paint(area,art,layers);
        if(illustrated) ash31::sky(area,art,layers);
        if(illustrated && (area==7151 || area==7221)) torch32::bubble(art,layers);
        if(desert23::exterior(area)) desert23::paint(art,layers);
        if(illustrated && forest27::exterior(area))
            forest27::paint(art,layers,forestPrevious,forestShade);
        QPoint camera(scroll+48,vertical);
        regional.paint(art,layers,camera,illustrated);
        if(dusk && stepRows==192 && sceneStride==256)
            regional.house.paint(art,layers,camera);
        if(illustrated && garden.rows[0]==192)
            regional.points.paint(art,layers,garden.planes[0],camera);
        mushrooms.paint(art,layers,camera);
        tower.paint(art,layers,camera);
        skySteps.paint(art,layers,camera);
    }
    QRect capSky;
    if(area==7) {
        sky14::polish(art,layers,vertical);
        if(illustrated && garden.rows[0]==192 && garden.rows[1]==192 && wipeTop==192) {
            const auto &far=garden.planes[1];
            int phase=far86::phase(far);
            const QImage *under=nullptr;
            if(phase>=0) {
                static const QImage band=far86::build(far,phase);
                under=&band;
            }
            const QImage sky=phase>=0 ? skyClouds.frame(garden.planes[0],far) : QImage{};
            const bool painted=hill85::paint(art,layers,garden.planes[0],far,scroll+48,under,phase,sky);
            // At this finish the cap is above the first hill row (32).
            // Restore its sky from the same scrolling cloud image.
            if(painted && stepRows==192 && !sky.isNull()) {
                capSky=finish50::cap(layers,area,sceneX,sceneY,sceneStride);
                if(!capSky.isEmpty()) {
                    QPainter painter(&art);
                    painter.drawImage(capSky,sky,capSky);
                }
            }
        }
        mushrooms.paint(art,layers,QPoint(scroll+48,vertical),
                        garden.rows[0]==192 && wipeTop==192 ? &garden.planes[0] : nullptr);
    }
    if(area==171) {
        tower15::background(art,layers);
        tower.paint(art,layers,QPoint(scroll+48,vertical));
    }
    float castlePhase=0;
    const bool skyReady=illustrated && garden.rows[0]==192 && garden.rows[1]==192 &&
                        sceneStride==256 && stepRows==192;
    const bool daylight=(skyReady && area==1 && vertical==304) || opening || clearZoom || panorama.climb;
    const bool exitDay=skyReady && area==5 && vertical==64 && wipeTop==192;
    if((exitDay || (daylight && !cloud.isNull())) && wipeTop==192)
        capSky=finish50::cap(layers,area,sceneX,sceneY,sceneStride);
    if(exitDay && !exitSky.paint(art,layers,garden.planes[0],garden.planes[1],panorama.reg[3],capSky))
        capSky={};
    if(daylight) {
        panorama.advance(opening ? 0 : clearZoom ? 3956 : scroll,distant);
        panorama.clouds(art,layers,cloud,capSky,skyDrop);
#ifdef SINGLEDECK_NATIVE
        // Where the current coin face draws narrower than the raw cel,
        // replace the exposed source backdrop with the moving ridge.
        auto restored=garden.replacedPlants.united(coinTiles.restoredCells());
        if(complete && sceneStride==256 && wipeTop==192) {
            if(terrain.hasMeadow()) {
                terrain.prepare();
                useMeadow=!terrain.empty();
                if(useMeadow) restored+=terrain.cutouts({scroll+48,vertical});
            } else {
                useMeadow=!meadowSurface.empty();
                if(useMeadow) restored+=meadowSurface.cutouts({scroll+48,vertical});
            }
        }
#else
        const auto &restored=garden.replacedPlants;
#endif
        castlePhase=panorama.ridges(art,layers,garden.planes[0],garden.planes[1],distant,garden.palace,restored,distanceLight,drop,skyDrop);
    } else panorama.valid=false;
    garden.paint(art,layers,castlePhase);
    replaceTiles();
    if(illustrated && !powers.samples.isEmpty()) { QPainter p(&art); powers.paint(p,layers,false); }
#ifdef SINGLEDECK_NATIVE
    coinTiles.paint(art,illustrated);
#else
    coinTiles.paint(art,illustrated,caveBackdropReady ? &caveBackdrop : nullptr);
#endif
    if(illustrated && stepRows==192 && finish50::lookup(area))
        finish50::paint(art,scores.finishLayers(layers),area,sceneX,sceneY,sceneStride,facade,reference,capSky);
    if(illustrated) counters.paint(art,wipeTop==192 ? &reference : nullptr);
    if(illustrated && wipeTop==192)
        scores.paint(art,layers,reference,powers);
}

static int face(uint32_t hash) {
    switch(hash) {
    // A02_1 rotates the same four poses in blue.
    case 0xc1b51986: return 0;
    case 0x7f5e5df3: return 12;
    case 0x0791c8e9: return 8;
    case 0xa56eda4b: return 4;
    case 0x5b9df506: return 0;
    case 0x5dc60a00: return 12;
    case 0x3f1c1c34: return 8;
    case 0x28b8574b: return 4;
    case 0xae46e347: return 16;
    case 0xfd59fdf5: return 25; // blue spent block
    case 0x9f4662a2: return 26; // amber staircase
    case 0xaef34b63: return 27; // pipe-room metal block
    case 0xa4557d2d: return 17;
    case 0x02dd97c7: return 18;
    case 0x17668421: return 19;
    case 0x2c19c3ce: return 20;
    case 0x5c448940: return 21;
    case 0x4f63939f: return 22;
    case 0x7bb1204a: return 23;
    case 0x66a824c3: return 24;
    default: return -1;
    }
}

// The animated DS question tiles have four distinct centers. Ignore corners
// where the transparent bevel reveals different pixels as the camera moves.
int Spawn::tileState(int x,int top) const {
    if(x<0 || x>240 || top<0 || top>176) return -1;
    uint32_t hash=2166136261u;
    for(int y=top+2;y<top+14;++y) {
        auto p=reference.constScanLine(y)+4*(x+2);
        for(int col=0;col<12;++col,p+=4)
            for(int k=0;k<3;++k) hash=(hash^p[k])*16777619u;
    }
    return face(hash);
}

// Identify rock from all four BG2 tile words, including flips and palette.
// The same predicate checks the central tile and the interpolation gutter.
static bool caveStone(int area,const uint16_t (&ids)[4]) {
    if(ids[1]!=ids[0]+((ids[0]&1024)?-1:1) ||
       ids[2]!=ids[0]+32 || ids[3]!=ids[1]+32) return false;
    const bool bonusCave=area==3 || area==6;
    if(area!=4 && !bonusCave) return false;
    if(bonusCave) {
        // A01_3 shows additional wall, slope, floor and ceiling
        // pieces on the pipe route. Brick and coin grids are separate.
        switch(ids[0]) {
        case 0x20cc: case 0x20ce: case 0x20d0: case 0x20d2:
        case 0x20d4: case 0x20d6: case 0x2100: case 0x2102:
        case 0x2114: case 0x2116: case 0x2118: case 0x211a:
        case 0x211c: case 0x211e: case 0x2180:
        case 0x30c0: case 0x30c2: case 0x30c4: case 0x30c6: case 0x30c8:
            return area==3;
        case 0x24cd: case 0x24cf: case 0x24d1: case 0x24d3:
        case 0x2142: case 0x20d8: case 0x20da: case 0x20dc: case 0x20de:
            return true;
        }
    } else switch(ids[0]) {
    // The sloped cells cross odd 8px boundaries. Mirrored rows
    // count backwards, even when the first tile ID is even.
    case 0x2142: case 0x2543: // pale-only slope and mirror
    case 0x211e: case 0x2182: case 0x21c6: case 0x2583:
    case 0x254e: case 0x258e:
    case 0x210c: case 0x210e: case 0x2110: case 0x2112:
    case 0x2114: case 0x2116: case 0x2118: case 0x211a:
    case 0x211c: case 0x2140: case 0x2154: case 0x2156:
    case 0x2158: case 0x215a: case 0x215c: case 0x215e:
    case 0x2188: case 0x21c8: case 0x250d: case 0x250f:
    case 0x2511: case 0x2513: case 0x3100: case 0x3102:
    case 0x3104: case 0x3106: case 0x3108: case 0x310a:
        return true;
    }
    return false;
}

// Read the four 8x8 BG2 tiles before the engine interleaves sprites.
// This 512x512 map wraps. A clipped face and one under a passing OBJ
// have the same identity as the full block, including its live animation.
void Spawn::tiles(unsigned line,int x,int y,const uint8_t *vram,unsigned mask,
                  unsigned base,unsigned map,const uint16_t *palette) {
    if(!loadedArea || line>=192 || mask!=0x7ffff || x<0 || y<0) return;
    tileFeed=true;
    ForegroundRow foreground(vram,mask,base,palette);
    for(int left=x&~15;left<x+256;left+=16) {
        int top=y&~15;
        uint16_t ids[4];
        for(int t=0;t<4;t++) {
            unsigned row=(top/8+t/2)&63, col=(left/8+t%2)&63;
            ids[t]=qFromLittleEndian<quint16>(vram+((map+2*(64*row+col))&mask));
        }
        if (shared(loadedArea)) {
            skySteps.observe(left,top,ids,vram,mask,base,palette);
            if(starWall::room(loadedArea)) bonusBlocks.observe(left,top,foreground.signature(ids));
            auto kind=regional.observe(left,top,ids,foreground,loadedArea);
            if(kind==RegionalTerrain::None) tower.observeArena(left,top,ids,foreground);
            if(kind==RegionalTerrain::Tower) tower.observe(left,top,ids,vram,mask,base,palette);
            if(kind==RegionalTerrain::Cap) mushrooms.observe(left,top,ids,vram,mask,base,palette);
            if(kind==RegionalTerrain::Cave && !caveRock.isNull()) rocks.append({left,top});
        }
        if (loadedArea == 171) tower.observe(left,top,ids,vram,mask,base,palette);
        if (loadedArea == 7) mushrooms.observe(left,top,ids,vram,mask,base,palette);
#ifdef SINGLEDECK_NATIVE
        if (loadedArea == 1) {
            if(terrain.hasMeadow()) terrain.observeMeadow({left,top},ids,vram,base,map,mask);
            else meadowSurface.observe(left,top,ids);
        }
#endif
        if ((loadedArea == 5 || loadedArea == 7 || shared(loadedArea)) && !wii.isNull())
            grassMaterial.observe(left, top, ids, foreground);
        coinTiles.observe(left,top,ids,vram,mask,base,palette);
        uint32_t hash=2166136261u;
        bool solid=true;
        for(int j=2;j<14 && solid;++j) for(int i=2;i<14;++i) {
            unsigned id=ids[2*(j/8)+i/8];
            int u=(i&7)^((id&1024)?7:0),v=(j&7)^((id&2048)?7:0);
            auto index=vram[(base+64*(id&1023)+8*v+u)&mask];
            if(!index) {solid=false;break;}
            unsigned rgb=palette[(id>>12)*256+index];
            for(int channel=0;channel<15;channel+=5) {
                unsigned val=(rgb>>channel)&31;
                hash=(hash^((val<<3)|(val>>3)))*16777619u;
            }
        }
        int state=solid?face(hash):-1;
        if(state>=17 && state<=24 && !wiiBricks && brickPoses[state-17].isNull()) {
            QImage tile(16,16,QImage::Format_RGB32);
            for(int j=0;j<16;++j) for(int i=0;i<16;++i) {
                unsigned id=ids[2*(j/8)+i/8];
                int u=(i&7)^((id&1024)?7:0),v=(j&7)^((id&2048)?7:0);
                auto index=vram[(base+64*(id&1023)+8*v+u)&mask];
                unsigned rgb=palette[(id>>12)*256+index];
                auto expand=[](int c){c&=31;return (c<<3)|(c>>2);};
                tile.setPixel(i,j,qRgb(expand(rgb),expand(rgb>>5),expand(rgb>>10)));
            }
            brickPoses[state-17]=masonry42::nativeFace(tile);
        }
        const bool blue=hash==0xc1b51986 || hash==0x7f5e5df3 ||
                        hash==0x0791c8e9 || hash==0xa56eda4b || (state>=21 && state<=25);
#ifdef SINGLEDECK_NATIVE
        auto stone=[this](const uint16_t (&words)[4]) {return caveStone(loadedArea,words);};
        if(stone(ids)) {
            rocks.append({left,top});
            if(!terrain.observeWii({left,top},loadedArea!=4,ids,vram,base,map,mask,stone))
                terrain.observe({left,top},vram,base,map,mask,palette,stone);
        }
#else
        if(!caveRock.isNull() && caveStone(loadedArea,ids))
            rocks.append({left,top});
#endif
        if(state>=0) blocks.append({QPoint(left,top),state,blue});
    }
}

// Regular 16x16 and double-size affine OBJ alternate over a strike.
// The object center identifies each face even on a simultaneous hit.
void Spawn::object(unsigned line,int x,const uint16_t *attr,const uint8_t *vram,unsigned mask,unsigned disp,int slot) {
    if(!loadedArea || !(disp&16) || line!=(attr[0]&255) || line>=192 ||
       ((attr[0]&0xff00)!=0x2000 && (attr[0]&0xff00)!=0x2300)) return;
    int half=(attr[0]&0x300)?16:8;
    int cx=x+half,cy=int(line)+half;
    unsigned base=(attr[2]&1023)<<(5+((disp>>20)&3));
    uint64_t hash=14695981039346656037ULL;
    for(unsigned i=0;i<256;i++) hash=(hash^vram[(base+i)&mask])*1099511628211ULL;
    int state=-1;
    switch(hash) {
    case 0x4582ae08585ededbULL: state=17;break;
    case 0x5ede78619f23d607ULL: state=16;break;
    case 0x1266fc49ab26ca8eULL: state=0;break;
    case 0x9f901ccdc834663cULL: state=12;break;
    case 0x26e685b14992061bULL: state=8;break;
    case 0x2c6244f3d7eef39cULL: state=4;break;
    }
    if(slot>=0 && state<0) return;
    movers.append({QPoint(cx,cy),state,false,half==8?16:0,slot});
}

void Spawn::blockScale(unsigned line,int x,const uint16_t *attr,const int16_t *matrix) {
    if(line!=(attr[0]&255) || movers.isEmpty() || !matrix || matrix[1] || matrix[2] ||
       matrix[0]!=matrix[3] || matrix[0]<196 || matrix[0]>256) return;
    auto &block=movers.last();
    if(block.world!=QPoint(x+16,int(line)+16) || block.state<0) return;
    // The affine sampler floors a signed 8.8 coordinate. Its valid
    // interval is [-8,8), including the extra negative edge at 1:1.
    block.side=1+2048/matrix[0]+2047/matrix[0];
#ifdef SINGLEDECK_NATIVE
    block.inverseScale=matrix[0];
#endif
}

#ifdef SINGLEDECK_NATIVE
bool Spawn::enableMovingBlockUnderlay(int slot) {
    if(loadedArea!=1 || movers.isEmpty()) return false;
    auto &block=movers.last();
    if(block.slot!=slot || block.side<16 || block.side>21 ||
       !reference.rect().contains(block.world) || block.state<0 || block.state>16)
        return false;
    // Remove the captured texture only for an eligible draw with a live replacement.
    if(block.state==16 ? used.isNull() : question.isNull()) return false;
    block.clean=true;
    return true;
}
#endif

void Spawn::replaceTiles() {
#ifdef SINGLEDECK_NATIVE
    if(useMeadow) {
        if(terrain.hasMeadow()) terrain.paint(art,layers,{scroll+48,vertical});
        else meadowSurface.paint(art,layers,{scroll+48,vertical});
    } else
#endif
    if(area==1) {
        grassland::paint(art,wii,layers,scroll,vertical);
        if(stepRows==192 && sceneStride==256 && wipeTop==192 && !wii.isNull())
            grassland::slopeEdges(art,layers,scroll,vertical);
    } else if (area == 5 || area == 7 || shared(area)) {
        grassMaterial.paint(art, layers, wii, scroll, vertical,shared(area));
    }
#ifdef SINGLEDECK_NATIVE
    if(caveBackdropReady && wipeTop==192 && stepRows==192 && sceneStride==256)
        terrain.paint(art,layers,{scroll+48,vertical});
#else
    if(area==4 || ((area==3 || area==6) && caveBackdropReady))
        mineral60::paint(art,layers,caveRelief,rocks,QPoint(scroll+48,vertical),
                         caveBackdropReady && wipeTop==192 ? &caveBackdrop : nullptr);
#endif
    // Keep the previously verified materials in the other cave rooms.
    if(shared(area)) for(const auto &origin:std::as_const(rocks)) {
        QPoint pos=origin-QPoint(scroll+48,vertical);
        for(int y=std::max(0,-pos.y()*4);y<std::min(64,(192-pos.y())*4);++y) {
            int sy=pos.y()*4+y, v=(origin.y()*4+y)&255;
            auto src=reinterpret_cast<const QRgb*>(caveRock.constScanLine(v<128?v:255-v));
            auto dst=reinterpret_cast<QRgb*>(art.scanLine(sy));
            auto tags=layers.constScanLine(sy/4);
            for(int x=std::max(0,-pos.x()*4);x<std::min(64,(256-pos.x())*4);++x) {
                int sx=pos.x()*4+x, u=(origin.x()*4+x)&511;
                QRgb c=dst[sx];
                if(tags[(sx/4)*4+3]!=68 || qBlue(c)<=qRed(c)) continue;
                int weight=std::clamp(qBlue(c)-qRed(c),0,32);
                int d=(qGray(src[u<256?u:511-u])-71)*weight/64;
                dst[sx]=qRgb(std::clamp(qRed(c)+d,0,255),std::clamp(qGreen(c)+d,0,255),
                             std::clamp(qBlue(c)+d,0,255));
            }
        }
    }
    QPainter p(&art);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const bool underground=area==3 || area==4 || area==6 || area==171;
#ifdef SINGLEDECK_NATIVE
    const bool useWiiCave=(area==3 || area==4 || area==6) && !blueBrick.isNull();
    const auto &stoneBrick=useWiiCave ? blueBrick : caveBrick;
    const auto &stoneQuestion=useWiiCave ? blueQuestion : caveQuestion;
    const auto &stoneUsed=useWiiCave ? blueUsed : caveUsed;
#else
    constexpr bool useWiiCave=false;
    const auto &stoneBrick=caveBrick, &stoneQuestion=caveQuestion, &stoneUsed=caveUsed;
#endif

    if(question.isNull()) return;
    QPoint camera(scroll+48,vertical);
    if(!tileFeed && !shared(area)) {
        for(int y=-(vertical&15);y<=176;y+=16) for(int x=-(scroll&15);x<=240;x+=16) {
            int state=tileState(x,y);
            if(state>=0) blocks.append({camera+QPoint(x,y),state});
        }
    }
    int current=-1;
    for(const auto &b:blocks) if(b.state<16) { current=b.state;break; }
    phaseAge=(current>=0 && current==phase)?std::min(12,phaseAge+1):0;
    phase=current;
    int frame=(phase-std::min(3,std::max(0,phaseAge-(phase==0?4:0))/2)+16)%16;
    // Use the actual tile grid, independent of sprite occlusion and
    // screen clipping. Only four amber neighbors form a closed joint.
    QSet<QPoint> stairs;
    for(const auto &b:std::as_const(blocks))
        if(b.state==26) stairs.insert(b.world);
    // Clip the replacement to visible background runs. A coin, enemy or
    // debris crossing a single pixel must never retire the entire face.
    for(const auto &b:std::as_const(blocks)) {
        // The 4x scene already contains the live DS tile, upscaled
        // with its neighbors before face substitution.
        const bool cavePose=useWiiCave && b.state>=21 && b.state<=24;
        if(b.state>=17 && b.state<=24 &&
           (nativeBricks || (!cavePose && !wiiBricks && brickPoses[b.state-17].isNull()))) continue;
        auto pos=b.world-camera;
        QRect region=QRect(pos,QSize(16,16)).intersected(layers.rect());
        QRegion visible;
        for(int y=region.top();y<=region.bottom();y++) {
            const auto *row=layers.constScanLine(y);
            int start=-1;
            for(int x=region.left();x<=region.right()+1;x++) {
                bool clear=x<=region.right() && (row[4*x+3]==68 ||
                    row[4*x+3]==66 || row[4*x+3]==72);
                if(clear && start<0) start=x;
                if(!clear && start>=0) {visible+=QRect(4*start,4*y,4*(x-start),4);start=-1;}
            }
        }
        if(visible.isEmpty()) continue;
        p.setClipRegion(visible);
        QRect dest(pos*4,QSize(64,64));
        if(b.state==27) {
            if(!steel.isNull()) p.drawImage(dest,steel);
        } else if(b.state==26) {
            int mask=0;
            for(int k=0;k<4;++k) {
                const QPoint h((k&1)?16:-16,0), v(0,(k&2)?16:-16);
                if(stairs.contains(b.world+h) && stairs.contains(b.world+v) &&
                   stairs.contains(b.world+h+v)) mask|=1<<k;
            }
            if(!steps[mask].isNull()) p.drawImage(dest,steps[mask]);
        } else if(b.state==25) {
            if(!stoneUsed.isNull()) p.drawImage(dest,stoneUsed);
        } else if(!cavePose && b.state>=17 && b.state<=24 && !brickPoses[b.state-17].isNull()) {
            p.drawImage(dest,brickPoses[b.state-17]);
        } else if(b.state>=21) {
            if(!stoneBrick.isNull()) p.drawImage(dest,stoneBrick,QRect(0,(b.state-21)*64,64,64));
        } else if(b.state>=17) {
            if(!brick.isNull()) p.drawImage(dest,brick,QRect(0,(b.state-17)*64,64,64));
        } else if(b.state==16) {
            if(!used.isNull()) p.drawImage(dest,used);
        } else {
            const auto &image=(underground || (shared(area) && b.blue))?stoneQuestion:question;
            p.drawImage(dest,image,QRect(0,(b.state==phase?frame:b.state)*120,120,120));
        }
    }
    p.setClipping(false);
    // Use the signed DS scale where available. A coin or another sprite
    // crossing the center column must not resize or cancel a recognized hit.
    for(const auto &m:std::as_const(movers)) {
        int cx=m.world.x(),cy=m.world.y();
        if(cx<0 || cx>=256 || cy<0 || cy>=192) continue;
        auto spriteAt=[&](int x,int y) {
            if(x<0 || x>=256 || y<0 || y>=192)return false;
            if(m.slot>=0) {
                if(blockOwners.constScanLine(y)[x]!=m.slot+1) return false;
#ifdef SINGLEDECK_NATIVE
                if(m.clean) return true;
#endif
            }
            int tag=layers.constScanLine(y)[4*x+3];
            return tag==80 || tag==16;
        };
        auto occupied=[&](int y){return spriteAt(cx,y);};
        if(!occupied(cy) && !(m.slot>=0 && m.side && m.state>=0)) continue;
        int top=cy,bottom=cy;
        while(top>cy-12 && occupied(top-1)) --top;
        while(bottom<cy+12 && occupied(bottom+1)) ++bottom;
        int side=bottom-top+1,state=m.state;
        if(m.side && state>=0) {
            side=m.side;top=cy-side/2;bottom=top+side-1;
        }
        if(side<16 || side>21) continue;
        bool blue=underground;
        QPoint origin;
        if(shared(area)) {
            // An OBJ hash identifies a pose, not a palette. Require a
            // unique predecessor in the same column and bounce interval.
            // Retain the original tile anchor through consecutive OBJ frames.
            if(state<0) continue;
            const Block *prior=nullptr;
            for(const auto &b:std::as_const(previous)) {
                QPoint delta=m.world+camera-b.world;
                if(std::abs(delta.x()-8)>1 || delta.y()<-4 || delta.y()>9) continue;
                if(prior) { prior=nullptr; break; }
                prior=&b;
            }
            if(!prior) continue;
            const int last=prior->state;
            if((state<16 && last>=16) ||
               (state==16 && last>16 && last!=25) ||
               (state==17 && (last<17 || last>24))) continue;
            blue=prior->blue;
            origin=prior->world;
        } else if(state<0) {
            for(const auto &b:std::as_const(previous)) {
                QPoint delta=m.world+camera-b.world;
                if(b.state<16 && std::abs(delta.x()-8)<=1 && delta.y()>=-4 && delta.y()<=9)
                    state=phase>=0?phase:b.state;
            }
        }
        if(state<0) continue;
        QRect box(4*(cx-side/2),top*4,4*side,4*side);
        QRectF target=box;
#ifdef SINGLEDECK_NATIVE
        if(m.clean) {
            // Draw the continuous affine size inside the DS owner mask.
            // Integer owner runs govern occlusion, not the face dimensions.
            const qreal size=16384.0/m.inverseScale;
            target=QRectF(cx*4-size/2,cy*4-size/2,size,size);
        }
#endif
        QRegion coverage;
        for(int y=top;y<=bottom;y++) {
            int first=-1;
            for(int x=std::max(0,box.left()/4);x<=std::min(256,box.right()/4+1);x++) {
                bool hit=x<256 && x<=box.right()/4 && spriteAt(x,y);
                if(hit && first<0) first=x;
                if(!hit && first>=0) {coverage+=QRect(first*4,y*4,(x-first)*4,4);first=-1;}
            }
        }
        if(m.slot>=0 && coverage.isEmpty()) continue;
        if(m.slot>=0 && state!=17) ++movingBlocksDrawn;
        p.setClipRegion(coverage);
        if(state==17) {
            // Keep the native bounce and its scale. Continue recording
            // the predecessor below for consecutive moving OBJ frames.
            if(!nativeBricks) {
                const auto &pose=brickPoses[blue?4:0];
                if(blue && useWiiCave) p.drawImage(box,stoneBrick,QRect(0,0,64,64));
                else if(!pose.isNull()) p.drawImage(box,pose);
                else if(wiiBricks) p.drawImage(box,blue?stoneBrick:brick,QRect(0,0,64,64));
                // A save loaded mid-strike may lack its resting tile.
                // Leave the live DS sprite in place until it is known.
            }
        } else if(state==16) {
            const auto &spent=blue?stoneUsed:used;
            if(!spent.isNull()) p.drawImage(target,spent);
        } else {
            const auto &faceArt=blue?stoneQuestion:question;
            const int pose=shared(area) && state!=phase ? state : (phase<0?state:frame);
            p.drawImage(target,faceArt,QRectF(0,pose*120,120,120));
            int wx=cx+camera.x()-8,wy=(cy+camera.y())&~15;
            if(cy+camera.y()-wy>10) wy+=16;
            if(!shared(area)) blocks.append({QPoint(wx,wy),state});
        }
        if(shared(area)) {
            blocks.append({origin,state,blue});
        }
    }
}

// Project onto the nearest confirmed receiver below a visible actor. Keep
// this in DS units so the footprint is stable at fractional output scales.
void Spawn::contact(float center,float foot,float radius,bool playerSpot) {
    const int x=int(std::floor(center)), sole=qRound(foot);
    if(x<0 || x>=256 || sole<0 || sole>=192 || wipeTop!=192 ||
       (stepRows==192 && sceneStride!=256)) return;
    const QPoint camera(scroll+48,vertical);
    enum Receiver { None,Grass,Stone,Block,Pipe };
    const bool ramps=area==1 && stepRows==192 && sceneStride==256 && !wii.isNull();
    auto ramp=[&](int u) {
        return ramps ? grassland::rampLip(layers,u,camera.x()+u,vertical) : grassland::RampLip{};
    };
    auto surface=[&](int u,int y) {
        if(u<0 || u>=256 || y<1 || y>=191) return None;
        if(area==1 && pipeSurfaces.rimTop(u,y)) return Pipe;
        const uchar *c=layers.constScanLine(y)+4*u;
        if(c[3]!=68) return None;
        // Use the same exposed boundary as the antialiased turf. The
        // lighter texels below the lip are not additional ground planes.
        if(const int top=ramp(u).y; top && y>=top) return y==top ? Grass : None;
        if((area==1 || meadowDay()) && !c[2] &&
           ((c[0]==105 && c[1]==227) || (c[0]==138 && c[1]==235))) return Grass;
        const QPoint world=camera+QPoint(u,y);
        if(!(world.y()&15)) {
            bool found=false;
            for(const auto &tile:std::as_const(blocks)) {
                if(unsigned(world.x()-tile.world.x())>=16) continue;
                if(tile.world.y()==world.y()-16) return None; // covered stair tread
                if(tile.world.y()==world.y()) found=true;
            }
            if(found) return Block;
        }
        // A visible pale rim is required. Interior stone or a sprite
        // cutting into the face must not invent a shelf halfway down.
        if(area==4 && c[1]>=121) {
            auto above=layers.constScanLine(y-1)[4*u+3];
            if(above==66 || above==72) {
                QPoint tile(world.x()&~15,world.y()&~15);
                if(rocks.contains(tile)) return Stone;
            }
        }
        return None;
    };
    const int reach=playerSpot ? 40 : 24;
    for(int y=std::max(1,sole-(playerSpot?5:3));y<std::min(191,sole+reach);++y) {
        auto type=surface(x,y);
        if(type==None) continue;
        const float gap=std::clamp((y-foot-1.f)/(reach-1),0.f,1.f);
        const float fade=(1-gap)*(1-gap);
        const bool daylightFoot=type==Grass && !playerSpot && meadowDay() &&
            !caster.isEmpty() && shadowX==center && caster.bottom()==sole;
        const float width=(daylightFoot ? 11.5f : radius)*(1.f+.30f*gap);
        if(type==Pipe) {
            if(rimCount<8) rimShade[rimCount++]={center,float(y),width,fade};
            return;
        }
        const float height=daylightFoot ? 4.f+gap : playerSpot ? 3.25f+1.5f*gap : 2.5f+gap;
        auto shadeColumn=[&](int u,int v) {
            const auto lip=type==Grass ? ramp(u) : grassland::RampLip{};
            const bool diagonal=lip.y==v;
            for(int j=diagonal?-2:0;j<4*height+(diagonal?2:0) && 4*v+j<768;++j) {
                if(j>=0 && layers.constScanLine(v+j/4)[4*u+3]!=68) break;
                auto row=reinterpret_cast<QRgb*>(art.scanLine(4*v+j));
                for(int i=0;i<4;++i) {
                    const float offset=diagonal ? .5f*lip.edge(i) : 0.f;
                    const float coverage=diagonal ? .25f*lip.coverage(i,j) : 1.f;
                    if(!coverage) continue;
                    const float dy=std::max(0.f,j+.5f-offset)/(4*height);
                    float dx=(u+(i+.5f)*.25f-center)/width;
                    float f=std::max(0.f,1.f-dx*dx-dy*dy);
                    float dim=fade*f*f*(.25f+.23f*f*f);
                    if(playerSpot || daylightFoot) {
                        // Feather the spot on the receiving side of the lip.
                        // A small dark core holds the shoe at ground level.
                        float vdist=1.3f*dy-.26f;
                        float r2=dx*dx+vdist*vdist;
                        float soft=std::max(0.f,1.f-r2);
                        float core=std::max(0.f,1.f-2.4f*r2);
#ifdef SINGLEDECK_NATIVE
                        dim=fade*(.18f*soft*soft+.105f*core*core*(1.f-gap));
#else
                        dim=fade*(.30f*soft*soft+.16f*core*core*(1.f-gap));
#endif
                    }
                    dim*=coverage;
                    auto &c=row[4*u+i];
                    c=qRgb(qRound(qRed(c)*(1.f-dim)),qRound(qGreen(c)*(1.f-.96f*dim)),
                           qRound(qBlue(c)*(1.f-.82f*dim)));
                }
            }
        };
        shadeColumn(x,y);
        // Walk outwards along connected ground. A cliff, riser or gap
        // ends this side of the footprint, even if another ledge is close.
        for(int direction : {-1,1}) {
            int v=y;
            for(int u=x+direction;u>=0 && u<256 && std::abs(u-x)<=int(width)+1;u+=direction) {
                if(surface(u,v)!=type) {
                    if(type!=Grass && type!=Stone) break;
                    if(surface(u,v-1)==type) --v;
                    else if(surface(u,v+1)==type) ++v;
                    else break;
                }
                shadeColumn(u,v);
            }
        }
        return;
    }
}
