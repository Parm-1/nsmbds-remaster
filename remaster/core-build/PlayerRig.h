#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
struct PlayerRig {
    enum Form { Small, Super, Fire };
    Form form=Small;
    float height() const { return form==Small ? 20.2f : 32.f; }
    const void* owner = nullptr;
    GLuint program = 0, vao = 0, buffer = 0, atlas = 0;
    GLint formLocation=-1;
    GLint transform = -1, blend = -1, stature = -1;
    unsigned count = 0;
    float sole[64]{};
    struct Footprint { float side=0, forward=0, low=0; };
    Footprint feet[64];
    using Contact = void (*)(float,float,float,float,float,float,int);
    using Action = int (*)(float,float,float,int,int,int*);
    enum { Free, Carry, Pole, Dismount };
    int action=Free;
    float worldX=0, midY=0, travel=0;
    bool companion=false;
    float x=0, y=0, depth=0, facing=1, phase=0;
    int clip=0;
    void release(const void* renderer) {
        if (owner != renderer) return;
        if (program) glDeleteProgram(program);
        if (vao) glDeleteVertexArrays(1,&vao);
        if (buffer) glDeleteBuffers(1,&buffer);
        if (atlas) glDeleteTextures(1,&atlas);
        *this = PlayerRig{};
    }
    static bool shader(GLuint prog, GLenum type, const char* src) {
        GLuint s=glCreateShader(type);
        if (!s) return false;
        glShaderSource(s,1,&src,nullptr);
        glCompileShader(s);
        GLint ok=0;
        glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
        if (ok) glAttachShader(prog,s);
        glDeleteShader(s);
        return ok;
    }
    bool load(const char* path) {
        FILE* f=std::fopen(path,"rb");
        if (!f) return false;
        unsigned h[4];
        if (std::fread(h,sizeof h,1,f)!=1 || h[0]!=(companion?0x31345247u:0x31345250u)+(unsigned(form)<<24) ||
            !h[1] || !h[2] || h[1]>2048 || h[2]>2048 ||
            !h[3] || h[3]>24576 || h[3]%3) { std::fclose(f); return false; }
        count=h[3];
        std::vector<unsigned char> pixels(h[1]*h[2]*4);
        std::vector<float> data(count*64*8);
        bool ok=std::fread(pixels.data(),1,pixels.size(),f)==pixels.size() &&
            std::fread(data.data(),sizeof(float),data.size(),f)==data.size() && std::fgetc(f)==EOF;
        std::fclose(f);
        if (!ok) return false;
        // Reject an empty atlas or a collapsed mesh before hiding DS geometry.
        unsigned opaque=0;
        for (unsigned i=3;i<pixels.size();i+=4) opaque+=pixels[i]>=128;
        if (opaque<1024 || count<3000) return false;
        for (unsigned frame=0;frame<64;frame++) {
            float lo=4,hi=-4;
            for (unsigned i=0;i<count;i++) {
                auto v=&data[(frame*count+i)*8];
                lo=std::min(lo,v[1]); hi=std::max(hi,v[1]);
                if(v[6]<0 || v[6]>1 || v[7]<0 || v[7]>1) return false;
            }
            if (hi-lo<(companion && form!=Small && frame>=48?.52f:.65f) || hi-lo>1.5f) return false;
            // Track only the lowest part of each shoe. Compute this once
            // per pose, never by reading the GPU back during gameplay.
            Footprint& foot=feet[frame];
            foot.low=lo;
            unsigned samples=0;
            for (unsigned i=0;i<count;i++) {
                auto v=&data[(frame*count+i)*8];
                if (v[1]>lo+.05f) continue;
                foot.side+=v[0];
                foot.forward+=v[2];
                samples++;
            }
            if (!samples) return false;
            foot.side/=samples;
            foot.forward/=samples;
        }
        for (unsigned i=0;i<data.size();i++) {
            if (!std::isfinite(data[i]) || std::abs(data[i])>4) return false;
            if (i%8==1) sole[i/(count*8)]=std::min(sole[i/(count*8)],data[i]);
        }
        program=glCreateProgram();
        if (!program || !shader(program,GL_VERTEX_SHADER,R"(#version 150
in vec3 pos,normal,nextPos,nextNormal;
in vec2 uv;
uniform vec4 anchor;
uniform float lerp, stature;
out vec2 tex;
out vec3 n;
void main(){
    float s=anchor.w, c=sqrt(1.-s*s);
    mat3 rot=mat3(c,0.,-s, 0.,1.,0., s,0.,c);
    vec3 p=rot*mix(pos,nextPos,lerp);
    n=rot*mix(normal,nextNormal,lerp);
    tex=uv;
    vec2 screen=anchor.xy+stature*vec2(p.x,-p.y);
    gl_Position=vec4(screen/vec2(128.,96.)-1.,(anchor.z-p.z*(stature>25.?109000.:79000.))/8388608.-1.,1.);
})") || !shader(program,GL_FRAGMENT_SHADER,R"(#version 150
in vec2 tex;
in vec3 n;
uniform sampler2D skin;
uniform int formId;
out vec4 color,attr;
void main(){
    vec4 t=texture(skin,tex);
    if(t.a<0.5) discard;
    float key=dot(normalize(n),normalize(vec3(-.38,.76,.64)));
    vec3 lit=t.rgb*(.79+.31*smoothstep(-.45,1.,key));
    // Preserve the Wii highlights. Pull the broad skin, denim and fabric
    // midtones toward the observed DS averages before the scene grade.
    float warm=smoothstep(.08,.28,t.r-t.b)*smoothstep(.16,.44,t.g);
    float denim=smoothstep(.13,.4,t.b-t.r);
    float red=smoothstep(.27,.52,t.r-t.g)*(1.-warm);
    lit*=mix(vec3(1.),vec3(.91,.89,.86),warm);
    lit*=mix(vec3(1.),vec3(.86,.85,.86),denim);
    lit*=1.+red*(formId==2?.055:-.083);
    color=vec4(lit.bgr,1.);
    attr=vec4(1./63.,0.,0.,1.);
})")) return false;
        const char* names[]={"pos","normal","uv","nextPos","nextNormal"};
        for (int i=0;i<5;i++) glBindAttribLocation(program,i,names[i]);
        glBindFragDataLocation(program,0,"color");
        glBindFragDataLocation(program,1,"attr");
        glLinkProgram(program);
        GLint linked=0;
        glGetProgramiv(program,GL_LINK_STATUS,&linked);
        if (!linked) return false;
        formLocation=glGetUniformLocation(program,"formId");
        transform=glGetUniformLocation(program,"anchor");
        stature=glGetUniformLocation(program,"stature");
        blend=glGetUniformLocation(program,"lerp");
        GLint oldBuffer,oldTex;
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&oldBuffer);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&oldTex);
        glGenTextures(1,&atlas);
        glBindTexture(GL_TEXTURE_2D,atlas);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,h[1],h[2],0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D,oldTex);
        glGenVertexArrays(1,&vao);
        glGenBuffers(1,&buffer);
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,data.size()*sizeof(float),data.data(),GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER,oldBuffer);
        return buffer && vao && atlas && glGetError()==GL_NO_ERROR;
    }
    // Only an exact image/palette pair can identify or hide the eyes.
    // A missing eye draw occurs during play. An unknown one vetoes the rig.
    enum Eye { NoneDrawn, ShortEye, TallEye, Unrecognized };
    static Eye eye(unsigned t, unsigned b) {
        if ((t>>16)!=0x151f && (t>>16)!=0x551f) return NoneDrawn;
        unsigned low=t&0xffff;
        if ((low==0 && b==0xf1a) || (low==0x10 && b==0xf26) || (low==0x20 && b==0xf33))
            return (t>>16)==0x151f ? TallEye : ShortEye;
        return Unrecognized;
    }
    int part(const melonDS::Polygon& p) const {
        if(p.Attr!=0x011f0081) return 0;
        unsigned t=p.TexParam,b=p.TexPalette;
        if(t==0x11a37d00 && b==(form==Fire?0xf60u:0xf40u)) return 1;
        if(t==0x11b37e00 && b==(form==Fire?0xfa0u:0xf80u)) return 2;
        return eye(t,b)==(form==Small ? ShortEye : TallEye) ? 3 : 0;
    }
    struct Point {
        float x=0,y=0,z=0;
        bool seen=false;
        bool accept(float a,float b,float c,bool rear,bool goal=false) {
            if (seen) {
                if (a==x && b==y && c==z) return true;
                // The back seam shares a UV on the near and far hip. At
                // sprint yaw both can be visible. Keep the near vertex.
                const float dz=std::abs(z-c);
                const bool sprint=b==y && std::abs(a-x)<=3.25f && std::abs(dz-59392.f)<=1024.f;
                // The far hip rotates around the same UV during the pole
                // handover. Restrict this exception to the goal camera.
                const bool pivot=goal && std::abs(b-y)<=4 && std::abs(a-x)<=2.5f &&
                                 dz>=53248 && dz<=65536;
                if (!rear || (!sprint && !pivot)) return false;
                if (c>z) return true;
            }
            x=a; y=b; z=c; seen=true;
            return true;
        }
    };
    bool ready=false, tracked=false;
    float lastFoot=0, lastY=0;
    // The native pass is always complete. Only the enhanced pass can claim
    // a single orthographic player with both waist seam landmarks.
    // Keep map perspective, other forms, cut-off and ambiguous actors native.
    bool ensure(const void* renderer, Form requested, bool grip) {
        if (!owner) {
            owner=renderer;
            form=requested;
            companion=grip;
            const char* path=grip ? std::getenv(form==Small ? "SINGLEDECK_SMALL_GRIP" :
                form==Super ? "SINGLEDECK_SUPER_GRIP" : "SINGLEDECK_FIRE_GRIP") :
                std::getenv(form==Small ? "SINGLEDECK_PLAYER_PACK" :
                form==Super ? "SINGLEDECK_SUPER_PACK" : "SINGLEDECK_FIRE_PACK");
            ready=path && *path && load(path);
            if (path) std::fprintf(stderr,"Player mesh %d %s\n",int(form),ready?"loaded":"unavailable");
        }
        return owner==renderer && ready;
    }
    bool prepare(const void* renderer, const melonDS::GPU3D& gpu, Form requested, bool goal=false) {
        if (!ensure(renderer,requested,false)) return false;
        bool continuous=tracked;
        tracked=false;
        Point front,back;
        bool tall=form!=Small;
        int projectionW=0;
        float top=192,bottom=0,left=256,right=0,body=192,hat=0;
        for (unsigned i=0;i<gpu.RenderNumPolygons;i++) {
            const auto& p=*gpu.RenderPolygonRAM[i];
            int id=part(p);
            if (!id || p.Degenerate) continue;
            if (p.WBuffer) return false;
            for (unsigned j=0;j<p.NumVertices;j++) {
                if(p.FinalW[j]!=32768) return false;
                const auto& v=*p.Vertices[j];
                if (!projectionW) projectionW=v.Position[3];
                if (!projectionW || v.Position[3]!=projectionW) return false;
                float a=v.HiresPosition[0]/16.f,b=v.HiresPosition[1]/16.f;
                left=std::min(left,a);right=std::max(right,a);
                top=std::min(top,b); bottom=std::max(bottom,b);
                if(id==1) hat=std::max(hat,b);
                if(id!=2) continue;
                body=std::min(body,b);
                int u=v.TexCoords[0], w=v.TexCoords[1];
                if (u==(tall?975:330) && w==(tall?554:691) &&
                    !front.accept(a,b,p.FinalZ[j],false)) return false;
                if (u==(tall?160:631) && w==(tall?756:758) &&
                    !back.accept(a,b,p.FinalZ[j],!tall,goal)) return false;
            }
        }
        if (!front.seen || !back.seen || left<=0 || right>=256 || bottom>=192) return false;
        if (tall) {
            if (right-left>34 || bottom-top<24 || bottom-top>39 ||
                hat-top<13.5f || hat-top>17) return false;
        } else if (right-left>26 || bottom-top>27 || bottom-top<(goal?12.8f:15.f) ||
                   hat-top<10 || hat-top>(goal?16.5f:13.f)) return false;
        midY=(top+bottom)*.5f;
        float dx=front.x-back.x;
        float footOffset=tall?7.95f:5.f;
        float nx=(front.x+back.x)*.5f, ny=(front.y+back.y)*.5f+footOffset;
        // Waist separation encodes yaw even when the camera scrolls.
        // A raised glove marks jump takeoff. The lowered torso distinguishes
        // sprint from walk without using wall time or host button events.
        float torso=ny-footOffset-top;
        float foot=bottom-ny;
        continuous=continuous && std::abs(nx-x)<10 && std::abs(ny-lastY)<12;
        float dy=continuous ? ny-lastY : 0;
        bool raised=body-top<(tall?5.f:4.f);
        bool falling=dy>1.7f && torso>(tall?22.f:14.5f);
        bool airborne=raised || falling || (continuous && clip==3 && dy>1.f);
        bool still=tall ? torso>23.65f && torso<24.88f && std::abs(foot)<.8f && right-left<20.f :
                        torso>14.6f && torso<15.55f && std::abs(foot)<.6f && right-left<15.6f;
        int next=airborne?3:still?0:torso<(tall?23.9f:14.35f)?2:1;
        if (!continuous || (next!=clip && (next==3 || clip==3 || !next || !clip)))
            phase=0;
        if (next==3) {
            phase=std::min(15.f,phase+.4f);
            if (falling && !raised) phase=std::max(phase,tall?12.f:10.f);
        } else if (next==0 || !continuous || foot!=lastFoot || ny!=lastY || nx!=x) {
            phase=std::fmod(phase+(next==0?.15f:next==1?.76f:1.1f),16.f);
        }
        // Reject the DS walk cycle's subpixel hip bob as a second source
        // of vertical motion. The Wii pose already contains its own bob.
        y=continuous && clip!=3 && next!=3 && std::abs(ny-y)<1.6f ? y*.85f+ny*.15f : ny;
        // When the DS knees flex on landing, the hip drops without the
        // floor moving. Keep the planted shoe above the native low point.
        if (tall && next!=3) y=std::min(y,bottom);
        clip=next; x=nx; lastY=ny; lastFoot=foot; tracked=true;
        depth=(front.z+back.z)*.5f;
        facing=std::clamp(dx*(tall?.294f:.122f),-.9f,.9f);
        return true;
    }
    // The game supplies translation, direction, capture and release.
    // Wii animation phase depends on travelled distance during a carry.
    bool follow(const void* renderer, const PlayerRig& base, Action query) {
        int scroll=0;
        int prev=tracked ? action : Free;
        int next=query(base.x,base.y,base.facing,base.form,prev,&scroll);
        if (!next || !ensure(renderer,base.form,true)) return false;
        float world=base.x+scroll;
        float distance=std::abs(world-worldX);
        if (prev!=next) phase=0;
        action=next;
        tracked=true;
        x=base.x; y=base.y; depth=base.depth;
        facing=base.facing;
        if (action==Carry) {
            travel=prev==Carry ? .55f*travel+.45f*std::min(distance,4.f) : 0;
            clip=travel>(clip==1?.18f:.36f) ? 1 : 0;
            phase=std::fmod(phase+(clip?travel*.29f:.10f),16.f);
        } else if (action==Pole) {
            clip=2;
            phase=std::fmod(phase+16.f/75.f,16.f);
            // World 1-1 pole center is column 96 in the locked camera.
            x=96.f+facing*(form==Small?.45f:1.2f);
        } else {
            clip=3;
            facing=.88f;
            y=base.midY+height()*.5f;
            phase=std::min(15.f,phase+15.f/38.f);
        }
        worldX=world;
        return true;
    }
    void draw(Contact contact) {
        GLint oldProgram,oldVao,oldBuffer,oldUnit,oldTex;
        glGetIntegerv(GL_CURRENT_PROGRAM,&oldProgram);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&oldVao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&oldBuffer);
        glGetIntegerv(GL_ACTIVE_TEXTURE,&oldUnit);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&oldTex);
        glBindTexture(GL_TEXTURE_2D,atlas);
        glUseProgram(program);
        int a=16*clip+int(phase), b=16*clip+((int(phase)+1)%16);
        float t=phase-int(phase);
        float adjust=clip==3?0:height()*(sole[a]*(1-t)+sole[b]*t);
        if (contact) {
            const float side=std::sqrt(1.f-facing*facing);
            auto project=[&](Footprint f){return side*f.side+facing*f.forward;};
            float shoe=height()*((1-t)*project(feet[a])+t*project(feet[b]));
            float low=height()*((1-t)*feet[a].low+t*feet[b].low);
            // The broad spot belongs to the body. Bias it toward the
            // planted foot without swinging it by a whole stride.
            float shift=clip==3 ? 0.f : std::clamp(shoe*.42f,-2.5f,2.5f);
            contact(x+shift,y+adjust-low,action==Pole ? 0.f : form==Small ? 7.75f : 9.25f,x,y,facing,action);
        }
        glUniform4f(transform,x,y+adjust,depth,facing);
        glUniform1f(blend,t);
        glUniform1f(stature,height());
        glUniform1i(formLocation,int(form));
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        const unsigned offsets[]={0,3,6,0,3};
        for (int i=0;i<5;i++) {
            glEnableVertexAttribArray(i);
            size_t offset=((i<3?a:b)*count*8+offsets[i])*sizeof(float);
            glVertexAttribPointer(i,i==2?2:3,GL_FLOAT,GL_FALSE,32,reinterpret_cast<void*>(offset));
        }
        glDepthFunc(GL_LESS);
        glStencilFunc(GL_ALWAYS,1,0xff);
        glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE);
        glStencilMask(0xff);
        glDrawArrays(GL_TRIANGLES,0,count);
        glBindVertexArray(oldVao);
        glBindBuffer(GL_ARRAY_BUFFER,oldBuffer);
        glUseProgram(oldProgram);
        glBindTexture(GL_TEXTURE_2D,oldTex);
        glActiveTexture(oldUnit);
    }
};
}
