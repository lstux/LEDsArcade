#pragma once
#include "../core/App.h"
#include "../core/Config.h"

// Horloge (spec §7.2). La mise en page s'adapte à la taille de la matrice.
class ClockApp : public App {
 public:
  explicit ClockApp(const ClockCfg& c) : cfg_(c) {}
  const char* id() const override { return "clock"; }
  void begin() override { scroll_ = 0; }
  void update(uint32_t dt, uint32_t now) override;
  void render(Display& d) override;
  void handleInput(const InputEvent& e) override;
  static bool timeValid();

 private:
  const ClockCfg& cfg_;
  uint32_t now_ = 0;
  float scroll_ = 0;
  bool dateFirst_ = false;
};
