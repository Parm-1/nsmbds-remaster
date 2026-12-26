#pragma once
#include <QSemaphore>
#include <QThreadPool>
#include <algorithm>
#include <memory>

namespace sd {
// Only used on the main thread. Each task sees immutable sources and
// writes a disjoint range of preallocated rows or tile jobs.
template <typename Draw>
void drawRows(int start, int end, Draw draw, int maxWorkers = 2) {
  auto *pool = QThreadPool::globalInstance();
  int workers =
      std::min({maxWorkers, pool->maxThreadCount() - 1, end - start - 1});
  if (workers <= 0)
    return draw(start, end);
  auto done = std::make_shared<QSemaphore>();
  auto edge = [=](int n) { return start + (end - start) * n / (workers + 1); };
  for (int n = 0; n < workers; ++n)
    pool->start([=] {
      draw(edge(n), edge(n + 1));
      done->release();
    });
  draw(edge(workers), end);
  done->acquire(workers);
}
} // namespace sd
