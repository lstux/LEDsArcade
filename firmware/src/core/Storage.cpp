#include "Storage.h"
#include <Preferences.h>
#include <memory>

namespace Storage {

bool loadConfig(Config& cfg) {
  cfg.setDefaults();
  Preferences p;
  if (!p.begin("ledarcade", true)) return false;
  size_t len = p.getBytesLength("cfg");
  if (len == 0 || len > 16384) {
    p.end();
    return false;
  }
  std::unique_ptr<char[]> buf(new char[len + 1]);
  p.getBytes("cfg", buf.get(), len);
  buf[len] = 0;
  p.end();

  JsonDocument doc;
  if (deserializeJson(doc, buf.get(), len)) return false;
  int v = doc["v"] | 0;
  if (v < 1 || v > CONFIG_VERSION) return false;
  // Migrations futures : if (v == 1) { ... }
  cfg.mergeJson(doc.as<JsonObjectConst>());
  return true;
}

bool saveConfig(const Config& cfg) {
  JsonDocument doc;
  cfg.toJson(doc.to<JsonObject>(), true);
  String out;
  serializeJson(doc, out);
  Preferences p;
  if (!p.begin("ledarcade", false)) return false;
  // Les écritures NVS sont atomiques par clé : une coupure de courant
  // laisse l'ancienne valeur intacte.
  size_t n = p.putBytes("cfg", out.c_str(), out.length());
  p.end();
  return n == out.length();
}

void eraseConfig() {
  Preferences p;
  if (p.begin("ledarcade", false)) {
    p.remove("cfg");
    p.end();
  }
}

uint32_t loadHighscore(const char* game) {
  Preferences p;
  if (!p.begin("scores", true)) return 0;
  uint32_t v = p.getUInt(game, 0);
  p.end();
  return v;
}

void saveHighscore(const char* game, uint32_t score) {
  Preferences p;
  if (!p.begin("scores", false)) return;
  if (p.getUInt(game, 0) != score) p.putUInt(game, score);
  p.end();
}

}  // namespace Storage
