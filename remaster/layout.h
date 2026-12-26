#pragma once
#include <QImage>
#include <QRect>
#include <algorithm>

enum Scene { Menu, Map, Level, Focus };
inline const char *names[] = {"Menu", "Map", "Level", "Focus"};

// Fixed DS coordinates. Use color populations so score, lives, language,
// route geometry and the particular stored power-up can vary.
inline Scene classify(const QImage &bottom) {
  if (bottom.size() != QSize(256, 192))
    return Menu;
  auto count = [&](QRect area, auto match) {
    int hits = 0;
    for (int y = area.top(); y <= area.bottom(); ++y)
      for (int x = area.left(); x <= area.right(); ++x) {
        QRgb c = bottom.pixel(x, y);
        hits += match(qRed(c), qGreen(c), qBlue(c));
      }
    return hits;
  };
  int gray = count({12, 38, 232, 53}, [](int r, int g, int b) {
    return r > 110 && r < 199 && abs(g - r) < 16 && b >= r - 4 && b < r + 30;
  });
  int paper = count({0, 97, 256, 95}, [](int r, int g, int b) {
    return r > 175 && abs(r - g) < 32 && abs(b - g) < 26;
  });
  if (gray < 6400 || paper < 5800)
    return Menu;
  // A level has a nearly straight horizontal progress bar. Look for
  // the green outer ring in all four quadrants as a second cue.
  auto blue = [](int r, int g, int b) {
    return b > r + 26 && b > g + 12 && r < 120;
  };
  for (int y = 66; y <= 88; ++y)
    if (count({12, y, 232, 1}, blue) > 145)
      return Level;
  int quadrants = 0;
  for (int y : {116, 150})
    for (int x : {184, 218})
      if (count({x, y, 34, 34}, [](int r, int g, int b) {
            return g > 85 && g > r + 35 && g > b + 5;
          }) > 42)
        ++quadrants;
  if (quadrants == 4)
    return Level;
  int route = count({13, 37, 229, 53}, blue);
  int land = count({8, 105, 240, 69}, [](int r, int g, int b) {
    return std::max({r, g, b}) < 125;
  });
  return route > 100 && land > 1250 ? Map : Menu;
}

struct Detector {
  Scene active = Menu, candidate = Menu;
  int streak = 0;
  void observe(const QImage &frame) {
    auto next = classify(frame);
    if (next != candidate) {
      candidate = next;
      streak = 0;
    }
    if (++streak >= 3) {
      active = next;
      streak = 3;
    }
  }
};
