#include "backend.h"
#include "ext/host/classic_feed.h"
#include <QCoreApplication>
#include <QDebug>
#include <cstring>

template <class T> bool read(const QByteArray &blob, qint64 pos, T &dest) {
  if (pos < 0 || pos > blob.size() - qint64(sizeof(T)))
    return false;
  memcpy(&dest, blob.constData() + pos, sizeof(T));
  return true;
}
static bool check(const sd::Snapshot &frame, int tick, int x, QRgb touch) {
  ClassicHead head{};
  ClassicSprite sprite{};
  ClassicLine lines[192]{};
  if (frame.tick != unsigned(tick) || !frame.topIsMain ||
      frame.screens.size() != QSize(256, 384) ||
      !read(frame.classic, 0, head) || head.magic != CLASSIC_MAGIC ||
      head.version != CLASSIC_VERSION || head.extra != 0 ||
      head.turn != frame.tick || head.sprite_count != 1 ||
      !read(frame.classic, head.sprite_at, sprite) ||
      !read(frame.classic, head.line_at, lines) || sprite.x != 4096 * x ||
      sprite.y != 4096 * 40 || sprite.pa != 1 || sprite.pd != -1 ||
      (lines[95].weights & 255) != 3 || (lines[96].weights & 255) != 9)
    return false;
  for (int y = 0; y < 384; y++)
    for (int i = 0; i < 256; i++) {
      QRgb expected =
          y >= 192 ? touch
                   : (y == 52 && i >= x + 4 && i < x + 12 ? qRgb(251, 0, 0)
                                                          : qRgb(0, 0, 0));
      if (frame.screens.pixel(i, y) != expected) {
        qWarning() << "pixel mismatch" << i << y
                   << frame.screens.pixelColor(i, y) << QColor(expected);
        return false;
      }
    }
  return true;
}
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc != 2)
    return 2;
  sd::LinuxBackend backend;
  sd::Snapshot first{}, current{};
  QString error;
  auto worker = QString::fromLocal8Bit(argv[1]);
  const auto black = qRgb(0, 0, 0);
  // An exec failure and a process that exits before Ready must both be
  // recoverable.
  if (backend.open(worker + ".missing", error) ||
      backend.open("/bin/true", error))
    return 3;
  for (int run = 0; run < 2; run++) {
    if (!backend.open(worker, error)) {
      qWarning() << error;
      return 4;
    }
    for (int n = 1; n <= 120; n++) {
      bool pressed = n % 2 == 0;
      unsigned buttons = n == 1 ? 0 : n <= 61 ? 128 : 64;
      int x = 68 + (n <= 61 ? n - 1 : 121 - n);
      if (!backend.step(buttons, pressed ? 256 : -1, pressed ? 192 : 40,
                        current, error) ||
          !check(current, n, x, pressed ? qRgb(251, 186, 251) : black)) {
        qWarning() << "failed at tick" << n << error;
        return 5;
      }
      if (n == 1)
        first = current;
    }
    backend.close();
    if (!check(first, 1, 68, black) || backend.step(0, -1, -1, current, error))
      return 6;
  }
  qInfo() << "240 ticks matched on both screens, including frame retention and "
             "restart.";
}
