#include "power_art.h"
#include "model.h"

namespace {
// The local Wii mesh uses green panels, a white lip and a gold underside.
// The reserve has a warm rim and brighter underside. The airborne DS
// item uses a neutral rim and deeper shadows on the same shell.
template<bool reserve>
void tintShell(QImage &tex) {
  for(int y=0;y<tex.height();++y) {
    auto row=reinterpret_cast<QRgb*>(tex.scanLine(y));
    for(int x=0;x<tex.width();++x) {
      const QRgb c=row[x];
      int r=qRed(c),g=qGreen(c),b=qBlue(c);
      if(g>r+5) {
        double t=std::clamp((g-60)/132.,0.,1.);
        r=reserve ? qRound(5+24*t*t*t) : 0;
        g=qRound((reserve ? 34 : 38)+70*t*t);
        b=qRound((reserve ? 210 : 200)+45*t);
      } else if(r-g<=5) {
        if(!reserve) r=g=b=qRound(r*.91);
        else {
          g=qRound(r*.95);
          b=qRound(r*.81);
        }
      } else if(reserve) {
        r=std::min(255,r+11);
        g=std::min(255,g+10);
        b=std::min(255,b+9);
      } else {
        r=qRound(r*.79);
        g=qRound(g*.82);
        b=qRound(b*.75);
      }
      // Close the texture cutouts over a dark interior. Otherwise the
      // opposite gold wall shows through both openings at badge scale.
      auto blend=[&](int v){return 20+qRound((v-20)*qAlpha(c)/255.);};
      row[x]=qRgb(blend(r),blend(g),blend(b));
    }
  }
}
}

void PowerArt::loadShell(const QString &directory) {
  const QString base=directory+"/grounded/shell";
  const auto mesh=base+"-green-10.obj", texture=base+".png";
  const QVector3D view{.22f,0.f,1.f};
  badges[Shell]=renderModelIcon(mesh,texture,view,tintShell<true>);
  sprites[Shell]={};
  if(badges[Shell].isNull()) return;
  auto world=renderModelIcon(mesh,texture,view,tintShell<false>);
  // Strip the icon camera padding. The world uses the full DS ink box.
  if(!world.isNull()) sprites[Shell]=world.copy(5,14,182,165);
}

// The world sprites and lower-screen badges use different DS palettes.
// Grade the original Wii art independently for each, retaining spot edges.
QImage PowerArt::worldMushroom(const QImage &source, Id kind) {
  QImage out=source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  for(int y=0;y<out.height();++y) {
    auto row=reinterpret_cast<QRgb*>(out.scanLine(y));
    for(int x=0;x<out.width();++x) {
      const QRgb px=qUnpremultiply(row[x]);
      int r=qRed(px),g=qGreen(px),b=qBlue(px);
      auto lift=[](int v,double delta) { return std::clamp(v+qRound(delta),0,255); };
      if(kind==Mini) {
        // The original blue stays saturated even in the shaded cap.
        const double cap=std::clamp((b-r)/100.,0.,1.);
        const double face=std::clamp((r-b)/75.,0.,1.);
        r=lift(r,cap*(60+.9*(b-175))+face*12);
        g=lift(g,cap*(42+.6*(b-175))-face*6);
        b=lift(b,cap*(73-.75*(b-175))-face*64);
      } else {
        const double cap=std::clamp((r-g-35)/70.,0.,1.);
        const double light=std::clamp((r-125)/60.,0.,1.);
        r=lift(r,cap*(17+31*light));
        g=lift(g,cap*(11+86*light*light));
        b=lift(b,cap*(18+77*light*light));
      }
      row[x]=qPremultiply(qRgba(r,g,b,qAlpha(px)));
    }
  }
  return out;
}
