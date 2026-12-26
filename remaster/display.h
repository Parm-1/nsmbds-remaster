#pragma once
#include "torch32.h"
#include "map_foliage.h"
#include "display_color.h"
#include "actors.h"
#include "live_enemies.h"
#include "backend.h"
#include "video.h"
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QPainter>

// This widget owns its program and VAO. Only the color texture crosses
// contexts. All calls, including the backend's fence handoff, use the GUI
// thread.
class GameDisplay : public QOpenGLWidget {
  Backend &core;
  QOpenGLShaderProgram program;
  QOpenGLVertexArrayObject vertices;
  bool usable = false;
  bool hudAllocated = false;
  GLuint mapInk=0;
  qint64 mapKey=0;
  void bindMap(QOpenGLExtraFunctions *g,const MapHud53 &map) {
    g->glActiveTexture(GL_TEXTURE7);
    g->glBindTexture(GL_TEXTURE_2D,map.source);
    g->glActiveTexture(GL_TEXTURE9);
    if(!mapInk) {
      g->glGenTextures(1,&mapInk);
      g->glBindTexture(GL_TEXTURE_2D,mapInk);
      g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
      g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
      g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
      g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    } else g->glBindTexture(GL_TEXTURE_2D,mapInk);
    if(mapKey!=map.ink.cacheKey()) {
      g->glPixelStorei(GL_UNPACK_ALIGNMENT,4);
      g->glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
      g->glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
      g->glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
      g->glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1024,768,0,GL_RGBA,GL_UNSIGNED_BYTE,map.ink.constBits());
      mapKey=map.ink.cacheKey();
    }
    g->glActiveTexture(GL_TEXTURE0);
  }
  std::unique_ptr<LiveEnemies> enemies;
  GLuint actorTextures[2] = {};
  bool scoreAllocated = false;
  GLuint spawnTextures[6] = {};
  torch32::Light torchLight;
  void bindSpawn(QOpenGLExtraFunctions *g,const Spawn &scene) {
    const bool first=!spawnTextures[0];
    if(first) g->glGenTextures(6,spawnTextures);
    g->glPixelStorei(GL_UNPACK_ALIGNMENT,4);
    g->glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    g->glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
    g->glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    if(scene.inkSource()) {
      g->glActiveTexture(GL_TEXTURE7);
      g->glBindTexture(GL_TEXTURE_2D,scene.inkSource());
    }
    if(scene.counters.source()) {
      g->glActiveTexture(GL_TEXTURE8);
      g->glBindTexture(GL_TEXTURE_2D,spawnTextures[4]);
      const auto &ink=scene.counters.ink();
      if(!hudAllocated) {
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        g->glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1024,64,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        hudAllocated=true;
      }
      g->glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1024,64,GL_RGBA,GL_UNSIGNED_BYTE,ink.constBits());
    }
    if(scene.scores.source()) {
      g->glActiveTexture(GL_TEXTURE9);
      g->glBindTexture(GL_TEXTURE_2D,spawnTextures[5]);
      const auto &ink=scene.scores.ink();
      if(!scoreAllocated) {
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        g->glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1024,768,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        scoreAllocated=true;
      }
      const QPoint origin=scene.scores.inkBounds().topLeft()*4;
      g->glTexSubImage2D(GL_TEXTURE_2D,0,origin.x(),origin.y(),ink.width(),ink.height(),
                         GL_RGBA,GL_UNSIGNED_BYTE,ink.constBits());
    }
    const bool castle=torch32::interior(scene.area);
    if(first || castle) {
      g->glActiveTexture(GL_TEXTURE6);
      g->glBindTexture(GL_TEXTURE_2D,spawnTextures[3]);
      using Light=torch32::Light;
      if(first) {
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        g->glTexImage2D(GL_TEXTURE_2D,0,GL_R8,Light::width,Light::height,0,GL_RED,GL_UNSIGNED_BYTE,nullptr);
      }
      if(castle) g->glTexSubImage2D(GL_TEXTURE_2D,0,0,0,Light::width,Light::height,
                                    GL_RED,GL_UNSIGNED_BYTE,torchLight.build(scene.layerImage()));
    }
    for(int i=0;i<3;++i) {
      if(i==2 && !first && !scene.ashBackdrop() && !castle && !scene.hasCaveBackdrop()) continue;
      const auto &im=i==2 ? (scene.hasCaveBackdrop()?scene.caveBackdrop:scene.layerImage()) : i ? scene.art : scene.reference;
      g->glActiveTexture(GL_TEXTURE3+i);
      g->glBindTexture(GL_TEXTURE_2D,spawnTextures[i]);
      if(first) {
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,i==1?GL_LINEAR:GL_NEAREST);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,i==1?GL_LINEAR:GL_NEAREST);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        g->glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,im.width(),im.height(),0,GL_RGBA,GL_UNSIGNED_BYTE,im.constBits());
      } else {
        g->glTexSubImage2D(GL_TEXTURE_2D,0,0,0,im.width(),im.height(),GL_RGBA,GL_UNSIGNED_BYTE,im.constBits());
      }
    }
    g->glActiveTexture(GL_TEXTURE0);
  }
  qint64 uploadedAtlas = 0;
  std::array<unsigned,ActorPack::koopaPoses> uploadedKoopas{};

  void bindActorTextures(QOpenGLExtraFunctions *gl, const ActorPack &actors) {
    const QImage *images[] = {&actors.map, &actors.atlas};
    const bool allocate = actorTextures[0] == 0;
    if (allocate)
      gl->glGenTextures(2, actorTextures);
    gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl->glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    gl->glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    gl->glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    for (int i = 0; i < 2; ++i) {
      gl->glActiveTexture(GL_TEXTURE1 + i);
      gl->glBindTexture(GL_TEXTURE_2D, actorTextures[i]);
      const QImage &image = *images[i];
      if (allocate) {
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, i ? GL_LINEAR : GL_NEAREST);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, i ? GL_LINEAR : GL_NEAREST);
        gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width(),
                         image.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         image.constBits());
      } else if (i == 0 || actors.atlasIdentity != uploadedAtlas) {
        gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, image.width(),
                            image.height(), GL_RGBA, GL_UNSIGNED_BYTE,
                            image.constBits());
      }
    }
    if (!allocate && actors.atlasIdentity==uploadedAtlas) {
      gl->glPixelStorei(GL_UNPACK_ROW_LENGTH,actors.atlas.width());
      for (unsigned pose=0; pose<ActorPack::koopaPoses; ++pose) {
        if (uploadedKoopas[pose]==actors.koopaRevision[pose]) continue;
        const QPoint origin=ActorPack::koopaOrigin(pose);
        gl->glTexSubImage2D(GL_TEXTURE_2D,0,origin.x(),origin.y(),128,256,
                            GL_RGBA,GL_UNSIGNED_BYTE,
                            actors.atlas.constScanLine(origin.y())+4*origin.x());
      }
      gl->glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    }
    uploadedKoopas=actors.koopaRevision;
    uploadedAtlas=actors.atlasIdentity;
    if (enemies) enemies->draw(gl,actors,actorTextures[1]);
    gl->glActiveTexture(GL_TEXTURE0);
  }

public:
  bool softCRT = qEnvironmentVariableIsSet("SINGLEDECK_CRT");
  bool sceneLight = !qEnvironmentVariableIsSet("SINGLEDECK_NO_SCENE_LIGHT");
  std::function<void(QPainter &)> compose;
  GameDisplay(QWidget *parent, Backend &backend)
      : QOpenGLWidget(parent), core(backend) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    QSurfaceFormat f = format();
    f.setRenderableType(QSurfaceFormat::OpenGL);
    f.setVersion(3, 2);
    f.setProfile(QSurfaceFormat::CoreProfile);
    f.setSwapInterval(0);
    setFormat(f);
  }
  ~GameDisplay() override {
    core.setDirect(false);
    if (isValid()) {
      makeCurrent();
      if(enemies) enemies->release(context()->extraFunctions());
      enemies.reset();
      context()->extraFunctions()->glDeleteTextures(2, actorTextures);
      context()->extraFunctions()->glDeleteTextures(6,spawnTextures);
      context()->extraFunctions()->glDeleteTextures(1,&mapInk);
      vertices.destroy();
      program.removeAllShaders();
      doneCurrent();
    }
  }
  void initializeGL() override {
    enemies=std::make_unique<LiveEnemies>();
    actorTextures[0] = actorTextures[1] = 0;
    spawnTextures[0] = spawnTextures[1] = spawnTextures[2] = spawnTextures[3] = spawnTextures[4] = spawnTextures[5] = 0;
    mapInk=0; mapKey=0;
    scoreAllocated = false;
    hudAllocated = false;
    uploadedAtlas = 0;
    qInfo() << "Display GL" << context()->format().version()
            << context()->isOpenGLES();
    static const char *vertex = R"GLSL(#version 150
out vec2 uv;
void main(){
 vec2 p = vec2((gl_VertexID<<1)&2,gl_VertexID&2);
 gl_Position=vec4(2.*p-1.,0.,1.);
 uv=p;
})GLSL";
    static const char *fragment = R"GLSL(#version 150
in vec2 uv;
out vec4 color;
uniform sampler2D pixels;
uniform sampler2D actorMap;
uniform sampler2D actorAtlas;
uniform vec4 shellMatrix[32];
uniform int showActors;
uniform bool gradeWalk;
uniform bool sceneLight;
uniform bool meadowLight;
vec4 daylightInk(vec4 ink,float strength);
vec4 towerInk(vec4 ink,vec2 pos);
uniform bool softCRT;
uniform bool glowLight;
uniform int rimCount;
uniform vec4 carriedShell;
uniform vec4 rimShade[8];
uniform float shellTrim[8];
uniform int counterStrips;
uniform sampler2D nativeScene;
uniform sampler2D hudUnder;
uniform sampler2D hudInk;
uniform int hudActive;
uniform sampler2D awardInk;
uniform vec4 awardBox;
uniform sampler2D sceneArt;
uniform sampler2D nativeLayers;
uniform int ashBackdrop;
uniform bool duskMist;
uniform sampler2D torchField;
uniform float remaster;
uniform vec4 playerBox;
uniform int lift;
uniform vec2 turfContact;
uniform int itemLift;
uniform int smooth3D;
uniform int modernSDR;
uniform int scale;
uniform int upper;
uniform int swapLCD;
uniform int style;
uniform int menu;
uniform int worldMap;
uniform int splitView;
uniform int mapHud;
uniform float density;
uniform vec4 lcdRect;
ivec2 size;
vec4 sceneTap(ivec2 at){
 at=clamp(at,ivec2(0),size-1);
 if(mapHud!=0 && upper==1){
   ivec2 rawAt=ivec2(at.x,size.y-1-at.y);
   ivec2 cell=rawAt/scale;
   if(mapHud==2) return vec4(0.);
   if((cell.y<36 && cell.x<112) || (cell.y>=160 && cell.x<80) || (cell.y>=144 && cell.x>=208)){
     vec4 raw=texelFetch(hudUnder,rawAt,0);
     int a=int(raw.a*31.);
     ivec3 rgb=a==0 ? ivec3(0) : (ivec3(raw.bgr*63.)*(a+1)+16)>>5;
     return vec4(vec3((rgb<<2)|(rgb>>4))/255.,1.);
   }
 }
 at.y+=(swapLCD!=0?1-upper:upper)*size.y;
 return texelFetch(pixels,at,0);
}
vec3 readAt(ivec2 at){ return sceneTap(at).rgb; }
float diff(vec3 a,vec3 b){return dot(abs(a-b),vec3(.25,.55,.2));}
bool heldCell(ivec4 info,ivec2 cell,ivec2 origin){
 // Same half-open 20x20 footprint checked by groundContacts.
 if(any(lessThan(cell,origin-2)) || any(greaterThanEqual(cell,origin+18))) return false;
 if((info.a & 224)==160) return cell-(info.rg & 31)==origin-8;
 if(info.a>=232 && info.a<=235 && (info.g&32)==0)
   return cell-ivec2(info.r,info.g & 15)==origin;
 return false;
}
vec4 actorAt(vec2 q, ivec2 at, vec3 composed, out bool underPolygon){
 underPolygon=false;
 vec2 source = vec2(q.x,float(size.y)-q.y) / float(scale);
 // Ownership and the occlusion test must use the same DS cell as
 // sceneTap / playerSample. A display center can land exactly on a cell
 // boundary (e.g. 11.25x). Rounding a second top-down coordinate there
 // compares the adjacent background against Mario and opens a 1px gap.
 ivec2 cell=ivec2(at.x/scale,191-at.y/scale);
 // Keep continuous physical coordinates for the subpixel atlas lookup.
 // The clamp below selects the correct edge for either tie direction.
 if(showActors==3){
   vec2 pos=gl_FragCoord.xy-lcdRect.xy;
   source=vec2(pos.x,lcdRect.w-pos.y)*vec2(256.,192.)/lcdRect.zw;
 }
 ivec4 info = ivec4(texelFetch(actorMap,cell,0)*255.+.5);
 if(showActors==3 && carriedShell!=vec4(0.)){
   ivec2 origin=ivec2(carriedShell.xy);
   if(heldCell(info,cell,origin)) info=ivec4(0);
   vec2 local=source-carriedShell.zw;
   if(all(greaterThanEqual(local,vec2(-2))) && all(lessThan(local,vec2(18)))){
     ivec2 old=origin+ivec2(floor(local));
     if(all(greaterThanEqual(old,ivec2(0))) && all(lessThan(old,ivec2(256,192)))){
       ivec4 held=ivec4(texelFetch(actorMap,old,0)*255.+.5);
       if(heldCell(held,old,origin)){
         info=held;
         source=vec2(origin)+local;
         cell=old;
       }
     }
   }
 }
 if((info.a & 128)==0) return vec4(0.);

 // The core expands each 5-bit component to six bits by shifting left,
 // then to eight by repeating the top two bits. Only refine matching
 // composed pixels so other layers and color effects usually mask the
 // candidate. Identical DS colors can still match through an occluder.
 int packedColor = info.b | (info.a << 8);
 ivec3 rgb5 = ivec3(packedColor,packedColor >> 5,packedColor >> 10) & 31;
 ivec3 rgb8 = (rgb5 << 3) | (rgb5 >> 3);
 if(showActors!=3 && any(notEqual(rgb8,ivec3(composed*255.+.5)))) return vec4(0.);

 vec2 sub = clamp(source-vec2(cell),0.,1.);
 if((info.r & 32)!=0) sub.x=1.-sub.x;
 if((info.g & 32)!=0) sub.y=1.-sub.y;
 vec2 texel = vec2((info.rg >> 6)*256) + (vec2(info.rg & 31)+sub)*8.;
 if(showActors==3 && ((info.a>=129 && info.a<=140) || info.a>=240)) {
   bool turtle=info.a>=240;
   int id=(info.a-(turtle?240:129))*16+(info.r>>6)+4*(info.g>>6);
   vec2 uv=vec2(info.rg & 31)+sub;
   if(turtle) {
     texel=vec2((id%21)*96,3328+(id/21)*192)+clamp(uv*6.,vec2(.5),vec2(95.5,191.5));
   } else {
     vec2 local=(uv-vec2(5.,12.))*vec2(128./22.,128./20.);
     texel=vec2((id%16)*128,1792+(id/16)*128)+clamp(local,vec2(.5),vec2(127.5));
   }
 } else if(showActors==3 && (info.a & 64)!=0) {
   int frame=(info.a & 63) | (info.r & 64);
   vec2 local=clamp((vec2(info.rg & 31)+sub)*8.,vec2(.5),vec2(127.5,255.5));
   int tick=info.g>>6;
   if(info.a<230 && (info.r&128)!=0){
     // Gesture sample 0..6, in two seven-cell strips after the walk.
     frame=112+7*((info.a-192)/19)+tick+((info.r&64)>>4);
   } else if(frame<38 && tick>0) {
     frame=48+(tick-1)*32+(frame/19)*16+frame%19;
   } else if(frame>=40) {
     float base=float(info.g & 16)*8.;
     if(frame<44 && (info.g&32)!=0){
       local.y+=shellTrim[frame-40+((info.g&16)>>2)];
       if(local.y>=base+128.) return vec4(0.);
     }
     local.y=clamp(local.y,base+.5,base+127.5);
   }
   texel=vec2((frame%16)*128,1024+(frame/16)*256)+local;
 }
 if(showActors==3 && info.a>=144 && info.a<158) {
   int id=info.a-144;
   vec2 local=clamp((vec2(info.rg & 31)+sub)*8.,vec2(.5),vec2(255.5));
   texel=vec2(1024+(id%4)*256,(id/4)*256)+local;
 }
 bool outside=false;
 bool mini=showActors==3 && (info.a==158 || info.a==159);
 if(mini) {
   // Invert the generic flip above. Affine OBJs reflect around their
   // own center, independently of the packed walk or turn atlas cell.
   bool reverse=(info.r & 32)!=0;
   vec2 delta=vec2(info.rg & 31)+vec2(reverse ? 1.-sub.x : sub.x,sub.y)-16.5;
   vec2 local=16.+delta*vec2(reverse ? -482. : 481.,481.)/256.;
   outside=any(lessThan(local,vec2(0.))) || any(greaterThanEqual(local,vec2(32.)));
   vec2 origin=info.a==159 ? vec2(1024+((info.r>>6)-1)*256,768) : vec2((info.rg>>6)*256);
   texel=origin+clamp(local*8.,vec2(.5),vec2(255.5));
 }
 if(showActors==3 && (info.a & 224)==160) {
   vec4 m=shellMatrix[info.a & 31];
   vec2 delta=vec2(info.rg & 31)+sub-vec2(16.5);
   // Same inverse translation as ActorPack::affineShell's mask.
   float inverted=max(0.,-m.w);
   float crown=shellTrim[3+4*((info.g>>6)&1)]/8.;
   delta.y-=max(0.,crown-1.)*inverted*inverted;
   vec2 uv=vec2(8.5)+vec2(dot(m.xy,delta),dot(m.zw,delta));
   outside=any(lessThan(uv,vec2(0.))) || any(greaterThanEqual(uv,vec2(16.)));
   // Unflipped side view, frame 43. Facing is part of the DS matrix.
   texel=vec2(1408,1536+((info.g>>6)&1)*128)+clamp(uv*8.,vec2(.5),vec2(127.5));
 }
 vec4 pose = outside ? vec4(0.) : textureLod(actorAtlas,texel/vec2(textureSize(actorAtlas,0)),0.);
 // Filter in atlas space, inside this pose. Never borrow an adjacent
 // actor's pixels or re-sample the DS ownership map across an occluder.
 if(sceneLight && showActors==3 && info.a>=192 && info.a<230 && !outside){
   vec2 extent=vec2(textureSize(actorAtlas,0));
   vec2 lo=floor(texel/vec2(128.,256.))*vec2(128.,256.)+.5;
   vec2 hi=lo+vec2(127.,255.);
   vec2 d=vec2(.72,.72);
   vec4 taps=textureLod(actorAtlas,clamp(texel+d,lo,hi)/extent,0.)
            +textureLod(actorAtlas,clamp(texel-d,lo,hi)/extent,0.)
            +textureLod(actorAtlas,clamp(texel+vec2(d.x,-d.y),lo,hi)/extent,0.)
            +textureLod(actorAtlas,clamp(texel+vec2(-d.x,d.y),lo,hi)/extent,0.);
   pose=mix(pose,.25*taps,.60);
 }
 // Match the DS walk palette before stage lighting. Work in straight color
 // so antialiased silhouettes get the same correction as solid pixels.
 if(gradeWalk && showActors==3 && info.a>=192 && info.a<230 && pose.a>0.) {
   vec3 c=clamp(pose.rgb/pose.a,0.,1.);
   float lo=12./255., hi=56./255.;
   float green=smoothstep(lo,hi,c.g-max(c.r,c.b));
   float red=smoothstep(lo,hi,c.r-2.*c.g)*smoothstep(lo,hi,c.r-c.b);
   float gold=smoothstep(lo,hi,min(c.g,c.r)-c.b)*smoothstep(lo,hi,2.*c.g-c.r)*(1.-green);
   vec3 tint=green*vec3(.108*c.g,.144*c.g,-.54*c.b)
            +red*vec3(-.09*c.r,-.46*c.g,.077*c.r)
            +gold*vec3(-.087*c.r,-.108*c.g,.023*c.r);
   pose.rgb=pose.a*clamp(c+tint,0.,1.);
 }
 vec4 behind = texelFetch(actorMap,cell+ivec2(0,192),0);
 if(showActors==3){
   if(behind.a<.25) return vec4(0.);
   // A transparent water polygon can be in front of the mini sprite.
   // Blend the actor into its background before resolving that polygon.
   underPolygon=mini && behind.a<.75 && remaster>0. &&
                texelFetch(nativeScene,cell,0).a==1.;
   if(!underPolygon && behind.a<.75 && any(greaterThan(abs(composed-behind.rgb),vec3(.5/255.)))) return vec4(0.);
   float light=float(info.b-16)/16.;
   pose.rgb=mix(pose.rgb,light>0.?vec3(pose.a):vec3(0.),abs(light));
   if(meadowLight && light==0.) pose=daylightInk(pose,.45);
   return pose;
 }
 if(showActors==2 && behind.a<.5) return vec4(0.);
 // The atlas is premultiplied, so transparent texels restore the actual
 // background without leaking the native proxy color along the outline.
 vec3 base = showActors==2 ? behind.rgb : composed;
 return vec4(pose.rgb + (1.-pose.a)*base,1.);
}
vec4 playerSample(ivec2 p,vec4 c){
 // Only move samples contributed by 3D. Recover the game background at
 // vacated boot pixels, and let the actor shader see the shifted occluder.
 ivec2 cell=ivec2(p.x/scale,191-p.y/scale);
 if(lift==0 || any(lessThan(vec2(cell),playerBox.xy)) ||
    any(greaterThan(vec2(cell),playerBox.zw))) return c;
 vec4 bg=texelFetch(nativeScene,cell,0);
 if(bg.a<.5) return c;
 // Distribute contact compression over the lower body only. The cap
 // and face keep their native path even when a boot reaches full stride.
 float height=(float(p.y)+.5)/float(scale)-turfContact.x;
 int extra=int(turfContact.y*clamp((10.-height)/11.,0.,1.)+.5);
 ivec2 src=p-ivec2(0,lift+extra);
 if(src.y<0) return vec4(bg.rgb,1.);
 vec4 below=texelFetch(nativeScene,ivec2(src.x/scale,191-src.y/scale),0);
 vec3 shifted=readAt(src);
 if(below.a>.5 && any(greaterThan(abs(shifted-below.rgb),vec3(.5/255.)))) return vec4(shifted,1.);
 return vec4(bg.rgb,1.);
}
// A missing polygon contributes zero coverage, not a sample of the
// low-resolution backdrop. Resolve the polygon onto the HD scene once.
vec4 polygonTap(ivec2 at,vec4 sampleColor){
 vec3 value=sampleColor.rgb;
 ivec2 cell=ivec2(at.x/scale,191-at.y/scale);
 vec4 ref=texelFetch(nativeScene,cell,0);
 if(ref.a<.5) return vec4(0.);
 // The castle quads duplicate the foreground plane. Other polygons
 // have already been subtracted from this coverage.
 if(int(ref.a*255.+.5)==176) return vec4(0.);
 // Restore the exact 3D taps hidden by the original counter sprites.
 // The DS compositor expands RGB666 and treats zero alpha as no polygon.
 if(hudActive>=2 || (hudActive==1 && cell.y<16)){
   int tag=int(ref.a*255.+.5);
   // Match playerSample's source coordinate on both sides of a
   // foreground item edge. Only marked source taps were copied at VBlank.
   ivec2 tap=at;
   if(itemLift>0 && at.y>=itemLift && all(greaterThanEqual(vec2(cell),playerBox.xy)) &&
      all(lessThanEqual(vec2(cell),playerBox.zw))){
     tap.y-=itemLift;
     ivec2 shifted=ivec2(tap.x/scale,191-tap.y/scale);
     tag=int(texelFetch(nativeScene,shifted,0).a*255.+.5);
   }
   if(tag==160 || tag==161){
     ivec2 rawAt=ivec2(tap.x,size.y-1-tap.y);
     vec4 raw=texelFetch(hudUnder,rawAt,0);
     int a=int(raw.a*31.);
     if(a==0) return vec4(0.);
     // The libretro LCD bridge swaps red and blue once more.
     ivec3 rgb=ivec3(raw.bgr*63.);
     float weight=tag==161 ? float(a+1)/32. : 1.;
     return vec4(vec3((rgb<<2)|(rgb>>4))*(weight/255.),weight);
   }
 }
 // Mode 4 contributes (32-eva)/32 of the raw background. The core
 // marks only taps where this is also the captured fallback color.
 // Remove that term before averaging, even if the RGBs happen to match.
 int weight=int(sampleColor.a*255.+.5)-96;
 // A fully covered polygon may be identical to the DS fallback.
 if(weight==0) return vec4(value,1.);
 if(weight>0 && weight<=30){
   float behind=float(weight)/32.;
   // Keep the signed RGB666 rounding residual until the final resolve.
   return vec4(value-ref.rgb*behind,1.-behind);
 }
 if(all(lessThanEqual(abs(ref.rgb-value),vec3(.5/255.)))) return vec4(0.);
 return vec4(value,1.);
}
bool pipeSurfaceTag(float tag);
vec3 pipeSurface(vec2 q,ivec2 at,vec3 c);
// Reconstruct painted cloud and rock interiors at the actual display
// sample. A different DS plane may be moving at a different speed.
vec4 ashWeights(float t){
 float u=1.-t;
 vec4 soft=vec4(u*u*u,4.-6.*t*t+3.*t*t*t,4.-6.*u*u+3.*u*u*u,t*t*t)/6.;
 vec4 sharp=vec4(-t*u*u,2.-5.*t*t+3.*t*t*t,2.-5.*u*u+3.*u*u*u,-u*t*t)*.5;
 return mix(soft,sharp,.82);
}
// Sample the two painted cave planes before foreground coverage.
// Native alpha here identifies the frontmost DS layer, not opacity.
// Cubic B-spline coverage is symmetric at an axis-aligned surface.
// Threshold at half coverage to retain the original contact height.
vec4 rockWeights(float t) {
 float u=1.-t;
 return vec4(u*u*u,4.-6.*t*t+3.*t*t*t,4.-6.*u*u+3.*u*u*u,t*t*t)/6.;
}
vec3 caveColor(vec2 pos,ivec2 cell,vec3 art){
 int tag=int(texelFetch(nativeLayers,cell,0).a*255.+.5);
 if(tag!=66 && tag!=72 && tag!=253) return art;
 vec2 point=pos*vec2(256.,192.)-.5;
 ivec2 origin=ivec2(floor(point))-1;
 vec4 wx=ashWeights(fract(point.x)),wy=ashWeights(fract(point.y));
 vec3 shaded=vec3(0.);
 float foreground=0.;
 float low=1.,high=0.;
 vec4 sx=rockWeights(fract(point.x)),sy=rockWeights(fract(point.y));
 float stone=0.,obstacle=0.;
 vec2 inside=vec2(0.);
 for(int j=0;j<4;++j) for(int i=0;i<4;++i){
   ivec2 at=clamp(origin+ivec2(i,j),ivec2(0),ivec2(255,191));
   vec4 tap=texelFetch(nativeLayers,at,0);
   int layer=int(tap.a*255.+.5);
   float w=wx[i]*wy[j];
   shaded+=w*tap.rgb;
   if(i>0 && i<3 && j>0 && j<3) {
     low=min(low,tap.g);
     high=max(high,tap.g);
   }
   float area=sx[i]*sy[j];
   if(layer==252 || layer==253) {
     stone+=area;
     inside+=area*(vec2(at)-point);
   } else if(layer!=66 && layer!=72) obstacle+=area;
   // A coin rim (254) displays painted art at its own pixel, but
   // remains a backdrop sample for its neighbours.
   if(layer!=66 && layer!=72 && layer!=254) foreground+=w;
 }
 // Recover the edge-aware 4x contour without replacing the lamp
 // lighting. Bound the residual and reject it near unrelated layers.
 float clear=1.-smoothstep(.0,.14,max(stone,obstacle));
 vec3 delta=art-shaded;
 float contrast=max(abs(delta.r),max(abs(delta.g),abs(delta.b)));
 float detail=smoothstep(.035,.18,high-low)*(1.-smoothstep(.11,.24,contrast));
 vec3 facets=shaded+clamp(delta,vec3(-.07),vec3(.07))*detail*clear*.70;
 vec3 original=tag==253 ? art : mix(facets,art,smoothstep(.10,.55,foreground));
 // Do not round through a coin, a block, a HUD element or a sprite.
 if(stone<.0001 || stone>.9999) return original;
 // Exclude opaque neighbours from the estimate rather than abruptly
 // switching to the old outline at the edge of their filter footprint.
 float support=1.-obstacle;
 stone/=max(.001,support);
 float feather=clamp(220./lcdRect.z,.055,.25);
 float cover=smoothstep(.5-feather,.5+feather,stone);
 vec3 face=art;
 if(stone<.86 && cover>0.) {
   vec2 inward=inside/max(length(inside),.0001);
   vec2 offset=inward*(.72*(1.-smoothstep(.43,.86,stone)));
   face=textureLod(sceneArt,pos+offset/vec2(256.,192.),0.).bgr;
 }
 float confidence=smoothstep(.0,.08,stone)*smoothstep(.15,.45,support);
 return mix(original,mix(shaded,face,cover),confidence);
}
vec3 ashColor(vec2 pos,ivec2 cell,vec3 art){
 vec4 center=texelFetch(nativeLayers,cell,0);
 int tag=int(center.a*255.+.5);
 if(tag!=66 && tag!=72) return art;
 vec2 q=pos*vec2(256.,192.)-.5;
 ivec2 base=ivec2(floor(q))-1;
 vec4 wx=ashWeights(fract(q.x)),wy=ashWeights(fract(q.y));
 vec3 tone=vec3(0.),lo=center.rgb,hi=center.rgb;
 float coverage=0.,contrast=0.,missing=0.;
 for(int j=0;j<4;j++) for(int i=0;i<4;i++){
   ivec2 at=clamp(base+ivec2(i,j),ivec2(0),ivec2(255,191));
   vec4 tap=texelFetch(nativeLayers,at,0);
   float w=wx[i]*wy[j];
   if(tap.a!=center.a){ missing+=abs(w); continue; }
   lo=min(lo,tap.rgb);
   hi=max(hi,tap.rgb);
   tone+=w*tap.rgb;
   coverage+=w;
   contrast=max(contrast,diff(tap.rgb,center.rgb));
 }
 // Retain the long sky gradients and xBRZ silhouettes at occlusions.
 float weight=smoothstep(.02,.075,contrast)*(1.-smoothstep(.02,.32,missing));
 vec3 bounded=clamp(tone/max(coverage,.001),lo,hi);
 float strength=ashBackdrop==2 ? mix(.69,.36,smoothstep(.09,.24,contrast)) : .74;
 vec3 painted=mix(art,bounded,strength*weight);
 if(ashBackdrop==2){
   // Keep a cool shadow between lanterns. Apply the light before polygon
   // coverage so the player, foreground stone and HUD keep their colors.
   float light=textureLod(torchField,pos,0.).r;
   float gain=(tag==72 ? 1.0 : .36);
   if(glowLight) gain*=1.18;
   painted+=(1.-painted)*vec3(.65,.25,.065)*light*gain;
 }
 return painted;
}
// The exterior mist moves on half-column, whole-row texels. Recover
// premultiplied ink from the core's mode-4 blend before filtering it.
// These are measured color and opacity limits, not a unique material ID.
bool mistInk(vec4 ink) {
 return ink.a>0. && ink.a<=10.01/32. &&
        all(greaterThanEqual(ink.rgb,ink.a*vec3(.60,.57,.79))) &&
        all(lessThanEqual(ink.rgb,vec3(ink.a*1.13)));
}
// Check each contributing tap before averaging. A narrow opaque edge can
// otherwise look like pale mist once its coverage has been averaged down.
vec4 checkedTap(ivec2 at,vec4 value,inout bool eligible) {
 vec4 ink=polygonTap(at,value);
 if(eligible && ink.a>0.){
   int code=int(value.a*255.+.5);
   eligible=code>=118 && code<=126 && mistInk(ink);
 }
 return ink;
}
vec4 resolveMist(vec2 q,vec4 original) {
 ivec2 pitch=ivec2(scale/2,scale);
 vec2 grid=q/vec2(pitch)-.5;
 ivec2 base=ivec2(floor(grid))-1;
 vec4 wx=rockWeights(fract(grid.x)),wy=rockWeights(fract(grid.y));
 vec4 fog=vec4(0.);
 float missing=0.;
 for(int j=0;j<4;j++) for(int i=0;i<4;i++){
   ivec2 at=clamp((base+ivec2(i,j))*pitch+pitch/2,ivec2(0),size-1);
   vec4 tap=sceneTap(at);
   ivec2 cell=ivec2(at.x/scale,191-at.y/scale);
   vec4 ref=texelFetch(nativeScene,cell,0);
   float weight=wx[i]*wy[j];
   if(ref.a<.999){ missing+=weight; continue; }
   int code=int(tap.a*255.+.5);
   if(code==255 && all(lessThan(abs(tap.rgb-ref.rgb),vec3(.5/255.)))) continue;
   if(code<118 || code>126){ missing+=weight; continue; }
   float coverage=float(128-code)/32.;
   vec4 ink=vec4(tap.rgb-(1.-coverage)*ref.rgb,coverage);
   if(!mistInk(ink)){ missing+=weight; continue; }
   fog+=weight*ink;
 }
 // A distant HUD or player tap enters the cubic footprint at zero
 // weight. Fade back continuously as its contribution grows.
 if(fog.a<=0. || missing>=.125) return original;
 return mix(fog/(1.-missing),original,smoothstep(0.,.125,missing));
}
vec3 opening(vec2 q,ivec2 p,vec4 center,vec4 underActor) {
 vec3 c=center.rgb;
 ivec2 cell=ivec2(p.x/scale,191-p.y/scale);
 float nativeTag=texelFetch(nativeScene,cell,0).a;
 if(nativeTag<.5) return c;
 vec2 pos=gl_FragCoord.xy-lcdRect.xy;
 vec2 uv=vec2(pos.x,lcdRect.w-pos.y)/lcdRect.zw;
 vec3 hd=textureLod(sceneArt,uv,0.).bgr;
 if(ashBackdrop==3 || ashBackdrop==4) hd=caveColor(uv,cell,hd);
 else if(ashBackdrop!=0) hd=ashColor(uv,cell,hd);
 if(modernSDR!=0){
   vec4 ref=texelFetch(nativeScene,cell,0);
   if ((ref.a>.74 && ref.a<.77) || abs(ref.a-208./255.)<.5/255.) {
     float t=max(0.,uv.y*192.-83.);
     vec3 ramp=vec3(24.+3.99*t,146.+1.93*t,251.)/255.;
     float edge=length(hd-ref.rgb);
     hd=mix(hd,ramp,1.-smoothstep(.012,.055,edge));
   }
 }
 bool eligible=duskMist && smooth3D!=0;
 vec4 result=checkedTap(p,center,eligible);
 if(smooth3D!=0 && scale==8 && density<.85) {
   // Downsample premultiplied coverage before adding the high-resolution
   // background. A tent spanning one display pixel on either side keeps
   // the edge stable as the output size and the subpixel phase change.
   float radius=clamp(1./density,1.45,2.5);
   vec2 f=fract(q)-.5;
   float total=0.;
   result=vec4(0.);
   for(int y=-2;y<=2;++y) for(int x=-2;x<=2;++x) {
     vec2 w=max(vec2(0.),radius-abs(vec2(x,y)-f));
     float weight=w.x*w.y;
     if(weight>0.) {
       ivec2 at=clamp(p+ivec2(x,y),ivec2(0),size-1);
       result+=weight*checkedTap(at,playerSample(at,sceneTap(at)),eligible);
       total+=weight;
     }
   }
   result/=total;
 } else if(smooth3D!=0) {
   // Separable quadratic B-spline centered on the physical display sample.
   // Includes a fractional outer fringe even at integer render scales.
   vec2 f=fract(q)-.5;
   vec2 lo=.5*(.5-f)*(.5-f),hi=.5*(.5+f)*(.5+f),mid=.75-f*f;
   result*=mid.x*mid.y;
   for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x) {
     if(x==0 && y==0) continue;
     ivec2 at=clamp(p+ivec2(x,y),ivec2(0),size-1);
     float w=(x<0?lo.x:x>0?hi.x:mid.x)*(y<0?lo.y:y>0?hi.y:mid.y);
     result+=w*checkedTap(at,playerSample(at,sceneTap(at)),eligible);
   }
 }
 if(eligible) result=resolveMist(q,result);
 // Only an opaque polygon interior has all coverage samples on the face.
 if(result.a>.999 && pipeSurfaceTag(nativeTag)){
   result.rgb+=pipeSurface(q,p,c)-c;
   // Rims are opaque polygons. Apply shading after the pipe resolve
   // only on confirmed pipe samples outside the other polygon bounds.
   vec2 pt=uv*vec2(256.,192.);
   for(int i=0;i<rimCount;++i){
     vec4 s=rimShade[i];
     vec2 d=(pt-s.xy)/vec2(s.z,2.7);
     if(d.y>=0.){
       float f=max(0.,1.-dot(d,d));
       result.rgb*=1.-.43*s.w*f*f;
     }
   }
 }
 // Light covered geometry before resolving it over the art. Applying
 // fill to the composite would also brighten the sky around the body.
 if(meadowLight) result=daylightInk(result,1.);
 else if(sceneLight && ashBackdrop==2 && result.a>0.) result=towerInk(result,uv);
 hd=underActor.rgb+(1.-underActor.a)*hd;
 return result.rgb+(1.-result.a)*hd;
}
// Work around the nearest DS grid intersection. A straight edge covers one
// display pixel. At a joined corner continue the contour diagonally, unless
// that would clip a dot, a thin line end or a checkerboard junction.
vec3 menuInk(ivec2 mid, ivec2 dir, vec2 d, vec3 c, vec3 a, vec3 b, vec3 x, vec3 y){
 ivec2 dx=ivec2(dir.x*scale,0), dy=ivec2(0,dir.y*scale);
 vec3 farCorner=readAt(mid+dx+dy);
 vec2 footprint=clamp(vec2(256.,192.)/lcdRect.zw,vec2(.15),vec2(1.));
 vec2 dist=.5-abs(d);
 vec2 t=clamp(.5-dist/footprint,0.,.5);
 vec3 straight=mix(mix(c,a,t.x),mix(b,farCorner,t.x),t.y);
 // Choose which diagonal crosses the intersection consistently from all
 // four incident cells. The two remaining colors may be different inks.
 float ab=diff(a,b), cf=diff(c,farCorner);
 float width=length(footprint)*.86;
 if(ab<=cf && ab<.085){
   float contrast=min(diff(c,a),diff(c,b));
   float support=min(diff(a,x),diff(b,y));
   float join=smoothstep(.025,.105,min(contrast,support)-ab);
   float coverage=clamp(.5+(.39-dist.x-dist.y)/width,0.,1.);
   return mix(straight,mix(c,(a+b)*.5,coverage),join);
 }
 if(cf<ab && cf<.085){
   // Across a straight run adjacent to a corner only the outer part
   // of the output pixel can still overlap the contrasting cell.
   float cutA=min(diff(c,a),min(diff(c,readAt(mid+2*dx)),diff(c,readAt(mid+dx-dy))));
   float cutB=min(diff(c,b),min(diff(c,readAt(mid+2*dy)),diff(c,readAt(mid+dy-dx))));
   vec2 cut=smoothstep(vec2(.025),vec2(.105),vec2(cutA,cutB)-cf);
   vec2 ink=clamp(.5+(abs(d)-abs(d.yx)-.39)/width,0.,1.);
   return mix(mix(c,a,mix(t.x,ink.x,cut.x)),mix(b,farCorner,t.x),mix(t.y,ink.y,cut.y));
 }
 return straight;
}
vec3 scenery(vec2 q, ivec2 p, vec3 c){
 if(style==2) return c;
 // Narrow the bilinear transition at enlarged texels. Retain coverage
 // when the display is smaller than the internal render target.
 vec2 f=fract(q-.5);
 vec2 t=clamp((f-.5)*max(1.,density)+.5,0.,1.);
 ivec2 base=ivec2(floor(q-.5));
 vec3 sampleColor=mix(mix(readAt(base),readAt(base+ivec2(1,0)),t.x),
                      mix(readAt(base+ivec2(0,1)),readAt(base+ivec2(1)),t.x),t.y);
 if(style==1) return sampleColor;
 // Reconstruct joined diagonal corners only on repeated DS sprite texels.
 // Never replace a distinct polygon sample with the center of a DS cell.
 ivec2 cell=p/scale*scale;
 ivec2 mid=cell+scale/2;
 vec2 d=fract(q/float(scale))-.5;
 ivec2 dir=ivec2(sign(d));
 if(menu==1 && remaster==0.) dir=ivec2(step(vec2(0.),d))*2-1;
 vec3 a=readAt(mid+ivec2(dir.x*scale,0));
 vec3 b=readAt(mid+ivec2(0,dir.y*scale));
 vec3 x=readAt(mid-ivec2(dir.x*scale,0));
 vec3 y=readAt(mid-ivec2(0,dir.y*scale));
 bool uniformCell=all(equal(c,readAt(mid))) && all(equal(c,readAt(cell))) &&
           all(equal(c,readAt(cell+ivec2(scale-1)))) &&
           all(equal(c,readAt(cell+ivec2(0,scale-1)))) &&
           all(equal(c,readAt(cell+ivec2(scale-1,0))));
 if(uniformCell && menu==1 && remaster==0.) return menuInk(mid,dir,d,c,a,b,x,y);
 if(uniformCell && diff(a,b)<.055 && diff(a,x)>.11 && diff(b,y)>.11 && diff(a,c)>.07){
   // Keep small menu strokes fuller than the longer gameplay contours.
   float coverage=smoothstep(menu==1?.69:.58,.94,abs(d.x)+abs(d.y));
   sampleColor=mix(sampleColor,(a+b)*.5,coverage);
 }
 // Local contrast restores detail in textures and fine strokes. Limit
 // excursions to the local color range to avoid bright/dark halos.
 vec3 l=readAt(p-ivec2(1,0)), r=readAt(p+ivec2(1,0));
 vec3 u=readAt(p+ivec2(0,1)), v=readAt(p-ivec2(0,1));
 vec3 lo=min(min(l,r),min(u,v)), hi=max(max(l,r),max(u,v));
 vec3 result=sampleColor+(c-(l+r+u+v)*.25)*(menu==1?.48:.36);
 return clamp(result,min(min(lo,c),sampleColor),max(max(hi,c),sampleColor));
}
// Integrate each high-resolution sample's overlap with one output pixel.
// Map scene taps restore the polygon layer under the native HUD. The
// replacement artwork is composited after the resolve at display resolution.
vec3 mapResolve(vec2 q) {
 vec2 span=min(vec2(size)/lcdRect.zw,vec2(3.));
 vec2 lo=q-span*.5,hi=q+span*.5;
 ivec2 first=ivec2(floor(lo)),end=ivec2(ceil(hi));
 vec3 sum=vec3(0.);
 for(int y=first.y;y<end.y;++y){
   float wy=min(hi.y,float(y+1))-max(lo.y,float(y));
   for(int x=first.x;x<end.x;++x){
     float wx=min(hi.x,float(x+1))-max(lo.x,float(x));
     sum+=wx*wy*readAt(ivec2(x,y));
   }
 }
 return sum/(span.x*span.y);
}
vec3 lightScene(vec3 rgb);
vec3 softCrtResponse(vec3 base);
vec3 gradeSdr(vec3 base);
vec3 mapFoliage(vec2 q, ivec2 p, vec3 base);
void main(){
 size=ivec2(256,192)*scale;
 vec2 q=uv*vec2(size);
 ivec2 p=ivec2(q);
 if(splitView!=0 && upper==1 && uv.x<.5){
   ivec2 at=clamp(p/scale,ivec2(0),ivec2(255,191))*scale+ivec2(scale/2);
   if(swapLCD==0) at.y+=size.y;
   color=vec4(texelFetch(pixels,at,0).rgb,1.);
   return;
 }
 vec4 center=sceneTap(p);
 vec3 c=center.rgb;
 // In coverage mode every texture tap sees only the original scenery.
 // Apply the premultiplied actor once after all filtering, including outlines.
 bool resolvedMap=mapHud==1 && upper==1;
 vec3 base=c;
 if(resolvedMap){
   if(smooth3D!=0) base=mapResolve(q);
 } else if(remaster!=1. || upper!=1) base=scenery(q,p,c);
 if(!resolvedMap && worldMap==1 && upper==1 && style==0)
   base=mapFoliage(q,p,base);
 if(remaster>0. && upper==1) {
   center=playerSample(p,center);
   c=center.rgb;
 }
 bool underPolygon=false;
 vec4 actor=vec4(0.);
 if(upper==1 && showActors!=0) actor=actorAt(q,p,c,underPolygon);
 if(remaster>0. && upper==1)
   base=opening(q,p,center,underPolygon ? actor : vec4(0.));
 if(!underPolygon && actor.a>0.) base=actor.rgb+(1.-actor.a)*base;
 if(sceneLight && upper==1 && remaster>0.) base=lightScene(base);
 if(mapHud!=0 && upper==1){
   vec2 pos=gl_FragCoord.xy-lcdRect.xy;
   vec4 ink=textureLod(awardInk,vec2(pos.x,lcdRect.w-pos.y)/lcdRect.zw,0.).bgra;
   base=ink.rgb+(1.-ink.a)*base;
 }
 // Only validated strips are present in the transparent HUD plane.
 if(hudActive!=0 && upper==1){
   vec2 pos=gl_FragCoord.xy-lcdRect.xy;
   vec2 at=vec2(pos.x,lcdRect.w-pos.y)/lcdRect.zw;
   // The upload includes a clear border. Sample only this frame's
   // rectangle so old glyphs cannot appear as an award moves.
   if(hudActive>=2 && all(greaterThanEqual(at,awardBox.xy)) && all(lessThan(at,awardBox.zw))){
     vec4 ink=textureLod(awardInk,at,0.).bgra;
     base=ink.rgb+(1.-ink.a)*base;
   }
   if((hudActive&1)!=0 && at.y<1./12.){
     vec4 ink=textureLod(hudInk,at*vec2(1.,12.),0.).bgra;
     base=ink.rgb+(1.-ink.a)*base;
   }
 }
 // Both display effects include HUD ink. The beam precedes SDR dithering.
 if(upper==1 && remaster>0.){
   if(softCRT) base=softCrtResponse(base);
   if(modernSDR!=0) base=gradeSdr(base);
 }
 color=vec4(base,1.);
})GLSL";
    usable =
        vertices.create() &&
        program.addShaderFromSourceCode(QOpenGLShader::Vertex, vertex) &&
        program.addShaderFromSourceCode(QOpenGLShader::Fragment,
                                        QByteArray(fragment) + mapFoliageShader + pipeSurfaceShader +
                                        displayColorShader) &&
        program.link();
    core.setDirect(usable);
    if (!usable)
      qWarning() << "GameDisplay shader unavailable" << program.log();
  }
  void paintGL() override {
    QPainter p(this);
    compose(p);
  }
  bool draw(QPainter &p, QRect top, QRect bottom, int scale, Filter style,
            bool menu, bool worldMap = false) {
    p.beginNativePainting();
    unsigned texture = usable ? core.beginDisplay() : 0;
    if (!texture) {
      core.setDirect(false);
      p.endNativePainting();
      return false;
    }
    auto *g = context()->extraFunctions();
    g->glDisable(GL_BLEND);
    g->glDisable(GL_SCISSOR_TEST);
    g->glDisable(GL_DEPTH_TEST);
    g->glDisable(GL_STENCIL_TEST);
    g->glDisable(GL_CULL_FACE);
    g->glActiveTexture(GL_TEXTURE0);
    g->glBindTexture(GL_TEXTURE_2D, texture);
    vertices.bind();
    program.bind();
    program.setUniformValue("pixels", 0);
    program.setUniformValue("actorMap", 1);
    program.setUniformValue("actorAtlas", 2);
    const ActorPack *actors = core.actors();
    program.setUniformValue("swapLCD",int(actors && actors->spawn.onBottom));
    const bool showActors = actors && actors->visible;
    const Spawn *scene = style==Filter::Illustrated && actors && actors->spawn.opacity>0 ? &actors->spawn : nullptr;
    program.setUniformValue("nativeScene",3);
    program.setUniformValue("sceneArt",4);
    program.setUniformValue("nativeLayers",5);
    program.setUniformValue("torchField",6);
    program.setUniformValue("hudUnder",7);
    program.setUniformValue("hudInk",8);
    program.setUniformValue("awardInk",9);
    int mapMode=0;
    if(!scene && actors && style==Filter::Illustrated) {
      const auto &map=actors->mapHud;
      if((worldMap && map.kind==MapHud53::Map) || (menu && map.kind==MapHud53::Card)) {
        bindMap(g,map);
        mapMode=map.kind;
      }
    }
    program.setUniformValue("mapHud",mapMode);
    const bool awards=scene && scene->scores.source();
    const int hud=(scene && scene->counters.source() ? 1 : 0) | (awards ? 2 : 0);
    if(awards) {
      const QRect box=scene->scores.inkBounds();
      // Stay one 4x texel inside each uploaded edge so both bilinear
      // taps land on fresh pixels. The outer texture edges clamp on GPU.
      const float left=box.x() ? box.x()+.25f : 0.f;
      const float topEdge=box.y() ? box.y()+.25f : 0.f;
      const float right=box.right()==255 ? 256.f : box.right()+.75f;
      const float bottomEdge=box.bottom()==191 ? 192.f : box.bottom()+.75f;
      program.setUniformValue("awardBox",QVector4D(left/256.f,topEdge/192.f,
                                                  right/256.f,bottomEdge/192.f));
    }
    program.setUniformValue("hudActive",int(hud));
    int backdrop=scene && scene->hasCaveBackdrop() ? (scene->area==6 ? 4 : 3) : scene && torch32::interior(scene->area) ? 2 : int(scene && scene->ashBackdrop());
    program.setUniformValue("ashBackdrop",backdrop);
    program.setUniformValue("duskMist",int(scene && scene->duskReady() &&
        scale>=4 && scale%4==0));
    program.setUniformValue("remaster",scene?scene->opacity:0.f);
    static const bool modernSDR=!qEnvironmentVariableIsSet("SINGLEDECK_NO_SDR");
    static const int grade=qEnvironmentVariableIsSet("SINGLEDECK_LEGACY_SDR") ? 1 : 2;
    program.setUniformValue("modernSDR",modernSDR ? grade : 0);
    static const bool smooth3D=!qEnvironmentVariableIsSet("SINGLEDECK_NO_AA");
    program.setUniformValue("smooth3D",int(smooth3D));
    if(scene) {
      const QRect &b=scene->player;
      program.setUniformValue("playerBox",QVector4D(b.left(),b.top(),b.right(),b.bottom()));
      const int lift=qRound(scene->lift*scale);
      program.setUniformValue("lift",lift);
      const int depth=scene->turfDepth;
      const float extra=depth==3 ? 1.125f : depth==2 ? .625f : 0.f;
      program.setUniformValue("turfContact",QVector2D(192-(scene->caster.bottom()-depth),scale*extra));
      program.setUniformValue("itemLift",scene->scores.itemsReady() &&
                              scene->powers.foreground.intersects(b) ? lift : 0);
      bindSpawn(g,*scene);
    }
    if (showActors) {
      bindActorTextures(g, *actors);
      program.setUniformValueArray("shellTrim[0]",actors->shellTrim,8,1);
      if(actors->matrixCount)
        program.setUniformValueArray("shellMatrix[0]",actors->shellMatrices.data(),actors->matrixCount);
    }
    program.setUniformValue("softCRT",int(scene && softCRT && !menu && !worldMap));
    program.setUniformValue("glowLight",int(scene && scene->glowLight));
    program.setUniformValue("carriedShell",scene ? scene->carriedShell : QVector4D{});
    program.setUniformValue("rimCount",scene ? scene->rimCount : 0);
    if(scene && scene->rimCount)
      program.setUniformValueArray("rimShade[0]",scene->rimShade,scene->rimCount);
    program.setUniformValue("counterStrips",scene ? scene->counters.visibleStrips() : 0);
    const bool lighting=scene && sceneLight && !menu && !worldMap;
    program.setUniformValue("sceneLight",int(lighting));
    program.setUniformValue("meadowLight",int(lighting && scene->meadowDay()));
    program.setUniformValue("gradeWalk", int(showActors && actors->usesDetailedWalk()));
    program.setUniformValue("showActors", showActors ? (actors->maskOnly ? 3 : actors->layered ? 2 : 1) : 0);
    program.setUniformValue("scale", scale);
    program.setUniformValue("style", int(style));
    program.setUniformValue("menu", menu ? 1 : 0);
    program.setUniformValue("worldMap", int(worldMap));
    program.setUniformValue("splitView", int(qEnvironmentVariableIsSet("SINGLEDECK_COMPARE")));
    const auto ratio = devicePixelRatioF();
    auto lcd = [&](QRect rect, int upper) {
      int w = qRound(rect.width() * ratio);
      int x = qRound(rect.x()*ratio);
      int y = qRound((height()-rect.y()-rect.height())*ratio);
      int h = qRound(rect.height()*ratio);
      g->glViewport(x,y,w,h);
      program.setUniformValue("lcdRect",QVector4D(x,y,w,h));
      program.setUniformValue("density", w / (256.f * scale));
      program.setUniformValue("upper", upper);
      g->glDrawArrays(GL_TRIANGLES, 0, 3);
    };
    lcd(top, 1);
    if (!bottom.isEmpty())
      lcd(bottom, 0);
    g->glViewport(0, 0, qRound(width() * ratio), qRound(height() * ratio));
    program.release();
    vertices.release();
    if (showActors) {
      g->glActiveTexture(GL_TEXTURE2);
      g->glBindTexture(GL_TEXTURE_2D, 0);
      g->glActiveTexture(GL_TEXTURE1);
      g->glBindTexture(GL_TEXTURE_2D, 0);
      g->glActiveTexture(GL_TEXTURE0);
    }
    g->glBindTexture(GL_TEXTURE_2D, 0);
    if(mapMode) {
      for(auto unit:{GL_TEXTURE7,GL_TEXTURE9}) {
        g->glActiveTexture(unit);
        g->glBindTexture(GL_TEXTURE_2D,0);
      }
      g->glActiveTexture(GL_TEXTURE0);
    }
    if(scene) {
      for(int i=3;i<=(awards?9:hud?8:6);++i) {
        g->glActiveTexture(GL_TEXTURE0+i);
        g->glBindTexture(GL_TEXTURE_2D,0);
      }
      g->glActiveTexture(GL_TEXTURE0);
    }
    core.endDisplay();
    p.endNativePainting();
    return true;
  }
};
