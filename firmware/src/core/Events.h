#pragma once
#include <Arduino.h>

// Événements d'entrée normalisés (spec §6.1). Les applications ne savent
// jamais d'où vient un événement.
enum class Key : uint8_t {
  NONE = 0,
  UP, DOWN, LEFT, RIGHT,
  ACTION, ROTATE, DROP, PAUSE,
  BACK, SELECT, MODE_NEXT, MENU,
  COUNT
};

enum class Phase : uint8_t { PRESS, REPEAT, RELEASE };

enum class Source : uint8_t { BUTTON, IR, WEB, INTERNAL };

struct InputEvent {
  Key key = Key::NONE;
  Phase phase = Phase::PRESS;
  uint8_t player = 1;
  Source source = Source::INTERNAL;
  uint32_t ms = 0;
};

const char* keyName(Key k);
Key keyFromName(const char* name);
