#pragma once
#include "actors.h"
#include <QOpenGLExtraFunctions>
#include <QOpenGLFramebufferObject>
#include <QOpenGLShaderProgram>
#include <memory>

// Draw one depth-tested instance of each visible pose. The DS compositor
// then places all instances, including flips and per-pixel priority, using
// exactly the same atlas addressing as the CPU fallback.
class LiveEnemies {
    QOpenGLShaderProgram shader;
    std::unique_ptr<QOpenGLFramebufferObject> stage;
    GLuint vao=0, buffer=0, dest=0;
    GLuint skins[4]{};
    qint64 identity=0;
    bool failed=false;
    bool init(QOpenGLExtraFunctions *g) {
        if (!shader.addShaderFromSourceCode(QOpenGLShader::Vertex,R"(#version 150
            in vec3 position;
            in vec3 material;
            uniform vec2 extent;
            out vec3 surface;
            void main() {
                gl_Position=vec4(position.xy*2./extent-1.,.9-1.8*position.z,1.);
                surface=material;
            })") ||
            !shader.addShaderFromSourceCode(QOpenGLShader::Fragment,R"(#version 150
            uniform sampler2D skin;
            in vec3 surface;
            out vec4 color;
            void main() {
                vec2 size=vec2(textureSize(skin,0));
                vec2 uv=(clamp(surface.xy,0.,1.)*(size-1.)+.5)/size;
                vec4 texel=texture(skin,uv);
                if(texel.a<.5) discard;
                color=vec4(texel.rgb*surface.z,1.);
            })")) return false;
        shader.bindAttributeLocation("position",0);
        shader.bindAttributeLocation("material",1);
        if (!shader.link()) return false;
        QOpenGLFramebufferObjectFormat format;
        format.setAttachment(QOpenGLFramebufferObject::Depth);
        format.setSamples(4);
        format.setInternalTextureFormat(GL_RGBA8);
        stage=std::make_unique<QOpenGLFramebufferObject>(256,256,format);
        if (!stage->isValid()) return false;
        g->glGenFramebuffers(1,&dest);
        g->glGenVertexArrays(1,&vao);
        g->glBindVertexArray(vao);
        g->glGenBuffers(1,&buffer);
        g->glBindBuffer(GL_ARRAY_BUFFER,buffer);
        for(int i=0;i<2;i++) {
            g->glEnableVertexAttribArray(i);
            g->glVertexAttribPointer(i,3,GL_FLOAT,GL_FALSE,sizeof(LiveVertex),
                reinterpret_cast<void*>(i*offsetof(LiveVertex,u)));
        }
        qInfo()<<"Live enemy renderer, samples"<<stage->format().samples();
        return true;
    }
public:
    void release(QOpenGLExtraFunctions *g) {
        stage.reset();
        g->glDeleteTextures(4,skins);
        g->glDeleteBuffers(1,&buffer);
        g->glDeleteVertexArrays(1,&vao);
        g->glDeleteFramebuffers(1,&dest);
    }
    void draw(QOpenGLExtraFunctions *g,const ActorPack &pack,GLuint atlas) {
        if(failed || !pack.liveMeshes || !pack.maskOnly) return;
        GLint read,draw,unit,texture,program,vertices,array;
        g->glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
        g->glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
        g->glGetIntegerv(GL_CURRENT_PROGRAM,&program);
        g->glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vertices);
        g->glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&array);
        g->glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);
        g->glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
        if(!vao && !init(g)) failed=true;
        if(!failed) {
            g->glBindFramebuffer(GL_DRAW_FRAMEBUFFER,dest);
            g->glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,atlas,0);
            failed=g->glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE;
        }
        if(failed) qWarning()<<"Live enemy renderer unavailable. Using cached poses.";
        else {
            if(identity!=pack.atlasIdentity) {
                g->glDeleteTextures(4,skins);
                skins[0]=skins[1]=skins[2]=skins[3]=0;
                identity=pack.atlasIdentity;
            }
            shader.bind();
            shader.setUniformValue("skin",int(unit-GL_TEXTURE0));
            g->glBindVertexArray(vao);
            g->glBindBuffer(GL_ARRAY_BUFFER,buffer);
            g->glEnable(GL_DEPTH_TEST);
            g->glDepthMask(GL_TRUE);
            g->glDepthFunc(GL_LESS);
            const GLfloat clear[4]={},farPlane=1;
            for(unsigned i=0;i<pack.poses.size();++i) {
                const auto &pose=pack.poses[i];
                const auto &mesh=pose.mesh;
                if(!pose.active || mesh.vertices.empty()) continue;
                auto &skin=skins[i>=ActorPack::mushroomBase && i<ActorPack::turtleBase ? 3 :
                                 (i<ActorPack::koopaBase || i>=ActorPack::turnBase) ? 0 :
                                 i>=ActorPack::shellBase && i<ActorPack::revivalBase ? 2 : 1];
                if(!skin) {
                    const auto &im=mesh.texture;
                    g->glGenTextures(1,&skin);
                    g->glBindTexture(GL_TEXTURE_2D,skin);
                    g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                    g->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                    g->glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,im.width(),im.height(),0,GL_RGBA,GL_UNSIGNED_BYTE,im.constBits());
                } else g->glBindTexture(GL_TEXTURE_2D,skin);
                const QRect r=pose.target;
                g->glBindFramebuffer(GL_FRAMEBUFFER,stage->handle());
                g->glViewport(0,0,r.width(),r.height());
                g->glClearBufferfv(GL_COLOR,0,clear);
                g->glClearBufferfv(GL_DEPTH,0,&farPlane);
                shader.setUniformValue("extent",QVector2D(r.width(),r.height()));
                g->glBufferData(GL_ARRAY_BUFFER,mesh.vertices.size()*sizeof(LiveVertex),mesh.vertices.data(),GL_STREAM_DRAW);
                g->glDrawArrays(GL_TRIANGLES,0,mesh.vertices.size());
                g->glBindFramebuffer(GL_DRAW_FRAMEBUFFER,dest);
                g->glBlitFramebuffer(0,0,r.width(),r.height(),r.x(),r.y(),r.x()+r.width(),r.y()+r.height(),GL_COLOR_BUFFER_BIT,GL_NEAREST);
            }
            g->glDisable(GL_DEPTH_TEST);
        }
        g->glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
        g->glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);
        g->glBindVertexArray(vertices);
        g->glBindBuffer(GL_ARRAY_BUFFER,array);
        g->glUseProgram(program);
        g->glActiveTexture(unit);
        g->glBindTexture(GL_TEXTURE_2D,texture);
        // GameDisplay sets the viewport for each LCD immediately after this pass.
    }
};
