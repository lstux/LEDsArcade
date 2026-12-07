#pragma once
#include <vector>
#include "Config.h"
#include "Env.h"
#include "Motion.h"
#include "../apps/AmbientApp.h"
#include "../apps/ClockApp.h"
#include "../games/Maze.h"
#include "../games/SandGame.h"
#include "../games/Tetris.h"

enum class Mode : uint8_t { CLOCK, AMBIENT, GAMES };

const char* modeName(Mode m);
bool modeFromName(const String& s, Mode& out);

// Gestionnaire de modes (spec §3) : indépendant des moteurs. Gère les
// bascules automatiques, l'inactivité, les messages défilants et le menu des jeux.
// Les jeux qui exigent un capteur absent ne sont pas proposés.
class ModeManager {
 public:
  ModeManager(Config& cfg, const MotionState& motion, const EnvState& env);
  void begin();
  void setMode(Mode m);
  Mode mode() const { return mode_; }
  void handleInput(const InputEvent& e, uint32_t now);
  void frame(uint32_t dt, uint32_t now, Display& d);
  void displayChanged();  // la géométrie a changé : réinitialise l'application
  void showMessage(const String& text, RGB color, uint8_t passes = 1);
  void status(JsonObject o) const;
  bool consumeConfigDirty() { bool c = cfgDirty_; cfgDirty_ = false; return c; }

  // Jeux.
  int gameCount() const { return (int)games_.size(); }
  bool gameAvailable(int i) const;
  int currentGame() const { return game_; }  // -1 : menu
  // Lance un jeu par son identifiant (passe en mode Jeux). Faux s'il est inconnu ou indisponible.
  bool startGame(const char* id);

  AmbientApp& ambient() { return ambient_; }
  Tetris& tetris() { return tetris_; }
  Maze& maze() { return maze_; }
  SandGame& sand() { return sand_; }

 private:
  App* app();
  Mode resolve(const String& name) const;
  int playable() const;
  int nextAvailable(int from, int dir) const;
  void enterGames();
  void openGame(int i);
  void menuInput(const InputEvent& e);
  void renderMenu(Display& d);

  Config& cfg_;
  const MotionState& motion_;
  ClockApp clock_;
  AmbientApp ambient_;
  Tetris tetris_;
  Maze maze_;
  SandGame sand_;
  std::vector<Game*> games_;
  int game_ = -1, menuSel_ = 0, lastGame_ = 0;
  uint32_t menuT_ = 0, shakesSeen_ = 0;
  Mode mode_ = Mode::CLOCK;
  uint32_t modeSince_ = 0, lastInput_ = 0, now_ = 0;
  bool cfgDirty_ = false;

  String msg_;
  RGB msgColor_;
  int msgPasses_ = 0;
  uint32_t msgT_ = 0;
};
