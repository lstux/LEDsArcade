// Tests sur PC de la logique indépendante du matériel :
// mapping, configuration, texte, horloge, effets, Tetris, gestionnaire de modes.
// Lancement : ./run.sh (compile avec AddressSanitizer + UBSan).
#include <assert.h>
#include <set>
#include <cmath>
#include "core/ModeManager.h"
#include "core/Storage.h"
#include "display/Mapping.h"
#include "update/Version.h"
#include "core/Motion.h"
#include "games/Maze.h"
#include "games/SandSim.h"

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
  MotionState still;
  AmbientApp amb(ac, still);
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
  MotionState motion;
  ModeManager mm(cfg, motion);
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
  CHECK(s["effects"].size() == 5);
  CHECK(s["games"].size() == 3);
  CHECK(s["games"][0]["available"] == true && s["games"][1]["available"] == false);

  // Accéléromètre présent : le labyrinthe et le sable sont proposés, l'entrée en mode Jeux ouvre le menu.
  motion.present = true;
  mm.setMode(Mode::GAMES);
  CHECK(mm.currentGame() == -1);
  mm.handleInput(ev(Key::RIGHT), now);
  mm.handleInput(ev(Key::DROP), now);
  CHECK(mm.currentGame() == 1);  // Labyrinthe
  run(100);
  mm.handleInput(ev(Key::BACK), now);  // écran titre -> menu
  run(50);
  CHECK(mm.mode() == Mode::GAMES && mm.currentGame() == -1);
  mm.handleInput(ev(Key::BACK), now);  // menu -> mode d'inactivité
  CHECK(mm.mode() == Mode::CLOCK);
  CHECK(mm.startGame("sand") && mm.currentGame() == 2);
  run(100);
  CHECK(mm.sand().sim().count() > 0);
  JsonDocument s2;
  mm.status(s2.to<JsonObject>());
  CHECK(s2["game"]["id"] == "sand");
  run(cfg.modes.idleSec * 1000 + 200);  // jouet sans fin : quitté après l'inactivité
  CHECK(mm.mode() == Mode::CLOCK);
  // Capteur absent : jeux indisponibles, menu sauté.
  motion.present = false;
  CHECK(!mm.startGame("maze"));
  CHECK(!mm.startGame("inconnu"));
  mm.setMode(Mode::GAMES);
  CHECK(mm.currentGame() == 0);
  run(50);
  for (int f = 0; f < 3; f++) run(40);  // le menu et les jeux se dessinent sans planter
  mm.setMode(Mode::CLOCK);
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

// ------------------------------------------------------------------ capteurs et jeux
static void testMotion() {
  printf("Mouvement\n");
  float x, y;
  mapAxes(0, 0.3f, -0.2f, x, y);
  CHECK(x == 0.3f && y == -0.2f);
  mapAxes(1, 0.3f, -0.2f, x, y);  // échange
  CHECK(x == -0.2f && y == 0.3f);
  mapAxes(2 | 4, 0.3f, -0.2f, x, y);  // inversions
  CHECK(x == -0.3f && y == 0.2f);
  MotionFilter f;
  MotionState m;
  // Matrice penchée vers la droite : l'accéléromètre mesure -x (réaction), la gravité va vers +x.
  for (int i = 0; i < 50; i++) f.feed(-0.5f, 0, 0.86f, 0, 0, 0, 0, 10, m);
  CHECK(m.x > 0.45f && m.x < 0.55f && std::fabs(m.y) < 0.01f);
  f.feed(-0.5f, 0, 0.86f, 0, 0, 0.5f, 0, 10, m);  // calibrage : cette position devient « à plat »
  CHECK(std::fabs(m.x) < 0.02f && m.rawX > 0.45f);
  const uint32_t s0 = m.shakes;
  f.feed(2.5f, 0, 0, 0, 0, 0, 0, 10, m);
  f.feed(2.5f, 0, 0, 0, 0, 0, 0, 10, m);  // même secousse, pas comptée deux fois
  CHECK(m.shakes == s0 + 1);
  int dx, dy;
  gravityDir(0.05f, 0.05f, 0.2f, dx, dy);
  CHECK(dx == 0 && dy == 0);
  gravityDir(0, 0.8f, 0.2f, dx, dy);
  CHECK(dx == 0 && dy == 1);
  gravityDir(-0.5f, 0.5f, 0.2f, dx, dy);
  CHECK(dx == -1 && dy == 1);
  gravityDir(0.9f, -0.1f, 0.2f, dx, dy);
  CHECK(dx == 1 && dy == 0);
}

static void testSand() {
  printf("Sable\n");
  SandSim s;
  s.resize(8, 6);
  for (int x = 0; x < 8; x++) s.add(x, 0, 10);
  CHECK(s.count() == 8 && !s.add(0, 0, 10));
  for (int i = 0; i < 20; i++) s.step(0, 1);
  int bottom = 0, total = 0;
  for (int y = 0; y < 6; y++)
    for (int x = 0; x < 8; x++)
      if (s.at(x, y)) {
        total++;
        bottom += y == 5;
      }
  CHECK(total == 8 && bottom == 8);  // tout est tombé, rien n'a disparu
  for (int i = 0; i < 30; i++) s.step(1, 0);  // gravité vers la droite
  int right = 0, nearRight = 0;  // tas en pente contre le bord droit
  for (int y = 0; y < 6; y++) {
    right += s.at(7, y) != 0;
    for (int x = 5; x < 8; x++) nearRight += s.at(x, y) != 0;
  }
  CHECK(right >= 4 && nearRight == 8);
  CHECK(s.step(0, 0) == 0);
  // Pile en diagonale, beaucoup de grains : conservation.
  for (int y = 0; y < 6; y++)
    for (int x = 0; x < 4; x++) s.add(x, y, 50);
  const int n = s.count();
  for (int i = 0; i < 100; i++) s.step(i % 3 - 1, (i / 3) % 3 - 1);
  s.scatter(0, 1, 4);
  s.scatter(0, 0, 4);
  int c = 0;
  for (int y = 0; y < 6; y++)
    for (int x = 0; x < 8; x++) c += s.at(x, y) != 0;
  CHECK(c == n && s.count() == n);
}

static void testMaze() {
  printf("Labyrinthe\n");
  MotionState m;
  Maze mz(m);
  mz.begin();
  for (int size = 0; size < 3; size++) {
    const int W = size == 0 ? 32 : size == 1 ? 16 : 64, H = size == 0 ? 16 : size == 1 ? 16 : 32;
    mz.debugLayout(W, H);
    for (int rep = 0; rep < 5; rep++) {
      mz.debugStart();
      const int gw = mz.gridW(), gh = mz.gridH();
      CHECK(gw <= W && gh <= H);
      // Bord fermé, départ et sortie ouverts, toutes les cases accessibles depuis le départ.
      bool border = true;
      for (int x = 0; x < gw; x++) border &= mz.wall(x, 0) && mz.wall(x, gh - 1);
      for (int y = 0; y < gh; y++) border &= mz.wall(0, y) && mz.wall(gw - 1, y);
      CHECK(border);
      CHECK(!mz.wall(1, 1) && !mz.wall(mz.exitX(), mz.exitY()));
      CHECK(mz.exitX() != 1 || mz.exitY() != 1);
      std::vector<char> seen(gw * gh, 0);
      std::vector<int> q{1 * gw + 1};
      seen[gw + 1] = 1;
      for (size_t i = 0; i < q.size(); i++) {
        const int c = q[i], cx = c % gw, cy = c / gw;
        const int d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (auto& k : d) {
          const int nx = cx + k[0], ny = cy + k[1];
          if (!mz.wall(nx, ny) && !seen[ny * gw + nx]) {
            seen[ny * gw + nx] = 1;
            q.push_back(ny * gw + nx);
          }
        }
      }
      int cells = 0, reached = 0;
      for (int y = 1; y < gh; y += 2)
        for (int x = 1; x < gw; x += 2) {
          cells++;
          reached += seen[y * gw + x];
        }
      CHECK(cells == reached && cells == ((gw - 1) / 2) * ((gh - 1) / 2));
    }
  }
  // Forte inclinaison dans tous les sens : la bille ne traverse jamais un mur.
  mz.debugLayout(32, 16);
  mz.debugStart();
  CHECK(mz.state() == Game::State::PLAYING);
  bool inWall = false;
  uint32_t t = 0;
  for (int i = 0; i < 2000 && mz.state() == Game::State::PLAYING; i++) {
    m.x = (i / 97) % 3 - 1;
    m.y = (i / 61) % 3 - 1;
    t += 25;
    mz.update(25, t);
    inWall |= mz.wall(mz.ballX(), mz.ballY());
  }
  CHECK(!inWall);
  // Le temps finit par manquer : partie terminée.
  m.x = m.y = 0;
  for (int i = 0; i < 4000 && mz.state() == Game::State::PLAYING; i++) mz.update(50, t += 50);
  CHECK(mz.state() == Game::State::OVER);
  Display d;
  d.begin(dcfg(32, 16));
  mz.render(d);
}

int main() {
  testVersion();
  testMotion();
  testSand();
  testMaze();
  testMapping();
  testConfig();
  testText();
  testAmbient();
  testTetris();
  testModes();
  printf(failures ? "\n%d ÉCHEC(S)\n" : "\nTous les tests passent.\n", failures);
  return failures ? 1 : 0;
}
