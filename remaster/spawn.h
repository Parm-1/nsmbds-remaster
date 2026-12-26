#pragma once
#include "garden.h"
#include "power65.h"
#include "panorama61.h"
#include "cloud88.h"
#include "exit_sky.h"
#include "finish50.h"
#include "counters40.h"
#include "floating46.h"
#include "regional17.h"
#include "bonus_blocks.h"
#include "sky_steps20b.h"
#include "course_index.h"
#include "mushroom14.h"
#include "tower15.h"
#include "grass13.h"
#include "pipes12.h"
#include "coins12.h"
#ifdef SINGLEDECK_NATIVE
#include "meadow_surface.h"
#include "terrain_faces.h"
#endif
#include <QImage>
#include <QVector4D>
#include <QList>
#include <QThreadPool>
#include <array>
#include <cstdint>

// A2DE campaign rooms. Preserve the live pre-polygon scene, including
// animated tiles and counters, and keep native 3D samples in the GL pass.
struct Spawn {
    QImage reference{256,192,QImage::Format_RGBA8888};
    QImage art{1024,768,QImage::Format_RGB32};
    QImage flyingFace;
    QByteArray blockFaceLayers() const;
    PowerItems powers;
    void blockScale(unsigned line,int x,const uint16_t *attr,const int16_t *matrix);
    float opacity=0;
    int scroll=0, distant=0, caveY=0;
    QImage caveBackdrop;
    std::array<QPoint,192> bonusOrigin;
    bool caveBackdropReady=false;
    bool hasCaveBackdrop() const {
        return caveBackdropReady;
    }
    void load(const QString &path);
    void indexCartridge(QByteArrayView rom) {
        garden.layout.load(courseIndex.load(rom) ? rom : QByteArrayView{});
    }
    void begin(const uint8_t *ram,size_t size);
    void gradeNativeDaylight();
    void beginCourse(int current);
    void finishCourse(int current,bool illustrated,const QImage *actors=nullptr);
    int loadedArea=0;
    bool sharedCourse() const { return shared(loadedArea); }
    bool onBottom=false;
    void polygon(unsigned texture,unsigned palette,unsigned attr,int l,int t,int r,int b);
    // A full-width wipe may cover true black cave pixels with identical
    // black. Let the DS depth test resolve any actor it reaches.
    bool underWipe(unsigned top,int height=32) const {
        return wipeTop<192 && int(top<192?top:0)+height>wipeTop;
    }
    bool nativeBricks=qEnvironmentVariableIsSet("SINGLEDECK_NATIVE_BRICKS");
    bool wiiBricks=qEnvironmentVariableIsSet("SINGLEDECK_WII_BRICKS");
    QImage brickPoses[8];
    bool contactLight=!qEnvironmentVariableIsSet("SINGLEDECK_NO_CONTACTS");
    bool distanceLight=!qEnvironmentVariableIsSet("SINGLEDECK_NO_AIR");
    bool glowLight=!qEnvironmentVariableIsSet("SINGLEDECK_NO_GLOW");
    QVector4D rimShade[8];
    int rimCount=0;
    QRect caster;
    float shadowX=0;
    // The mesh and polygon callbacks describe the same pending DS batch.
    struct Spot {
        float x=0, sole=0, radius=0, bodyX=0, bodyY=0, facing=0;
        int action=0;
    } spot;
    QVector4D carriedShell;
    void playerContact(Spot value) { next.spot=value; }
    void contact(float center,float foot,float radius,bool playerSpot=false);
    QRect player;
    float lift=0;
    int turfDepth=0;
    // The A01_1 opening zoom is centered on (144,400) in course
    // space. Check the whole transform before widening the stride range.
    bool openingZoom() const {
        return loadedArea==1 && sceneStride>=136 && sceneStride<256 &&
               sceneX==144*256-96*sceneStride && sceneY==400*256-96*sceneStride;
    }
    int sceneStride=0, stepRows=0, sceneX=0, sceneY=0;
    void captureStep(unsigned line,int a,int b,int c,int d,int x,int y) {
        if(!line) { sceneStride=a; sceneX=x; sceneY=y; }
        if(line==unsigned(stepRows) && !b && !c && a==d && a==sceneStride &&
           (a>=160 || openingZoom()) && a<=256 && x==sceneX && y==sceneY+int(line)*a) ++stepRows;
    }
    void scan(unsigned line,unsigned disp,unsigned brightness,const uint16_t *cnt,
              const uint16_t *x,const uint16_t *y,const uint8_t *layer,const uint32_t *rgb,
              const int32_t *rx,const int32_t *ry);
    // Native scanlines can identify which slot won at each pixel.
    QImage blockOwners;
    int movingBlocksDrawn=0;
#ifdef SINGLEDECK_NATIVE
    bool enableMovingBlockUnderlay(int slot);
    void setTerrainDetail(bool on) { terrain.highDetail=on; }
    QRect terrainDetail() const {
        if(wipeTop!=192 || stepRows!=192 || sceneStride!=256 || !terrain.hasDetail())
            return {};
        if(caveBackdropReady) return {0,0,256,192};
        if(useMeadow && terrain.hasMeadow()) return terrain.bounds({scroll+48,vertical});
        return {};
    }
    void paintTerrainDetail(QImage &ink,QPoint origin) const {
        terrain.detail(ink,art,layers,{scroll+48,vertical},origin);
    }
#endif
    void object(unsigned line,int x,const uint16_t *attr,const uint8_t *vram,unsigned mask,unsigned disp,int slot=-1);
    void tiles(unsigned line,int x,int y,const uint8_t *vram,unsigned mask,
               unsigned base,unsigned map,const uint16_t *palette);
    void finish(const uint8_t *ram, size_t size, bool illustrated, const QImage *actors=nullptr);
    int area=0;
    const QImage &layerImage() const { return layers; }
    bool pipeAt(int x,int y) const { return pipeSurfaces.contains(x,y); }
    bool duskReady() const {
        return wipeTop==192 && garden.rows[1]==192 && !HauntedHouse::anchor(area).isNull();
    }
    bool ashBackdrop() const { return ash31::exterior(area); }
    Garden garden;
#ifdef SINGLEDECK_NATIVE
    float skyRampOrigin() const { return 83.f+panorama.climb.farPixels*.25f; }
#endif
    bool meadowDay() const {
        return wipeTop==192 && stepRows==192 && sceneStride==256 &&
               garden.layout.find(area) && area!=191;
    }
    CourseCounters counters;
    FloatingScores scores;
    QRect awardBounds() {
        if(rows!=192 || wipeTop!=192 || !loadedArea) return {};
        return scores.requested(reference).united(scores.requestItems(powers.request()));
    }
    unsigned inkSource() const { return scores.source() ? scores.source() : counters.source(); }
    CoinTiles coinTiles;
private:
    struct Batch {
        Spot spot;
        QRect bounds,body,lowest;
        unsigned parts=0,contactParts=0;
        bool other=false;
    } next;
    // Ordinary A-H course files have an encoded ID. The original rooms
    // and A07_1 retain their individually tuned composition paths.
    static bool shared(int id) { return id>=100 && id<8100 && id!=171; }
    RegionalTerrain regional;
    BonusBlocks bonusBlocks;
    SkySteps skySteps;
    CourseIndex courseIndex;
    finish50::Facade facade;
    PipeSurfaces pipeSurfaces;
    GrassMaterial grassMaterial;
    MushroomCaps mushrooms;
    TowerStone tower;
    int wipeTop=192, pendingWipe=192;
    int rows=0;
    Panorama61 panorama;
    Cloud88 skyClouds;
    ExitSky exitSky;
    QList<QPoint> rocks;
#ifdef SINGLEDECK_NATIVE
    sd::MeadowSurface meadowSurface;
    sd::TerrainFaces terrain;
    QImage blueBrick,blueQuestion,blueUsed;
    bool useMeadow = false;
#endif
    QImage caveRock,caveInterior,caveRelief,caveBrick,caveQuestion,caveUsed,steel;
    std::array<QImage,16> steps;
    QImage cloud,question,used,wii,brick;
    bool playerValid=false;
    int vertical=0;
    int phase=-1, phaseAge=0;
    struct Block {
        QPoint world;
        int state;
        bool blue=false;
        int side=0,slot=-1;
#ifdef SINGLEDECK_NATIVE
        int inverseScale=256;
        bool clean=false;
#endif
    };
    QList<Block> blocks,previous,movers;
    bool tileFeed=false;
    QImage forestPrevious, forestShade;
    QImage layers{256,192,QImage::Format_RGBA8888};
    int tileState(int x,int y) const;
    QThreadPool scenePool;
    void scaleScene(const QImage &input);
    void replaceTiles();
};
