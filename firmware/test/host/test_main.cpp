// Tests sur PC de la logique indépendante du matériel :
// mapping, configuration, texte, horloge, effets, Tetris, gestionnaire de modes.
// Lancement : ./run.sh (compile avec AddressSanitizer + UBSan).
#include <assert.h>
#include <set>
#include "core/ModeManager.h"
#include "core/Storage.h"
#include "display/Mapping.h"
#include "update/Version.h"

// --- Storage factice (pas de NVS sur PC)
static uint32_t gHigh = 0;
namespace Storage {
bool loadConfig(Config& c) { c.setDefaults(); return true; }
bool saveConfig(const Config&) { return true; }
void eraseConfig() {}
uint32_t loadHighscore(const char*) { return gHigh; }
void saveHighscore(const char*, uint32_t s) { gHigh = s; }
}  // namespace Storage

static int failures = 0;
#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) {                                                     \
      printf("  ÉCHEC %s:%d  %s\n", __FILE__, __LINE__, #c);        \
      failures++;                                                   \
    }                                                               \
  } while (0)

static void dump(Display& d) {
  for (int y = 0; y < d.height(); y++) {
    printf("    ");
    for (int x = 0; x < d.width(); x++) printf("%c", d.getPixel(x, y).isBlack() ? '.' : '#');
    printf("\n");
  }
}

static DisplayCfg dcfg(int w, int h) {
  DisplayCfg c;
  c.panelW = w;
  c.panelH = h;
  return c;
}

// ------------------------------------------------------------------ mapping
static void testMapping() {
  printf("Mapping\n");
  // Permutation complète pour toutes les combinaisons.
  int combos = 0;
  for (int pw : {1, 3, 8, 16})
    for (int ph : {1, 2, 8})
      for (int tx : {1, 2, 3})
        for (int ty : {1, 2})
          for (int corner = 0; corner < 4; corner++)
            for (int flags = 0; flags < 32; flags++)
              for (int rot = 0; rot < 4; rot++) {
                MappingParams p;
                p.panelW = pw; p.panelH = ph; p.tilesX = tx; p.tilesY = ty;
                p.startCorner = corner;
                p.serpentine = flags & 1; p.vertical = flags & 2; p.tileSerpentine = flags & 4;
                p.mirrorX = flags & 8; p.mirrorY = flags & 16; p.rotation = rot;
                auto m = buildMap(p);
                std::set<int> s(m.begin(), m.end());
                CHECK((int)s.size() == pw * ph * tx * ty);
                CHECK(*s.rbegin() == pw * ph * tx * ty - 1);
                combos++;
              }
  printf("  %d combinaisons : toutes bijectives\n", combos);

  MappingParams p;
  p.panelW = 4; p.panelH = 2; p.serpentine = true;
  auto m = buildMap(p);
  CHECK(m[0] == 0 && m[3] == 3 && m[4] == 7 && m[7] == 4);  // 2e ligne inversée
  p.serpentine = false; p.startCorner = 2;                    // départ en bas à gauche
  m = buildMap(p);
  CHECK(m[4] == 0 && m[0] == 4);
  p = MappingParams(); p.panelW = 2; p.panelH = 3; p.vertical = true;  // colonnes en serpentin
  m = buildMap(p);
  CHECK(m[0] == 0 && m[4] == 2 && m[5] == 3 && m[1] == 5);
  p = MappingParams(); p.panelW = 8; p.panelH = 8; p.tilesX = 4; p.serpentine = false;  // 4 panneaux 8x8 -> 32x8
  m = buildMap(p);
  CHECK(logicalW(p) == 32 && logicalH(p) == 8);
  CHECK(m[8] == 64 && m[9 * 1 + 32 * 1] == 64 + 8 + 1);
  p = MappingParams(); p.panelW = 4; p.panelH = 2; p.serpentine = false; p.rotation = 1;
  CHECK(logicalW(p) == 2 && logicalH(p) == 4);
}

// ------------------------------------------------------------------ config
static void testConfig() {
  printf("Configuration\n");
  Config a;
  a.setDefaults();
  CHECK(a.input.buttons.size() == 4);
  a.display.panelW = 16; a.clock.color = 0x123456; a.net.ssid = "Maison";
  a.input.irCodes.push_back({0x20DF10EFULL, 3, 32, Key::LEFT});
  JsonDocument doc;
  a.toJson(doc.to<JsonObject>(), true);
  Config b;
  b.setDefaults();
  uint32_t ch = b.mergeJson(doc.as<JsonObjectConst>());
  CHECK(ch & CFG_DISPLAY);
  CHECK(b.display.panelW == 16 && b.clock.color == 0x123456 && b.net.ssid == "Maison");
  CHECK(b.input.irCodes.size() == 1 && b.input.irCodes[0].value == 0x20DF10EFULL && b.input.irCodes[0].action == Key::LEFT);
  CHECK(b.input.buttons[2].longAction == Key::MODE_NEXT);

  JsonDocument bad;
  deserializeJson(bad, R"({"display":{"brightness":999,"colorOrder":"XYZ","panelW":64,"panelH":64,"tilesX":8},
                           "net":{"hostname":"mauvais nom","apPass":"court"},"modes":{"start":"inconnu"}})");
  Config c;
  c.setDefaults();
  c.mergeJson(bad.as<JsonObjectConst>());
  CHECK(c.display.brightness == 255);
  CHECK(c.display.colorOrder == "GRB");
  CHECK(c.display.panelW * c.display.panelH * c.display.tilesX * c.display.tilesY <= 2048);
  CHECK(c.net.hostname == "ledarcade");
  CHECK(c.net.apPass.length() == 0);
  CHECK(c.modes.start == "clock");

  JsonDocument nochange;
  a.toJson(nochange.to<JsonObject>(), true);
  CHECK(a.mergeJson(nochange.as<JsonObjectConst>()) == CFG_INPUT);  // les listes sont toujours réécrites
}

// ------------------------------------------------------------------ texte et horloge
static void testText() {
  printf("Texte et horloge\n");
  CHECK(Display::textWidth("00:00") == 17);
  CHECK(Display::textWidth("é") == 3);
  Display d;
  d.begin(dcfg(32, 8));
  d.clear();
  int w = d.drawText(0, 1, "LED 2026!", RGB(255, 255, 255));
  CHECK(w == Display::textWidth("LED 2026!"));
  dump(d);
  d.drawText(-100, -100, "HORS LIMITES", RGB(1, 1, 1));  // ne doit rien casser

  ClockCfg cc;
  ClockApp clk(cc);
  for (auto sz : {std::pair<int, int>{32, 16}, {16, 16}, {17, 5}, {8, 8}}) {
    d.reconfigure(dcfg(sz.first, sz.second));
    clk.begin();
    clk.update(16, 0);
    clk.render(d);
    printf("  horloge %dx%d (heure non réglée)\n", sz.first, sz.second);
    if (sz.first == 32) dump(d);
  }
}

// ------------------------------------------------------------------ effets
static void testAmbient() {
  printf("Effets d'ambiance\n");
  AmbientCfg ac;
  AmbientApp amb(ac);
  Display d;
  for (auto sz : {std::pair<int, int>{32, 16}, {8, 8}, {1, 1}, {64, 32}}) {
    d.begin(dcfg(sz.first, sz.second));
    for (int e = 0; e < amb.count(); e++) {
      ac.effect = e;
      amb.begin();
      for (int f = 0; f < 300; f++) {
        amb.update(25, f * 25);
        amb.render(d);
      }
      int lit = 0;
      for (int y = 0; y < d.height(); y++)
        for (int x = 0; x < d.width(); x++) lit += !d.getPixel(x, y).isBlack();
      if (sz.first >= 8) CHECK(lit > 0);
    }
  }
  printf("  %d effets OK sur 4 tailles\n", amb.count());
}

// ------------------------------------------------------------------ Tetris
static InputEvent ev(Key k, Phase p = Phase::PRESS) {
  InputEvent e;
  e.key = k;
  e.phase = p;
  return e;
}

static void testTetris() {
  printf("Tetris\n");
  GamesCfg gc;
  Tetris t(gc);
  Display d;
  for (auto sz : {std::pair<int, int>{32, 16}, {16, 16}, {8, 8}, {10, 20}}) {
    d.begin(dcfg(sz.first, sz.second));
    t.begin();
    t.render(d);
    CHECK(t.state() == Game::State::TITLE);
    t.handleInput(ev(Key::ROTATE));
    CHECK(t.state() == Game::State::PLAYING);

    // Joueur aléatoire : doit finir par perdre sans jamais planter.
    srand(42 + sz.first);
    uint32_t now = 0;
    int overs = 0, frames = 0, maxLines = 0;
    for (; frames < 200000 && overs < 5; frames++) {
      now += 16;
      int r = rand() % 40;
      if (r == 0) t.handleInput(ev(Key::LEFT));
      else if (r == 1) t.handleInput(ev(Key::RIGHT));
      else if (r == 2) t.handleInput(ev(Key::ROTATE));
      else if (r == 3) t.handleInput(ev(Key::DROP));
      else if (r == 4) t.handleInput(ev(Key::DOWN));
      else if (r == 5) t.handleInput(ev(Key::DOWN, Phase::RELEASE));
      t.update(16, now);
      if (frames % 3 == 0) t.render(d);
      JsonDocument s;
      t.status(s.to<JsonObject>());
      maxLines = max(maxLines, (int)(s["lines"] | 0));
      if (t.state() == Game::State::OVER) {
        overs++;
        now += 1000;
        t.update(1000, now);
        t.handleInput(ev(Key::DROP));
        CHECK(t.state() == Game::State::PLAYING);
      }
    }
    printf("  %dx%d : %d parties perdues en %d trames, record %u, max %d lignes\n", sz.first, sz.second, overs,
           frames, gHigh, maxLines);
    CHECK(overs >= 1);
  }

  // Lignes : ligne du bas remplie sauf 4 cases, une barre I horizontale la complète.
  d.begin(dcfg(10, 20));
  t.begin();
  t.render(d);
  t.handleInput(ev(Key::DROP));
  for (int x = 0; x < 6; x++) t.debugSetCell(x, 19, 1);
  for (int x = 0; x < 3; x++) t.debugSetCell(x, 18, 2);  // 2e ligne incomplète
  t.debugSetCurrent(0);
  for (int k = 0; k < 5; k++) t.handleInput(ev(Key::RIGHT));
  t.handleInput(ev(Key::DROP));
  uint32_t now = 0;
  for (int k = 0; k < 30; k++) { now += 16; t.update(16, now); }
  {
    JsonDocument s;
    t.status(s.to<JsonObject>());
    int lines = s["lines"] | 0, score = s["score"] | 0;
    printf("  ligne complétée : %d ligne(s), score %d\n", lines, score);
    CHECK(lines == 1);
    CHECK(score >= 100);
    gc.tetrisGhost = false;  // la pièce fantôme fausserait le comptage
    t.render(d);
    gc.tetrisGhost = true;
    int bottom = 0, row18 = 0;
    for (int x = 0; x < 10; x++) {
      bottom += !d.getPixel(x, 19).isBlack();
      row18 += !d.getPixel(x, 18).isBlack();
    }
    CHECK(bottom == 3);  // l'ancienne ligne 18 est descendue
  }

  // Pause / reprise.
  t.begin();
  t.render(d);
  t.handleInput(ev(Key::DROP));
  t.handleInput(ev(Key::PAUSE));
  CHECK(t.state() == Game::State::PAUSED);
  t.handleInput(ev(Key::PAUSE));
  CHECK(t.state() == Game::State::PLAYING);
  t.render(d);
  printf("  rendu 10x20 en cours de partie :\n");
  dump(d);
}

// ------------------------------------------------------------------ modes
static void testModes() {
  printf("Gestionnaire de modes\n");
  Config cfg;
  cfg.setDefaults();
  cfg.modes.clockSec = 10;
  cfg.modes.ambientSec = 5;
  cfg.modes.idleSec = 20;
  Display d;
  d.begin(dcfg(32, 16));
  _fakeMillis() = 1000;
  ModeManager mm(cfg);
  mm.begin();
  CHECK(mm.mode() == Mode::CLOCK);
  uint32_t now = 1000;
  auto run = [&](uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 25) {
      now += 25;
      _fakeMillis() = now;
      mm.frame(25, now, d);
    }
  };
  run(10100);
  CHECK(mm.mode() == Mode::AMBIENT);
  run(5100);
  CHECK(mm.mode() == Mode::CLOCK);
  InputEvent e = ev(Key::MODE_NEXT);
  mm.handleInput(e, now);
  mm.handleInput(e, now);
  CHECK(mm.mode() == Mode::GAMES);
  run(21000);  // titre du jeu, aucune entrée : retour au mode d'inactivité
  CHECK(mm.mode() == Mode::CLOCK);
  mm.handleInput(ev(Key::DROP), now);
  CHECK(mm.mode() == Mode::GAMES);
  mm.handleInput(ev(Key::BACK), now);
  run(50);
  CHECK(mm.mode() == Mode::CLOCK);
  cfg.modes.autoCycle = false;
  run(60000);
  CHECK(mm.mode() == Mode::CLOCK);
  mm.showMessage("192.168.1.42", RGB(0, 255, 0));
  run(500);
  mm.handleInput(ev(Key::UP), now);  // interrompt le message
  run(100);
  JsonDocument s;
  mm.status(s.to<JsonObject>());
  CHECK(s["effects"].size() == 4);
}

static void testVersion() {
  printf("versions\n");
  FwVersion v;
  CHECK(parseVersion("0.2.0+57", v) && v.major == 0 && v.minor == 2 && v.patch == 0 && v.build == 57);
  CHECK(parseVersion("1.10.3", v) && v.minor == 10 && v.build == 0);
  CHECK(!parseVersion("dev", v));
  CHECK(!parseVersion("", v));
  CHECK(!parseVersion(nullptr, v));
  CHECK(versionNewer("0.2.0+58", "0.2.0+57"));
  CHECK(!versionNewer("0.2.0+57", "0.2.0+57"));
  CHECK(!versionNewer("0.2.0+9", "0.2.0+57"));
  CHECK(versionNewer("0.2.0+1", "0.2.0"));    // compilation locale : la version publiée est plus récente
  CHECK(versionNewer("0.10.0", "0.9.9+999"));  // comparaison numérique, pas alphabétique
  CHECK(versionNewer("1.0.0", "0.99.0"));
  CHECK(!versionNewer("0.1.9+99", "0.2.0"));
  CHECK(!versionNewer("n'importe quoi", "0.2.0"));
  CHECK(!versionNewer("0.3.0", "illisible"));
}

int main() {
  testVersion();
  testMapping();
  testConfig();
  testText();
  testAmbient();
  testTetris();
  testModes();
  printf(failures ? "\n%d ÉCHEC(S)\n" : "\nTous les tests passent.\n", failures);
  return failures ? 1 : 0;
}
