#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "../display/Display.h"
#include "Events.h"

// Interface commune des applications (spec §5.1 et §7.1). Une application
// ne dépend que du Display et des InputEvent : jamais du matériel.
// update() et render() ne doivent ni allouer ni bloquer.
class App {
 public:
  virtual ~App() = default;
  virtual const char* id() const = 0;
  virtual void begin() {}
  virtual void update(uint32_t dt, uint32_t now) = 0;
  virtual void render(Display& d) = 0;
  virtual void handleInput(const InputEvent& e) {}
  virtual void end() {}
  // État publié vers la WebApp.
  virtual void status(JsonObject o) const {}
};

// Jeux (spec §5) : cycle de vie complet.
class Game : public App {
 public:
  enum class State : uint8_t { TITLE, PLAYING, PAUSED, OVER };
  virtual State state() const = 0;
  virtual void pause() = 0;
  virtual void resume() = 0;
  virtual uint32_t overSince() const = 0;  // millis() du game over
  virtual bool wantsExit() const { return false; }
  virtual void clearExit() {}
  // Nom affiché (menu, WebApp) et capacités exigées (CAP_TILT… : voir core/Motion.h).
  virtual const char* name() const = 0;
  virtual uint32_t needs() const { return 0; }
  // Jeu sans fin (jouet) : quitté après une période d'inactivité même en cours de partie.
  virtual bool endless() const { return false; }
  // Petite icône du menu, dans un carré de 8×8 en (x, y).
  virtual void drawIcon(Display& d, int x, int y, uint32_t t) const {}
};
