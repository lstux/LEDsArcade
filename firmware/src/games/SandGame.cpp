#include "SandGame.h"

static const uint32_t STEP_MS = 16;  // ~60 pas de simulation par seconde

void SandGame::begin() {
  state_ = State::PLAYING;
  W_ = H_ = 0;  // layout() au prochain rendu
  pouring_ = exit_ = false;
  acc_ = pourAcc_ = 0;
  shakes_ = m_.shakes;
}

void SandGame::layout(int W, int H) {
  W_ = W;
  H_ = H;
  sim_.resize(W, H);
  fill();
}

// Remplissage de départ : bandes de couleurs sur le bas de la matrice (~40 %).
void SandGame::fill() {
  sim_.clear();
  const int rows = H_ * 2 / 5;
  for (int y = H_ - 1; y >= H_ - rows && y >= 0; y--) {
    const uint8_t c = (uint8_t)(1 + ((H_ - 1 - y) / 2 * 37 + hue_) % 255);
    for (int x = 0; x < W_; x++)
      if (sim_.rnd() % 8) sim_.add(x, y, c);
  }
}

void SandGame::update(uint32_t dt, uint32_t now) {
  if (state_ != State::PLAYING || W_ == 0) return;
  int dx, dy;
  gravityDir(m_.x, m_.y, 0.2f, dx, dy);

  if (m_.shakes != shakes_) {
    shakes_ = m_.shakes;
    sim_.scatter(dx, dy, 4);
  }
  if (pouring_) {
    pourAcc_ += dt;
    const int maxGrains = W_ * H_ * 7 / 10;
    // Source au milieu du bord opposé à la gravité.
    const int sx = W_ / 2 - dx * (W_ / 2 - 1), sy = (dx || dy) ? H_ / 2 - dy * (H_ / 2 - 1) : 0;
    while (pourAcc_ >= 25) {
      pourAcc_ -= 25;
      if (sim_.count() >= maxGrains) break;
      sim_.add(sx + (int)(sim_.rnd() % 3) - 1, sy, hue_ ? hue_ : 1);
    }
  }
  acc_ += dt;
  int steps = 0;
  while (acc_ >= STEP_MS && steps < 4) {
    acc_ -= STEP_MS;
    sim_.step(dx, dy);
    steps++;
  }
  if (acc_ > STEP_MS * 4) acc_ = 0;
}

void SandGame::render(Display& d) {
  if (d.width() != W_ || d.height() != H_) layout(d.width(), d.height());
  d.clear();
  for (int y = 0; y < H_; y++)
    for (int x = 0; x < W_; x++) {
      const uint8_t c = sim_.at(x, y);
      if (c) d.setPixel(x, y, hsv(c, 230, state_ == State::PAUSED ? 70 : 255));
    }
  if (state_ == State::PAUSED) {
    d.fillRect(W_ / 2 - 3, H_ / 2 - 3, 2, 6, RGB(255, 255, 255));
    d.fillRect(W_ / 2 + 1, H_ / 2 - 3, 2, 6, RGB(255, 255, 255));
  }
}

void SandGame::handleInput(const InputEvent& e) {
  const bool press = e.phase == Phase::PRESS;
  const Key k = e.key;
  if (state_ == State::PAUSED) {
    if (press && k == Key::BACK) exit_ = true;
    else if (press) resume();
    return;
  }
  if (k == Key::ROTATE || k == Key::ACTION || k == Key::SELECT || k == Key::UP) {
    if (press) pouring_ = true;
    else if (e.phase == Phase::RELEASE) pouring_ = false;
    return;
  }
  if (!press && e.phase != Phase::REPEAT) return;
  if (k == Key::LEFT || k == Key::RIGHT) hue_ = (uint8_t)(hue_ + (k == Key::RIGHT ? 23 : -23));
  else if (press && k == Key::DROP) {
    if (sim_.count() > 0) sim_.clear();
    else fill();
  } else if (press && k == Key::PAUSE) pause();
  else if (press && k == Key::BACK) exit_ = true;
}

void SandGame::status(JsonObject o) const {
  o["state"] = state_ == State::PAUSED ? "paused" : "playing";
  o["grains"] = sim_.count();
}

void SandGame::drawIcon(Display& d, int x, int y, uint32_t t) const {
  // Petit tas de sable multicolore, un grain qui tombe.
  static const uint8_t h[8] = {0, 0, 1, 2, 2, 1, 0, 0};
  for (int i = 0; i < 8; i++)
    for (int j = 0; j <= h[i] + 1; j++) d.setPixel(x + i, y + 7 - j, hsv((uint8_t)(i * 30 + j * 50), 230, 255));
  d.setPixel(x + 4, y + (int)((t / 150) % 4), hsv(40, 230, 255));
}
