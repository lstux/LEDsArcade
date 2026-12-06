#include "Tetris.h"
#include <math.h>
#include "../core/Storage.h"

// Formes en rotation 0 dans une boîte n x n : {x, y} x4, puis n.
struct Shape {
  int8_t c[4][2];
  int8_t n;
};
static const Shape SHAPES[7] = {
  {{{0, 1}, {1, 1}, {2, 1}, {3, 1}}, 4},  // I
  {{{0, 0}, {1, 0}, {0, 1}, {1, 1}}, 2},  // O
  {{{1, 0}, {0, 1}, {1, 1}, {2, 1}}, 3},  // T
  {{{1, 0}, {2, 0}, {0, 1}, {1, 1}}, 3},  // S
  {{{0, 0}, {1, 0}, {1, 1}, {2, 1}}, 3},  // Z
  {{{0, 0}, {0, 1}, {1, 1}, {2, 1}}, 3},  // J
  {{{2, 0}, {0, 1}, {1, 1}, {2, 1}}, 3},  // L
};
static const RGB COLORS[8] = {
  RGB(0, 0, 0),     RGB(0, 200, 255), RGB(255, 190, 0), RGB(170, 0, 255),
  RGB(0, 220, 0),   RGB(255, 0, 0),   RGB(0, 60, 255),  RGB(255, 100, 0),
};
static const char* const STATE_NAMES[] = {"title", "playing", "paused", "over"};

static const uint32_t LOCK_MS = 450;
static const uint32_t CLEAR_MS = 300;

void Tetris::begin() {
  state_ = State::TITLE;
  high_ = Storage::loadHighscore("tetris");
  exit_ = false;
  startPending_ = false;
  W_ = H_ = 0;  // forcera layout() au prochain rendu
  board_.clear();
}

void Tetris::layout(int W, int H) {
  W_ = W;
  H_ = H;
  bw_ = min(10, W);
  walls_ = W >= bw_ + 2 && W >= 12;
  bh_ = min(H, 32);
  ox_ = (W - bw_) / 2;
  oy_ = H - bh_;
  board_.assign((size_t)bw_ * bh_, 0);
  if (state_ != State::TITLE) state_ = State::TITLE;  // la grille a changé : partie perdue
}

int Tetris::nextFromBag() {
  if (bagPos_ >= 7) {  // sac de 7 pièces mélangées
    for (int i = 0; i < 7; i++) bag_[i] = i;
    for (int i = 6; i > 0; i--) {
      int j = random(0, i + 1);
      uint8_t t = bag_[i];
      bag_[i] = bag_[j];
      bag_[j] = t;
    }
    bagPos_ = 0;
  }
  return bag_[bagPos_++];
}

void Tetris::newGame() {
  std::fill(board_.begin(), board_.end(), 0);
  score_ = lines_ = 0;
  level_ = cfg_.tetrisStartLevel;
  bagPos_ = 7;
  next_ = nextFromBag();
  clearRows_ = 0;
  softDrop_ = false;
  newHigh_ = false;
  state_ = State::PLAYING;
  spawn();
}

void Tetris::spawn() {
  cur_.type = next_;
  next_ = nextFromBag();
  cur_.rot = 0;
  int n = SHAPES[cur_.type].n;
  cur_.x = (bw_ - n) / 2;
  cur_.y = cur_.type == 0 ? -1 : 0;
  fallAcc_ = lockAcc_ = 0;
  lockResets_ = 0;
  if (!fits(cur_)) gameOver();
}

void Tetris::gameOver() {
  state_ = State::OVER;
  overSince_ = now_;
  softDrop_ = false;
  if (score_ > high_) {
    high_ = score_;
    newHigh_ = true;
    Storage::saveHighscore("tetris", high_);  // une seule écriture, en fin de partie
  }
}

void Tetris::cells(const Piece& p, int8_t out[4][2]) const {
  const Shape& s = SHAPES[p.type];
  for (int i = 0; i < 4; i++) {
    int x = s.c[i][0], y = s.c[i][1];
    for (int r = 0; r < (p.rot & 3); r++) {  // rotation horaire
      int nx = s.n - 1 - y;
      y = x;
      x = nx;
    }
    out[i][0] = p.x + x;
    out[i][1] = p.y + y;
  }
}

bool Tetris::fits(const Piece& p) const {
  int8_t c[4][2];
  cells(p, c);
  for (auto& q : c) {
    if (q[0] < 0 || q[0] >= bw_ || q[1] >= bh_) return false;
    if (q[1] >= 0 && at(q[0], q[1])) return false;
  }
  return true;
}

bool Tetris::tryMove(int dx, int dy) {
  Piece p = cur_;
  p.x += dx;
  p.y += dy;
  if (!fits(p)) return false;
  cur_ = p;
  if (dx != 0 && lockAcc_ > 0 && lockResets_ < 15) {
    lockAcc_ = 0;
    lockResets_++;
  }
  return true;
}

bool Tetris::tryRotate(int dir) {
  static const int8_t KICKS[][2] = {{0, 0}, {-1, 0}, {1, 0}, {-2, 0}, {2, 0}, {0, -1}, {-1, -1}, {1, -1}};
  Piece p = cur_;
  p.rot = (p.rot + dir + 4) & 3;
  for (auto& k : KICKS) {
    Piece q = p;
    q.x += k[0];
    q.y += k[1];
    if (fits(q)) {
      cur_ = q;
      if (lockAcc_ > 0 && lockResets_ < 15) {
        lockAcc_ = 0;
        lockResets_++;
      }
      return true;
    }
  }
  return false;
}

void Tetris::lockPiece() {
  int8_t c[4][2];
  cells(cur_, c);
  for (auto& q : c) {
    if (q[1] < 0) {  // la pièce dépasse en haut : fin de partie
      gameOver();
      return;
    }
  }
  for (auto& q : c) at(q[0], q[1]) = cur_.type + 1;
  clearRows_ = 0;
  int n = 0;
  for (int y = 0; y < bh_; y++) {
    bool full = true;
    for (int x = 0; x < bw_ && full; x++) full = at(x, y) != 0;
    if (full) {
      clearRows_ |= (1UL << y);
      n++;
    }
  }
  if (n) {
    static const uint16_t PTS[5] = {0, 100, 300, 500, 800};
    score_ += PTS[min(n, 4)] * level_;
    lines_ += n;
    uint32_t lvl = cfg_.tetrisStartLevel + lines_ / 10;
    if (lvl > level_) level_ = lvl;
    clearT_ = 0;
  } else {
    spawn();
  }
}

void Tetris::hardDrop() {
  int d = 0;
  while (tryMove(0, 1)) d++;
  score_ += 2 * d;
  lockPiece();
}

int Tetris::gravityMs() const {
  float ms = 800.0f * powf(0.85f, (float)(level_ - 1));
  return max(50, (int)ms);
}

void Tetris::pause() {
  if (state_ == State::PLAYING) {
    state_ = State::PAUSED;
    softDrop_ = false;
  }
}

void Tetris::resume() {
  if (state_ == State::PAUSED) state_ = State::PLAYING;
}

void Tetris::update(uint32_t dt, uint32_t now) {
  now_ = now;
  titleT_ += dt;
  if (state_ != State::PLAYING || board_.empty()) return;

  if (clearRows_) {  // animation d'effacement des lignes
    clearT_ += dt;
    if (clearT_ >= CLEAR_MS) {
      int dst = bh_ - 1;
      for (int y = bh_ - 1; y >= 0; y--) {
        if (clearRows_ & (1UL << y)) continue;
        if (dst != y)
          for (int x = 0; x < bw_; x++) at(x, dst) = at(x, y);
        dst--;
      }
      for (; dst >= 0; dst--)
        for (int x = 0; x < bw_; x++) at(x, dst) = 0;
      clearRows_ = 0;
      spawn();
    }
    return;
  }

  const uint32_t interval = softDrop_ ? (uint32_t)min(40, gravityMs()) : (uint32_t)gravityMs();
  fallAcc_ += dt;
  while (fallAcc_ >= interval) {
    fallAcc_ -= interval;
    if (tryMove(0, 1)) {
      if (softDrop_) score_ += 1;
    } else {
      fallAcc_ = 0;
      break;
    }
  }
  Piece below = cur_;
  below.y++;
  if (!fits(below)) {
    lockAcc_ += dt;
    if (lockAcc_ >= LOCK_MS || lockResets_ >= 15) lockPiece();
  } else {
    lockAcc_ = 0;
  }
}

void Tetris::handleInput(const InputEvent& e) {
  const bool press = e.phase == Phase::PRESS;
  const bool pressOrRep = press || e.phase == Phase::REPEAT;
  const Key k = e.key;

  switch (state_) {
    case State::TITLE:
      if (press && (k == Key::ACTION || k == Key::ROTATE || k == Key::DROP || k == Key::SELECT ||
                    k == Key::UP || k == Key::DOWN || k == Key::PAUSE)) {
        if (board_.empty()) startPending_ = true;  // grille pas encore dimensionnée
        else newGame();
      }
      else if (press && k == Key::BACK)
        exit_ = true;
      return;
    case State::OVER:
      if (!press || now_ - overSince_ < 800) return;
      if (k == Key::BACK) state_ = State::TITLE;
      else if (k == Key::ACTION || k == Key::ROTATE || k == Key::DROP || k == Key::SELECT || k == Key::PAUSE)
        newGame();
      return;
    case State::PAUSED:
      if (!press) return;
      if (k == Key::BACK) state_ = State::TITLE;
      else if (k == Key::PAUSE || k == Key::ACTION || k == Key::SELECT || k == Key::ROTATE) resume();
      return;
    case State::PLAYING:
      break;
  }

  if (k == Key::DOWN) {
    if (press) softDrop_ = true;
    else if (e.phase == Phase::RELEASE) softDrop_ = false;
    return;
  }
  if (press && (k == Key::PAUSE || k == Key::BACK)) {
    pause();
    return;
  }
  if (clearRows_) return;
  if (pressOrRep && k == Key::LEFT) tryMove(-1, 0);
  else if (pressOrRep && k == Key::RIGHT) tryMove(1, 0);
  else if (press && (k == Key::ROTATE || k == Key::ACTION || k == Key::UP)) tryRotate(1);
  else if (press && k == Key::DROP) hardDrop();
}

// ----------------------------------------------------------------- rendu
void Tetris::render(Display& d) {
  if (d.width() != W_ || d.height() != H_) layout(d.width(), d.height());
  if (startPending_) {
    startPending_ = false;
    newGame();
  }
  d.clear();
  const int W = W_, H = H_;

  if (W < 4 || H < 6) {  // matrice trop petite
    d.drawLine(0, 0, W - 1, H - 1, RGB(255, 0, 0));
    d.drawLine(W - 1, 0, 0, H - 1, RGB(255, 0, 0));
    return;
  }

  if (state_ == State::TITLE) {
    // Pluie de blocs colorés en fond + titre.
    uint32_t t = titleT_ / 120;
    for (int x = 0; x < W; x++) {
      int y = (int)((t + x * 7) % (H + 6)) - 3;
      d.setPixel(x, y, COLORS[1 + (x % 7)].scaled(60));
    }
    const char* title = "TETRIS";
    int tw = Display::textWidth(title);
    int ty = H >= 12 ? (H - 12) / 2 : (H - 5) / 2;
    int tx = tw <= W ? (W - tw) / 2 : W - (int)((titleT_ / 60) % (tw + W));
    d.fillRect(0, ty - 1, W, 7, RGB());
    char buf[2] = {0, 0};
    for (int i = 0; title[i]; i++) {
      buf[0] = title[i];
      tx += d.drawText(tx, ty, buf, COLORS[1 + i]) + 1;
    }
    if (H >= 12 && high_ > 0) {
      char hs[12];
      snprintf(hs, sizeof hs, "%lu", (unsigned long)high_);
      int w = Display::textWidth(hs);
      if (w <= W) {
        d.fillRect(0, ty + 6, W, 7, RGB());
        d.drawText((W - w) / 2, ty + 7, hs, RGB(120, 120, 120));
      }
    }
    return;
  }

  const bool dim = state_ == State::PAUSED || state_ == State::OVER;
  const uint8_t dimK = state_ == State::OVER ? 70 : 45;
  auto put = [&](int x, int y, RGB c) { d.setPixel(ox_ + x, oy_ + y, dim ? c.scaled(dimK) : c); };

  if (walls_) {
    RGB wc(35, 35, 45);
    for (int y = 0; y < bh_; y++) {
      d.setPixel(ox_ - 1, oy_ + y, wc);
      d.setPixel(ox_ + bw_, oy_ + y, wc);
    }
  }

  const bool flashOn = (clearT_ / 60) % 2 == 0;
  for (int y = 0; y < bh_; y++) {
    bool clearing = clearRows_ & (1UL << y);
    for (int x = 0; x < bw_; x++) {
      uint8_t v = at(x, y);
      if (clearing) put(x, y, flashOn ? RGB(255, 255, 255) : RGB());
      else if (v) put(x, y, COLORS[v]);
    }
  }

  if (state_ != State::OVER && !clearRows_) {
    int8_t c[4][2];
    if (cfg_.tetrisGhost) {
      Piece g = cur_;
      while (true) {
        Piece n = g;
        n.y++;
        if (!fits(n)) break;
        g = n;
      }
      cells(g, c);
      for (auto& q : c)
        if (q[1] >= 0) put(q[0], q[1], COLORS[cur_.type + 1].scaled(35));
    }
    cells(cur_, c);
    for (auto& q : c)
      if (q[1] >= 0) put(q[0], q[1], COLORS[cur_.type + 1]);
  }

  // Panneau de droite : pièce suivante.
  const int rx = ox_ + bw_ + (walls_ ? 2 : 1);
  const int rw = W - rx;
  if (rw >= 4 && H >= 4) {
    const Shape& s = SHAPES[next_];
    int px = rx + (rw - 4) / 2 + (s.n == 2 ? 1 : 0);
    for (auto& q : s.c) d.setPixel(px + q[0], 1 + q[1], COLORS[next_ + 1].scaled(dim ? 60 : 255));
  }
  // Panneau de gauche : lignes et niveau.
  const int lw = ox_ - (walls_ ? 1 : 0);
  if (lw >= 3 && H >= 6) {
    char b[12];
    snprintf(b, sizeof b, "%lu", (unsigned long)lines_);
    int w = Display::textWidth(b);
    if (w <= lw) d.drawText((lw - w) / 2, 1, b, RGB(160, 160, 160));
    if (H >= 13) {
      snprintf(b, sizeof b, "L%lu", (unsigned long)level_);
      w = Display::textWidth(b);
      if (w <= lw) d.drawText((lw - w) / 2, 8, b, RGB(90, 90, 140));
    }
  }

  if (state_ == State::PAUSED) {  // symbole pause
    int cx = ox_ + bw_ / 2, cy = oy_ + bh_ / 2;
    d.fillRect(cx - 2, cy - 2, 1, 5, RGB(255, 255, 255));
    d.fillRect(cx + 1, cy - 2, 1, 5, RGB(255, 255, 255));
  } else if (state_ == State::OVER) {
    char msg[32];
    snprintf(msg, sizeof msg, newHigh_ ? "RECORD %lu" : "GAME OVER %lu", (unsigned long)score_);
    int tw = Display::textWidth(msg);
    int y = (H - 5) / 2;
    int x = W - (int)(((now_ - overSince_) / 55) % (tw + W));
    d.fillRect(0, y - 1, W, 7, RGB());
    d.drawText(x, y, msg, newHigh_ ? RGB(255, 200, 0) : RGB(255, 60, 60));
  }
}

void Tetris::status(JsonObject o) const {
  o["state"] = STATE_NAMES[(int)state_];
  o["score"] = score_;
  o["lines"] = lines_;
  o["level"] = level_;
  o["high"] = high_;
  o["next"] = next_;
}

void Tetris::debugSetCell(int x, int y, uint8_t v) {
  if (x >= 0 && y >= 0 && x < bw_ && y < bh_ && !board_.empty()) at(x, y) = v;
}

void Tetris::debugSetCurrent(int type) {
  cur_.type = constrain(type, 0, 6);
  cur_.rot = 0;
  int n = SHAPES[cur_.type].n;
  cur_.x = (bw_ - n) / 2;
  cur_.y = cur_.type == 0 ? -1 : 0;
}

void Tetris::drawIcon(Display& d, int x, int y, uint32_t t) const {
  // Pièce en T (violette) posée sur une pile.
  const RGB T = COLORS[3], I = COLORS[1], O = COLORS[2];
  d.fillRect(x + 2, y + 1, 3, 1, T);
  d.setPixel(x + 3, y + 2, T);
  d.fillRect(x, y + 6, 4, 1, I);
  d.fillRect(x + 6, y + 5, 2, 2, O);
  d.fillRect(x, y + 7, 8, 1, RGB(0, 60, 255));
  d.setPixel(x + 4, y + 6, RGB(0, 220, 0));
}
