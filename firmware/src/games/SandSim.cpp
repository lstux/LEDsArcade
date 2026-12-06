#include "SandSim.h"

static int sgn(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

void SandSim::resize(int w, int h) {
  w_ = w > 0 ? w : 0;
  h_ = h > 0 ? h : 0;
  cells_.assign((size_t)w_ * h_, 0);
  count_ = 0;
}

void SandSim::clear() {
  std::fill(cells_.begin(), cells_.end(), 0);
  count_ = 0;
}

uint32_t SandSim::rnd() {  // xorshift32
  seed_ ^= seed_ << 13;
  seed_ ^= seed_ >> 17;
  seed_ ^= seed_ << 5;
  return seed_;
}

bool SandSim::add(int x, int y, uint8_t color) {
  if (!in(x, y) || cells_[idx(x, y)] || !color) return false;
  cells_[idx(x, y)] = color;
  count_++;
  return true;
}

bool SandSim::tryMove(int x, int y, int mx, int my) {
  const int nx = x + mx, ny = y + my;
  if (!in(nx, ny) || cells_[idx(nx, ny)]) return false;
  cells_[idx(nx, ny)] = cells_[idx(x, y)];
  cells_[idx(x, y)] = 0;
  return true;
}

int SandSim::step(int dx, int dy) {
  if (!dx && !dy) return 0;
  // Deux directions de repli, à ±45° de la gravité.
  const int ax = sgn(dx - dy), ay = sgn(dx + dy);
  const int bx = sgn(dx + dy), by = sgn(dy - dx);
  flip_ = !flip_;
  int moved = 0;
  // On traite d'abord les grains les plus « en aval » : un grain ne bouge qu'une fois par pas.
  auto visit = [&](int x, int y) {
    if (!cells_[idx(x, y)]) return;
    if (tryMove(x, y, dx, dy)) {
      moved++;
      return;
    }
    const bool aFirst = rnd() & 1;
    if (aFirst ? tryMove(x, y, ax, ay) || tryMove(x, y, bx, by) : tryMove(x, y, bx, by) || tryMove(x, y, ax, ay))
      moved++;
  };
  const bool xRev = dx > 0 || (dx == 0 && flip_);
  const bool yRev = dy > 0 || (dy == 0 && flip_);
  if (dy != 0) {
    for (int j = 0; j < h_; j++) {
      const int y = yRev ? h_ - 1 - j : j;
      for (int i = 0; i < w_; i++) visit(xRev ? w_ - 1 - i : i, y);
    }
  } else {
    for (int i = 0; i < w_; i++) {
      const int x = xRev ? w_ - 1 - i : i;
      for (int j = 0; j < h_; j++) visit(x, yRev ? h_ - 1 - j : j);
    }
  }
  return moved;
}

void SandSim::scatter(int dx, int dy, int strength) {
  if (w_ == 0 || h_ == 0) return;
  const int n = count_ / 3 + 1;
  for (int k = 0; k < n; k++) {
    const int x = rnd() % w_, y = rnd() % h_;
    if (!cells_[idx(x, y)]) continue;
    // Saut à l'opposé de la gravité (ou au hasard si elle est nulle), avec un peu de dispersion.
    int jx = -dx * (1 + (int)(rnd() % strength)) + (int)(rnd() % 3) - 1;
    int jy = -dy * (1 + (int)(rnd() % strength)) + (int)(rnd() % 3) - 1;
    if (!dx && !dy) {
      jx = (int)(rnd() % (2 * strength + 1)) - strength;
      jy = (int)(rnd() % (2 * strength + 1)) - strength;
    }
    const int nx = x + jx, ny = y + jy;
    if (in(nx, ny) && !cells_[idx(nx, ny)]) {
      cells_[idx(nx, ny)] = cells_[idx(x, y)];
      cells_[idx(x, y)] = 0;
    }
  }
}
