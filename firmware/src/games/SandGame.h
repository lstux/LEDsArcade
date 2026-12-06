#pragma once
// « Sable » : jouet. On penche la matrice et le sable coule ; on le secoue pour le projeter.
// Commandes : Rotation/Action = verser (maintenu), Gauche/Droite = couleur, Chute = vider/remplir,
// Pause = pause, Retour = quitter.
#include "../core/App.h"
#include "../core/Motion.h"
#include "SandSim.h"

class SandGame : public Game {
 public:
  explicit SandGame(const MotionState& m) : m_(m) {}
  const char* id() const override { return "sand"; }
  const char* name() const override { return "Sable"; }
  uint32_t needs() const override { return CAP_TILT; }
  bool endless() const override { return true; }
  void begin() override;
  void update(uint32_t dt, uint32_t now) override;
  void render(Display& d) override;
  void handleInput(const InputEvent& e) override;
  void status(JsonObject o) const override;
  void drawIcon(Display& d, int x, int y, uint32_t t) const override;

  State state() const override { return state_; }
  void pause() override { state_ = State::PAUSED; }
  void resume() override { state_ = State::PLAYING; }
  uint32_t overSince() const override { return 0; }
  bool wantsExit() const override { return exit_; }
  void clearExit() override { exit_ = false; }

  SandSim& sim() { return sim_; }  // tests

 private:
  void layout(int W, int H);
  void fill();
  const MotionState& m_;
  SandSim sim_;
  State state_ = State::PLAYING;
  int W_ = 0, H_ = 0;
  uint8_t hue_ = 20;
  bool pouring_ = false, exit_ = false;
  uint32_t acc_ = 0, pourAcc_ = 0, shakes_ = 0;
};
