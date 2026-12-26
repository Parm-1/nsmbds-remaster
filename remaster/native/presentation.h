#pragma once
#include <QOffscreenSurface>
#include <QOpenGLFunctions>
#include <QOpenGLWidget>
#include <QPainter>
#include <functional>

namespace sd {
// This widget only presents completed SDR images. Simulation, coverage
// masks and both LCDs remain on the same deterministic native path.
class Presentation final : public QOpenGLWidget {
public:
  std::function<void(QPainter &)> compose;

  explicit Presentation(QWidget *parent) : QOpenGLWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    auto f = format();
    f.setSwapInterval(0);
    setFormat(f);
  }
  static bool accelerated() {
    QOpenGLContext probe;
    if (!probe.create())
      return false;
    QOffscreenSurface surface;
    surface.setFormat(probe.format());
    surface.create();
    if (!surface.isValid() || !probe.makeCurrent(&surface))
      return false;
    QByteArray renderer(reinterpret_cast<const char *>(
        probe.functions()->glGetString(GL_RENDERER)));
    probe.doneCurrent();
    renderer = renderer.toLower();
    return !renderer.isEmpty() && !renderer.contains("llvmpipe") &&
           !renderer.contains("softpipe") && !renderer.contains("swrast") &&
           !renderer.contains("software rasterizer");
  }

private:
  void initializeGL() override {
    qInfo() << "Native presentation"
            << reinterpret_cast<const char *>(
                   context()->functions()->glGetString(GL_RENDERER));
  }
  void paintGL() override {
    QPainter painter(this);
    compose(painter);
  }
};
} // namespace sd
