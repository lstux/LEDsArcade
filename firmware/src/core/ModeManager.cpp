#include "ModeManager.h"

static const char* const MODE_NAMES[] = {"clock", "ambient", "games"};

const char* modeName(Mode m) { return MODE_NAMES[(int)m]; }

bool modeFromName(const String& s, Mode& out) {
  for (int i = 0; i < 3; i++)
    if (s == MODE_NAMES[i]) {
      out = (Mode)i;
      return true;
    }
  return false;
}

ModeManager::ModeManager(Config& cfg) : cfg_(cfg), clock_(cfg.clock), ambient_(cfg.ambient), tetris_(cfg.games) {}

App* ModeManager::app() {
  switch (mode_) {
    case Mode::AMBIENT: return &ambient_;
    case Mode::GAMES: return &tetris_;
    default: return &clock_;
  }
}

Mode ModeManager::resolve(const String& name) const {
  Mode m = Mode::CLOCK;
  if (name == "auto" || !modeFromName(name, m)) modeFromName(cfg_.modes.start, m);
  return m;
}

void ModeManager::begin() {
  mode_ = resolve(cfg_.modes.start);
  modeSince_ = lastInput_ = millis();
  app()->begin();
}

void ModeManager::setMode(Mode m) {
  app()->end();
  mode_ = m;
  modeSince_ = now_ ? now_ : millis();
  app()->begin();
}

void ModeManager::displayChanged() { app()->begin(); }

void ModeManager::showMessage(const String& text, RGB color, uint8_t passes) {
  msg_ = text;
  msgColor_ = color;
  msgPasses_ = passes;
  msgT_ = 0;
}

void ModeManager::handleInput(const InputEvent& e, uint32_t now) {
  lastInput_ = now;
  const bool press = e.phase == Phase::PRESS;

  // Un appui pendant un message l'interrompt.
  if (msgPasses_ > 0 && press) {
    msgPasses_ = 0;
    return;
  }

  // Commandes globales.
  if (press && e.key == Key::MODE_NEXT) {
    setMode((Mode)(((int)mode_ + 1) % 3));
    return;
  }
  if (press && e.key == Key::MENU) {
    setMode(mode_ == Mode::GAMES ? Mode::CLOCK : Mode::GAMES);
    return;
  }

  switch (mode_) {
    case Mode::CLOCK:
      if (press && (e.key == Key::DROP || e.key == Key::SELECT)) setMode(Mode::GAMES);
      else if (press && (e.key == Key::LEFT || e.key == Key::RIGHT)) setMode(Mode::AMBIENT);
      else if ((press || e.phase == Phase::REPEAT) && (e.key == Key::UP || e.key == Key::DOWN)) {
        int b = cfg_.display.brightness + (e.key == Key::UP ? 8 : -8);
        cfg_.display.brightness = constrain(b, 4, 255);
        cfgDirty_ = true;
      } else clock_.handleInput(e);
      break;
    case Mode::AMBIENT:
      if (press && (e.key == Key::DROP || e.key == Key::SELECT)) setMode(Mode::GAMES);
      else ambient_.handleInput(e);
      break;
    case Mode::GAMES:
      tetris_.handleInput(e);
      break;
  }
}

void ModeManager::frame(uint32_t dt, uint32_t now, Display& d) {
  now_ = now;
  d.setBrightness(cfg_.display.brightness);
  const auto& mc = cfg_.modes;
  const uint32_t idleFor = now - lastInput_;
  const uint32_t inMode = now - max(modeSince_, lastInput_);

  // Transitions automatiques (spec §3.4).
  switch (mode_) {
    case Mode::CLOCK:
      if (mc.autoCycle && inMode >= mc.clockSec * 1000UL) setMode(Mode::AMBIENT);
      break;
    case Mode::AMBIENT:
      if (mc.autoCycle && inMode >= mc.ambientSec * 1000UL) setMode(Mode::CLOCK);
      break;
    case Mode::GAMES: {
      Game::State st = tetris_.state();
      if (tetris_.wantsExit()) {
        tetris_.clearExit();
        setMode(resolve(mc.idleMode));
      } else if (st != Game::State::PLAYING && idleFor >= mc.idleSec * 1000UL) {
        setMode(resolve(mc.idleMode));
      } else if (st == Game::State::OVER && now - tetris_.overSince() >= 8000 && idleFor >= 8000 &&
                 mc.afterGame != "menu") {
        setMode(resolve(mc.afterGame));
      }
      break;
    }
  }

  App* a = app();
  a->update(dt, now);
  if (ambient_.consumeChanged()) cfgDirty_ = true;

  const bool gameActive = mode_ == Mode::GAMES && tetris_.state() == Game::State::PLAYING;
  if (msgPasses_ > 0 && !gameActive) {
    msgT_ += dt;
    const int W = d.width(), H = d.height();
    const int tw = Display::textWidth(msg_.c_str());
    const int span = tw + W;
    int pos = (int)(msgT_ / 45);
    if (pos >= span) {
      msgPasses_--;
      msgT_ = 0;
      pos = 0;
    }
    if (msgPasses_ > 0) {
      d.clear();
      d.drawText(W - pos, (H - 5) / 2, msg_.c_str(), msgColor_);
      return;
    }
  }
  a->render(d);
}

void ModeManager::status(JsonObject o) const {
  o["mode"] = modeName(mode_);
  if (mode_ == Mode::AMBIENT) ambient_.status(o["ambient"].to<JsonObject>());
  tetris_.status(o["tetris"].to<JsonObject>());
  JsonArray effects = o["effects"].to<JsonArray>();
  for (int i = 0; i < const_cast<AmbientApp&>(ambient_).count(); i++)
    effects.add(const_cast<AmbientApp&>(ambient_).effectName(i));
}
