#include "actors.h"
#include "backend.h"
#include "cartridge_materials.h"
#include "core-build/MaterialABI.h"
#include "third_party/libretro.h"

#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QImageReader>
#include <QLibrary>
#include <QLockFile>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLFramebufferObject>
#include <QSaveFile>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <utility>

namespace {
constexpr int screenWidth = 256;
constexpr int screenHeight = 192;
constexpr int frameHeight = 2 * screenHeight;
constexpr int defaultRenderScale = 3;
constexpr qsizetype maxRomSize = 512 * 1024 * 1024;
constexpr size_t maxSaveSize = 16 * 1024 * 1024;

// Pixel centers keep the inverse transform away from rounding boundaries.
int16_t pointerCoordinate(int pixel, int extent)
{
    return static_cast<int16_t>(((2 * pixel + 1) * 32767) / extent - 32767);
}

const QHash<QByteArray, QByteArray> &preferredOptions()
{
    static const QHash<QByteArray, QByteArray> options {
        {"melonds_console_mode", "ds"},
        {"melonds_sysfile_mode", "builtin"},
        {"melonds_boot_mode", "direct"},
        {"melonds_jit_enable", "enabled"},
        {"melonds_render_mode", "software"},
        {"melonds_screen_layout1", "top-bottom"},
        {"melonds_number_of_screen_layouts", "1"},
        {"melonds_screen_gap", "0"},
        {"melonds_opengl_filtering", "nearest"},
        {"melonds_touch_mode", "touch"},
        {"melonds_show_cursor", "disabled"},
        {"melonds_homebrew_sdcard", "disabled"},
        {"melonds_network_mode", "disabled"},
    };
    return options;
}

bool supportedGeometry(const retro_game_geometry &geometry, unsigned scale)
{
    return geometry.base_width == screenWidth * scale &&
           geometry.base_height == frameHeight * scale;
}
}

struct Backend::State {
    explicit State(Backend *owner) : host(owner) {}
    ~State();

    static State *active;
    std::unique_ptr<ActorPack> pack;
    bool spriteEnemies = false;
    static void sprite(unsigned engine, unsigned line, unsigned slot, int x, unsigned w, unsigned h,
                       const uint16_t *attr, const uint8_t *vram, unsigned mask, unsigned disp,
                       const uint16_t *palette, uint16_t *out) {
        if(!engine && (w==16 || w==32) && h==w && active && active->pack &&
           active->pack->maskOnly && active->effectiveObjPalette && active->pack->spawn.loadedArea)
            active->pack->spawn.powers.observe(slot,line,x,w,attr,vram,mask,disp,palette);
        if (!engine && w==16 && h==16 && active && active->pack && active->pack->maskOnly)
        {
            active->pack->spawn.object(line,x,attr,vram,mask,disp);
            if(!active->spriteEnemies && active->effectiveObjPalette)
                active->pack->shellRow(line,x,attr,vram,mask,disp,palette,out);
        }
        // Keep block and power-up tracking independent of the enemy style.
        if (active && active->spriteEnemies) return;
        if (!engine && w==32 && h==32 && active && active->pack)
            active->pack->row(line, slot, x, attr, vram, mask, disp, out);
        else if (!engine && w==16 && h==32 && active && active->pack)
            active->pack->koopaRow(line,slot,x,attr,vram,mask,disp,
                                   active->effectiveObjPalette ? palette : nullptr,out);
        if(!engine && active && active->pack && active->effectiveObjPalette && !out[64])
            active->pack->revivalRow(line,x,w,h,attr,vram,mask,disp,palette,out);
    }
    static void affine(unsigned line,int x,const uint16_t *attr,const uint8_t *vram,
                       unsigned mask,unsigned disp,const uint16_t *colors,const int16_t *matrix,uint16_t *out) {
        if(active && active->pack && active->effectiveObjPalette)
        {
            active->pack->spawn.blockScale(line,x,attr,matrix);
            active->pack->spawn.powers.itemScale(line,x,attr,matrix);
            if (!active->spriteEnemies)
                active->pack->affineShell(line,x,attr,vram,mask,disp,colors,matrix,out);
        }
    }
    static void affine32(unsigned line,int x,const uint16_t *attr,const uint8_t *vram,
                         unsigned mask,unsigned disp,const uint16_t *colors,const int16_t *matrix,uint16_t *out) {
        if(active && active->illustrating && !active->spriteEnemies && active->pack && active->effectiveObjPalette)
            active->pack->miniRow(line,x,attr,vram,mask,disp,colors,matrix,out);
    }
    static void wideItem(unsigned slot,int top,int x,const uint16_t *attr,const uint8_t *vram,
                         unsigned mask,unsigned disp,const uint16_t *colors,const int16_t *matrix) {
        if(active && active->pack && active->pack->maskOnly &&
           active->effectiveObjPalette && active->pack->spawn.loadedArea)
            active->pack->spawn.powers.observe(slot,top,x,32,attr,vram,mask,disp,colors,matrix);
    }
    static void objWinners(unsigned line,const uint32_t *stack,const uint8_t *winners) {
        if(active && active->pack && active->pack->maskOnly && active->pack->spawn.loadedArea)
            active->pack->spawn.powers.capture(line,stack,winners);
    }
    using RegisterWinners=void (*)(decltype(&objWinners));
    RegisterWinners registerWinners=nullptr;
    using RegisterWide=void (*)(decltype(&wideItem));
    RegisterWide registerWide=nullptr;
    using RegisterAffine=void (*)(decltype(&affine));
    RegisterAffine registerAffine=nullptr, registerAffine32=nullptr;
    static int playerAction(float x,float foot,float facing,int form,int prev,int* scroll) {
        if(!active || !active->pack || !active->pack->maskOnly) return 0;
        return active->pack->interaction(x,foot,facing,form,prev,scroll);
    }
    static void playerContact(float x,float sole,float radius,float cx,float cy,float facing,int action) {
        if (active && active->pack && active->pack->maskOnly)
            active->pack->spawn.playerContact({x,sole,radius,cx,cy,facing,action});
    }
    void (*registerPlayerContact)(decltype(&playerContact),decltype(&playerAction))=nullptr;
    static void polygon(unsigned texture,unsigned palette,unsigned attr,
                        int l,int t,int r,int b,int,int,int) {
        if (active && active->pack && active->pack->maskOnly)
            active->pack->spawn.polygon(texture,palette,attr,l,t,r,b);
    }
    using RegisterPolygon=void (*)(decltype(&polygon));
    RegisterPolygon registerPolygon=nullptr;
    static void sceneStep(unsigned line,int a,int b,int c,int d,int x,int y) {
        if(active && active->pack && active->pack->maskOnly)
            active->pack->spawn.captureStep(line,a,b,c,d,x,y);
    }
    void (*registerStep)(decltype(&sceneStep))=nullptr;
    static void scene(unsigned l,unsigned d,unsigned b,const uint16_t *cnt,const uint16_t *x,
                      const uint16_t *y,const uint8_t *layers,const uint32_t *rgb,
                      const int32_t *rx,const int32_t *ry) {
        if (active && active->pack && active->pack->maskOnly)
            active->pack->spawn.scan(l,d,b,cnt,x,y,layers,rgb,rx,ry);
        if(active && active->illustrating && active->pack && active->pack->maskOnly)
            active->pack->mapHud.confirm(l,d,b);
    }
    static void counterRow(unsigned line,const uint32_t *src) {
        if(active && active->pack && active->pack->maskOnly && active->pack->spawn.loadedArea)
            active->pack->spawn.counters.capture(line,src);
    }
    void (*registerCounters)(decltype(&counterRow))=nullptr;
    std::unique_ptr<QOpenGLFramebufferObject> hudFramebuffer;
    static void hudLine(unsigned line,const uint32_t *src,unsigned shift,unsigned blend) {
        if(active && active->pack && active->pack->maskOnly && active->pack->spawn.loadedArea)
            active->pack->spawn.counters.capture(line,src,shift,blend);
    }
    static void hudSource(unsigned fbo,unsigned scale) {
        if(!active || !active->pack || !active->pack->maskOnly || !active->direct ||
           !fbo || !scale || scale!=active->renderScale ||
           QOpenGLContext::currentContext()!=active->context.get()) return;
        auto &scene=active->pack->spawn;
        auto &c=scene.counters;
        const QRect awards=active->illustrating ? scene.awardBounds() : QRect();
        c.keepAbove(awards.intersected(scene.powers.wideInkBounds()));
        auto &map=active->pack->mapHud;
        const bool terrain=active->illustrating && map.prepare()==MapHud53::Map;
        if(!terrain && !c.needsSource() && awards.isEmpty()) return;
        // VBlank still owns the polygon buffer for this frame. The next
        // batch overwrites it before retro_run returns. This copy shares
        // the same producer and consumer fences as the two LCDs.
        auto gl=active->context->extraFunctions();
        GLint read,draw;
        gl->glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
        gl->glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
        auto &dst=active->hudFramebuffer;
        // Keep the short counter strip until an award first appears.
        // Grow once, then reuse the storage between awards.
        const int rows=!terrain && awards.isEmpty() && (!dst || dst->height()==int(16*scale)) ? 16 : 192;
        const QSize size(int(256*scale),int(rows*scale));
        if(!dst || dst->size()!=size) {
            GLint texture;
            gl->glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
            QOpenGLFramebufferObjectFormat fmt;
            fmt.setInternalTextureFormat(GL_RGBA8);
            dst=std::make_unique<QOpenGLFramebufferObject>(size,fmt);
            gl->glBindTexture(GL_TEXTURE_2D,texture);
        }
        if(dst->isValid()) {
            gl->glBindFramebuffer(GL_READ_FRAMEBUFFER,fbo);
            gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER,dst->handle());
            GLint buffer;
            gl->glGetIntegerv(GL_READ_BUFFER,&buffer);
            gl->glReadBuffer(GL_COLOR_ATTACHMENT0);
            const bool scissor=gl->glIsEnabled(GL_SCISSOR_TEST);
            if(scissor) gl->glDisable(GL_SCISSOR_TEST);
            auto copy=[&](QRect box) {
                int x=box.x()*scale,y=box.y()*scale;
                int r=x+box.width()*scale,b=y+box.height()*scale;
                gl->glBlitFramebuffer(x,y,r,b,x,y,r,b,GL_COLOR_BUFFER_BIT,GL_NEAREST);
            };
            if(c.needsSource()) copy(QRect(0,0,256,16));
            if(!awards.isEmpty()) copy(awards);
            if(terrain) {
                for(int i=0;i<3;++i) copy(map.boxes[i]);
                map.source=dst->texture();
                map.kind=MapHud53::Map;
            }
            if(scissor) gl->glEnable(GL_SCISSOR_TEST);
            gl->glReadBuffer(buffer);
            if(c.needsSource()) c.supply(dst->texture());
            if(!awards.isEmpty()) scene.scores.supply(dst->texture());
        }
        gl->glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
        gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);
    }
    void (*registerHudLine)(decltype(&hudLine))=nullptr;
    void (*registerHudSource)(decltype(&hudSource))=nullptr;
    bool illustrating=false;
    static void scoreLine(unsigned line,const uint32_t *src,unsigned shift,unsigned blend) {
        if(active && active->pack && active->pack->maskOnly && active->pack->spawn.loadedArea)
        {
            if(!active->registerWinners) active->pack->spawn.powers.capture(line,src);
            active->pack->spawn.scores.capture(line,src,shift,blend);
        }
        if(active && active->illustrating && active->pack && active->pack->maskOnly)
            active->pack->mapHud.capture(line,src,shift,blend);
    }
    void (*registerScoreLine)(decltype(&scoreLine))=nullptr;
    static void scoreRow(unsigned line,const uint32_t *src) {
        if(active && active->pack && active->pack->maskOnly && active->pack->spawn.loadedArea)
            active->pack->spawn.scores.capture(line,src);
    }
    void (*registerScores)(decltype(&scoreRow))=nullptr;
    static void backdropRow(unsigned line,unsigned layer,const uint32_t *src) {
        if(active && active->pack && active->pack->maskOnly && active->pack->spawn.loadedArea)
            active->pack->spawn.garden.capture(line,layer,src);
    }
    void (*registerBackdrop)(decltype(&backdropRow))=nullptr;
    static void tiles(unsigned line,int x,int y,const uint8_t *vram,unsigned mask,
                      unsigned base,unsigned map,const uint16_t *palette) {
        if(active && active->pack && active->pack->maskOnly)
            active->pack->spawn.tiles(line,x,y,vram,mask,base,map,palette);
    }
    void (*registerTiles)(decltype(&tiles))=nullptr;
    using RegisterScene = void (*)(decltype(&scene));
    RegisterScene registerScene = nullptr;
    bool (*engineABottom)() = nullptr;
    singledeck::SetMaterials setMaterials=nullptr;
    void (*platformFilter)(bool) = nullptr;
    void (*starArt)(const unsigned char *,unsigned) = nullptr;
    void (*pipeArt)(const unsigned char *,unsigned) = nullptr;
    void (*spikeArt)(const unsigned char *,unsigned) = nullptr;
    void (*towerArt)(const unsigned char *,unsigned) = nullptr;
    void (*towerFilter)(bool) = nullptr;
    void (*flyingFilter)(bool) = nullptr;
    void (*shareBlend)(bool) = nullptr;
    void (*coastFilter)(bool) = nullptr;
    void (*rollerFilter)(bool) = nullptr;
    void (*playerFilter)(unsigned) = nullptr;
    unsigned playerMode = 3;
    void (*flyingFace)(const unsigned char *,unsigned) = nullptr;
    void (*actorAtlas)(const unsigned char *,unsigned) = nullptr;
    static void backdrop(unsigned line, unsigned x, uint32_t rgb6) {
        if (active && active->pack) active->pack->underlay(line,x,rgb6);
    }
    static void coverage(unsigned line, unsigned x, uint32_t rgb6, unsigned brightness,
                         unsigned foreground3D) {
        if (active && active->pack)
            active->pack->coverage(line,x,rgb6,brightness,foreground3D);
    }
    using RegisterCoverage = void (*)(decltype(&coverage));
    RegisterCoverage registerCoverage = nullptr;
    using RegisterUnderlay = void (*)(decltype(&backdrop));
    RegisterUnderlay registerUnderlay = nullptr;
    using RegisterSprite = void (*)(decltype(&sprite));
    RegisterSprite registerSprite = nullptr;
    bool effectiveObjPalette = false;

    Backend *host;
    QLibrary library;
    std::unique_ptr<QLockFile> saveLock;
    QByteArray directory;
    QByteArray romPath;
    QByteArray rom;
    QString savePath;
    QByteArray previousSave;
    QHash<QByteArray, QByteArray> options;
    QElapsedTimer saveTimer;
    QImage frame;
    QString error;
    QString coreMessage;
    retro_system_timing timing {};
    bool initialized = false;
    bool loaded = false;
    bool requestedShutdown = false;
    bool highResolution = false;
    unsigned renderScale = defaultRenderScale;
    bool hardwareReset = false;
    retro_hw_render_callback hardware {};
    std::unique_ptr<QOpenGLContext> context;
    std::unique_ptr<QOffscreenSurface> surface;
    std::unique_ptr<QOpenGLFramebufferObject> framebuffer;
    std::unique_ptr<QOpenGLFramebufferObject> lowerFramebuffer;
    bool direct = false;
    bool ready = false;
    QOpenGLContext *displayContext = nullptr;
    GLsync rendered = nullptr;
    GLsync presented = nullptr;
    unsigned buttons = 0;
    int touchX = -1;
    int touchY = -1;

    decltype(&::retro_api_version) retro_api_version = nullptr;
    decltype(&::retro_get_system_info) retro_get_system_info = nullptr;
    decltype(&::retro_get_system_av_info) retro_get_system_av_info = nullptr;
    decltype(&::retro_set_environment) retro_set_environment = nullptr;
    decltype(&::retro_set_video_refresh) retro_set_video_refresh = nullptr;
    decltype(&::retro_set_audio_sample) retro_set_audio_sample = nullptr;
    decltype(&::retro_set_audio_sample_batch) retro_set_audio_sample_batch = nullptr;
    decltype(&::retro_set_input_poll) retro_set_input_poll = nullptr;
    decltype(&::retro_set_input_state) retro_set_input_state = nullptr;
    decltype(&::retro_init) retro_init = nullptr;
    decltype(&::retro_deinit) retro_deinit = nullptr;
    decltype(&::retro_load_game) retro_load_game = nullptr;
    decltype(&::retro_unload_game) retro_unload_game = nullptr;
    decltype(&::retro_run) retro_run = nullptr;
    decltype(&::retro_get_memory_data) retro_get_memory_data = nullptr;
    decltype(&::retro_get_memory_size) retro_get_memory_size = nullptr;

    bool resolve(QString &failure);
    bool loadSave(QString &failure);
    bool writeSave(QString &failure);
    bool requestHardware(retro_hw_render_callback &callback);
    bool initializeFramebuffer(const retro_game_geometry &geometry, QString &failure);
    void readHardwareFrame(unsigned width, unsigned height);
    static void waitForFence(QOpenGLExtraFunctions *gl, GLsync &fence);

    static uintptr_t currentFramebuffer();
    static retro_proc_address_t procAddress(const char *symbol);

    static bool environment(unsigned command, void *data);
    static void coreLog(retro_log_level level, const char *format, ...);
    static void video(const void *data, unsigned width, unsigned height, size_t pitch);
    static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id);
    static size_t audioBatch(const int16_t *samples, size_t frames);
    static void audioSample(int16_t left, int16_t right);
};

Backend::State *Backend::State::active = nullptr;

Backend::State::~State()
{
    if (setMaterials) setMaterials(nullptr,0);
    if (platformFilter) platformFilter(false);
    if (starArt) starArt(nullptr,0);
    if (pipeArt) pipeArt(nullptr,0);
    if (spikeArt) spikeArt(nullptr,0);
    if (towerArt) towerArt(nullptr,0);
    if (towerFilter) towerFilter(false);
    if (flyingFilter) flyingFilter(false);
    if (shareBlend) shareBlend(false);
    if (coastFilter) coastFilter(false);
    if (rollerFilter) rollerFilter(false);
    if (playerFilter) playerFilter(0);
    if (flyingFace) flyingFace(nullptr,0);
    if (actorAtlas) actorAtlas(nullptr,0);
    if (registerPlayerContact) registerPlayerContact(nullptr,nullptr);
    if (registerPolygon) registerPolygon(nullptr);
    if (registerBackdrop) registerBackdrop(nullptr);
    if (registerCounters) registerCounters(nullptr);
    if (registerHudLine) registerHudLine(nullptr);
    if (registerHudSource) registerHudSource(nullptr);
    if (registerScoreLine) registerScoreLine(nullptr);
    if (registerScores) registerScores(nullptr);
    if (registerTiles) registerTiles(nullptr);
    if (registerStep) registerStep(nullptr);
    if (registerScene) registerScene(nullptr);
    if (registerCoverage) registerCoverage(nullptr);
    if (registerUnderlay) registerUnderlay(nullptr);
    if (registerAffine) registerAffine(nullptr);
    if (registerAffine32) registerAffine32(nullptr);
    if (registerWide) registerWide(nullptr);
    if (registerWinners) registerWinners(nullptr);
    if (registerSprite) registerSprite(nullptr);
    const bool contextCurrent = context && context->makeCurrent(surface.get());
    if (contextCurrent) {
        auto *gl = context->extraFunctions();
        waitForFence(gl, presented);
        if (rendered)
            gl->glDeleteSync(rendered);
    }
    if (contextCurrent && hardwareReset && hardware.context_destroy)
        hardware.context_destroy();
    if (loaded) {
        QString failure;
        if (!writeSave(failure))
            qWarning().noquote() << failure;
        retro_unload_game();
    }
    if (initialized)
        retro_deinit();
    hudFramebuffer.reset();
    lowerFramebuffer.reset();
    framebuffer.reset();
    if (contextCurrent)
        context->doneCurrent();
    if (active == this)
        active = nullptr;
    if (library.isLoaded())
        library.unload();
}

bool Backend::State::requestHardware(retro_hw_render_callback &callback)
{
    if (callback.context_type == RETRO_HW_CONTEXT_NONE) {
        // The core has released its GL resources and may fall back to software.
        hardware = {};
        hardwareReset = false;
        return true;
    }
    if (!highResolution || callback.context_type != RETRO_HW_CONTEXT_OPENGL_CORE ||
        !callback.context_reset || context || !qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return false;

    auto candidateContext = std::make_unique<QOpenGLContext>();
    candidateContext->setShareContext(QOpenGLContext::globalShareContext());
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setProfile(QSurfaceFormat::CoreProfile);
    const auto requested = std::make_pair(int(callback.version_major), int(callback.version_minor));
    format.setVersion(requested.first, requested.second);
    format.setOption(QSurfaceFormat::DebugContext, callback.debug_context);
    candidateContext->setFormat(format);
    if (!candidateContext->create() || candidateContext->isOpenGLES() ||
        candidateContext->format().version() < requested)
        return false;

    auto candidateSurface = std::make_unique<QOffscreenSurface>();
    candidateSurface->setFormat(candidateContext->format());
    candidateSurface->create();
    if (!candidateSurface->isValid() || !candidateContext->makeCurrent(candidateSurface.get()))
        return false;
    candidateContext->doneCurrent();

    context = std::move(candidateContext);
    surface = std::move(candidateSurface);
    callback.get_current_framebuffer = &currentFramebuffer;
    callback.get_proc_address = &procAddress;
    hardware = callback;
    return true;
}

bool Backend::State::initializeFramebuffer(const retro_game_geometry &geometry, QString &failure)
{
    if (!context->makeCurrent(surface.get())) {
        failure = QStringLiteral("Could not make the OpenGL context current. Start in software mode.");
        return false;
    }
    GLint maxTexture = 0;
    auto *gl = context->extraFunctions();
    qInfo() << "melonDS OpenGL renderer:" << reinterpret_cast<const char *>(gl->glGetString(GL_VENDOR))
            << reinterpret_cast<const char *>(gl->glGetString(GL_RENDERER));
    gl->glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture);
    // The patched core draws exactly BufferWidth x BufferHeight. Both
    // geometry callbacks reject changes to this fixed vertical layout.
    // Preserve the advertised maximum for other libretro cores.
    const bool fixedLayout = library.resolve("singledeck_set_player_filter_v1") != nullptr;
    const unsigned width = fixedLayout ? geometry.base_width : geometry.max_width;
    const unsigned height = fixedLayout ? geometry.base_height : geometry.max_height;
    qInfo() << "OpenGL framebuffer" << width << height << "visible" << geometry.base_width << geometry.base_height;
    if (maxTexture <= 0 || geometry.max_width < geometry.base_width ||
        geometry.max_height < geometry.base_height || width > unsigned(maxTexture) ||
        height > unsigned(maxTexture)) {
        failure = QStringLiteral("The emulator requested an unsupported OpenGL framebuffer size. Start in software mode.");
        context->doneCurrent();
        return false;
    }
    QOpenGLFramebufferObjectFormat format;
    if (hardware.depth)
        format.setAttachment(hardware.stencil ? QOpenGLFramebufferObject::CombinedDepthStencil
                                              : QOpenGLFramebufferObject::Depth);
    // The patched compositor can transport its background coefficient
    // in the otherwise opaque channel. Other cores retain an RGB target.
    if (!qEnvironmentVariableIsSet("SINGLEDECK_NO_BLEND"))
        shareBlend = reinterpret_cast<decltype(shareBlend)>(library.resolve("singledeck_set_blend_v1"));
    format.setInternalTextureFormat(shareBlend ? GL_RGBA8 : GL_RGB8);
    if (shareBlend) qInfo() << "DS blend weights available";
    framebuffer = std::make_unique<QOpenGLFramebufferObject>(int(width),
                                                             int(height), format);
    if (!framebuffer->isValid()) {
        failure = QStringLiteral("Could not allocate the OpenGL framebuffer. Start in software mode.");
        context->doneCurrent();
        return false;
    }
    // melonDS DS needs its console to exist before context_reset.
    hardwareReset = true;
    hardware.context_reset();
    context->doneCurrent();
    return true;
}

uintptr_t Backend::State::currentFramebuffer()
{
    const auto &fbo = active->framebuffer;
    return fbo ? fbo->handle() : 0;
}

retro_proc_address_t Backend::State::procAddress(const char *symbol)
{
    return active->context->getProcAddress(symbol);
}

void Backend::State::readHardwareFrame(unsigned width, unsigned height)
{
    if (!hardwareReset || !framebuffer ||
        width != screenWidth * renderScale || height != frameHeight * renderScale) {
        error = QStringLiteral("The core returned unexpected OpenGL frame dimensions. Start in software mode.");
        return;
    }
    auto *gl = context->extraFunctions();
    if (direct && !lowerFramebuffer) {
        QOpenGLFramebufferObjectFormat format;
        format.setInternalTextureFormat(GL_RGB8);
        lowerFramebuffer = std::make_unique<QOpenGLFramebufferObject>(screenWidth, screenHeight, format);
        if (!lowerFramebuffer->isValid()) {
            qWarning() << "Could not allocate a native lower-screen buffer. Using CPU presentation.";
            lowerFramebuffer.reset();
            direct = false;
        }
    }

    const bool reduce = direct && hardware.bottom_left_origin;
    const int readWidth = reduce ? screenWidth : int(width);
    const int readHeight = reduce ? screenHeight : int(height);
    QImage pixels(readWidth, readHeight, QImage::Format_RGBX8888);
    if (pixels.isNull()) {
        error = QStringLiteral("Could not allocate memory to read the OpenGL frame.");
        return;
    }
    // For cores with extra space for other layouts, the visible
    // viewport starts at its lower-left origin and is exactly two screens.
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer->handle());
    gl->glReadBuffer(GL_COLOR_ATTACHMENT0);
    if (reduce) {
        // The visible lower LCD occupies the bottom half of the FBO viewport.
        // Center-sample native pixels on the GPU before transferring the LCD.
        gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, lowerFramebuffer->handle());
        gl->glDisable(GL_SCISSOR_TEST);
        // Some pipe rooms move engine A to the touch LCD. Route the
        // opposite LCD to the status panel and classifier for this frame.
        if(pack && pack->spawn.loadedArea && engineABottom)
            pack->spawn.onBottom=engineABottom();
        const int y=pack && pack->spawn.onBottom ? int(height)/2 : 0;
        gl->glBlitFramebuffer(0, y, int(width), y+int(height) / 2,
                              0, 0, readWidth, readHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, lowerFramebuffer->handle());
        gl->glReadBuffer(GL_COLOR_ATTACHMENT0);
        if (rendered)
            gl->glDeleteSync(rendered);
        rendered = gl->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        if (rendered)
            gl->glFlush();
        else
            gl->glFinish(); // Rare sync allocation failure.
    }
    gl->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    gl->glPixelStorei(GL_PACK_ALIGNMENT, 4);
    gl->glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    gl->glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    gl->glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    gl->glReadPixels(0, 0, readWidth, readHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.bits());
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    if (hardware.bottom_left_origin) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        pixels.flip(Qt::Vertical);
#else
        pixels.mirror(false, true);
#endif
    }
    // Metadata is exclusively for the shared GL texture. The CPU path
    // expects opaque RGBX, even on frames immediately after a mode switch.
    if (shareBlend && !reduce) {
        for (int y=0; y<pixels.height(); ++y) {
            auto line=pixels.scanLine(y);
            for (int x=0; x<pixels.width(); ++x) line[4*x+3]=255;
        }
    }
    frame = std::move(pixels);
    ready = reduce;
}

void Backend::State::waitForFence(QOpenGLExtraFunctions *gl, GLsync &fence)
{
    if (!fence)
        return;
    gl->glWaitSync(fence, 0, GL_TIMEOUT_IGNORED);
    gl->glDeleteSync(fence);
    fence = nullptr;
}

bool Backend::State::resolve(QString &failure)
{
#define LOAD_SYMBOL(name) \
    name = reinterpret_cast<decltype(name)>(library.resolve(#name)); \
    if (!name) { \
        failure = QStringLiteral("The core is missing %1.").arg(QStringLiteral(#name)); \
        return false; \
    }
    LOAD_SYMBOL(retro_api_version)
    LOAD_SYMBOL(retro_get_system_info)
    LOAD_SYMBOL(retro_get_system_av_info)
    LOAD_SYMBOL(retro_set_environment)
    LOAD_SYMBOL(retro_set_video_refresh)
    LOAD_SYMBOL(retro_set_audio_sample)
    LOAD_SYMBOL(retro_set_audio_sample_batch)
    LOAD_SYMBOL(retro_set_input_poll)
    LOAD_SYMBOL(retro_set_input_state)
    LOAD_SYMBOL(retro_init)
    LOAD_SYMBOL(retro_deinit)
    LOAD_SYMBOL(retro_load_game)
    LOAD_SYMBOL(retro_unload_game)
    LOAD_SYMBOL(retro_run)
    LOAD_SYMBOL(retro_get_memory_data)
    LOAD_SYMBOL(retro_get_memory_size)
#undef LOAD_SYMBOL
    return true;
}

bool Backend::State::loadSave(QString &failure)
{
    QFile file(savePath);
    if (!file.exists())
        return true;

    const size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    void *memory = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    if (!memory || size == 0 || size > maxSaveSize || file.size() != qint64(size)) {
        failure = QStringLiteral("The save at %1 does not match the cartridge save size.").arg(savePath);
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        failure = QStringLiteral("Could not open save %1. %2").arg(savePath, file.errorString());
        return false;
    }
    previousSave = file.read(qint64(size));
    if (previousSave.size() != qsizetype(size)) {
        failure = QStringLiteral("Could not read the complete save at %1.").arg(savePath);
        return false;
    }
    // Retain the first pre-upgrade cartridge save before any core write.
    const QString backup=savePath+QStringLiteral(".before-v3");
    if(!QFile::exists(backup) && !QFile::copy(savePath,backup)){
        failure=QStringLiteral("Could not back up the existing cartridge save to %1.").arg(backup);
        return false;
    }
    std::memcpy(memory, previousSave.constData(), size);
    return true;
}

bool Backend::State::writeSave(QString &failure)
{
    if (!saveTimer.isValid())
        return true; // Only write after open has accepted the save and core.

    const size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    const auto *memory = static_cast<const char *>(retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
    if (size == 0 || !memory)
        return true;
    if (size > maxSaveSize) {
        failure = QStringLiteral("Cartridge save size exceeds the supported limit.");
        return false;
    }
    if (previousSave.size() == qsizetype(size) && std::memcmp(memory, previousSave.constData(), size) == 0)
        return true;

    QSaveFile file(savePath);
    if (!file.open(QIODevice::WriteOnly) || file.write(memory, qint64(size)) != qint64(size) || !file.commit()) {
        failure = QStringLiteral("Could not write save %1. %2").arg(savePath, file.errorString());
        return false;
    }
    previousSave = QByteArray(memory, qsizetype(size));
    return true;
}

bool Backend::State::environment(unsigned command, void *data)
{
    State &self = *active;
    switch (command) {
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *static_cast<const char **>(data) = self.directory.constData();
        return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        *static_cast<bool *>(data) = true;
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return *static_cast<retro_pixel_format *>(data) == RETRO_PIXEL_FORMAT_XRGB8888;
    case RETRO_ENVIRONMENT_SET_HW_RENDER:
        return data && self.requestHardware(*static_cast<retro_hw_render_callback *>(data));
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
        *static_cast<unsigned *>(data) = 2;
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2: {
        const auto *options = static_cast<const retro_core_options_v2 *>(data);
        self.options.clear();
        for (const auto *option = options->definitions; option && option->key; ++option) {
            const QByteArray key(option->key);
            QByteArray preferred = preferredOptions().value(key);
            if (self.highResolution && key == "melonds_render_mode")
                preferred = "opengl";
            if (self.highResolution && key == "melonds_opengl_resolution")
                preferred = QByteArray::number(self.renderScale);
            QByteArray selected = option->default_value ? option->default_value : option->values[0].value;
            if (!preferred.isEmpty()) {
                for (const auto &value : option->values) {
                    if (!value.value)
                        break;
                    if (preferred == value.value) {
                        selected = preferred;
                        break;
                    }
                }
            }
            self.options.insert(key, selected);
        }
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        auto *variable = static_cast<retro_variable *>(data);
        const auto found = self.options.constFind(variable->key);
        variable->value = found != self.options.cend() ? found->constData() : nullptr;
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *static_cast<bool *>(data) = false;
        return true;
    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
    case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
        return true;
    case RETRO_ENVIRONMENT_SET_GEOMETRY: {
        const auto &geometry = *static_cast<const retro_game_geometry *>(data);
        return supportedGeometry(geometry, self.hardwareReset ? self.renderScale : 1);
    }
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
        const auto &av = *static_cast<const retro_system_av_info *>(data);
        return supportedGeometry(av.geometry, self.hardwareReset ? self.renderScale : 1) &&
               av.timing.fps == self.timing.fps && av.timing.sample_rate == self.timing.sample_rate;
    }
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        static_cast<retro_log_callback *>(data)->log = &coreLog;
        return true;
    case RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION:
        *static_cast<unsigned *>(data) = 1;
        return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE_EXT: {
        const auto &message = *static_cast<const retro_message_ext *>(data);
        if (message.level == RETRO_LOG_ERROR)
            self.coreMessage = QString::fromUtf8(message.msg);
        return true;
    }
    case RETRO_ENVIRONMENT_SHUTDOWN:
        self.requestedShutdown = true;
        return true;
    default:
        return false;
    }
}

void Backend::State::coreLog(retro_log_level level, const char *format, ...)
{
    if (level < RETRO_LOG_WARN)
        return;

    char message[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    qWarning().noquote() << QString::fromUtf8(message).trimmed();
}

void Backend::State::video(const void *data, unsigned width, unsigned height, size_t pitch)
{
    if (!data)
        return; // Libretro signals that the previous frame is unchanged.
    if (data == RETRO_HW_FRAME_BUFFER_VALID) {
        active->readHardwareFrame(width, height);
        return;
    }
    if (width != screenWidth || height != frameHeight ||
        pitch < screenWidth * 4 || pitch > 1024 * 1024) {
        active->error = QStringLiteral("The core did not return a 256 × 384 software frame.");
        return;
    }
    active->ready = false;
    const QImage image(static_cast<const uchar *>(data), screenWidth, frameHeight,
                       qsizetype(pitch), QImage::Format_RGB32);
    active->frame = image.copy(); // The core owns the callback buffer.
}

int16_t Backend::State::input(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if (port != 0 || index != 0)
        return 0;

    const State &self = *active;
    if (device == RETRO_DEVICE_JOYPAD) {
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK)
            return static_cast<int16_t>(self.buttons);
        return id < 16 && ((self.buttons >> id) & 1);
    }

    if (device != RETRO_DEVICE_POINTER || self.touchX < 0 || self.touchY < 0)
        return 0;

    switch (id) {
    case RETRO_DEVICE_ID_POINTER_X:
        return pointerCoordinate(self.touchX, screenWidth);
    case RETRO_DEVICE_ID_POINTER_Y:
        return pointerCoordinate(self.touchY + screenHeight, frameHeight);
    case RETRO_DEVICE_ID_POINTER_PRESSED:
    case RETRO_DEVICE_ID_POINTER_COUNT:
        return 1;
    default:
        return 0;
    }
}

size_t Backend::State::audioBatch(const int16_t *samples, size_t frames)
{
    if (active->host->audio)
        active->host->audio(samples, frames);
    return frames;
}

void Backend::State::audioSample(int16_t left, int16_t right)
{
    const int16_t samples[] = {left, right};
    audioBatch(samples, 1);
}

Backend::Backend() = default;
Backend::~Backend() = default;

bool Backend::open(QString corePath, QString romPath, QString dataDir, QString &error,
                   bool highResolution, int scale)
{
    if (!flush(error))
        return false;
    state.reset();
    if (State::active) {
        error = QStringLiteral("A melonDS DS session is already open in this process.");
        return false;
    }

    auto candidate = std::make_unique<State>(this);
    candidate->highResolution = highResolution;
    candidate->renderScale = (scale == 8 || scale == 4) ? scale : defaultRenderScale;
    QFile romFile(QFileInfo(romPath).absoluteFilePath());
    if (!QFileInfo(romFile).isFile() || !romFile.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("Could not open ROM %1.").arg(romPath);
        return false;
    }
    const auto romSize = romFile.size();
    if (romSize < 512 || romSize > maxRomSize) {
        error = QStringLiteral("The file size does not match a supported DS cartridge dump.");
        return false;
    }
    candidate->rom = romFile.read(romSize);
    if (candidate->rom.size() != romSize) {
        error = QStringLiteral("Could not read the complete ROM at %1.").arg(romPath);
        return false;
    }
    candidate->romPath = QFile::encodeName(romFile.fileName());

    const QDir dir(QFileInfo(dataDir).absoluteFilePath());
    if (!QDir().mkpath(dir.absolutePath())) {
        error = QStringLiteral("Could not create the save directory %1.").arg(dir.path());
        return false;
    }
    candidate->directory = QFile::encodeName(dir.absolutePath());
    candidate->savePath = dir.filePath(QStringLiteral("cartridge.sav"));
    candidate->saveLock = std::make_unique<QLockFile>(dir.filePath(QStringLiteral("session.lock")));
    if (!candidate->saveLock->tryLock()) {
        error = QStringLiteral("Could not lock %1. Check whether the game is already open or the folder is writable.").arg(dir.path());
        return false;
    }

    if (corePath.isEmpty() || !QFileInfo(corePath).isFile()) {
        error = QStringLiteral("Choose the melonDS DS libretro core file.");
        return false;
    }
    candidate->library.setFileName(QFileInfo(corePath).absoluteFilePath());
    candidate->library.setLoadHints(QLibrary::ResolveAllSymbolsHint);
    if (!candidate->library.load()) {
        error = candidate->library.errorString();
        return false;
    }
    if (!candidate->resolve(error))
        return false;
    if (candidate->retro_api_version() != RETRO_API_VERSION) {
        error = QStringLiteral("The core uses a different version of the libretro API.");
        return false;
    }
    retro_system_info system {};
    candidate->retro_get_system_info(&system);
    if (QByteArray(system.library_name) != "melonDS DS" || system.need_fullpath) {
        error = QStringLiteral("This launcher requires the melonDS DS libretro core.");
        return false;
    }

    State::active = candidate.get();
    candidate->retro_set_environment(&State::environment);
    candidate->retro_set_video_refresh(&State::video);
    candidate->retro_set_audio_sample(&State::audioSample);
    candidate->retro_set_audio_sample_batch(&State::audioBatch);
    candidate->retro_set_input_poll(+[] {});
    candidate->retro_set_input_state(&State::input);
    candidate->retro_init();
    candidate->initialized = true;
    const retro_game_info game {
        candidate->romPath.constData(), candidate->rom.constData(), size_t(candidate->rom.size()), nullptr
    };
    candidate->loaded = candidate->retro_load_game(&game);
    if (!candidate->loaded || candidate->requestedShutdown) {
        error = candidate->coreMessage.isEmpty() ? QStringLiteral("melonDS DS could not boot this ROM.") : candidate->coreMessage;
        return false;
    }

    // Register once after loading, before the first emulated frame. The
    // optional ABI keeps stock and earlier presentation cores usable.
    candidate->setMaterials=reinterpret_cast<singledeck::SetMaterials>(
        candidate->library.resolve("singledeck_set_materials_v1"));
    if (auto bind=candidate->setMaterials) {
        std::vector<singledeck::MaterialUpload> materials;
        cartridge_materials::load(candidate->rom,
            [&](const cartridge_materials::Spec &spec,const unsigned char *image,unsigned bytes,
                const unsigned char *palette,unsigned colors) {
                materials.push_back({spec.style,spec.texturePage,spec.polygon,image,bytes,palette,colors});
            });
        const singledeck::MaterialUpload empty{};
        const auto accepted=bind(materials.empty()?&empty:materials.data(),unsigned(materials.size()));
        qInfo()<<"Cartridge materials registered"<<accepted<<"of"<<materials.size();
    }

    retro_system_av_info av {};
    candidate->retro_get_system_av_info(&av);
    const bool hasHardware = candidate->hardware.context_reset != nullptr;
    if (!supportedGeometry(av.geometry, hasHardware ? candidate->renderScale : 1) ||
        !std::isfinite(av.timing.fps) || av.timing.fps < 1 || av.timing.fps > 1000 ||
        !std::isfinite(av.timing.sample_rate) || av.timing.sample_rate < 1000 || av.timing.sample_rate > 384000) {
        error = candidate->coreMessage.isEmpty() ? QStringLiteral("The core returned an incompatible screen layout or timing.") : candidate->coreMessage;
        return false;
    }
    candidate->timing = av.timing;
    if (hasHardware && !candidate->initializeFramebuffer(av.geometry, error))
        return false;
    if (candidate->requestedShutdown) {
        error = candidate->coreMessage.isEmpty()
                    ? QStringLiteral("OpenGL initialization failed. Start in software mode.")
                    : candidate->coreMessage;
        return false;
    }
    if (highResolution && !hasHardware)
        qWarning().noquote() << "OpenGL rendering unavailable. Using the original DS resolution.";

    if (!candidate->loadSave(error))
        return false;
    candidate->saveTimer.start();
    state = std::move(candidate);
    return true;
}

bool Backend::toggleEffect(int effect) {
    if(!state || !state->pack) return false;
    auto &scene=state->pack->spawn;
    bool &enabled=effect==0 ? scene.contactLight : effect==1 ? scene.distanceLight :
                  effect==2 ? scene.glowLight : scene.nativeBricks;
    enabled=!enabled;
    return enabled;
}
void Backend::setSpriteEnemies(bool enabled) { if (state) state->spriteEnemies = enabled; }
bool Backend::spriteEnemies() const { return state && state->spriteEnemies; }
const ActorPack *Backend::actors() const { return state ? state->pack.get() : nullptr; }

bool Backend::loadActors(const QString &directory, QString &error, bool wiiAnimations, bool wiiKoopas)
{
    if (!state || state->rom.mid(12,4) != "A2DE") {
        error = "Actor mapping requires the A2DE cartridge.";
        return false;
    }
    auto hook = reinterpret_cast<State::RegisterSprite>(state->library.resolve("singledeck_set_obj_v2"));
    state->effectiveObjPalette = bool(hook);
    if (!hook)
        hook = reinterpret_cast<State::RegisterSprite>(state->library.resolve("singledeck_set_obj_v1"));
    if (!hook) {
        error = "This core lacks the sprite presentation hook.";
        return false;
    }
    auto pack = std::make_unique<ActorPack>();
    if (!pack->load(directory,error,wiiAnimations,wiiKoopas)) return false;
    state->pack = std::move(pack);
    state->registerSprite = hook;
    state->registerUnderlay = reinterpret_cast<State::RegisterUnderlay>(
        state->library.resolve("singledeck_set_underlay_v1"));
    state->registerCoverage = reinterpret_cast<State::RegisterCoverage>(
        state->library.resolve("singledeck_set_coverage_v1"));
    if (state->registerCoverage) state->registerCoverage(State::coverage);
    else if (state->registerUnderlay) state->registerUnderlay(State::backdrop);
    else qWarning() << "Older core, using native actor coverage";
    if (!qEnvironmentVariableIsSet("SINGLEDECK_NO_SPAWN"))
        state->registerScene = reinterpret_cast<State::RegisterScene>(
            state->library.resolve("singledeck_set_scene_v1"));
    if (state->registerScene) {
        state->platformFilter=reinterpret_cast<decltype(state->platformFilter)>(
            state->library.resolve("singledeck_set_platform_filter_v1"));
        state->towerFilter=reinterpret_cast<decltype(state->towerFilter)>(
            state->library.resolve("singledeck_set_tower_filter_v1"));
        state->starArt=reinterpret_cast<decltype(state->starArt)>(
            state->library.resolve("singledeck_set_star_gold_v1"));
        if (state->starArt) {
            QImageReader reader(directory+"/wii-star-gold.png","png");
            QImage sheet;
            if (reader.size()==QSize(32,32))
                sheet=reader.read().convertToFormat(QImage::Format_RGBA8888);
            state->starArt(sheet.constBits(),unsigned(sheet.sizeInBytes()));
            if (!sheet.isNull()) qInfo() << "Wii Star Coin material loaded";
        }
        state->pipeArt=reinterpret_cast<decltype(state->pipeArt)>(
            state->library.resolve("singledeck_set_pipe_v1"));
        if (state->pipeArt) {
            QImageReader reader(directory+"/wii-pipe.png","png");
            QImage sheet;
            if (reader.size()==QSize(96,96))
                sheet=reader.read().convertToFormat(QImage::Format_RGBA8888);
            PipeSurfaces::gradeWiiMaterial(sheet);
            state->pipeArt(sheet.constBits(),unsigned(sheet.sizeInBytes()));
            if (!sheet.isNull()) qInfo() << "Wii green pipe material loaded";
        }
        state->spikeArt=reinterpret_cast<decltype(state->spikeArt)>(
            state->library.resolve("singledeck_set_spike_art_v1"));
        if (state->spikeArt) {
            QImageReader reader(directory+"/wii-spike.png","png");
            QImage sheet;
            if (reader.size()==QSize(24,12))
                sheet=reader.read().convertToFormat(QImage::Format_RGBA8888_Premultiplied);
            state->spikeArt(sheet.constBits(),unsigned(sheet.sizeInBytes()));
            if (!sheet.isNull()) qInfo() << "Wii spike material loaded";
        }
        state->towerArt=reinterpret_cast<decltype(state->towerArt)>(
            state->library.resolve("singledeck_set_tower_art_v1"));
        if (state->towerArt) {
            QImageReader reader(directory+"/wii-tower.png","png");
            QImage sheet;
            if (reader.size()==QSize(144,48))
                sheet=reader.read().convertToFormat(QImage::Format_RGBA8888);
            state->towerArt(sheet.constBits(),unsigned(sheet.sizeInBytes()));
            if (!sheet.isNull()) qInfo() << "Wii tower lift material loaded";
        }
        state->actorAtlas=reinterpret_cast<decltype(state->actorAtlas)>(
            state->library.resolve("singledeck_set_actor_atlas_v1"));
        if (state->actorAtlas) {
            QImageReader reader(directory+"/wii-bones.png","png");
            QImage atlas;
            if (reader.size()==QSize(256,256))
                atlas=reader.read().convertToFormat(QImage::Format_RGBA8888_Premultiplied);
            state->actorAtlas(atlas.constBits(),unsigned(atlas.sizeInBytes()));
            if (!atlas.isNull()) qInfo() << "Wii Dry Bones material loaded";
        }
        state->engineABottom=reinterpret_cast<bool(*)()>(
            state->library.resolve("singledeck_engine_a_bottom_v1"));
        state->pack->spawn.load(directory);
        state->coastFilter=reinterpret_cast<decltype(state->coastFilter)>(
            state->library.resolve("singledeck_set_coast_filter_v1"));
        if (state->coastFilter) qInfo() << "Coastal material filter available";
        state->rollerFilter=reinterpret_cast<decltype(state->rollerFilter)>(
            state->library.resolve("singledeck_set_roller_filter_v1"));
        state->playerFilter=reinterpret_cast<decltype(state->playerFilter)>(
            state->library.resolve("singledeck_set_player_filter_v1"));
        if(state->playerFilter) {
            bool ok=false;
            int mode=qEnvironmentVariableIntValue("SINGLEDECK_PLAYER_FILTER",&ok);
            state->playerMode=ok && mode>=0 && mode<=3 ? unsigned(mode) : 3u;
            qInfo()<<"Player texture and geometry mode"<<state->playerMode;
        }
        state->flyingFilter=reinterpret_cast<decltype(state->flyingFilter)>(
            state->library.resolve("singledeck_set_flying_filter_v1"));
        const auto &art=state->pack->spawn;
        // Use three independent array layers so wrapping UVs cannot sample
        // a neighboring face. Older cores and incomplete packs keep red only.
        using Upload=decltype(state->flyingFace);
        state->flyingFace=reinterpret_cast<Upload>(state->library.resolve("singledeck_set_block_faces_v1"));
        const auto faces=state->flyingFace ? art.blockFaceLayers() : QByteArray{};
        if(!faces.isEmpty() && state->flyingFilter) {
            state->flyingFace(reinterpret_cast<const unsigned char*>(faces.constData()),unsigned(faces.size()));
            qInfo()<<"Flying block face array loaded";
        } else {
            state->flyingFace=reinterpret_cast<Upload>(state->library.resolve("singledeck_set_flying_face_v1"));
            if(state->flyingFace && state->flyingFilter)
                state->flyingFace(art.flyingFace.constBits(),unsigned(art.flyingFace.sizeInBytes()));
        }
        state->pack->spawn.indexCartridge(state->rom);
        state->registerStep=reinterpret_cast<decltype(state->registerStep)>(
            state->library.resolve("singledeck_set_scene_step_v1"));
        if(state->registerStep) state->registerStep(State::sceneStep);
        state->registerScene(State::scene);
        state->registerCounters=reinterpret_cast<decltype(state->registerCounters)>(
            state->library.resolve("singledeck_set_counters_v1"));
        state->registerHudLine=reinterpret_cast<decltype(state->registerHudLine)>(
            state->library.resolve("singledeck_set_hud_line_v1"));
        state->registerHudSource=reinterpret_cast<decltype(state->registerHudSource)>(
            state->library.resolve("singledeck_set_hud_source_v1"));
        if(state->registerHudLine && state->registerHudSource) {
            state->registerHudLine(State::hudLine);
            state->registerHudSource(State::hudSource);
        } else if(state->registerCounters) state->registerCounters(State::counterRow);
        state->registerScores=reinterpret_cast<decltype(state->registerScores)>(
            state->library.resolve("singledeck_set_scores_v1"));
        state->registerScoreLine=reinterpret_cast<decltype(state->registerScoreLine)>(
            state->library.resolve("singledeck_set_score_line_v1"));
        if(state->registerScoreLine && state->registerHudSource && state->registerHudLine)
            state->registerScoreLine(State::scoreLine);
        else if(state->registerScores) state->registerScores(State::scoreRow);
        state->registerBackdrop=reinterpret_cast<decltype(state->registerBackdrop)>(
            state->library.resolve("singledeck_set_backdrop_v1"));
        if(state->registerBackdrop) state->registerBackdrop(State::backdropRow);
        state->registerTiles=reinterpret_cast<decltype(state->registerTiles)>(
            state->library.resolve("singledeck_set_tiles_v1"));
        if(state->registerTiles) state->registerTiles(State::tiles);
        if (!qEnvironmentVariableIsSet("SINGLEDECK_NO_LIFT"))
            state->registerPolygon = reinterpret_cast<State::RegisterPolygon>(
                state->library.resolve("singledeck_set_poly_v1"));
        if (state->registerPolygon) {
            state->registerPolygon(State::polygon);
            state->registerPlayerContact=reinterpret_cast<decltype(state->registerPlayerContact)>(
                state->library.resolve("singledeck_set_player_contact_v2"));
            if (state->registerPlayerContact) state->registerPlayerContact(State::playerContact,State::playerAction);
        }
        qInfo() << "World 1 scene renderer loaded";
    }
    hook(State::sprite);
    state->registerAffine=reinterpret_cast<State::RegisterAffine>(
        state->library.resolve("singledeck_set_affine_v1"));
    if(state->registerAffine) state->registerAffine(State::affine);
    state->registerAffine32=reinterpret_cast<State::RegisterAffine>(
        state->library.resolve("singledeck_set_affine32_v1"));
    if(state->registerAffine32) state->registerAffine32(State::affine32);
    state->registerWide=reinterpret_cast<State::RegisterWide>(
        state->library.resolve("singledeck_set_wide_observer_v1"));
    if(state->registerWide) state->registerWide(State::wideItem);
    state->registerWinners=reinterpret_cast<State::RegisterWinners>(
        state->library.resolve("singledeck_set_obj_winners_v1"));
    if(state->registerWinners) state->registerWinners(State::objWinners);
    return true;
}

QImage Backend::run(unsigned buttons, int touchX, int touchY, bool illustrated)
{
    if (!state || state->requestedShutdown || !state->error.isEmpty())
        return {};
    if (state->displayContext) {
        state->error = QStringLiteral("The previous OpenGL presentation was not completed.");
        return {};
    }
    state->buttons = buttons & 0xffff;
    state->touchX = touchX < 0 ? -1 : std::min(touchX, screenWidth - 1);
    state->touchY = touchY < 0 ? -1 : std::min(touchY, screenHeight - 1);
    // Some driver failures make the core switch to software during retro_run.
    const bool contextNeeded = state->hardwareReset;
    if (contextNeeded && !state->context->makeCurrent(state->surface.get())) {
        state->error = QStringLiteral("Lost access to the OpenGL context. Restart in software mode.");
        return {};
    }
    if (contextNeeded)
        State::waitForFence(state->context->extraFunctions(), state->presented);
    if (state->pack) {
        state->pack->layered = (state->registerCoverage || state->registerUnderlay) && state->direct &&
                               contextNeeded && state->hardware.bottom_left_origin;
        state->pack->maskOnly = state->pack->layered && state->registerCoverage;
        state->pack->beginFrame();
        state->pack->mapHud.begin();
        if (state->registerScene) state->pack->spawn.begin(
            static_cast<const uint8_t *>(state->retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM)),
            state->retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM));
    }
    if (state->platformFilter)
        state->platformFilter(illustrated && state->pack && state->pack->maskOnly && state->pack->spawn.loadedArea==7);
    if (state->towerFilter)
        state->towerFilter(illustrated && state->pack && state->pack->maskOnly && state->pack->spawn.loadedArea==171);
    // The same mesh flies across the map before any course is loaded.
    // Use its verified image and palette even when the course ID is stale.
    if (state->flyingFilter)
        state->flyingFilter(illustrated && state->pack && state->pack->maskOnly);
    if (state->shareBlend)
        state->shareBlend(illustrated && state->pack && state->pack->maskOnly);
    if (state->coastFilter)
        state->coastFilter(illustrated && state->pack && state->pack->maskOnly);
    if (state->rollerFilter)
        state->rollerFilter(illustrated && state->pack && state->pack->maskOnly);
    if (state->playerFilter)
        state->playerFilter(illustrated && state->pack && state->pack->maskOnly ? state->playerMode : 0u);
    state->illustrating=illustrated;
    state->retro_run();
    if (state->registerScene && state->pack) state->pack->spawn.finish(
        static_cast<const uint8_t *>(state->retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM)),
        state->retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM), illustrated,
        state->pack->visible ? &state->pack->map : nullptr);
    if (illustrated && state->registerScene && state->pack) state->pack->groundContacts();
    // A core may signal an unchanged frame right after switching back to CPU
    // presentation. Recover the full image from the last valid GPU frame.
    if (contextNeeded && state->hardwareReset && !state->direct && state->ready)
        state->readHardwareFrame(screenWidth * state->renderScale, frameHeight * state->renderScale);
    if (contextNeeded)
        state->context->doneCurrent();
    if (state->requestedShutdown) {
        state->error = state->coreMessage.isEmpty() ? QStringLiteral("melonDS DS requested shutdown.") : state->coreMessage;
        return {};
    }
    if (state->saveTimer.elapsed() >= 5000) {
        QString failure;
        if (!state->writeSave(failure))
            qWarning().noquote() << failure;
        state->saveTimer.restart();
    }
    if (!state->error.isEmpty())
        return {};
    return state->frame;
}

void Backend::setDirect(bool enabled)
{
    if (state)
        state->direct = enabled;
}

unsigned Backend::beginDisplay()
{
    if (!state || !state->direct || !state->ready || !state->hardwareReset || state->displayContext)
        return 0;
    auto *consumer = QOpenGLContext::currentContext();
    if (!consumer || consumer == state->context.get() ||
        !QOpenGLContext::areSharing(consumer, state->context.get()))
        return 0;
    auto *gl = consumer->extraFunctions();
    State::waitForFence(gl, state->rendered);
    State::waitForFence(gl, state->presented);
    state->displayContext = consumer;
    return state->framebuffer->texture();
}

void Backend::endDisplay()
{
    auto *consumer = QOpenGLContext::currentContext();
    if (!state || !consumer || consumer != state->displayContext)
        return;
    auto *gl = consumer->extraFunctions();
    state->presented = gl->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (state->presented)
        gl->glFlush();
    else
        gl->glFinish(); // Rare sync allocation failure.
    state->displayContext = nullptr;
}

double Backend::fps() const
{
    return state ? state->timing.fps : 0;
}

double Backend::sampleRate() const
{
    return state ? state->timing.sample_rate : 0;
}

QString Backend::lastError() const
{
    return state ? state->error : QString();
}

bool Backend::flush(QString &error)
{
    error.clear();
    return !state || state->writeSave(error);
}
