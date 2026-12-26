#include "backend.h"
#include <csignal>
static volatile std::sig_atomic_t stopRequested = 0;
#ifdef SINGLEDECK_NATIVE
#include "actors.h"
#include "presentation.h"
#ifdef SD_VULKAN_VIEW
#include "vulkan_view.h"
#endif
#else
#include "display.h"
#endif
#include "hud.h"
#include "layout.h"
#include "video.h"
#include <QtWidgets>
#include <SDL.h>
#include <cmath>
#include <memory>

static QString storage() {
  return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

class Banner : public QWidget {
public:
  Banner() {
    setMinimumHeight(220);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    int w = width(), h = height();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(rect(), 20, 20);
    p.setClipPath(path);
    QLinearGradient sky(0, 0, w, h);
    sky.setColorAt(0, QColor("#262059"));
    sky.setColorAt(.58, QColor("#5644b5"));
    sky.setColorAt(1, QColor("#ff9b82"));
    p.fillRect(rect(), sky);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#ffde99"));
    p.drawEllipse(QPoint(w * 0.79, h * .47), h / 4, h / 4);
    for (int i = 0; i < 46; i++) {
      int x = (i * 213 + 37) % w, y = (i * i * 71 + 11) % (h * 7 / 10);
      if (x < w * .54)
        continue;
      p.fillRect(x - 3, y, 7, 1, Qt::white);
      p.fillRect(x, y - 3, 1, 7, Qt::white);
    }
    for (int n = 0; n < 3; n++) {
      p.setBrush(QColor(QStringList{"#8361ca", "#443496", "#221d51"}[n]));
      for (int x = 0; x < w; x += 7) {
        int y = h * (.73 + .11 * n + .095 * sin(x * .018 + n * 5) +
                     .06 * cos(x * .031 + n * 3));
        if (x < w * .55)
          y = std::max(y, int(h * .8));
        p.drawRect(x, y / 6 * 6, 7, h);
      }
    }
    auto title = [&](int size, int y, QString s, QColor c) {
      QFont f = font();
      f.setPixelSize(size);
      f.setWeight(QFont::ExtraBold);
      p.setFont(f);
      p.setPen(c);
      p.drawText(30, y, s);
    };
    title(13, h * .23, "NINTENDO DS    /    2006", QColor("#ffdc90"));
    title(std::min(48, w / 18), h * .48, "New Super", Qt::white);
    title(std::min(48, w / 18), h * .48 + std::min(51, w / 17), "Mario Bros.",
          Qt::white);
  }
};

struct Pad {
  SDL_GameController *handle = nullptr;
  void update() {
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    if (handle && !SDL_GameControllerGetAttached(handle)) {
      SDL_GameControllerClose(handle);
      handle = nullptr;
    }
    for (int i = 0; !handle && i < SDL_NumJoysticks(); i++)
      if (SDL_IsGameController(i))
        handle = SDL_GameControllerOpen(i);
  }
  bool held(SDL_GameControllerButton b) {
    return handle && SDL_GameControllerGetButton(handle, b);
  }
  int axis(SDL_GameControllerAxis a) {
    return handle ? SDL_GameControllerGetAxis(handle, a) : 0;
  }
  ~Pad() {
    if (handle)
      SDL_GameControllerClose(handle);
  }
};

class Player : public QWidget {
  Backend core;
#ifdef SINGLEDECK_NATIVE
  std::unique_ptr<sd::Presentation> display;
#ifdef SD_VULKAN_VIEW
  std::unique_ptr<sd::VulkanView> vulkan;
#endif
#else
  std::unique_ptr<GameDisplay> display;
#endif
  int scale = 3;
  bool direct = false, showRate = false, actionOnTouch = false;
  qint64 rateStart = 0;
  int ticks = 0;
  double rate = 0;
  Pad pad;
  QTimer timer;
  QElapsedTimer clock;
  qint64 next = 0;
  SDL_AudioDeviceID device = 0;
  QImage frame;
  DisplaySurface upper, lower;
  PanelArt panelArt;
  Filter filter = qEnvironmentVariableIsSet("SINGLEDECK_COMPARE") ? Filter::Illustrated : validFilter(QSettings().value("picture", 0).toInt());
  bool checkRenderer = false;
  void changeFilter() {
    if (qEnvironmentVariableIsSet("SINGLEDECK_COMPARE")) return;
    filter = validFilter((int(filter) + 1) % 3);
    QSettings().setValue("picture", int(filter));
    hint(QString("Picture    /    ") + filterNames[int(filter)]);
  }
  Detector detector;
  int manual = -1;
  bool peek = false, trigger = false, prevCycle = false, prevFull = false;
  int tap = 0;
  QPoint stylus{-1, -1}, pending{-1, -1};
  QSet<int> keys;
  QRect touchRect, item;
  QString notice;
  qint64 until = 0;
  bool running = false;
  QWidget *presenter() const {
#ifdef SD_VULKAN_VIEW
    if (vulkan)
      return vulkan.get();
#endif
    return display.get();
  }
  void hint(QString s) {
    notice = s;
    until = clock.elapsed() + 1900;
  }
  void cycle() {
    manual = manual == Focus ? -1 : manual + 1;
    hint(manual < 0 ? "Automatic" : names[manual]);
  }
  void fullscreen() { isFullScreen() ? showNormal() : showFullScreen(); }
  Scene scene() const {
#ifdef SINGLEDECK_NATIVE
    // The status LCD can look like a menu during the pipe fade. The
    // completed level tick already identifies the lower playfield.
    if (manual < 0 && actionOnTouch)
      return Level;
#endif
    const Scene base = manual < 0 ? detector.active : Scene(manual);
    return base != Level && (peek || keys.contains(Qt::Key_Tab)) ? Menu : base;
  }
  int playfieldWidth(Scene mode) const {
    const int w = width();
    return std::min(height() * 4 / 3, mode == Menu ? (w - 12) / 2
                                      : mode == Map ? w * 2 / 3 : w);
  }
  void tick() {
    if (!isActiveWindow()) {
      rateStart = 0;
      ticks = 0;
      next = clock.nsecsElapsed();
      timer.start(40);
      return;
    }
    // show() initializes the child when the native window is exposed.
    // A working global context alone does not guarantee a widget FBO.
    if (display && isVisible() && windowHandle() &&
        windowHandle()->isExposed() && !display->isValid()) {
      display.reset();
      direct = false;
      hint("GPU display unavailable    ·    Using compatibility display");
      update();
    }
    pad.update();
    peek = pad.axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 14000;
    bool t = pad.axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 14000;
    if (t && !trigger)
      tap = 5;
    trigger = t;
    bool c = pad.held(SDL_CONTROLLER_BUTTON_RIGHTSTICK);
    if (c && !prevCycle)
      cycle();
    prevCycle = c;
    bool full = pad.held(SDL_CONTROLLER_BUTTON_LEFTSTICK);
    if (full && !prevFull)
      fullscreen();
    prevFull = full;
    static const int keyboard[] = {
        Qt::Key_Z,  Qt::Key_A,    Qt::Key_Backspace, Qt::Key_Return,
        Qt::Key_Up, Qt::Key_Down, Qt::Key_Left,      Qt::Key_Right,
        Qt::Key_X,  Qt::Key_S,    Qt::Key_Q,         Qt::Key_W};
    static const SDL_GameControllerButton gamepad[] = {
        SDL_CONTROLLER_BUTTON_A,
        SDL_CONTROLLER_BUTTON_X,
        SDL_CONTROLLER_BUTTON_BACK,
        SDL_CONTROLLER_BUTTON_START,
        SDL_CONTROLLER_BUTTON_DPAD_UP,
        SDL_CONTROLLER_BUTTON_DPAD_DOWN,
        SDL_CONTROLLER_BUTTON_DPAD_LEFT,
        SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
        SDL_CONTROLLER_BUTTON_B,
        SDL_CONTROLLER_BUTTON_Y,
        SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
        SDL_CONTROLLER_BUTTON_RIGHTSHOULDER};
    unsigned bits = 0;
    for (int i = 0; i < 12; i++)
      if (keys.contains(keyboard[i]) || pad.held(gamepad[i]))
        bits |= 1u << i;
    int x = pad.axis(SDL_CONTROLLER_AXIS_LEFTX),
        y = pad.axis(SDL_CONTROLLER_AXIS_LEFTY);
    if (x < -16000)
      bits |= 64;
    if (x > 16000)
      bits |= 128;
    if (y < -16000)
      bits |= 16;
    if (y > 16000)
      bits |= 32;
    QPoint point = pending.x() >= 0 ? pending : stylus;
    pending = {-1, -1};
    if (actionOnTouch) tap = 0;
    if (tap > 0) {
      if (scene() == Level || scene() == Focus)
        point = {218, 150};
      --tap;
    }
#ifdef SINGLEDECK_NATIVE
    core.setHighDetail(presenter() && playfieldWidth(scene()) * devicePixelRatioF() >= 1536);
#endif
    frame = core.run(bits, point.x(), point.y(), filter == Filter::Illustrated);
    if (!core.lastError().isEmpty()) {
      QMessageBox::critical(this, "Emulation stopped", core.lastError());
      close();
      return;
    }
    if (!frame.isNull()) {
      direct = display && frame.size() == QSize(256, 192);
#ifdef SINGLEDECK_NATIVE
      const bool swapped = core.gameplayOnTouch();
#else
      const bool swapped = direct && core.actors() && core.actors()->spawn.onBottom;
#endif
      if (actionOnTouch != swapped) {
        actionOnTouch = swapped;
        stylus = pending = {-1, -1};
        tap = 0;
        item = touchRect = {};
      }
      if (!direct && frame.size() != QSize(256, 384) &&
          frame.size() != QSize(scale * 256, scale * 384)) {
        QMessageBox::critical(this, "Video layout",
                              "Unexpected DS frame dimensions.");
        close();
        return;
      }
      if (checkRenderer) {
        hint((direct || frame.width() > 256)
                 ? QString("%1× OpenGL    ·    F4 for speed").arg(scale)
                 : "OpenGL unavailable    ·    Software rendering active");
        checkRenderer = false;
      }
      if (direct) {
        if (stylus.x() < 0 && !tap)
          detector.observe(frame);
        if (scene() == Level || scene() == Map)
          lower.update(frame, Filter::Original);
      } else {
        int half = frame.height() / 2;
#ifdef SINGLEDECK_NATIVE
        // Artwork, the fallback playfield and touch placement follow the same tick.
        const int mainY = actionOnTouch ? half : 0;
        auto bottom = frame.copy(0, half - mainY, frame.width(), half);
        auto top = core.enhancedTop().isNull()
                       ? frame.copy(0, mainY, frame.width(), half)
                       : QImage{};
#else
        auto bottom = frame.copy(0, half, frame.width(), half);
        auto top = frame.copy(0, 0, frame.width(), half);
#endif
        if (frame.width() > 768) {
          bottom = bottom.scaled(768, 576, Qt::IgnoreAspectRatio,
                                 Qt::SmoothTransformation);
          top = top.scaled(768, 576, Qt::IgnoreAspectRatio,
                           Qt::SmoothTransformation);
        }
#ifdef SINGLEDECK_NATIVE
        // Gameplay uses raw touch pixels for both the reserve and the
        // temporary panel. Only a visible second screen needs scaling.
        if (!core.enhancedTop().isNull() && scene() == Level)
          lower.update(bottom, Filter::Original);
        else
#endif
          lower.update(bottom, filter);
        if (stylus.x() < 0 && !tap)
          detector.observe(lower.native());
#ifdef SINGLEDECK_NATIVE
        if (core.enhancedTop().isNull())
#endif
          upper.update(top, filter);
      }
    }
    if (auto *screen = presenter())
      screen->update();
    else
      update();
    if (!rateStart)
      rateStart = clock.nsecsElapsed();
    else if (++ticks >= 60) {
      qint64 end = clock.nsecsElapsed();
      rate = 1e9 * ticks / (end - rateStart);
#ifdef SINGLEDECK_NATIVE
      if (qEnvironmentVariableIsSet("SINGLEDECK_TIMINGS"))
        qInfo() << "Native ticks/s" << rate << "enhanced" << !core.enhancedTop().isNull();
#endif
      rateStart = end;
      ticks = 0;
    }
    qint64 now = clock.nsecsElapsed();
    // Preserve fractional deadlines through short compositor stalls, but
    // never run a burst to repay a pause or a long shader compile.
    const qint64 period = qRound64(1e9 / core.fps());
    next += period;
    if (next < now - period)
      next = now;
    timer.start(std::max(0, int((next - now + 500000) / 1000000)));
  }

public:
  Player() {
    setWindowTitle("SingleDeck · Play");
    resize(1152, 720);
    setMinimumSize(640, 400);
    timer.setSingleShot(true);
    timer.setTimerType(Qt::PreciseTimer);
    connect(&timer, &QTimer::timeout, this, &Player::tick);
  }
  bool start(QString rom, QString dir, QString &err, int requested) {
    auto bin = QCoreApplication::applicationDirPath();
    auto pack = bin + "/../local-packs/wii";
    auto patched = bin + "/singledeck-obj-v1.so";
    bool actors = !QCoreApplication::arguments().contains("--stock") &&
                  QFileInfo::exists(pack + "/kuribo.png");
    auto path = qEnvironmentVariable("SINGLEDECK_CORE",
        actors && QFileInfo::exists(patched) ? patched : bin + "/melondsds-1.3.0_libretro.so");
    bool hd = requested > 1;
    scale = hd ? requested : 3;
    checkRenderer = hd;
    if (!core.open(path, rom, dir, err, hd, scale))
      return false;
    if (actors) {
      QString message;
      if (!core.loadActors(pack, message, QCoreApplication::arguments().contains("--wii-animations"),
                           QCoreApplication::arguments().contains("--wii-koopas")))
        qWarning().noquote() << "Using original sprites." << message;
      else
        qInfo() << "Wii Goomba poses loaded";
      core.setSpriteEnemies(QCoreApplication::arguments().contains("--sprite-enemies"));
    }
#ifdef SINGLEDECK_NATIVE
#ifdef SD_VULKAN_VIEW
    const auto args = QCoreApplication::arguments();
    if (!args.contains("--cpu-display") && !args.contains("--opengl") &&
        sd::VulkanView::accelerated()) {
      vulkan = std::make_unique<sd::VulkanView>(this);
      vulkan->compose = [this](auto &layers) { drawScene(nullptr, &layers); };
      vulkan->failed = [this] {
        // Never destroy the widget in its own render callback. Keep the live
        // core and the user's temporary game running on the raster presenter.
        if (auto *view = vulkan.release()) {
          view->hide();
          view->deleteLater();
          hint("Vulkan unavailable    ·    Using software display");
          update();
        }
      };
      vulkan->setGeometry(rect());
    } else if (args.contains("--vulkan")) {
      err = "A hardware Vulkan device is unavailable. Use --opengl or --cpu-display.";
      return false;
    } else
#endif
    if (!QCoreApplication::arguments().contains("--cpu-display") &&
        sd::Presentation::accelerated()) {
      display = std::make_unique<sd::Presentation>(this);
#else
    if (QOpenGLContext::globalShareContext() &&
        !QCoreApplication::arguments().contains("--cpu-display")) {
      display = std::make_unique<GameDisplay>(this, core);
#endif
      display->compose = [this](QPainter &p) { paintScene(p); };
      display->setGeometry(rect());
    }
    SDL_AudioSpec spec{};
    spec.freq = qRound(core.sampleRate());
    spec.format = AUDIO_S16SYS;
    spec.channels = 2;
    spec.samples = 512;
    device = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
    if (device) {
      core.audio = [this](const int16_t *data, size_t frames) {
        if (SDL_GetQueuedAudioSize(device) < core.sampleRate() * .32)
          SDL_QueueAudio(device, data, frames * 4);
      };
      SDL_PauseAudioDevice(device, 0);
    }
    running = true;
    clock.start();
    hint(device ? "Auto layout    ·    Hold Tab / L2 for touch    ·    F2 / R3 "
                  "to switch"
                : "Audio device unavailable");
    timer.start(0);
    return true;
  }
  ~Player() {
    core.audio = {};
    if (device)
      SDL_CloseAudioDevice(device);
  }
  void closeEvent(QCloseEvent *e) override {
    timer.stop();
    QString err;
    if (running && !core.flush(err)) {
      if (QMessageBox::warning(this, "Save failed", err + "\nClose anyway?",
                               QMessageBox::Yes | QMessageBox::No,
                               QMessageBox::No) != QMessageBox::Yes) {
        e->ignore();
        timer.start(0);
        return;
      }
    }
    e->accept();
  }
  void focusOutEvent(QFocusEvent *) override {
    keys.clear();
    pending = {-1, -1};
    stylus = {-1, -1};
    tap = 0;
  }
  void keyPressEvent(QKeyEvent *e) override {
    if (e->isAutoRepeat())
      return;
    keys.insert(e->key());
    switch (e->key()) {
    case Qt::Key_F1:
      if(core.actors()) hint(core.toggleEffect(3) ? "Bricks    ·    DS upscale" : (qEnvironmentVariableIsSet("SINGLEDECK_WII_BRICKS") ? "Bricks    ·    Wii" : "Bricks    ·    DS bevel"));
      break;
#ifndef SINGLEDECK_NATIVE
    case Qt::Key_F10:
      if(display) {
        display->softCRT=!display->softCRT;
        hint(display->softCRT ? "Soft CRT" : "Clean SDR");
        display->update();
      }
      break;
#endif
    case Qt::Key_F7:
    case Qt::Key_F8:
    case Qt::Key_F9:
      if(core.actors()){
        const int effect=e->key()-Qt::Key_F7;
        const char *labels[]={"Contact shadows","Atmospheric perspective","Coin and lamp glow"};
        hint(QString::fromLatin1(labels[effect])+(core.toggleEffect(effect) ? " on" : " off"));
      }
      break;
#ifndef SINGLEDECK_NATIVE
    case Qt::Key_F6:
      if (display) {
        display->sceneLight = !display->sceneLight;
        hint(display->sceneLight ? "Scene lighting on" : "Scene lighting off");
        display->update();
      }
      break;
#endif
    case Qt::Key_F5:
      if (core.actors()) {
        core.setSpriteEnemies(!core.spriteEnemies());
        if (core.spriteEnemies()) hint("Goombas & Koopas    ·    DS sprites");
        else if (core.actors()->usesDSKoopas()) hint("Wii Goombas    ·    DS Koopas");
        else hint("Goombas & Koopas    ·    Wii models");
      }
      break;
    case Qt::Key_F4:
      showRate = !showRate;
      break;
    case Qt::Key_F3:
      changeFilter();
      break;
    case Qt::Key_F2:
      cycle();
      break;
    case Qt::Key_Space:
      tap = 5;
      break;
    case Qt::Key_F11:
      fullscreen();
      break;
    case Qt::Key_Escape:
      if (isFullScreen())
        showNormal();
      else
        close();
      break;
    }
  }
  void keyReleaseEvent(QKeyEvent *e) override {
    if (!e->isAutoRepeat())
      keys.remove(e->key());
  }
  void pointer(QPoint pos) {
    if (touchRect.contains(pos))
      stylus = {(pos.x() - touchRect.x()) * 256 / touchRect.width(),
                (pos.y() - touchRect.y()) * 192 / touchRect.height()};
    else
      stylus = {-1, -1};
  }
  void mousePressEvent(QMouseEvent *e) override {
    if (!item.isEmpty() && QLineF(item.center(), e->pos()).length() <= item.width() * .5)
      tap = 5;
    else {
      pointer(e->pos());
      pending = stylus;
    }
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (e->buttons())
      pointer(e->pos());
  }
  void mouseReleaseEvent(QMouseEvent *) override { stylus = {-1, -1}; }
  void resizeEvent(QResizeEvent *) override {
    if (auto *screen = presenter())
      screen->setGeometry(rect());
  }
  void paintEvent(QPaintEvent *) override {
    if (presenter())
      return;
    QPainter p(this);
    paintScene(p);
  }
  void paintScene(QPainter &p) { drawScene(&p); }
  void drawScene(QPainter *output
#ifdef SD_VULKAN_VIEW
                 , std::vector<sd::ViewLayer> *layers = nullptr
#endif
                 ) {
    // The layout and hit targets stay identical across presenters. Vulkan
    // receives the LCDs, the remastered planes and small HUD panels directly.
    const bool smooth = filter != Filter::Original;
    auto image = [&](QRectF target, const QImage &src) {
      if (src.isNull() || target.isEmpty())
        return;
#ifdef SD_VULKAN_VIEW
      if (layers) {
        layers->push_back({src, target, smooth});
        return;
      }
#endif
      output->drawImage(target, src);
    };
    auto region = [&](QRect bounds, auto draw) {
#ifdef SD_VULKAN_VIEW
      if (layers) {
        if (bounds.isEmpty())
          return;
        const qreal ratio = devicePixelRatioF();
        QImage plate(bounds.size() * ratio, QImage::Format_ARGB32_Premultiplied);
        plate.setDevicePixelRatio(ratio);
        plate.fill(Qt::transparent);
        QPainter p(&plate);
        p.translate(-bounds.topLeft());
        p.setRenderHint(QPainter::SmoothPixmapTransform, smooth);
        draw(p);
        p.end();
        layers->push_back({plate, bounds, true});
        return;
      }
#endif
      draw(*output);
    };
    QLinearGradient backdrop(0, 0, width(), height());
    backdrop.setColorAt(0, QColor("#16192f"));
    backdrop.setColorAt(1, QColor("#090c16"));
#ifdef SINGLEDECK_NATIVE
    if (core.enhancedTop().isNull() || (scene() != Level && scene() != Focus))
#endif
    {
#ifdef SD_VULKAN_VIEW
      if (layers) {
        static const QImage ramp = [] {
          QImage row(1, 256, QImage::Format_RGB32);
          QLinearGradient g(0, 0, 0, 256);
          g.setColorAt(0, QColor("#16192f"));
          g.setColorAt(1, QColor("#090c16"));
          QPainter p(&row);
          p.fillRect(row.rect(), g);
          p.end();
          return row;
        }();
        layers->push_back({ramp, rect(), true});
      } else
#endif
        output->fillRect(rect(), backdrop);
    }
    if (frame.isNull()) {
      region(QRect(width()/2-160, height()/2-24, 320, 48), [&](QPainter &p) {
        p.setPen(QColor("#d4d0fa"));
        p.drawText(rect(), Qt::AlignCenter,
                   checkRenderer ? QString("Preparing %1× OpenGL…").arg(scale)
                                 : "Starting cartridge…");
      });
      return;
    }
    int w = width(), h = height();
    Scene mode = scene();
    touchRect = {};
    item = {};
    int mainW = playfieldWidth(mode);
    int side = (mode == Focus || mode == Level) ? 0
               : mode == Menu
                   ? mainW
                   : std::min(w - mainW - 12,
                              mode == Map ? mainW / 2 - 12 : mainW / 3);
    int left = (w - mainW - (side ? side + 12 : 0)) / 2;
    QRect top(left, (h - mainW * 3 / 4) / 2, mainW, mainW * 3 / 4);
    if (output)
      output->setRenderHint(QPainter::SmoothPixmapTransform, smooth);

    int x = top.right() + 13;
    auto style = [&](QPainter &p) {
      QFont f = font();
      f.setBold(true);
      f.setPixelSize(std::clamp(w / 85, 11, 18));
      p.setFont(f);
      p.setPen(QColor("#d4d0fa"));
    };
    if (output)
      style(*output);
    if (mode == Menu)
      touchRect = QRect(x, top.y(), side, top.height());
#ifndef SINGLEDECK_NATIVE
    if (direct) {
      if (!display->draw(*output, top, touchRect, scale, filter, mode == Menu,
                         mode == Map)) {
        hint("Using compatibility display");
        return;
      }
    } else
#endif
    {
#ifdef SINGLEDECK_NATIVE
      if (!core.enhancedTop().isNull()) {
#ifdef SD_VULKAN_VIEW
        if (layers) {
          image(top, core.enhancedTop());
          QRect cells;
          const auto &ink = core.enhancedInk(cells);
          if (!cells.isEmpty()) {
            QTransform transform;
            transform.translate(top.x(), top.y());
            transform.scale(top.width() / 256., top.height() / 192.);
            image(transform.mapRect(QRectF(cells)), ink);
          }
        } else
#endif
        {
          if (mode == Level || mode == Focus)
            output->fillRect(rect(), Qt::black);
          core.paintEnhanced(*output, top);
        }
      } else
#endif
        image(top, upper.forWidth(qRound(mainW * devicePixelRatioF())));
      if (mode == Menu)
        image(touchRect, lower.forWidth(qRound(side * devicePixelRatioF())));
    }
    if (mode == Level && !lower.native().isNull()) {
      const auto &lcd = lower.native();
      const bool overlay = peek || keys.contains(Qt::Key_Tab);
      // Keep the playfield fixed when the touch LCD is requested.
      if (overlay) {
        const int unit = std::max(1, top.width() * 3 / 20);
        QRect panel(0, 0, 4 * unit, 3 * unit);
        panel.moveCenter(top.center());
#ifdef SD_VULKAN_VIEW
        if (layers) {
          static const QImage shade = [] {
            QImage pixel(1, 1, QImage::Format_ARGB32_Premultiplied);
            pixel.fill(qRgba(0, 0, 0, 107));
            return pixel;
          }();
          image(top, shade);
        } else
#endif
          output->fillRect(top, QColor(0, 0, 0, 107));
        region(panel.adjusted(-8,-8,8,8), [&](QPainter &p) {
          p.save();
          p.setRenderHint(QPainter::Antialiasing);
          p.setPen(QPen(QColor(255,255,255,205), 2));
          p.setBrush(QColor(13,22,34));
          p.drawRoundedRect(panel.adjusted(-6,-6,6,6), 9, 9);
          if (filter == Filter::Illustrated)
            p.drawImage(panel, panelArt.render(1, lcd, {0,0,256,192},
                        panel.size() * devicePixelRatioF()));
          else p.drawImage(panel, lower.image());
          p.restore();
        });
        if (!actionOnTouch) touchRect = panel;
      } else if (!actionOnTouch) {
        // Keep the reserve below and left of the coin even in a pillarboxed view.
        const qreal unit = top.width() / 256.;
        const QPoint center = top.topLeft() + QPoint(qRound(15*unit), qRound(33*unit));
        const int size = std::max(1, qRound(18*unit));
        const int hit = std::max(1, qRound(28*unit));
        QRect bubble(0,0,size,size);
        bubble.moveCenter(center);
        item = QRect(0,0,hit,hit);
        item.moveCenter(center);
        const auto *pack=core.actors();
        image(bubble, panelArt.reserve(lcd, qRound(size*devicePixelRatioF()),
              pack ? &pack->spawn.powers.art : nullptr));
      }
    }
    if (mode == Map) {
      int panelPixels = qRound(side * devicePixelRatioF());
      region(QRect(x, 0, side, h), [&](QPainter &p) {
        p.save();
        style(p);
        paintHud(p, lower.forWidth(panelPixels), mode, QRect(x, 0, side, h),
                 touchRect, item, !actionOnTouch,
                 direct && filter == Filter::Illustrated ? &panelArt : nullptr);
        p.restore();
      });
    }
    if (actionOnTouch) touchRect = top;
    if (mode == Level && touchRect.isEmpty()) stylus = pending = {-1,-1};
    if (showRate) {
      QRect counter(8, 8, 235, 30);
      region(counter, [&](QPainter &p) {
        style(p);
        p.fillRect(counter, QColor(17, 18, 34, 222));
        p.drawText(counter, Qt::AlignCenter,
#ifdef SINGLEDECK_NATIVE
                 QString("%1 ticks/s   ·   %2")
#else
                 QString("%1 fps   ·   %2")
#endif
                     .arg(rate, 0, 'f', 1)
                     .arg(direct                ? QString("%1× GPU").arg(scale)
#ifdef SD_VULKAN_VIEW
                          : vulkan ? "Vulkan"
#endif
#ifdef SINGLEDECK_NATIVE
                          : display ? "OpenGL"
#endif
                          : frame.width() > 256 ? "GL copy"
                                                : "Software"));
      });
    }
    if (clock.elapsed() < until) {
      QRect banner(0, h - 40, w, 40);
      region(banner, [&](QPainter &p) {
        style(p);
        p.fillRect(banner, QColor(20, 16, 45, 226));
        p.drawText(banner, Qt::AlignCenter, notice);
      });
    }
  }
};

class Launcher : public QWidget {
  QLabel *file = new QLabel, *status = new QLabel;
  QPushButton *play = new QPushButton("Play  →");
  QComboBox *hd = new QComboBox;
  QString rom;
  QSettings settings;
  std::unique_ptr<Player> player;
  Pad gamepad;
  QTimer poll;
  bool held = false;

public:
  Launcher() {
    setWindowTitle("SingleDeck");
    resize(850, 620);
    setAcceptDrops(true);
    setStyleSheet(R"(
 QWidget {background:#131324;color:#faf8ff;font-size:15px;}
 QLabel#brand {font-size:21px;font-weight:900;}
 QLabel#muted {color:#bdbad4;font-size:14px;}
 QPushButton {background:#302d47;border:none;border-radius:12px;font-weight:700;padding:15px 23px;}
 QPushButton:hover, QPushButton:focus {background:#494361;}
 QPushButton#play {background:#ffdc8a;color:#211c39;}
 QPushButton#play:focus {border:2px solid white;}
 QPushButton#play:hover {background:#fff0ca;}
 QPushButton#play:disabled {background:#39364e;color:#9690ac;}
 )");
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(32, 22, 32, 24);
    box->setSpacing(17);
    auto *head = new QHBoxLayout;
    auto label = [](QString s, QString id = "muted") {
      auto l = new QLabel(s);
      l->setObjectName(id);
      return l;
    };
    head->addWidget(label("◈  SingleDeck", "brand"));
    head->addStretch();
    head->addWidget(label("AUTO LAYOUT    •    DS"));
    box->addLayout(head);
    box->addWidget(new Banner, 1);
    auto *row = new QHBoxLayout;
    auto *choose = new QPushButton("Choose ROM");
    file->setTextFormat(Qt::PlainText);
    file->setMinimumWidth(120);
    file->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    row->addWidget(file, 1);
    row->addWidget(choose);
    row->addWidget(play);
    play->setObjectName("play");
    box->addLayout(row);
    status->setWordWrap(true);
    status->setObjectName("muted");
    box->addWidget(status);
    auto *controls = new QHBoxLayout;
    auto *picture = new QComboBox;
    for (auto name : filterNames)
      picture->addItem(name);
    picture->setCurrentIndex(
        int(validFilter(settings.value("picture", 0).toInt())));
    picture->setStyleSheet(
        "QComboBox {background:#302d47;border-radius:8px;padding:8px 20px 8px "
        "12px;} QAbstractItemView "
        "{background:#302d47;selection-background-color:#584e82;}");
    connect(picture, &QComboBox::currentIndexChanged, this,
            [this](int n) { settings.setValue("picture", n); });
    hd->addItem("Software · Fast", 1);
    hd->addItem("3× GPU · Balanced", 3);
    hd->addItem("4× GPU · Detail", 4);
    hd->addItem("8× GPU · Ultra", 8);
    hd->setStyleSheet(picture->styleSheet());
    auto args = QCoreApplication::arguments();
    int fallback =
        settings.contains("hd") && !settings.value("hd").toBool() ? 0 : 2;
    hd->setCurrentIndex(
        args.contains("--software") ? 0
        : args.contains("--ultra") ? 3
        : args.contains("--detail") ? 2
        : args.contains("--hd")
            ? 1
            : std::clamp(settings.value("renderer", fallback).toInt(), 0, 3));
    connect(hd, &QComboBox::currentIndexChanged, this,
            [this](int i) { settings.setValue("renderer", i); });
    controls->addWidget(label("Picture   /   F3"));
    controls->addWidget(picture);
    controls->addStretch();
    controls->addWidget(hd);
    box->addLayout(controls);
    auto *line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet("color:#37344d");
    box->addWidget(line);
    box->addWidget(
        label("F2 / R3   Layout   ·   F4   Speed   ·   Tab / L2   Touch "
              "     ·      Space / RT   Reserve item"));
    box->addWidget(label("Arrows   Move      ·      Z X A S   B A Y X      ·   "
                         "   Enter   Start      ·      F11 / L3   Fullscreen"));
    connect(choose, &QPushButton::clicked, this, [this] {
      auto path = QFileDialog::getOpenFileName(
          this, "Select your cartridge dump", rom, "Nintendo DS (*.nds *.NDS)");
      if (!path.isEmpty())
        select(path);
    });
    connect(play, &QPushButton::clicked, this, [this] { launch(); });
    select(settings.value("rom").toString());
    connect(&poll, &QTimer::timeout, this, [this, choose] {
      if (!isActiveWindow() || !isVisible())
        return;
      gamepad.update();
      if (gamepad.held(SDL_CONTROLLER_BUTTON_DPAD_LEFT))
        choose->setFocus();
      if (gamepad.held(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) && play->isEnabled())
        play->setFocus();
      bool pressed = gamepad.held(SDL_CONTROLLER_BUTTON_A) ||
                     gamepad.held(SDL_CONTROLLER_BUTTON_START);
      if (pressed && !held) {
        held = true;
        if (choose->hasFocus() || !play->isEnabled())
          choose->click();
        else
          play->click();
      }
      held = pressed;
    });
    poll.start(35);
  }
  void select(QString path, bool homebrew = false) {
    QFile f(path);
    QByteArray code;
    if (!path.isEmpty() && f.open(QFile::ReadOnly))
      code = f.read(16).mid(12, 4);
    bool ok = code.size() == 4 && (homebrew || code.startsWith("A2D"));
    rom = ok ? QFileInfo(path).absoluteFilePath() : QString();
    play->setEnabled(ok);
    file->setText(ok ? QFileInfo(path).fileName() : "Drop your .nds file here");
    file->setToolTip(rom);
    status->setText(ok ? (homebrew ? "Homebrew session"
                                   : "Cartridge " + QString::fromLatin1(code) +
                                         "   ·   Automatic level HUD, world "
                                         "map and dual-screen menus.")
                    : path.isEmpty()
                        ? "Choose your own New Super Mario Bros. DS dump. Your "
                          "original file stays in place."
                        : "Could not read a New Super Mario Bros. DS cartridge "
                          "header (A2D).");
    if (ok && !homebrew) {
      settings.setValue("rom", rom);
      play->setFocus();
    }
  }
  bool launch() {
    if (rom.isEmpty())
      return false;
    QFile f(rom);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!f.open(QFile::ReadOnly) || !hash.addData(&f)) {
      status->setText("Could not read cartridge.");
      return false;
    }
    QString dir = storage() + "/saves/" + hash.result().toHex();
    QString error;
    player = std::make_unique<Player>();
    if (!player->start(rom, dir, error,
                       hd->currentData().toInt())) {
      player.reset();
      status->setText(error);
      qWarning() << error;
      return false;
    }
    if (QCoreApplication::arguments().contains("--fullscreen"))
      player->showFullScreen();
    else
      player->show();
    poll.stop();
    hide();
    return true;
  }
  void dragEnterEvent(QDragEnterEvent *e) override {
    if (e->mimeData()->hasUrls())
      e->acceptProposedAction();
  }
  void dropEvent(QDropEvent *e) override {
    auto urls = e->mimeData()->urls();
    if (!urls.isEmpty())
      select(urls.first().toLocalFile());
  }
};
int main(int argc, char **argv) {
  QSurfaceFormat glFormat;
  glFormat.setRenderableType(QSurfaceFormat::OpenGL);
  glFormat.setVersion(3, 2);
  glFormat.setProfile(QSurfaceFormat::CoreProfile);
  glFormat.setSwapInterval(0);
  QSurfaceFormat::setDefaultFormat(glFormat);
  QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
  QApplication app(argc, argv);
  app.setApplicationName("SingleDeck");
  QCommandLineParser cli;
  cli.addHelpOption();
  cli.addOption({"hd", "Request 3× OpenGL."});
  cli.addOption({"detail", "Request 4× OpenGL."});
  cli.addOption({"ultra", "Request 8× OpenGL for higher quality 3D."});
  cli.addOption({"cpu-display", "Disable shared GPU presentation."});
  cli.addOption({"software", "Use native-resolution software rendering."});
  cli.addOption(
      {"homebrew", "Allow a homebrew .nds test file for this invocation."});
  cli.addOption({"stock", "Disable local actor replacements and prefer the stock core."});
  cli.addOption({"sprite-enemies", "Start with DS Goomba and Koopa sprites. F5 switches styles."});
  cli.addOption({"wii-koopas", "Use the original v68 Wii Koopa poses."});
  cli.addOption({"wii-animations", "Use v65 Wii walk and recovery clips instead of DS-timed enemy poses."});
  cli.addOption({"fullscreen", "Start the game in fullscreen."});
  cli.addPositionalArgument("rom", "Game to boot directly.", "[rom]");
  cli.process(app);
  if (cli.isSet("ultra") + cli.isSet("hd") + cli.isSet("detail") + cli.isSet("software") > 1)
    cli.showHelp(1);
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  SDL_Init(SDL_INIT_AUDIO);
  SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
  std::signal(SIGTERM, [](int) { stopRequested = 1; });
  std::signal(SIGINT, [](int) { stopRequested = 1; });
  QTimer shutdown;
  QObject::connect(&shutdown, &QTimer::timeout, []() {
    if (stopRequested) {
      stopRequested = 0;
      QApplication::closeAllWindows();
    }
  });
  shutdown.start(150);
  int result;
  {
    Launcher window;
    window.show();
    if (!cli.positionalArguments().isEmpty()) {
      bool test = cli.isSet("homebrew");
      window.select(cli.positionalArguments().first(), test);
      if (!window.launch() && test)
        return 1;
    }
    result = app.exec();
  }
  SDL_Quit();
  return result;
}
