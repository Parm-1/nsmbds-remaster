#pragma once
#include <QByteArray>
#include <QImage>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>

namespace sd {
struct Artwork;
// Snapshots are owned by the caller and survive the next step or worker exit.
struct Snapshot {
  uint32_t tick;
  bool topIsMain;
  QImage screens; // Physical top above bottom, RGBA8888.
  QByteArray classic, audio, scene;
};

// Single calling thread, one completed simulation step per request.
class LinuxBackend {
public:
  LinuxBackend();
  ~LinuxBackend();
  bool open(const QString &executable, QString &error,
            const QStringList &args = {});
  bool step(unsigned buttons, int x, int y, Snapshot &out, QString &error,
            bool captureArt = false,
            // Runs synchronously while the worker owns the other slot.
            // Must not reenter this backend or retain the borrowed view.
            const std::function<void(const Artwork &)> &composePrevious = {});
  // Borrowed after a successful step until the next step or close.
  const Artwork &artwork() const;
  void close();

private:
  struct State;
  std::unique_ptr<State> state;
};
} // namespace sd
