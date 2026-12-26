#include "backend.h"
#include "remaster.h"
#include "wire.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <algorithm>

// Deterministic, disposable first-level input recording. Keep the map opening
// pan, select the first node, settle the opening zoom, then run and jump.
static unsigned input(int n, bool enemies, bool items, bool goombaTurn,
                      bool vine, bool pipe = false) {
  constexpr unsigned right = 1u << 7;
  constexpr unsigned a = 1u << 8;
  if (n > 510 && n < 555)
    return right;
  if (n == 601)
    return a;
  if (items && n > 1010) {
    if (n > 1231)
      return 0;
    return right |
           (((n >= 1026 && n <= 1044) || (n >= 1165 && n <= 1168)) ? a : 0);
  }
  // Take the same approach to the brick, then enter the pipe, cross the
  // lower-screen room and return to the main course through the right wall.
  if (pipe && n > 2495) {
    if (n >= 2657 && n <= 2780)
      return 1u << 5;
    if ((n >= 2620 && n < 2657) || (n >= 2928 && n < 2955) ||
        (n >= 2976 && n < 3008) || (n >= 3070 && n < 3100))
      return right | a;
    return right;
  }
  // Hit the center brick, double back for the climb and hold Up through
  // the real room transition. No camera, power or entrance overrides.
  if ((vine || pipe) && n > 2400) {
    constexpr unsigned up = 1u << 4, left = 1u << 6;
    if (n <= 2425 || (n >= 2461 && n <= 2495) || (n >= 2532 && n <= 2549) ||
        (n >= 2692 && n <= 2724))
      return right | a;
    if (n >= 2550 && n <= 2575)
      return 0;
    if (n >= 2576 && n <= 2667)
      return left;
    if (n >= 2737 && n <= 2767)
      return right | a | up;
    if (n >= 2768 && n <= 2785)
      return right | up;
    return n >= 2786 && n < 3280 ? up : right;
  }
  // Release the controls after the third hill so the Goomba can reach the
  // pipe and turn while both sides of the turn remain visible.
  if (n <= 1010 || (!enemies && n > 1070) || (goombaTurn && n >= 1669))
    return 0;

  // Inclusive start, exclusive end. The short jump at 2012 stomps a Goomba.
  constexpr int jumps[][2] = {
      {1026, 1045}, {1172, 1192}, {1286, 1306}, {1350, 1370},
      {1607, 1627}, {1698, 1720}, {1767, 1787}, {1853, 1873},
      {2012, 2019}, {2168, 2188}, {2237, 2263},
  };
  for (const auto &jump : jumps)
    if (n >= jump[0] && n < jump[1])
      return right | a;
  return right;
}

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  auto args = app.arguments();
  bool itemRoute = args.size() == 4 && args[3] == "--item-route";
  bool goombaTurn = args.size() == 4 && args[3] == "--goomba-turn-route";
  bool vineRoute = args.size() == 4 && args[3] == "--vine-route";
  bool pipeRoute = args.size() == 4 && args[3] == "--pipe-route";
  bool enemyRoute = vineRoute || pipeRoute || goombaTurn ||
                    (args.size() == 4 && args[3] == "--enemy-route");
  if (args.size() < 3 || args.size() > 4 ||
      (args.size() == 4 && !itemRoute && !enemyRoute &&
       args[3] != "--new-game")) {
    qWarning() << "native-run CARTRIDGE TICKS "
                  "[--new-game|--enemy-route|--goomba-turn-route|--item-route|-"
                  "-vine-route|--pipe-route]";
    return 2;
  }
  int ticks = args[2].toInt();
  bool route = args.size() == 4;
  if (ticks <= 0 || ticks > 36000)
    return 2;
  sd::LinuxBackend core;
  QString error;
  QStringList options{QFileInfo(args[1]).absoluteFilePath()};
  if (route)
    options << "--new-game";
  const bool playback = qEnvironmentVariableIsSet("SD_PLAYBACK");
  if (playback)
    options << "--no-classic";
  if (!core.open(app.applicationDirPath() + "/native-game", error, options)) {
    qWarning() << error;
    return 3;
  }
  sd::Snapshot out{};
  QString last;
  QString proof = qEnvironmentVariable("SD_PROOF");
  sd::Remaster art;
  art.setHighDetail(qEnvironmentVariableIsSet("SD_DETAIL"));
  if (!proof.isEmpty() && !art.load(args[1]))
    return 8;
  QCryptographicHash digest(QCryptographicHash::Sha256);
  int samples = 0;
  bool heard = false, entered = false, moved = false, jumped = false;
  QJsonObject origin;
  for (int n = 1; n <= ticks; n++) {
    if (!core.step(
            route ? input(n, enemyRoute, itemRoute, goombaTurn, vineRoute, pipeRoute) : 0,
            -1, -1, out, error, !proof.isEmpty())) {
      qWarning() << error;
      return 4;
    }
    digest.addData(
        QByteArrayView(reinterpret_cast<const char *>(out.screens.constBits()),
                       out.screens.sizeInBytes()));
    digest.addData(out.audio);
    digest.addData(out.scene);
    QImage hd;
    if (!proof.isEmpty())
      hd = art.compose(core.artwork(), out.screens, out.topIsMain);
    if (!proof.isEmpty() && route &&
        (n == 1010 || n == 1050 || n == 1075 || n == 1076)) {
      auto &foot = core.artwork().foot;
      bool onFloor = (foot.flags & sd::SupportedPlayer) != 0;
      if (hd.isNull() || foot.zoom != 4096 ||
          onFloor != (n == 1010 || n == 1076)) {
        qWarning() << "Unexpected draw-side contact at tick" << n << foot.flags
                   << foot.zoom;
        return 12;
      }
    }
    bool itemFrame =
        itemRoute && (n == 1207 || n == 1215 || n == 1225 || n == 1266 ||
                      n == 1316 || n == 1325 || n == 1326 || n == 1380);
    bool vineFrame =
        vineRoute && (n == 2600 || n == 2780 || n == 2860 || n == 2950 ||
                      n == 3130 || n == 3230 || n == 3370);
    bool pipeFrame = pipeRoute && (n == 2640 || n == 2820 || n == 2920 ||
                                  n == 3000 || n == 3160 || n == 3400);
    if (itemRoute && !proof.isEmpty() && n >= 1216 && n <= 1326 &&
        (hd.isNull() || (art.itemCells() > 0) != (n < 1326))) {
      qWarning() << "Mushroom appearance mismatch at" << n << art.itemCells();
      return 14;
    }
    // Bits 3–5 identify the three Goomba cels the renderer samples in
    // addition to bit 0 for the family. The native route fixes their timing.
    int expectedEnemyInk = -1;
    if (enemyRoute && (n == 1160 || (!goombaTurn && n == 2042)))
      expectedEnemyInk = 1;
    if (goombaTurn && n >= 1883 && n <= 1890)
      expectedEnemyInk = 1 | (n == 1883 || n == 1890   ? 0
                              : n == 1885 || n == 1886 ? 32
                                                       : 16);
    bool stomp = enemyRoute && !goombaTurn && n >= 2043 && n <= 2073;
    if (stomp)
      expectedEnemyInk = 1 | 8;
    if (enemyRoute && !goombaTurn && n == 2074)
      expectedEnemyInk = 0;
    if (enemyRoute && !goombaTurn && n == 2390)
      expectedEnemyInk = 2;
    bool checkpoint = expectedEnemyInk >= 0 &&
                      (!stomp || n == 2043 || n == 2045 || n == 2073);
    if (!proof.isEmpty() && expectedEnemyInk >= 0) {
      if (qEnvironmentVariableIsSet("SINGLEDECK_NATIVE_SPRITES"))
        expectedEnemyInk = 0;
      if (checkpoint)
        qInfo() << "Enemy ink at" << n << art.enemyTypes();
      if (art.enemyTypes() != unsigned(expectedEnemyInk)) {
        qWarning() << "Enemy ink mismatch at" << n << art.enemyTypes()
                   << "expected" << expectedEnemyInk;
        return 13;
      }
    }
    if (!proof.isEmpty() && route &&
        (pipeFrame || vineFrame || itemFrame || checkpoint || (enemyRoute && n == 1640) ||
         n == 1010 || n == 1050 || n == 1110)) {
      if (itemFrame) {
        qInfo() << "Interaction" << n << "block faces" << art.blockCount()
                << "item cells" << art.itemCells();
        if (n == 1207 && !art.blockCount())
          return 15;
      }
      auto &a = core.artwork();
      auto &r = a.planes.lines[0];
      if (pipeFrame) {
        const bool lower = n >= 2820 && n <= 3160;
        if (out.topIsMain == lower || a.room != (lower ? 2 : 0) ||
            (lower && (r.ry[0] >> 8) != 48)) {
          qWarning() << "Unexpected pipe route display/room at" << n
                     << out.topIsMain << a.room << r.ry[0];
          return 19;
        }
      }
      if (vineFrame && a.room != int(n > 3000)) {
        qWarning() << "Unexpected vine route room at" << n << a.room;
        return 17;
      }
      if (!a.tiles.valid || hd.size() != QSize(1024, 768))
        return 11;
      qInfo() << "Art" << a.world << a.level << a.room << a.polygons.valid
              << r.valid << Qt::hex << r.disp << Qt::dec << r.cnt[2] << r.rx[0]
              << r.ry[0] << r.gardenMask << r.stepValid << hd.size();
      QString prefix = proof + "/" + QString::number(n);
      QImage composite(hd.size(), QImage::Format_RGB32);
      {
        QPainter painter(&composite);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        art.paint(painter, composite.rect(), hd);
      }
      if (!out.screens.copy(0, out.topIsMain ? 0 : 192, 256, 192).save(prefix + "-ds.png") ||
          !composite.save(prefix + "-hd.png"))
        return 9;
      for (int h : {1080, 2160}) {
        QImage screen(h * 16 / 9, h, QImage::Format_RGB32);
        screen.fill(Qt::black);
        QPainter painter(&screen);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        art.paint(painter,
                  QRect((screen.width() - h * 4 / 3) / 2, 0, h * 4 / 3, h), hd);
        painter.end();
        if (!screen.save(prefix + "-" + QString::number(h) + ".png"))
          return 10;
      }
    }
    auto state = QJsonDocument::fromJson(out.scene).object();
    auto scene = state["scene"].toString();
    if (scene.isEmpty() || state["frame"].toInt() != n ||
        out.classic.isEmpty() != playback) {
      qWarning() << "Incomplete tick" << n;
      return 5;
    }
    samples += out.audio.size() / 4;
    heard = heard || std::any_of(out.audio.cbegin(), out.audio.cend(),
                                 [](char c) { return c != 0; });
    auto players = state["players"].toArray();
    auto player =
        players.isEmpty() ? QJsonObject() : players.first().toObject();
    if (vineFrame) {
      int x = player["x"].toInt(), y = player["y"].toInt();
      qInfo() << "Vine" << n << x << y;
      if (scene != "level" || state["lives"].toInt() != 5 ||
          (n == 2860 && (x != 8983119 || y != -266 * 4096)) ||
          (n == 2950 && (x != 8983119 || y != -176 * 4096)) ||
          (n == 3130 && (x != 72 * 4096 || y != -496 * 4096)) ||
          (n == 3230 && (x != 72 * 4096 || y != -399 * 4096)) ||
          (n == 3370 && (x <= 160 * 4096 || y != -442 * 4096)))
        return 18;
    }
    if (scene == "level" && state["world"].toInt(-1) == 0 &&
        state["level"].toInt() == 1 && player["x"].isDouble() &&
        player["y"].isDouble()) {
      if (itemRoute && (n == 1325 || n == 1326) &&
          (state["score"].toInt() != 1200 ||
           player["power"].toInt() != n - 1325))
        return 16;
      entered = true;
      if (n == 1010)
        origin = player;
      if (n > 1010 && n <= 1070 && !origin.isEmpty()) {
        moved |= player["x"].toInt() > origin["x"].toInt() + 4096;
        jumped |= player["y"].toInt() > origin["y"].toInt() + 8 * 4096;
      }
    }
    if (last != scene || n % 120 == 0 || n == ticks || n == 1010 || n == 1050) {
      qInfo() << n << scene << "player" << player["x"].toInt()
              << player["y"].toInt() << "classic bytes" << out.classic.size()
              << "audio frames" << samples;
      last = scene;
    }
  }
  qInfo() << "LCD + audio + state digest" << digest.result().toHex();
  qInfo() << "nonzero audio" << heard << "entered 1-1" << entered << "moved"
          << moved << "jumped" << jumped;
  if (!route && ticks == 1500 && (!heard || last != "title"))
    return 7;
  return route && ticks >= 1070 && !(heard && entered && moved && jumped) ? 6
                                                                          : 0;
}
