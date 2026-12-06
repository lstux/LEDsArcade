#pragma once
// Simulation de sable (automate cellulaire) avec une gravité orientable en 8 directions.
// Portable, sans allocation après resize(). Utilisée par le jeu « Sable » et l'effet d'ambiance.
#include <cstdint>
#include <vector>

class SandSim {
 public:
  void resize(int w, int h);
  void clear();
  int width() const { return w_; }
  int height() const { return h_; }
  // 0 = vide, sinon couleur du grain (teinte 1..255).
  uint8_t at(int x, int y) const { return in(x, y) ? cells_[idx(x, y)] : 0; }
  bool add(int x, int y, uint8_t color);
  int count() const { return count_; }
  // Un pas de simulation ; dx, dy dans -1..1 (0,0 : rien ne bouge). Renvoie le nombre de grains déplacés.
  int step(int dx, int dy);
  // Secousse : projette des grains au hasard, à l'opposé de la gravité.
  void scatter(int dx, int dy, int strength);
  uint32_t rnd();

 private:
  bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w_ && y < h_; }
  int idx(int x, int y) const { return y * w_ + x; }
  bool tryMove(int x, int y, int mx, int my);
  std::vector<uint8_t> cells_;
  int w_ = 0, h_ = 0, count_ = 0;
  uint32_t seed_ = 0x9E3779B9u;
  bool flip_ = false;
};
