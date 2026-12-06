#pragma once
// « Labyrinthe » : on penche la matrice pour mener la bille jusqu'à la sortie avant la fin du temps.
// Le bord du haut sert de minuterie. Aussi jouable aux flèches. Secouer = commencer.
#include <vector>
#include "../core/App.h"
#include "../core/Motion.h"

class Maze : public Game {
 public:
  explicit Maze(const MotionState& m) : m_(m) {}
  const char* id() const override { return "maze"; }
  const char* name() const override { return "Labyrinthe"; }
  uint32_t needs() const override { return CAP_TILT; }
  void begin() override;
  void update(uint32_t dt, uint32_t now) override;
  void render(Display& d) override;
  void handleInput(const InputEvent& e) override;
  void status(JsonObject o) const override;
  void drawIcon(Display& d, int x, int y, uint32_t t) const override;

  State state() const override { return state_; }
  void pause() override;
  void resume() override;
  uint32_t overSince() const override { return overSince_; }
  bool wantsExit() const override { return exit_; }
  void clearExit() override { exit_ = false; }

  // Tests sur PC.
  void debugLayout(int W, int H) { layout(W, H); }
  void debugStart() { newGame(); }
  bool wall(int x, int y) const;  // coordonnées de la grille (0..gw-1)
  int gridW() const { return gw_; }
  int gridH() const { return gh_; }
  int ballX() const { return (int)bx_; }
  int ballY() const { return (int)by_; }
  int exitX() const { return ex_; }
  int exitY() const { return ey_; }
  uint32_t level() const { return level_; }

 private:
  void layout(int W, int H);
  void newGame();
  void newLevel();
  void generate();
  void finishLevel();
  void gameOver();
  void moveBall(float dt);
  uint32_t levelMs() const;

  const MotionState& m_;
  State state_ = State::TITLE;
  int W_ = 0, H_ = 0, gw_ = 0, gh_ = 0, ox_ = 0, oy_ = 0, cw_ = 0, ch_ = 0;
  std::vector<uint8_t> grid_;     // 1 = mur
  std::vector<uint16_t> stack_;   // génération (pile du parcours en profondeur)
  std::vector<int16_t> dist_;     // distances depuis le départ (choix de la sortie)
  float bx_ = 0, by_ = 0, vx_ = 0, vy_ = 0;
  int ex_ = 0, ey_ = 0;
  int8_t keyX_ = 0, keyY_ = 0;
  uint32_t level_ = 1, score_ = 0, high_ = 0;
  uint32_t left_ = 0, winT_ = 0, now_ = 0, overSince_ = 0, t_ = 0, shakes_ = 0;
  bool exit_ = false, startPending_ = false, newHigh_ = false;
};
