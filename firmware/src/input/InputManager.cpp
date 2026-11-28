#include "InputManager.h"
#include <IRrecv.h>
#include <IRutils.h>

InputManager input;

static const uint32_t DEBOUNCE_MS = 25;
static const uint32_t LONG_MS = 600;
static const uint32_t REPEAT_DELAY_MS = 220;
static const uint32_t REPEAT_RATE_MS = 70;
static const uint32_t IR_RELEASE_MS = 180;   // pas de trame IR depuis… -> relâché
static const uint32_t WEB_RELEASE_MS = 700;  // pas de "hold" WebSocket depuis… -> relâché

static bool isRepeatable(Key k) {
  return k == Key::LEFT || k == Key::RIGHT || k == Key::DOWN || k == Key::UP;
}

void InputManager::begin(Config& cfg) {
  cfg_ = &cfg;
  if (!webQ_) webQ_ = xQueueCreate(32, sizeof(WebMsg));
  reconfigure();
}

void InputManager::reconfigure() {
  btns_.clear();
  for (const auto& b : cfg_->input.buttons) {
    if (b.pin < 0) continue;
    Btn x;
    x.cfg = b;
    pinMode(b.pin, b.activeLow ? INPUT_PULLUP : INPUT_PULLDOWN);
    btns_.push_back(x);
  }
  // Laisse les pull-ups s'établir avant la première lecture.
  delayMicroseconds(50);
  for (auto& b : btns_) {
    bool on = digitalRead(b.cfg.pin) == (b.cfg.activeLow ? LOW : HIGH);
    b.raw = b.stable = on;
    // Un bouton déjà enfoncé au démarrage ne déclenche rien tant qu'il n'est pas relâché.
    b.longFired = on;
  }

  int8_t pin = cfg_->input.irEnabled ? cfg_->input.irPin : -1;
  if (pin != irPin_) {
    if (irrecv_) {
      irrecv_->disableIRIn();
      delete irrecv_;
      irrecv_ = nullptr;
    }
    irPin_ = pin;
    if (pin >= 0) {
      irrecv_ = new IRrecv(pin, 1024, 15, true);
      irrecv_->enableIRIn();
    }
  }
  ir_.enabled = irrecv_ != nullptr;
}

bool InputManager::anyButtonHeldAtBoot() {
  for (auto& b : btns_)
    if (digitalRead(b.cfg.pin) == (b.cfg.activeLow ? LOW : HIGH)) return true;
  return false;
}

void InputManager::emit(Key k, Phase p, Source s, uint8_t player, uint32_t now) {
  if (k == Key::NONE) return;
  uint8_t nt = (qTail_ + 1) % (sizeof(q_) / sizeof(q_[0]));
  if (nt == qHead_) return;  // file pleine : on perd l'événement plutôt que de bloquer
  InputEvent& e = q_[qTail_];
  e.key = k;
  e.phase = p;
  e.source = s;
  e.player = player;
  e.ms = now;
  qTail_ = nt;
  lastActivity_ = now;
}

bool InputManager::next(InputEvent& ev) {
  if (qHead_ == qTail_) return false;
  ev = q_[qHead_];
  qHead_ = (qHead_ + 1) % (sizeof(q_) / sizeof(q_[0]));
  return true;
}

void InputManager::poll(uint32_t now) {
  pollButtons(now);
  pollIr(now);
  pollWeb(now);
  pollHeld(now);
}

// ---------------------------------------------------------------- boutons
void InputManager::pollButtons(uint32_t now) {
  for (auto& b : btns_) {
    bool on = digitalRead(b.cfg.pin) == (b.cfg.activeLow ? LOW : HIGH);
    if (on != b.raw) {
      b.raw = on;
      b.changed = now;
    }
    if (b.raw != b.stable && now - b.changed >= DEBOUNCE_MS) {
      b.stable = b.raw;
      if (b.stable) {  // appui
        b.pressedAt = now;
        b.lastRep = now;
        b.longFired = false;
        if (b.cfg.longAction == Key::NONE) emit(b.cfg.action, Phase::PRESS, Source::BUTTON, b.cfg.player, now);
      } else {  // relâchement
        if (b.cfg.longAction == Key::NONE) {
          emit(b.cfg.action, Phase::RELEASE, Source::BUTTON, b.cfg.player, now);
        } else if (b.longFired) {
          emit(b.cfg.longAction, Phase::RELEASE, Source::BUTTON, b.cfg.player, now);
        } else {
          // Appui court sur un bouton à double fonction : émis au relâchement.
          emit(b.cfg.action, Phase::PRESS, Source::BUTTON, b.cfg.player, now);
          emit(b.cfg.action, Phase::RELEASE, Source::BUTTON, b.cfg.player, now);
        }
        b.longFired = false;
      }
    }
    if (b.stable && !b.longFired && b.cfg.longAction != Key::NONE && now - b.pressedAt >= LONG_MS) {
      b.longFired = true;
      emit(b.cfg.longAction, Phase::PRESS, Source::BUTTON, b.cfg.player, now);
    }
    if (b.stable && b.cfg.repeat && b.cfg.longAction == Key::NONE && now - b.pressedAt >= REPEAT_DELAY_MS &&
        now - b.lastRep >= REPEAT_RATE_MS) {
      b.lastRep = now;
      emit(b.cfg.action, Phase::REPEAT, Source::BUTTON, b.cfg.player, now);
    }
  }
}

// ---------------------------------------------------------------- touches maintenues (IR, Web)
InputManager::Held* InputManager::findHeld(Key k, Source s, uint8_t player) {
  for (auto& h : held_)
    if (h.active && h.key == k && h.src == s && h.player == player) return &h;
  return nullptr;
}

void InputManager::pressHeld(Key k, Source s, uint8_t player, uint32_t now) {
  if (Held* h = findHeld(k, s, player)) {
    h->lastSeen = now;
    return;
  }
  for (auto& h : held_) {
    if (!h.active) {
      h.active = true;
      h.key = k;
      h.src = s;
      h.player = player;
      h.since = h.lastRep = h.lastSeen = now;
      emit(k, Phase::PRESS, s, player, now);
      return;
    }
  }
}

void InputManager::releaseHeld(Held& h, uint32_t now) {
  if (!h.active) return;
  h.active = false;
  emit(h.key, Phase::RELEASE, h.src, h.player, now);
}

void InputManager::pollHeld(uint32_t now) {
  for (auto& h : held_) {
    if (!h.active) continue;
    uint32_t timeout = h.src == Source::IR ? IR_RELEASE_MS : WEB_RELEASE_MS;
    if (now - h.lastSeen > timeout) {
      releaseHeld(h, now);
      if (h.src == Source::IR) irHeldKey_ = Key::NONE;
      continue;
    }
    if (isRepeatable(h.key) && now - h.since >= REPEAT_DELAY_MS && now - h.lastRep >= REPEAT_RATE_MS) {
      h.lastRep = now;
      emit(h.key, Phase::REPEAT, h.src, h.player, now);
    }
  }
}

// ---------------------------------------------------------------- infrarouge
void InputManager::pollIr(uint32_t now) {
  if (!irrecv_) return;
  decode_results r;
  if (!irrecv_->decode(&r)) return;
  irrecv_->resume();

  if (r.repeat) {  // trame de répétition (NEC…) : la touche reste enfoncée
    if (irHeldKey_ != Key::NONE)
      if (Held* h = findHeld(irHeldKey_, Source::IR, 1)) h->lastSeen = now;
    return;
  }
  if (r.decode_type == decode_type_t::UNKNOWN && r.rawlen < 12) return;  // parasite

  ir_.lastValue = r.value;
  ir_.lastProto = (int16_t)r.decode_type;
  ir_.lastBits = r.bits;
  ir_.lastProtoName = typeToString(r.decode_type, false);
  ir_.lastMs = now;
  ir_.seq++;

  if (ir_.learning) {
    auto& codes = cfg_->input.irCodes;
    // Un code ne peut être associé qu'à une seule action.
    for (size_t i = 0; i < codes.size();) {
      if (codes[i].value == r.value && codes[i].proto == (int16_t)r.decode_type) codes.erase(codes.begin() + i);
      else i++;
    }
    if ((int)codes.size() < MAX_IR_CODES) {
      IrCode c;
      c.value = r.value;
      c.proto = (int16_t)r.decode_type;
      c.bits = r.bits;
      c.action = ir_.learnKey;
      codes.push_back(c);
    }
    ir_.lastLearned = ir_.learnKey;
    ir_.learnedSeq++;
    ir_.learning = false;
    ir_.learnKey = Key::NONE;
    lastActivity_ = now;
    return;
  }

  for (const auto& c : cfg_->input.irCodes) {
    if (c.value == r.value && c.proto == (int16_t)r.decode_type) {
      // Même touche reçue en continu (protocoles sans trame de répétition).
      if (irHeldKey_ == c.action) {
        if (Held* h = findHeld(c.action, Source::IR, 1)) {
          h->lastSeen = now;
          return;
        }
      }
      if (irHeldKey_ != Key::NONE)
        if (Held* h = findHeld(irHeldKey_, Source::IR, 1)) releaseHeld(*h, now);
      irHeldKey_ = c.action;
      pressHeld(c.action, Source::IR, 1, now);
      return;
    }
  }
}

void InputManager::startLearn(Key k) {
  ir_.learning = k != Key::NONE;
  ir_.learnKey = k;
}

void InputManager::cancelLearn() {
  ir_.learning = false;
  ir_.learnKey = Key::NONE;
}

// ---------------------------------------------------------------- Web
void InputManager::postWeb(Key k, uint8_t phase, uint8_t player) {
  if (!webQ_ || k == Key::NONE) return;
  WebMsg m{k, phase, player};
  xQueueSend(webQ_, &m, 0);
}

void InputManager::postWebReleaseAll() {
  if (!webQ_) return;
  WebMsg m{Key::COUNT, 2, 0};
  xQueueSend(webQ_, &m, 0);
}

void InputManager::pollWeb(uint32_t now) {
  WebMsg m;
  while (webQ_ && xQueueReceive(webQ_, &m, 0) == pdTRUE) {
    if (m.key == Key::COUNT) {
      for (auto& h : held_)
        if (h.active && h.src == Source::WEB) releaseHeld(h, now);
      continue;
    }
    uint8_t player = m.player == 2 ? 2 : 1;
    if (m.phase == 0 || m.phase == 1) {
      pressHeld(m.key, Source::WEB, player, now);
    } else if (Held* h = findHeld(m.key, Source::WEB, player)) {
      releaseHeld(*h, now);
    }
  }
}
