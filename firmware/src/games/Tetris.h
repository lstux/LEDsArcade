#pragma once
#include <vector>
#include "../core/App.h"
#include "../core/Config.h"

// Tetris (spec §5.4). La grille s'adapte à la matrice : 10 colonnes au
// maximum, toute la hauteur disponible.
class Tetris : public Game {
 public:
  explicit Tetris(const GamesCfg& c) : cfg_(c) {}
  const char* id() const override { return "tetris"; }
  const char* name() const override { return "Tetris"; }
  void drawIcon(Display& d, int x, int y, uint32_t t) const override;
  void begin() override;
  void update(uint32_t dt, uint32_t now) override;
  void render(Display& d) override;
  void handleInput(const InputEvent& e) override;
  void status(JsonObject o) const override;

  State state() const override { return state_; }
  void pause() override;
  void resume() override;
  uint32_t overSince() const override { return overSince_; }
  bool wantsExit() const override { return exit_; }
  void clearExit() override { exit_ = false; }
  // Points d'accès pour les tests sur PC.
  void debugSetCell(int x, int y, uint8_t v);
  void debugSetCurrent(int type);

 private:
  struct Piece {
    int8_t type = 0, rot = 0, x = 0, y = 0;
  };
  void layout(int W, int H);
  void newGame();
  void spawn();
  void gameOver();
  int nextFromBag();
  void cells(const Piece& p, int8_t out[4][2]) const;
  bool fits(const Piece& p) const;
  bool tryMove(int dx, int dy);
  bool tryRotate(int dir);
  void lockPiece();
  void hardDrop();
  int gravityMs() const;
  uint8_t& at(int x, int y) { return board_[(size_t)y * bw_ + x]; }
  uint8_t at(int x, int y) const { return board_[(size_t)y * bw_ + x]; }

  const GamesCfg& cfg_;
  State state_ = State::TITLE;
  int W_ = 0, H_ = 0, bw_ = 10, bh_ = 16, ox_ = 0, oy_ = 0;
  bool walls_ = false;
  std::vector<uint8_t> board_;
  Piece cur_;
  int next_ = 0;
  uint8_t bag_[7];
  int bagPos_ = 7;
  uint32_t score_ = 0, lines_ = 0, level_ = 1, high_ = 0;
  uint32_t fallAcc_ = 0, lockAcc_ = 0;
  int lockResets_ = 0;
  bool softDrop_ = false;
  uint32_t clearRows_ = 0;  // masque des lignes en cours d'effacement (bas = ligne 0)
  uint32_t clearT_ = 0;
  uint32_t now_ = 0, overSince_ = 0, titleT_ = 0;
  bool exit_ = false;
  bool startPending_ = false;
  bool newHigh_ = false;
};
