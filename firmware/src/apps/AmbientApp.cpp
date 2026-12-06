#include "AmbientApp.h"
#include "../games/SandSim.h"
#include <math.h>

// ======================================================================= Plasma
class PlasmaEffect : public Effect {
 public:
  const char* name() const override { return "Plasma"; }
  void update(uint32_t dt, uint8_t speed) override { t_ += dt * 0.00035f * speed; }
  void render(Display& d) override {
    const int W = d.width(), H = d.height();
    const float sx = 6.0f / max(W, H), sy = sx;
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) {
        float fx = x * sx, fy = y * sy;
        float v = sinf(fx + t_) + sinf(fy * 0.8f - t_ * 1.3f) + sinf((fx + fy) * 0.6f + t_ * 0.7f) +
                  sinf(sqrtf(fx * fx + fy * fy) * 0.9f - t_);
        uint8_t h = (uint8_t)(v * 32.0f + t_ * 20.0f);
        d.setPixel(x, y, hsv(h, 240, 255));
      }
    }
  }

 private:
  float t_ = 0;
};

// ======================================================================= Fire
class FireEffect : public Effect {
 public:
  const char* name() const override { return "Fire"; }
  void begin(Display& d) override {
    w_ = d.width();
    h_ = d.height();
    heat_.assign((size_t)w_ * h_, 0);
    acc_ = 0;
  }
  void update(uint32_t dt, uint8_t speed) override {
    acc_ += dt;
    const uint32_t step = 90 - speed * 7;  // ms par itération
    while (acc_ >= step) {
      acc_ -= step;
      iterate();
    }
  }
  void render(Display& d) override {
    for (int y = 0; y < h_; y++)
      for (int x = 0; x < w_; x++) d.setPixel(x, h_ - 1 - y, heatColor(heat_[(size_t)y * w_ + x]));
  }

 private:
  void iterate() {
    const int cool = 55 * 10 / max(h_, 1) + 2;
    for (int x = 0; x < w_; x++) {
      // Refroidissement.
      for (int y = 0; y < h_; y++) {
        uint8_t& c = heat_[(size_t)y * w_ + x];
        uint8_t r = random(0, cool + 1);
        c = c > r ? c - r : 0;
      }
      // La chaleur monte et diffuse.
      for (int y = h_ - 1; y >= 2; y--) {
        heat_[(size_t)y * w_ + x] =
            (heat_[(size_t)(y - 1) * w_ + x] + heat_[(size_t)(y - 2) * w_ + x] * 2) / 3;
      }
      // Étincelles à la base.
      if (random(0, 255) < 140) {
        uint8_t& c = heat_[x];
        c = min(255, c + (int)random(120, 255));
      }
    }
    // Léger mélange horizontal pour éviter les colonnes.
    for (int y = 1; y < h_; y++)
      for (int x = 1; x < w_ - 1; x++) {
        size_t i = (size_t)y * w_ + x;
        heat_[i] = (heat_[i - 1] + heat_[i] * 2 + heat_[i + 1]) / 4;
      }
  }
  static RGB heatColor(uint8_t t) {
    uint8_t t192 = (uint8_t)((t * 191) / 255);
    uint8_t ramp = (t192 & 0x3F) << 2;
    if (t192 & 0x80) return RGB(255, 255, ramp);
    if (t192 & 0x40) return RGB(255, ramp, 0);
    return RGB(ramp, 0, 0);
  }
  int w_ = 0, h_ = 0;
  std::vector<uint8_t> heat_;
  uint32_t acc_ = 0;
};

// ======================================================================= Starfield
class StarfieldEffect : public Effect {
 public:
  const char* name() const override { return "Starfield"; }
  void begin(Display& d) override {
    for (auto& s : stars_) respawn(s, true);
  }
  void update(uint32_t dt, uint8_t speed) override {
    for (auto& s : stars_) {
      s.z -= dt * 0.00012f * speed;
      if (s.z <= 0.05f) respawn(s, false);
    }
  }
  void render(Display& d) override {
    d.clear();
    const float cx = (d.width() - 1) / 2.0f, cy = (d.height() - 1) / 2.0f;
    const float k = max(d.width(), d.height()) * 0.5f;
    for (auto& s : stars_) {
      int x = (int)lroundf(cx + s.x / s.z * k);
      int y = (int)lroundf(cy + s.y / s.z * k);
      uint8_t b = (uint8_t)constrain((int)((1.0f - s.z) * 255), 30, 255);
      d.setPixel(x, y, hsv(s.hue, 60, b));
    }
  }

 private:
  struct Star {
    float x, y, z;
    uint8_t hue;
  };
  static void respawn(Star& s, bool anyZ) {
    s.x = (random(-1000, 1001)) / 1000.0f;
    s.y = (random(-1000, 1001)) / 1000.0f;
    s.z = anyZ ? random(100, 1000) / 1000.0f : 1.0f;
    s.hue = random(0, 256);
  }
  Star stars_[48];
};

// ======================================================================= Rain
class RainEffect : public Effect {
 public:
  const char* name() const override { return "Rain"; }
  void begin(Display& d) override {
    w_ = d.width();
    h_ = d.height();
    drops_.assign(w_, Drop());
    for (auto& r : drops_) reset(r, true);
    d.clear();
    acc_ = 0;
  }
  void update(uint32_t dt, uint8_t speed) override {
    acc_ += dt;
    for (auto& r : drops_) r.y += dt * r.v * (0.3f + speed * 0.12f) / 1000.0f;
  }
  void render(Display& d) override {
    // Traînée : on assombrit l'image précédente à cadence fixe.
    while (acc_ >= 30) {
      acc_ -= 30;
      d.fade(205);
    }
    for (int x = 0; x < w_; x++) {
      Drop& r = drops_[x];
      int y = (int)r.y;
      if (y >= h_ + 2) reset(r, false);
      d.setPixel(x, y, RGB(180, 255, 180));
      d.setPixel(x, y - 1, RGB(0, 200, 40));
    }
  }

 private:
  struct Drop {
    float y = 0, v = 10;
  };
  void reset(Drop& r, bool any) {
    r.y = any ? random(-h_ * 2, h_) : -random(1, h_ * 2);
    r.v = random(60, 160) / 10.0f;
  }
  int w_ = 0, h_ = 0;
  std::vector<Drop> drops_;
  uint32_t acc_ = 0;
};

// ======================================================================= sable
// Sablier : le sable coule depuis le haut puis la gravité s'inverse régulièrement.
// Avec un accéléromètre, il suit l'inclinaison réelle de la matrice.
class SandEffect : public Effect {
 public:
  explicit SandEffect(const MotionState& m) : m_(m) {}
  const char* name() const override { return "Sand"; }
  void begin(Display& d) override {
    sim_.resize(d.width(), d.height());
    w_ = d.width();
    h_ = d.height();
    acc_ = pourAcc_ = flipT_ = 0;
    down_ = true;
    shakes_ = m_.shakes;
  }
  void update(uint32_t dt, uint8_t speed) override {
    if (!w_) return;
    int dx = 0, dy = down_ ? 1 : -1;
    if (m_.present) {
      gravityDir(m_.x, m_.y, 0.2f, dx, dy);
      if (m_.shakes != shakes_) {
        shakes_ = m_.shakes;
        sim_.scatter(dx, dy, 4);
      }
    }
    const int target = w_ * h_ * 2 / 5;
    if (sim_.count() < target) {
      pourAcc_ += dt * speed;
      const int sx = w_ / 2, sy = (dy < 0) ? h_ - 1 : 0;
      while (pourAcc_ >= 150) {
        pourAcc_ -= 150;
        hue_ += 1;
        sim_.add(sx + (int)(sim_.rnd() % 3) - 1, sy, hue_ ? hue_ : 1);
      }
    } else if (!m_.present) {
      flipT_ += dt;
      if (flipT_ > 16000UL - speed * 1200UL) {  // retournement du sablier
        flipT_ = 0;
        down_ = !down_;
      }
    }
    acc_ += dt;
    const uint32_t step = 70 - speed * 5;
    int n = 0;
    while (acc_ >= step && n++ < 4) {
      acc_ -= step;
      sim_.step(dx, dy);
    }
    if (acc_ > step * 4) acc_ = 0;
  }
  void render(Display& d) override {
    d.clear();
    for (int y = 0; y < h_; y++)
      for (int x = 0; x < w_; x++)
        if (uint8_t c = sim_.at(x, y)) d.setPixel(x, y, hsv(c, 220, 230));
  }

 private:
  const MotionState& m_;
  SandSim sim_;
  int w_ = 0, h_ = 0;
  uint32_t acc_ = 0, pourAcc_ = 0, flipT_ = 0, shakes_ = 0;
  uint8_t hue_ = 0;
  bool down_ = true;
};

// ======================================================================= moteur
AmbientApp::AmbientApp(AmbientCfg& c, const MotionState& m) : cfg_(c) {
  effects_.push_back(new PlasmaEffect());
  effects_.push_back(new FireEffect());
  effects_.push_back(new StarfieldEffect());
  effects_.push_back(new RainEffect());
  effects_.push_back(new SandEffect(m));
}

AmbientApp::~AmbientApp() {
  for (Effect* e : effects_) delete e;
}

void AmbientApp::begin() {
  current_ = constrain((int)cfg_.effect, 0, count() - 1);
  needBegin_ = true;
  since_ = millis();
}

void AmbientApp::select(int i) {
  i = ((i % count()) + count()) % count();
  if (i == current_) return;
  current_ = i;
  cfg_.effect = i;
  needBegin_ = true;
  since_ = now_;
  changed_ = true;
}

void AmbientApp::update(uint32_t dt, uint32_t now) {
  now_ = now;
  if (current_ != cfg_.effect && cfg_.effect < count()) {  // changé depuis la WebApp
    current_ = cfg_.effect;
    needBegin_ = true;
    since_ = now;
  }
  if (cfg_.autoNext > 0 && now - since_ >= cfg_.autoNext * 1000UL) select(current_ + 1);
  if (!needBegin_) effects_[current_]->update(dt, cfg_.speed);
}

void AmbientApp::render(Display& d) {
  if (needBegin_) {
    d.clear();
    effects_[current_]->begin(d);
    needBegin_ = false;
  }
  effects_[current_]->render(d);
}

void AmbientApp::handleInput(const InputEvent& e) {
  if (e.phase != Phase::PRESS) return;
  if (e.key == Key::RIGHT) select(current_ + 1);
  else if (e.key == Key::LEFT) select(current_ - 1);
  else if (e.key == Key::UP && cfg_.speed < 10) { cfg_.speed++; changed_ = true; }
  else if (e.key == Key::DOWN && cfg_.speed > 1) { cfg_.speed--; changed_ = true; }
}

void AmbientApp::status(JsonObject o) const {
  o["effect"] = current_;
  o["effectName"] = current_ >= 0 ? effects_[current_]->name() : "";
}
