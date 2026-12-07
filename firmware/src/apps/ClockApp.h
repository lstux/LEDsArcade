#pragma once
#include "../core/App.h"
#include "../core/Config.h"
#include "../core/Env.h"

// Horloge (spec §7.2). La mise en page s'adapte à la taille de la matrice.
// Avec des capteurs, la ligne de la date alterne avec température, humidité et pression (et sa tendance).
class ClockApp : public App {
 public:
  ClockApp(const ClockCfg& c, const EnvState& env) : cfg_(c), env_(env) {}
  const char* id() const override { return "clock"; }
  void begin() override { scroll_ = 0; }
  void update(uint32_t dt, uint32_t now) override;
  void render(Display& d) override;
  void handleInput(const InputEvent& e) override;
  static bool timeValid();

 private:
  // Ligne d'information affichée maintenant (date ou mesure), sa couleur, et la flèche de tendance.
  struct Info {
    char text[16];
    RGB color;
    int8_t arrow;  // -2 : aucune ; sinon -1, 0, +1
  };
  int infos(Info* out, const char* date) const;
  bool pick(Info& out, const char* date) const;
  static int infoWidth(const Info& i);
  static void drawInfo(Display& d, int x, int y, const Info& i);

  const ClockCfg& cfg_;
  const EnvState& env_;
  uint32_t now_ = 0;
  float scroll_ = 0;
  bool dateFirst_ = false;
};
