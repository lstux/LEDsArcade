#include "Maze.h"
#include <cmath>
#include "../core/Storage.h"

static const float ACCEL = 140.0f;     // px/s² pour 1 g d'inclinaison
static const float KEY_ACCEL = 0.35f;  // une flèche vaut une inclinaison de 0,35 g
static const float FRICTION = 2.5f;    // 1/s
static const float VMAX = 28.0f;       // px/s
static const uint32_t WIN_MS = 900;

static const RGB WALL(30, 50, 140), BALL(255, 240, 160), EXIT(0, 255, 90);

void Maze::begin() {
  state_ = State::TITLE;
  high_ = Storage::loadHighscore("maze");
  exit_ = startPending_ = false;
  keyX_ = keyY_ = 0;
  shakes_ = m_.shakes;
  W_ = H_ = 0;
}

void Maze::layout(int W, int H) {
  W_ = W;
  H_ = H;
  cw_ = (W - 1) / 2;
  ch_ = (H - 1) / 2;
  gw_ = cw_ * 2 + 1;
  gh_ = ch_ * 2 + 1;
  ox_ = (W - gw_) / 2;
  oy_ = (H - gh_) / 2;
  grid_.assign((size_t)gw_ * gh_, 1);
  stack_.reserve((size_t)cw_ * ch_);
  dist_.assign((size_t)cw_ * ch_, -1);
  if (state_ != State::TITLE) state_ = State::TITLE;
}

bool Maze::wall(int x, int y) const {
  if (x < 0 || y < 0 || x >= gw_ || y >= gh_) return true;
  return grid_[(size_t)y * gw_ + x] != 0;
}

uint32_t Maze::levelMs() const {
  // Plus de temps pour les grands labyrinthes, un peu moins à chaque niveau.
  const uint32_t base = 20000 + (uint32_t)cw_ * ch_ * 250;
  const uint32_t cut = (level_ - 1) * 4000;
  return cut + 15000 >= base ? 15000 : base - cut;
}

// Parcours en profondeur aléatoire : labyrinthe parfait (un seul chemin entre deux cases).
void Maze::generate() {
  std::fill(grid_.begin(), grid_.end(), 1);
  auto open = [&](int gx, int gy) { grid_[(size_t)gy * gw_ + gx] = 0; };
  std::vector<uint8_t>& g = grid_;
  stack_.clear();
  open(1, 1);
  stack_.push_back(0);
  static const int DX[4] = {1, -1, 0, 0}, DY[4] = {0, 0, 1, -1};
  while (!stack_.empty()) {
    const int c = stack_.back(), cx = c % cw_, cy = c / cw_;
    int dirs[4], n = 0;
    for (int k = 0; k < 4; k++) {
      const int nx = cx + DX[k], ny = cy + DY[k];
      if (nx < 0 || ny < 0 || nx >= cw_ || ny >= ch_) continue;
      if (!g[(size_t)(ny * 2 + 1) * gw_ + nx * 2 + 1]) continue;  // déjà visitée
      dirs[n++] = k;
    }
    if (!n) {
      stack_.pop_back();
      continue;
    }
    const int k = dirs[random(0, n)];
    const int nx = cx + DX[k], ny = cy + DY[k];
    open(cx * 2 + 1 + DX[k], cy * 2 + 1 + DY[k]);
    open(nx * 2 + 1, ny * 2 + 1);
    stack_.push_back((uint16_t)(ny * cw_ + nx));
  }
  // Sortie : la case la plus éloignée du départ (parcours en largeur, la pile sert de file).
  std::fill(dist_.begin(), dist_.end(), -1);
  stack_.clear();
  stack_.push_back(0);
  dist_[0] = 0;
  int far = 0;
  for (size_t head = 0; head < stack_.size(); head++) {
    const int c = stack_[head], cx = c % cw_, cy = c / cw_;
    if (dist_[c] > dist_[far]) far = c;
    for (int k = 0; k < 4; k++) {
      const int nx = cx + DX[k], ny = cy + DY[k];
      if (nx < 0 || ny < 0 || nx >= cw_ || ny >= ch_) continue;
      if (g[(size_t)(cy * 2 + 1 + DY[k]) * gw_ + cx * 2 + 1 + DX[k]]) continue;  // mur entre les deux
      const int nc = ny * cw_ + nx;
      if (dist_[nc] >= 0) continue;
      dist_[nc] = dist_[c] + 1;
      stack_.push_back((uint16_t)nc);
    }
  }
  ex_ = (far % cw_) * 2 + 1;
  ey_ = (far / cw_) * 2 + 1;
}

void Maze::newGame() {
  level_ = 1;
  score_ = 0;
  newHigh_ = false;
  newLevel();
  state_ = State::PLAYING;
}

void Maze::newLevel() {
  generate();
  bx_ = by_ = 1.5f;
  vx_ = vy_ = 0;
  left_ = levelMs();
  winT_ = 0;
}

void Maze::finishLevel() {
  score_ += 10 * level_ + left_ / 1000;
  winT_ = WIN_MS;
}

void Maze::gameOver() {
  state_ = State::OVER;
  overSince_ = now_;
  if (score_ > high_) {
    high_ = score_;
    newHigh_ = true;
    Storage::saveHighscore("maze", high_);
  }
}

void Maze::pause() {
  if (state_ == State::PLAYING) state_ = State::PAUSED;
}

void Maze::resume() {
  if (state_ == State::PAUSED) state_ = State::PLAYING;
}

// Déplacement par petits pas, axe par axe : la bille ne traverse jamais un mur.
void Maze::moveBall(float dt) {
  const float ax = (m_.x + keyX_ * KEY_ACCEL) * ACCEL, ay = (m_.y + keyY_ * KEY_ACCEL) * ACCEL;
  vx_ += ax * dt;
  vy_ += ay * dt;
  const float f = 1.0f - FRICTION * dt;
  vx_ *= f > 0 ? f : 0;
  vy_ *= f > 0 ? f : 0;
  vx_ = std::fmax(-VMAX, std::fmin(VMAX, vx_));
  vy_ = std::fmax(-VMAX, std::fmin(VMAX, vy_));
  const float dist = std::fmax(std::fabs(vx_), std::fabs(vy_)) * dt;
  const int n = 1 + (int)(dist / 0.4f);
  const float sx = vx_ * dt / n, sy = vy_ * dt / n;
  for (int i = 0; i < n; i++) {
    float nx = bx_ + sx;
    if (wall((int)std::floor(nx), (int)by_)) {
      nx = sx > 0 ? std::floor(nx) - 0.001f : std::floor(bx_) + 0.0f;
      vx_ *= -0.25f;  // petit rebond
    }
    bx_ = nx;
    float ny = by_ + sy;
    if (wall((int)bx_, (int)std::floor(ny))) {
      ny = sy > 0 ? std::floor(ny) - 0.001f : std::floor(by_) + 0.0f;
      vy_ *= -0.25f;
    }
    by_ = ny;
  }
}

void Maze::update(uint32_t dt, uint32_t now) {
  now_ = now;
  t_ += dt;
  const bool shook = m_.shakes != shakes_;
  shakes_ = m_.shakes;
  if (shook && grid_.size() && (state_ == State::TITLE || (state_ == State::OVER && now - overSince_ > 800)))
    newGame();
  if (state_ != State::PLAYING || grid_.empty()) return;
  if (winT_) {  // animation de sortie puis niveau suivant
    winT_ = winT_ > dt ? winT_ - dt : 0;
    if (!winT_) {
      level_++;
      newLevel();
    }
    return;
  }
  left_ = left_ > dt ? left_ - dt : 0;
  if (!left_) {
    gameOver();
    return;
  }
  moveBall(dt / 1000.0f);
  if ((int)bx_ == ex_ && (int)by_ == ey_) finishLevel();
}

void Maze::handleInput(const InputEvent& e) {
  const bool press = e.phase == Phase::PRESS, rel = e.phase == Phase::RELEASE;
  const Key k = e.key;
  // Flèches maintenues : inclinaison virtuelle.
  if (k == Key::LEFT || k == Key::RIGHT || k == Key::UP || k == Key::DOWN) {
    const int8_t v = rel ? 0 : (k == Key::LEFT || k == Key::UP ? -1 : 1);
    if (k == Key::LEFT || k == Key::RIGHT) keyX_ = v;
    else keyY_ = v;
  }
  if (!press) return;
  switch (state_) {
    case State::TITLE:
      if (k == Key::BACK) exit_ = true;
      else if (k != Key::LEFT && k != Key::RIGHT && k != Key::UP && k != Key::DOWN) {
        if (grid_.empty()) startPending_ = true;
        else newGame();
      }
      break;
    case State::OVER:
      if (now_ - overSince_ < 800) break;
      if (k == Key::BACK) state_ = State::TITLE;
      else if (k == Key::ACTION || k == Key::ROTATE || k == Key::DROP || k == Key::SELECT || k == Key::PAUSE)
        newGame();
      break;
    case State::PAUSED:
      if (k == Key::BACK) state_ = State::TITLE;
      else if (k == Key::PAUSE || k == Key::ACTION || k == Key::SELECT || k == Key::ROTATE) resume();
      break;
    case State::PLAYING:
      if (k == Key::PAUSE || k == Key::BACK) pause();
      break;
  }
}

void Maze::render(Display& d) {
  if (d.width() != W_ || d.height() != H_) layout(d.width(), d.height());
  if (startPending_) {
    startPending_ = false;
    newGame();
  }
  d.clear();
  if (cw_ < 2 || ch_ < 2) {  // matrice trop petite
    d.drawLine(0, 0, W_ - 1, H_ - 1, RGB(255, 0, 0));
    d.drawLine(W_ - 1, 0, 0, H_ - 1, RGB(255, 0, 0));
    return;
  }
  if (state_ == State::TITLE || state_ == State::OVER) {
    const bool over = state_ == State::OVER;
    // Fond : un labyrinthe qui défile doucement.
    for (int y = 0; y < H_; y++)
      for (int x = 0; x < W_; x++)
        if (((x + (t_ / 200)) % 4 == 0) || (y % 4 == 0 && (x / 4 + y / 4) % 2)) d.setPixel(x, y, WALL.scaled(70));
    char buf[12];
    const char* top = over ? "FIN" : "LABY";
    if (over) snprintf(buf, sizeof buf, "%lu", (unsigned long)score_);
    else snprintf(buf, sizeof buf, "%lu", (unsigned long)high_);
    const int ty = H_ >= 12 ? (H_ - 12) / 2 : (H_ - 5) / 2;
    d.fillRect(0, ty - 1, W_, 7, RGB());
    d.drawText((W_ - Display::textWidth(top)) / 2, ty, top, over ? RGB(255, 80, 40) : EXIT);
    if (H_ >= 12 && (over || high_ > 0)) {
      d.fillRect(0, ty + 6, W_, 7, RGB());
      d.drawText((W_ - Display::textWidth(buf)) / 2, ty + 7, buf,
                 over && newHigh_ ? RGB(255, 200, 0) : RGB(120, 120, 120));
    }
    return;
  }
  // Labyrinthe ; la rangée du haut sert de minuterie (orange → rouge).
  const uint32_t total = levelMs();
  const int timerPx = (int)((uint64_t)gw_ * left_ / (total ? total : 1));
  const RGB timerCol = left_ < 5000 ? RGB(255, 30, 0) : RGB(255, 140, 0);
  for (int y = 0; y < gh_; y++)
    for (int x = 0; x < gw_; x++) {
      if (!wall(x, y)) continue;
      RGB c = WALL;
      if (y == 0) c = x < timerPx ? timerCol.scaled(150) : WALL.scaled(90);
      d.setPixel(ox_ + x, oy_ + y, c);
    }
  const bool blink = (t_ / 250) % 2;
  if (winT_) {  // la sortie s'illumine
    const int r = (int)((WIN_MS - winT_) / 90);
    for (int y = -r; y <= r; y++)
      for (int x = -r; x <= r; x++)
        if (!wall(ex_ + x, ey_ + y)) d.setPixel(ox_ + ex_ + x, oy_ + ey_ + y, EXIT.scaled(120));
  } else {
    d.setPixel(ox_ + ex_, oy_ + ey_, blink ? EXIT : EXIT.scaled(90));
  }
  d.setPixel(ox_ + (int)bx_, oy_ + (int)by_, BALL);
  if (state_ == State::PAUSED) {
    d.fillRect(W_ / 2 - 3, H_ / 2 - 3, 2, 6, RGB(255, 255, 255));
    d.fillRect(W_ / 2 + 1, H_ / 2 - 3, 2, 6, RGB(255, 255, 255));
  }
}

static const char* const STATE_NAMES[] = {"title", "playing", "paused", "over"};

void Maze::status(JsonObject o) const {
  o["state"] = STATE_NAMES[(int)state_];
  o["score"] = score_;
  o["level"] = level_;
  o["high"] = high_;
  o["timeLeft"] = left_ / 1000;
}

void Maze::drawIcon(Display& d, int x, int y, uint32_t t) const {
  static const uint8_t ICON[8] = {0xFF, 0x81, 0xBD, 0xA5, 0xA5, 0xB5, 0x81, 0xFF};
  for (int j = 0; j < 8; j++)
    for (int i = 0; i < 8; i++)
      if (ICON[j] & (0x80 >> i)) d.setPixel(x + i, y + j, WALL);
  static const int8_t PATH[][2] = {{1, 1}, {2, 1}, {3, 1}, {4, 1}, {5, 1}, {6, 1}, {6, 2}, {6, 3}, {6, 4}, {6, 5}, {6, 6}};
  const int n = sizeof PATH / sizeof PATH[0];
  const int i = (int)((t / 180) % n);
  d.setPixel(x + 3, y + 3, (t / 250) % 2 ? EXIT : EXIT.scaled(90));
  d.setPixel(x + PATH[i][0], y + PATH[i][1], BALL);
}
