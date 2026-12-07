#include "Config.h"

static const char* const KEY_NAMES[] = {
  "NONE", "UP", "DOWN", "LEFT", "RIGHT", "ACTION", "ROTATE", "DROP",
  "PAUSE", "BACK", "SELECT", "MODE_NEXT", "MENU"};

const char* keyName(Key k) {
  uint8_t i = (uint8_t)k;
  return i < (uint8_t)Key::COUNT ? KEY_NAMES[i] : "NONE";
}

Key keyFromName(const char* name) {
  if (!name) return Key::NONE;
  for (uint8_t i = 0; i < (uint8_t)Key::COUNT; i++)
    if (strcasecmp(name, KEY_NAMES[i]) == 0) return (Key)i;
  return Key::NONE;
}

String colorToHex(uint32_t c) {
  char b[8];
  snprintf(b, sizeof b, "#%06lX", (unsigned long)(c & 0xFFFFFF));
  return String(b);
}

uint32_t hexToColor(const char* s, uint32_t def) {
  if (!s) return def;
  if (*s == '#') s++;
  if (strlen(s) != 6) return def;
  char* end = nullptr;
  uint32_t v = strtoul(s, &end, 16);
  return (end && *end == 0) ? v : def;
}

String u64ToHex(uint64_t v) {
  char b[20];
  snprintf(b, sizeof b, "%08lX%08lX", (unsigned long)(v >> 32), (unsigned long)(v & 0xFFFFFFFF));
  return String(b);
}

uint64_t hexToU64(const char* s) {
  if (!s) return 0;
  uint64_t v = 0;
  for (; *s; s++) {
    char c = *s;
    int d;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
    else continue;
    v = (v << 4) | (uint64_t)d;
  }
  return v;
}

void Config::setDefaults() {
  *this = Config();
  // Câblage par défaut : 4 boutons en rangée.
  ButtonCfg b;
  b.pin = 32; b.action = Key::LEFT; b.repeat = true; input.buttons.push_back(b);
  b = ButtonCfg(); b.pin = 33; b.action = Key::RIGHT; b.repeat = true; input.buttons.push_back(b);
  b = ButtonCfg(); b.pin = 25; b.action = Key::ROTATE; b.longAction = Key::MODE_NEXT; input.buttons.push_back(b);
  b = ButtonCfg(); b.pin = 26; b.action = Key::DROP; b.longAction = Key::PAUSE; input.buttons.push_back(b);
}

// ---------------------------------------------------------------- export
void Config::toJson(JsonObject root, bool withSecrets) const {
  root["v"] = CONFIG_VERSION;

  JsonObject d = root["display"].to<JsonObject>();
  d["pin"] = display.pin;
  d["panelW"] = display.panelW;
  d["panelH"] = display.panelH;
  d["tilesX"] = display.tilesX;
  d["tilesY"] = display.tilesY;
  d["serpentine"] = display.serpentine;
  d["startCorner"] = display.startCorner;
  d["vertical"] = display.vertical;
  d["tileSerpentine"] = display.tileSerpentine;
  d["rotation"] = display.rotation;
  d["mirrorX"] = display.mirrorX;
  d["mirrorY"] = display.mirrorY;
  d["colorOrder"] = display.colorOrder;
  d["brightness"] = display.brightness;
  d["maxCurrent"] = display.maxCurrent;
  d["fps"] = display.fps;

  JsonObject c = root["clock"].to<JsonObject>();
  c["tz"] = clock.tz;
  c["ntp"] = clock.ntp;
  c["h24"] = clock.h24;
  c["showDate"] = clock.showDate;
  c["blinkColon"] = clock.blinkColon;
  c["showEnv"] = clock.showEnv;
  c["color"] = colorToHex(clock.color);
  c["dateColor"] = colorToHex(clock.dateColor);

  JsonObject a = root["ambient"].to<JsonObject>();
  a["effect"] = ambient.effect;
  a["speed"] = ambient.speed;
  a["autoNext"] = ambient.autoNext;

  JsonObject m = root["modes"].to<JsonObject>();
  m["start"] = modes.start;
  m["autoCycle"] = modes.autoCycle;
  m["clockSec"] = modes.clockSec;
  m["ambientSec"] = modes.ambientSec;
  m["idleSec"] = modes.idleSec;
  m["idleMode"] = modes.idleMode;
  m["afterGame"] = modes.afterGame;

  JsonObject n = root["net"].to<JsonObject>();
  n["hostname"] = net.hostname;
  n["ssid"] = net.ssid;
  if (withSecrets) {
    n["pass"] = net.pass;
    n["apPass"] = net.apPass;
  } else {
    n["hasPass"] = net.pass.length() > 0;
    n["hasApPass"] = net.apPass.length() > 0;
  }

  JsonObject in = root["input"].to<JsonObject>();
  in["irPin"] = input.irPin;
  in["irEnabled"] = input.irEnabled;
  JsonArray bs = in["buttons"].to<JsonArray>();
  for (const auto& b : input.buttons) {
    JsonObject o = bs.add<JsonObject>();
    o["pin"] = b.pin;
    o["activeLow"] = b.activeLow;
    o["action"] = keyName(b.action);
    o["longAction"] = keyName(b.longAction);
    o["repeat"] = b.repeat;
    o["player"] = b.player;
  }
  JsonArray ir = in["irCodes"].to<JsonArray>();
  for (const auto& k : input.irCodes) {
    JsonObject o = ir.add<JsonObject>();
    o["value"] = u64ToHex(k.value);
    o["proto"] = k.proto;
    o["bits"] = k.bits;
    o["action"] = keyName(k.action);
  }

  JsonObject g = root["games"].to<JsonObject>();
  g["tetrisStartLevel"] = games.tetrisStartLevel;
  g["tetrisGhost"] = games.tetrisGhost;

  JsonObject se = root["sensors"].to<JsonObject>();
  se["enabled"] = sensors.enabled;
  se["sda"] = sensors.sda;
  se["scl"] = sensors.scl;
  se["axes"] = sensors.axes;
  se["offX"] = sensors.offX;
  se["offY"] = sensors.offY;
  se["tempOffset"] = sensors.tempOffset;
  se["altitude"] = sensors.altitude;
}

// ---------------------------------------------------------------- import
template <typename T>
static bool setIf(JsonObjectConst o, const char* k, T& dst, T lo, T hi) {
  JsonVariantConst v = o[k];
  if (v.isNull()) return false;
  long x = v.as<long>();
  if (x < (long)lo) x = lo;
  if (x > (long)hi) x = hi;
  if ((T)x == dst) return false;
  dst = (T)x;
  return true;
}

static bool setFloat(JsonObjectConst o, const char* k, float& dst, float lo, float hi) {
  JsonVariantConst v = o[k];
  if (v.isNull()) return false;
  float x = v.as<float>();
  if (!(x >= lo)) x = lo;  // NaN compris
  if (x > hi) x = hi;
  if (x == dst) return false;
  dst = x;
  return true;
}

static bool setBool(JsonObjectConst o, const char* k, bool& dst) {
  JsonVariantConst v = o[k];
  if (v.isNull()) return false;
  bool x = v.as<bool>();
  if (x == dst) return false;
  dst = x;
  return true;
}

static bool setStr(JsonObjectConst o, const char* k, String& dst, size_t maxLen,
                   const char* const* allowed = nullptr) {
  JsonVariantConst v = o[k];
  if (v.isNull() || !v.is<const char*>()) return false;
  String s = v.as<const char*>();
  if (s.length() > maxLen) return false;
  if (allowed) {
    bool ok = false;
    for (int i = 0; allowed[i]; i++) ok |= (s == allowed[i]);
    if (!ok) return false;
  }
  if (s == dst) return false;
  dst = s;
  return true;
}

static bool setColor(JsonObjectConst o, const char* k, uint32_t& dst) {
  JsonVariantConst v = o[k];
  if (v.isNull()) return false;
  uint32_t c = hexToColor(v.as<const char*>(), dst);
  if (c == dst) return false;
  dst = c;
  return true;
}

static const char* const MODE_NAMES[] = {"clock", "ambient", "games", nullptr};
static const char* const IDLE_NAMES[] = {"clock", "ambient", "auto", nullptr};
static const char* const AFTER_NAMES[] = {"menu", "clock", "ambient", "auto", nullptr};
static const char* const ORDERS[] = {"RGB", "RBG", "GRB", "GBR", "BRG", "BGR", nullptr};

uint32_t Config::mergeJson(JsonObjectConst root) {
  uint32_t changed = 0;

  JsonObjectConst d = root["display"];
  if (!d.isNull()) {
    bool c = false;
    c |= setIf<uint8_t>(d, "pin", display.pin, 0, 48);
    c |= setIf<uint8_t>(d, "panelW", display.panelW, 1, 64);
    c |= setIf<uint8_t>(d, "panelH", display.panelH, 1, 64);
    c |= setIf<uint8_t>(d, "tilesX", display.tilesX, 1, 8);
    c |= setIf<uint8_t>(d, "tilesY", display.tilesY, 1, 8);
    c |= setBool(d, "serpentine", display.serpentine);
    c |= setIf<uint8_t>(d, "startCorner", display.startCorner, 0, 3);
    c |= setBool(d, "vertical", display.vertical);
    c |= setBool(d, "tileSerpentine", display.tileSerpentine);
    c |= setIf<uint8_t>(d, "rotation", display.rotation, 0, 3);
    c |= setBool(d, "mirrorX", display.mirrorX);
    c |= setBool(d, "mirrorY", display.mirrorY);
    c |= setStr(d, "colorOrder", display.colorOrder, 3, ORDERS);
    c |= setIf<uint8_t>(d, "brightness", display.brightness, 1, 255);
    c |= setIf<uint16_t>(d, "maxCurrent", display.maxCurrent, 0, 20000);
    c |= setIf<uint8_t>(d, "fps", display.fps, 10, 60);
    // Garde-fou : 2048 LEDs maximum.
    while ((int)display.panelW * display.panelH * display.tilesX * display.tilesY > 2048) {
      if (display.tilesY > 1) display.tilesY--;
      else if (display.tilesX > 1) display.tilesX--;
      else display.panelH = 2048 / display.panelW;
    }
    if (c) changed |= CFG_DISPLAY;
  }

  JsonObjectConst c = root["clock"];
  if (!c.isNull()) {
    bool x = false;
    x |= setStr(c, "tz", clock.tz, 60);
    x |= setStr(c, "ntp", clock.ntp, 60);
    x |= setBool(c, "h24", clock.h24);
    x |= setBool(c, "showDate", clock.showDate);
    x |= setBool(c, "blinkColon", clock.blinkColon);
    x |= setBool(c, "showEnv", clock.showEnv);
    x |= setColor(c, "color", clock.color);
    x |= setColor(c, "dateColor", clock.dateColor);
    if (x) changed |= CFG_CLOCK;
  }

  JsonObjectConst a = root["ambient"];
  if (!a.isNull()) {
    bool x = false;
    x |= setIf<uint8_t>(a, "effect", ambient.effect, 0, 31);
    x |= setIf<uint8_t>(a, "speed", ambient.speed, 1, 10);
    x |= setIf<uint16_t>(a, "autoNext", ambient.autoNext, 0, 3600);
    if (x) changed |= CFG_AMBIENT;
  }

  JsonObjectConst m = root["modes"];
  if (!m.isNull()) {
    bool x = false;
    x |= setStr(m, "start", modes.start, 10, MODE_NAMES);
    x |= setBool(m, "autoCycle", modes.autoCycle);
    x |= setIf<uint16_t>(m, "clockSec", modes.clockSec, 5, 36000);
    x |= setIf<uint16_t>(m, "ambientSec", modes.ambientSec, 5, 36000);
    x |= setIf<uint16_t>(m, "idleSec", modes.idleSec, 10, 36000);
    x |= setStr(m, "idleMode", modes.idleMode, 10, IDLE_NAMES);
    x |= setStr(m, "afterGame", modes.afterGame, 10, AFTER_NAMES);
    if (x) changed |= CFG_MODES;
  }

  JsonObjectConst n = root["net"];
  if (!n.isNull()) {
    bool x = false;
    String h = net.hostname;
    if (setStr(n, "hostname", h, 31)) {
      bool ok = h.length() > 0;
      for (char ch : h) ok &= (isalnum((unsigned char)ch) || ch == '-');
      if (ok) { h.toLowerCase(); net.hostname = h; x = true; }
    }
    x |= setStr(n, "ssid", net.ssid, 32);
    x |= setStr(n, "pass", net.pass, 64);
    String ap = net.apPass;
    if (setStr(n, "apPass", ap, 63) && (ap.length() == 0 || ap.length() >= 8)) {
      net.apPass = ap;
      x = true;
    }
    if (x) changed |= CFG_NET;
  }

  JsonObjectConst in = root["input"];
  if (!in.isNull()) {
    bool x = false;
    x |= setIf<int8_t>(in, "irPin", input.irPin, -1, 48);
    x |= setBool(in, "irEnabled", input.irEnabled);
    JsonArrayConst bs = in["buttons"];
    if (!bs.isNull()) {
      std::vector<ButtonCfg> nb;
      for (JsonObjectConst o : bs) {
        if ((int)nb.size() >= MAX_BUTTONS) break;
        ButtonCfg b;
        b.pin = o["pin"] | -1;
        if (b.pin < 0 || b.pin > 48) continue;
        b.activeLow = o["activeLow"] | true;
        b.action = keyFromName(o["action"] | "NONE");
        b.longAction = keyFromName(o["longAction"] | "NONE");
        b.repeat = o["repeat"] | false;
        b.player = constrain((int)(o["player"] | 1), 1, 2);
        nb.push_back(b);
      }
      input.buttons = nb;
      x = true;
    }
    JsonArrayConst ir = in["irCodes"];
    if (!ir.isNull()) {
      std::vector<IrCode> nc;
      for (JsonObjectConst o : ir) {
        if ((int)nc.size() >= MAX_IR_CODES) break;
        IrCode k;
        k.value = hexToU64(o["value"] | "0");
        k.proto = o["proto"] | -1;
        k.bits = o["bits"] | 0;
        k.action = keyFromName(o["action"] | "NONE");
        if (k.action != Key::NONE) nc.push_back(k);
      }
      input.irCodes = nc;
      x = true;
    }
    if (x) changed |= CFG_INPUT;
  }

  JsonObjectConst g = root["games"];
  if (!g.isNull()) {
    bool x = false;
    x |= setIf<uint8_t>(g, "tetrisStartLevel", games.tetrisStartLevel, 1, 15);
    x |= setBool(g, "tetrisGhost", games.tetrisGhost);
    if (x) changed |= CFG_GAMES;
  }
  JsonObjectConst se = root["sensors"];
  if (!se.isNull()) {
    bool x = false;
    x |= setBool(se, "enabled", sensors.enabled);
    x |= setIf<int8_t>(se, "sda", sensors.sda, -1, 48);
    x |= setIf<int8_t>(se, "scl", sensors.scl, -1, 48);
    x |= setIf<uint8_t>(se, "axes", sensors.axes, 0, 7);
    x |= setFloat(se, "offX", sensors.offX, -1.5f, 1.5f);
    x |= setFloat(se, "offY", sensors.offY, -1.5f, 1.5f);
    x |= setFloat(se, "tempOffset", sensors.tempOffset, -10.0f, 10.0f);
    x |= setIf<int16_t>(se, "altitude", sensors.altitude, -500, 5000);
    if (x) changed |= CFG_SENSORS;
  }
  return changed;
}
