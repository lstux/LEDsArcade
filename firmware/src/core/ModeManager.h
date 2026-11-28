#pragma once
#include "Config.h"
#include "../apps/AmbientApp.h"
#include "../apps/ClockApp.h"
#include "../games/Tetris.h"

enum class Mode : uint8_t { CLOCK, AMBIENT, GAMES };

const char* modeName(Mode m);
bool modeFromName(const String& s, Mode& out);

// Gestionnaire de modes (spec §3) : indépendant des moteurs. Gère les
// bascules automatiques, l'inactivité et les messages défilants.
class ModeManager {
 public:
  explicit ModeManager(Config& cfg);
  void begin();
  void setMode(Mode m);
  Mode mode() const { return mode_; }
  void handleInput(const InputEvent& e, uint32_t now);
  void frame(uint32_t dt, uint32_t now, Display& d);
  void displayChanged();  // la géométrie a changé : réinitialise l'application
  void showMessage(const String& text, RGB color, uint8_t passes = 1);
  void status(JsonObject o) const;
  bool consumeConfigDirty() { bool c = cfgDirty_; cfgDirty_ = false; return c; }

  AmbientApp& ambient() { return ambient_; }
  Tetris& tetris() { return tetris_; }

 private:
  App* app();
  Mode resolve(const String& name) const;

  Config& cfg_;
  ClockApp clock_;
  AmbientApp ambient_;
  Tetris tetris_;
  Mode mode_ = Mode::CLOCK;
  uint32_t modeSince_ = 0, lastInput_ = 0, now_ = 0;
  bool cfgDirty_ = false;

  String msg_;
  RGB msgColor_;
  int msgPasses_ = 0;
  uint32_t msgT_ = 0;
};
