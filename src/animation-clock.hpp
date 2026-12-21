#pragma once
#include <algorithm>

struct AnimationClock {
  double debt = 0;
  double advance(float seconds) {
    debt = std::min(1.0, debt + std::max(0.0, double(seconds)));
    const double step = std::min(debt, 0.25);
    debt -= step;
    return step;
  }
  void reset() { debt = 0; }
};
