#pragma once
#include <QImage>
#include <memory>
struct ActorPack;
namespace sd {
struct Artwork;
struct Enemies;
class Remaster {

  std::unique_ptr<ActorPack> scene;
  std::unique_ptr<Enemies> enemies;
  QImage ink;
  QRect cells;
  bool highDetail = false;
  bool useEnemies = false;

public:
  Remaster();
  ~Remaster();
  bool loaded() const { return bool(scene); }
  bool load(const QString &rom);
  unsigned enemyTypes() const;
  int blockCount() const;
  int itemCells() const;
  void setHighDetail(bool enabled) { highDetail = enabled; }
  const QImage &foreground(QRect &bounds) const {
    bounds = cells;
    return ink;
  }
  // Paint the most recent compose result before advancing to the next tick.
  void paint(QPainter &p, QRect target, const QImage &base) const;
  QImage compose(const Artwork &a, const QImage &lcd, bool topIsMain);
};
} // namespace sd
