#pragma once
#include <QImage>
#include <QVector4D>
#include "spawn.h"
#include "goomba_frames.h"
#include "model.h"
#include "map_hud53.h"
#include <array>
#include <cstdint>

// The CPU atlas supplies DS coverage masks and the software fallback.
struct ActorPack {
    QImage atlas{2048,1792,QImage::Format_RGBA8888_Premultiplied};
    QImage map{256,384,QImage::Format_RGBA8888};
    // First 192 rows identify the pose. The next 192 hold the layer behind it.
    bool layered = false;
    bool maskOnly = false;
    void coverage(unsigned line, unsigned x, uint32_t rgb6, unsigned brightness, unsigned foreground3D);
    void underlay(unsigned line, unsigned x, uint32_t color);
    bool visible = false;
    bool load(const QString &directory, QString &error, bool wiiAnimations = false, bool wiiKoopas = false);
    void beginFrame();
    void row(unsigned line, unsigned slot, int x, const uint16_t *attr, const uint8_t *vram,
             unsigned mask, unsigned disp, uint16_t *out);
    void koopaRow(unsigned line, unsigned slot, int x, const uint16_t *attr, const uint8_t *vram,
                  unsigned mask, unsigned disp, const uint16_t *palette, uint16_t *out);
    static constexpr unsigned koopaPhases=19, koopaPoses=2*koopaPhases;
    static QPoint koopaOrigin(unsigned pose) { return {(int(pose)%16)*128,1024+(int(pose)/16)*256}; }
    std::array<unsigned,koopaPoses> koopaRevision{};
    static constexpr unsigned koopaBase=17;
    static constexpr unsigned shellBase=koopaBase+koopaPoses, shellAngles=4, shellFrame=40;
    void shellRow(unsigned line,int x,const uint16_t *attr,const uint8_t *vram,
                  unsigned mask,unsigned disp,const uint16_t *colors,uint16_t *out);
    void miniRow(unsigned line,int x,const uint16_t *attr,const uint8_t *vram,
                 unsigned mask,unsigned disp,const uint16_t *colors,const int16_t *matrix,uint16_t *out);
    void affineShell(unsigned line,int x,const uint16_t *attr,const uint8_t *vram,
                     unsigned mask,unsigned disp,const uint16_t *colors,const int16_t *matrix,uint16_t *out);
    std::array<QVector4D,32> shellMatrices{};
    int matrixCount=0;
    float shellTrim[2*shellAngles]{};
    static constexpr unsigned revivalBase=shellBase+2*shellAngles, revivalCount=12;
    void revivalRow(unsigned line,int x,unsigned width,unsigned height,const uint16_t *attr,
                    const uint8_t *vram,unsigned mask,unsigned disp,const uint16_t *colors,uint16_t *out);
    struct Pose {
        LiveMesh mesh;
        QRect target;
        bool active=false;
    };
    static constexpr unsigned mushroomBase=revivalBase+revivalCount, turtleBase=mushroomBase+180;
    static constexpr unsigned turnBase=turtleBase+80;
    std::array<Pose,turnBase+2> poses;
    bool liveMeshes=false;
    qint64 atlasIdentity=0;
    Spawn spawn;
    void groundContacts();
    int interaction(float x,float y,float facing,int form,int previous,int* scroll) const;
    int heldIndex(float x,float foot,bool tall) const;
    MapHud53 mapHud;
    bool usesDetailedWalk() const { return detailedWalk; }
    bool usesDSKoopas() const { return nativeKoopa; }
    bool smoothWalk = false;
private:
    GoombaFrames goombaFrames;
    struct Stride {
        int x,y;
        unsigned pose,family,ticks,frame;
        bool claimed;
        bool musicFlip=false;
    };
    Stride strides[128]{},lastStrides[128]{};
    uint16_t strideMask[260][32][32]{};
    bool mushroomStride=false,turtleStride=false;
    bool loadStride(const QString &,bool,QPainter &);
    void strideRow(unsigned,int,unsigned,unsigned,unsigned,unsigned,bool,bool,uint16_t *);
    bool nativeKoopa=false, shellsReady=false, revivalReady=false;
    uint16_t revivalMask[revivalCount][32][32]{};
    uint16_t shellMask[2*shellAngles][16][16]{};
    uint16_t flippedMask[2*shellAngles][16][16]{};
    QList<QPoint> shellFeet;
    std::array<QPoint,128> koopaFeet{};
    struct KoopaFrame {
        std::array<uint16_t,256> palette{};
        uint16_t mask[32][16]{};
    };
    std::array<KoopaFrame,koopaPoses> nativeKoopas;
    void prepareKoopa(unsigned pose,const uint8_t *vram,unsigned base,unsigned mask,const uint16_t *palette);
    // The fixed 16 walk cels and three pivots keep their original slots.
    // Two additional poses per walk cel occupy four rows below the shells.
    static constexpr unsigned stepBase=48, stepCount=64, beatCount=14;
    bool detailedWalk=false, rhythm=false;
    uint16_t koopaMask[stepBase+stepCount+beatCount][32][16]{};
    unsigned koopaStep(unsigned slot,int x,int y,unsigned pose,bool flip);
    struct Walk {
        int x = 0, y = 0;
        unsigned pose = 0, ticks = 0;
        bool claimed = false;
    };
    Walk previous[128]{}, current[128]{};
    unsigned walkPose(unsigned slot, int x, int y, unsigned pose);

    uint16_t covered[19][32][32]{};
    uint16_t native[19][32][32]{};
};
