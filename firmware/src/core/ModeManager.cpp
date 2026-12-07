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

ModeManager::ModeManager(Config& cfg, const MotionState& motion, const EnvState& env)
    : cfg_(cfg),
      motion_(motion),
      clock_(cfg.clock, env),
      ambient_(cfg.ambient, motion),
      tetris_(cfg.games),
      maze_(motion),
      sand_(motion) {
  games_ = {&tetris_, &maze_, &sand_};
}

// nullptr : menu des jeux (dessiné par le gestionnaire lui-même).
App* ModeManager::app() {
  switch (mode_) {
    case Mode::AMBIENT: return &ambient_;
    case Mode::GAMES: return game_ >= 0 ? games_[game_] : nullptr;
    default: return &clock_;
  }
}

// ------------------------------------------------------------------ jeux
bool ModeManager::gameAvailable(int i) const {
  if (i < 0 || i >= gameCount()) return false;
  const uint32_t need = games_[i]->needs();
  return (motionCaps(motion_) & need) == need;
}

int ModeManager::playable() const {
  int n = 0;
  for (int i = 0; i < gameCount(); i++) n += gameAvailable(i);
  return n;
}

int ModeManager::nextAvailable(int from, int dir) const {
  const int n = gameCount();
  for (int k = 1; k <= n; k++) {
    const int i = ((from + dir * k) % n + n) % n;
    if (gameAvailable(i)) return i;
  }
  return 0;
}

// Un seul jeu jouable : on le lance directement ; sinon, menu.
void ModeManager::enterGames() {
  menuT_ = 0;
  if (playable() <= 1) {
    openGame(nextAvailable(-1, 1));
    return;
  }
  game_ = -1;
  menuSel_ = gameAvailable(lastGame_) ? lastGame_ : nextAvailable(-1, 1);
}

void ModeManager::openGame(int i) {
  game_ = i;
  lastGame_ = i;
  games_[i]->begin();
}

bool ModeManager::startGame(const char* id) {
  for (int i = 0; i < gameCount(); i++) {
    if (strcmp(games_[i]->id(), id) != 0) continue;
    if (!gameAvailable(i)) return false;
    if (App* a = app()) a->end();
    if (mode_ != Mode::GAMES) {
      mode_ = Mode::GAMES;
      modeSince_ = now_ ? now_ : millis();
    }
    lastInput_ = now_ ? now_ : millis();
    openGame(i);
    return true;
  }
  return false;
}

void ModeManager::menuInput(const InputEvent& e) {
  const bool press = e.phase == Phase::PRESS;
  if (!press && e.phase != Phase::REPEAT) return;
  switch (e.key) {
    case Key::LEFT: case Key::UP:
      menuSel_ = nextAvailable(menuSel_, -1);
      menuT_ = 0;
      break;
    case Key::RIGHT: case Key::DOWN:
      menuSel_ = nextAvailable(menuSel_, 1);
      menuT_ = 0;
      break;
    case Key::DROP: case Key::ROTATE: case Key::ACTION: case Key::SELECT:
      if (press && gameAvailable(menuSel_)) openGame(menuSel_);
      break;
    case Key::BACK:
      if (press) setMode(resolve(cfg_.modes.idleMode));
      break;
    default: break;
  }
}

void ModeManager::renderMenu(Display& d) {
  const int W = d.width(), H = d.height();
  d.clear();
  if (!gameAvailable(menuSel_)) menuSel_ = nextAvailable(menuSel_, 1);
  const Game* g = games_[menuSel_];
  const bool icon = H >= 14 && W >= 12;
  if (icon) g->drawIcon(d, (W - 8) / 2, 1, menuT_);
  // Nom du jeu, défilant s'il est trop large.
  const char* name = g->name();
  const int tw = Display::textWidth(name);
  const int ty = icon ? H - 6 : (H - 5) / 2;
  const int room = W - 6;
  const int tx = tw <= room ? (W - tw) / 2 : 3 + room - (int)((menuT_ / 70) % (tw + room));
  d.drawText(tx, ty, name, RGB(255, 255, 255));
  // Flèches gauche / droite (s'il y a d'autres jeux), sur fond noir.
  if (playable() > 1) {
    const int ay = icon ? 4 : ty + 1;
    const RGB c = (menuT_ / 400) % 2 ? RGB(0, 160, 255) : RGB(0, 80, 140);
    d.fillRect(0, ty - 1, 3, 7, RGB());
    d.fillRect(W - 3, ty - 1, 3, 7, RGB());
    d.setPixel(0, ay + 1, c);
    d.drawLine(1, ay, 1, ay + 2, c);
    d.setPixel(W - 1, ay + 1, c);
    d.drawLine(W - 2, ay, W - 2, ay + 2, c);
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
  shakesSeen_ = motion_.shakes;
  if (mode_ == Mode::GAMES) enterGames();
  else app()->begin();
}

void ModeManager::setMode(Mode m) {
  if (App* a = app()) a->end();
  mode_ = m;
  modeSince_ = now_ ? now_ : millis();
  if (m == Mode::GAMES) enterGames();
  else app()->begin();
}

void ModeManager::displayChanged() {
  if (App* a = app()) a->begin();
}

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
      if (game_ < 0) menuInput(e);
      else games_[game_]->handleInput(e);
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
      if (game_ < 0) {  // menu
        menuT_ += dt;
        if (idleFor >= mc.idleSec * 1000UL) setMode(resolve(mc.idleMode));
        break;
      }
      Game* g = games_[game_];
      Game::State st = g->state();
      if (g->wantsExit()) {
        g->clearExit();
        if (playable() > 1) {  // retour au menu
          g->end();
          game_ = -1;
          menuSel_ = lastGame_;
          menuT_ = 0;
        } else {
          setMode(resolve(mc.idleMode));
        }
      } else if ((st != Game::State::PLAYING || g->endless()) && idleFor >= mc.idleSec * 1000UL) {
        setMode(resolve(mc.idleMode));
      } else if (st == Game::State::OVER && now - g->overSince() >= 8000 && idleFor >= 8000 &&
                 mc.afterGame != "menu") {
        setMode(resolve(mc.afterGame));
      }
      break;
    }
  }

  // Bouger ou secouer la matrice compte comme une activité dans les jeux.
  if (motion_.shakes != shakesSeen_) {
    shakesSeen_ = motion_.shakes;
    if (mode_ == Mode::GAMES) lastInput_ = now;
  }
  if (mode_ == Mode::GAMES && motion_.present && motion_.gyro > 25) lastInput_ = now;

  App* a = app();
  if (a) a->update(dt, now);
  if (ambient_.consumeChanged()) cfgDirty_ = true;

  const bool gameActive = mode_ == Mode::GAMES && game_ >= 0 && games_[game_]->state() == Game::State::PLAYING;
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
  if (a) a->render(d);
  else renderMenu(d);
}

void ModeManager::status(JsonObject o) const {
  o["mode"] = modeName(mode_);
  if (mode_ == Mode::AMBIENT) ambient_.status(o["ambient"].to<JsonObject>());
  tetris_.status(o["tetris"].to<JsonObject>());
  JsonObject g = o["game"].to<JsonObject>();
  if (mode_ == Mode::GAMES && game_ >= 0) {
    games_[game_]->status(g);
    g["id"] = games_[game_]->id();
    g["name"] = games_[game_]->name();
  } else {
    g["id"] = mode_ == Mode::GAMES ? "menu" : "";
    if (mode_ == Mode::GAMES) g["name"] = games_[menuSel_]->name();
  }
  JsonArray gl = o["games"].to<JsonArray>();
  for (int i = 0; i < gameCount(); i++) {
    JsonObject x = gl.add<JsonObject>();
    x["id"] = games_[i]->id();
    x["name"] = games_[i]->name();
    x["available"] = gameAvailable(i);
    if (games_[i]->needs() & CAP_TILT) x["needs"] = "accéléromètre";
  }
  JsonArray effects = o["effects"].to<JsonArray>();
  for (int i = 0; i < const_cast<AmbientApp&>(ambient_).count(); i++)
    effects.add(const_cast<AmbientApp&>(ambient_).effectName(i));
}
