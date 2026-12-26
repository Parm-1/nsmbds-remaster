#include "backend.h"
#include "remaster.h"
#include <QJsonDocument>
#include <QJsonObject>
// Reuse the reference player for input, layouts, sound and LCD fallback.
#define main singledeck_reference_entry
#include "main.cpp"
#undef main

struct Backend::State {
  sd::LinuxBackend worker;
  sd::Remaster art;
  QImage enhanced;
  QString error;
  sd::Snapshot previous{};
  bool captured = false;
  bool gameplayOnTouch = false;
};
Backend::Backend() : state(std::make_unique<State>()) {}
Backend::~Backend() = default;
bool Backend::open(QString, QString rom, QString, QString &error, bool, int) {
  state = std::make_unique<State>();
  QStringList args{QFileInfo(rom).absoluteFilePath()};
  if (QCoreApplication::arguments().contains("--new-game"))
    args << "--new-game";
  if (!QCoreApplication::arguments().contains("--stock") &&
      !state->art.load(rom))
    qWarning() << "Native art pack unavailable, using original LCD output";
  args << "--no-classic";
  return state->worker.open(
      QCoreApplication::applicationDirPath() + "/native-game", error, args);
}
QImage Backend::run(unsigned buttons, int x, int y, bool illustrated) {
  sd::Snapshot frame{};
  state->enhanced = {};
  bool capture = illustrated && state->art.loaded();
  // One frame in flight. Present the LCD pair and PCM from the same
  // completed tick. Never predict input or discard simulation steps.
  if (!state->worker.step(buttons, x, y, frame, state->error, capture,
                          [&](const sd::Artwork &previous) {
                            if (state->captured && illustrated)
                              state->enhanced = state->art.compose(
                                  previous, state->previous.screens,
                                  state->previous.topIsMain);
                          }))
    return {};
  state->captured = capture;
  if (state->art.loaded())
    std::swap(frame, state->previous);
  state->gameplayOnTouch = !frame.screens.isNull() && !frame.topIsMain &&
      QJsonDocument::fromJson(frame.scene).object().value("scene") == "level";
  if (audio && !frame.audio.isEmpty())
    audio(reinterpret_cast<const int16_t *>(frame.audio.constData()),
          frame.audio.size() / 4);
  return frame.screens;
}
bool Backend::gameplayOnTouch() const { return state->gameplayOnTouch; }
const QImage &Backend::enhancedTop() const { return state->enhanced; }
const QImage &Backend::enhancedInk(QRect &cells) const {
  return state->art.foreground(cells);
}
void Backend::setHighDetail(bool enabled) { state->art.setHighDetail(enabled); }
void Backend::paintEnhanced(QPainter &p, QRect target) const {
  state->art.paint(p, target, state->enhanced);
}
double Backend::fps() const { return 33513982.0 / (355 * 6 * 263); }
double Backend::sampleRate() const { return 33513982.0 / 1024; }
QString Backend::lastError() const { return state->error; }
// No save file has been opened. Only the in-process cartridge buffer exists.
bool Backend::flush(QString &) { return true; }
const ActorPack *Backend::actors() const { return nullptr; }
bool Backend::loadActors(const QString &, QString &error, bool, bool) {
  error = "Native actor binding is not implemented";
  return false;
}
bool Backend::toggleEffect(int) { return false; }
void Backend::setSpriteEnemies(bool) {}
bool Backend::spriteEnemies() const { return true; }
void Backend::setDirect(bool) {}
unsigned Backend::beginDisplay() { return 0; }
void Backend::endDisplay() {}

int main(int argc, char **argv) {
  // The compositor owns the top-level swapchain, not the child widget.
  // One fractional game deadline already paces each frame.
  auto format = QSurfaceFormat::defaultFormat();
  format.setSwapInterval(0);
  QSurfaceFormat::setDefaultFormat(format);
  QApplication app(argc, argv);
  app.setApplicationName("SingleDeck Native Preview");
  QCommandLineParser cli;
  cli.addHelpOption();
  cli.addOption({"new-game", "Begin on the world map with a temporary save."});
  cli.addOption({"cpu-display", "Use the software window presenter."});
#ifdef SD_VULKAN_VIEW
  cli.addOption({"vulkan", "Use the Vulkan layer compositor."});
  cli.addOption({"opengl", "Use the OpenGL window presenter."});
#endif
  cli.addOption({"stock", "Use the original LCD layers."});
  cli.addOption({"fullscreen", "Start fullscreen."});
  cli.addPositionalArgument("rom", "Original US A2DE cartridge, read-only.");
  cli.process(app);
#ifdef SD_VULKAN_VIEW
  if (int(cli.isSet("vulkan")) + int(cli.isSet("opengl")) +
          int(cli.isSet("cpu-display")) >
      1)
    cli.showHelp(2);
#endif
  if (cli.positionalArguments().size() != 1)
    cli.showHelp(2);
  SDL_Init(SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER);
  int result = 1;
  {
    Player player;
    QString error;
    if (player.start(cli.positionalArguments().first(), {}, error, 1)) {
      player.setWindowTitle(
          "SingleDeck Native Preview · Temporary session · No saves");
      if (cli.isSet("fullscreen"))
        player.showFullScreen();
      else
        player.show();
      result = app.exec();
    } else
      qCritical().noquote() << error;
  }
  SDL_Quit();
  return result;
}
