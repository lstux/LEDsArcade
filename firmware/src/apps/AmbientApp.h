#pragma once
#include <vector>
#include "../core/App.h"
#include "../core/Config.h"
#include "../core/Motion.h"

// Effet d'ambiance (spec §7.1 IAmbient) : un module indépendant.
class Effect {
 public:
  virtual ~Effect() = default;
  virtual const char* name() const = 0;
  virtual void begin(Display& d) {}
  // speed : 1..10
  virtual void update(uint32_t dt, uint8_t speed) = 0;
  virtual void render(Display& d) = 0;
};

// Moteur Ambient : héberge les effets et gère la rotation automatique.
class AmbientApp : public App {
 public:
  AmbientApp(AmbientCfg& c, const MotionState& m);
  ~AmbientApp() override;
  AmbientApp(const AmbientApp&) = delete;
  AmbientApp& operator=(const AmbientApp&) = delete;
  const char* id() const override { return "ambient"; }
  void begin() override;
  void update(uint32_t dt, uint32_t now) override;
  void render(Display& d) override;
  void handleInput(const InputEvent& e) override;
  void status(JsonObject o) const override;

  int count() const { return (int)effects_.size(); }
  const char* effectName(int i) const { return effects_[i]->name(); }
  void select(int i);
  bool consumeChanged() { bool c = changed_; changed_ = false; return c; }

 private:
  AmbientCfg& cfg_;
  std::vector<Effect*> effects_;
  int current_ = -1;
  uint32_t since_ = 0;
  uint32_t now_ = 0;
  bool needBegin_ = true;
  bool changed_ = false;
};
