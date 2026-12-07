#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>
#include "Events.h"

// Configuration complète, sérialisée en JSON et stockée en NVS (spec §10).
// Toute la configuration est modifiable depuis la WebApp, sans recompiler.

static const int CONFIG_VERSION = 1;
static const int MAX_BUTTONS = 8;
static const int MAX_IR_CODES = 48;

struct ButtonCfg {
  int8_t pin = -1;
  bool activeLow = true;
  Key action = Key::NONE;      // appui court
  Key longAction = Key::NONE;  // appui long (désactive la répétition)
  bool repeat = false;         // répétition tant que l'appui dure
  uint8_t player = 1;
};

struct IrCode {
  uint64_t value = 0;
  int16_t proto = -1;  // decode_type_t d'IRremoteESP8266 (-1 = UNKNOWN/brut)
  uint16_t bits = 0;
  Key action = Key::NONE;
};

struct DisplayCfg {
  uint8_t pin = 16;
  uint8_t panelW = 32, panelH = 16;
  uint8_t tilesX = 1, tilesY = 1;
  bool serpentine = true;
  uint8_t startCorner = 0;  // 0 haut-gauche, 1 haut-droite, 2 bas-gauche, 3 bas-droite
  bool vertical = false;    // câblage en colonnes plutôt qu'en lignes
  bool tileSerpentine = false;
  uint8_t rotation = 0;     // 0, 1, 2, 3 = 0°, 90°, 180°, 270°
  bool mirrorX = false, mirrorY = false;
  String colorOrder = "GRB";
  uint8_t brightness = 40;
  uint16_t maxCurrent = 2000;  // mA, 0 = sans limite
  uint8_t fps = 40;
};

struct ClockCfg {
  String tz = "CET-1CEST,M3.5.0,M10.5.0/3";
  String ntp = "pool.ntp.org";
  bool h24 = true;
  bool showDate = true;
  bool blinkColon = true;
  bool showEnv = true;  // alterne la date avec température, humidité, pression (si capteurs)
  uint32_t color = 0x30A0FF;
  uint32_t dateColor = 0xFF8020;
};

struct AmbientCfg {
  uint8_t effect = 0;
  uint8_t speed = 5;       // 1..10
  uint16_t autoNext = 0;   // secondes, 0 = pas de rotation
};

struct ModesCfg {
  String start = "clock";     // clock | ambient | games
  bool autoCycle = true;      // horloge <-> ambiance
  uint16_t clockSec = 60;
  uint16_t ambientSec = 30;
  uint16_t idleSec = 120;     // inactivité dans les jeux
  String idleMode = "clock";  // clock | ambient | auto
  String afterGame = "menu";  // menu | clock | ambient | auto
};

struct NetCfg {
  String hostname = "ledarcade";
  String ssid;
  String pass;
  String apPass;  // vide = point d'accès ouvert
};

struct InputCfg {
  std::vector<ButtonCfg> buttons;
  int8_t irPin = 27;
  bool irEnabled = true;
  std::vector<IrCode> irCodes;
};

// Capteurs optionnels sur bus I2C (accéléromètre MPU-6050…).
#if defined(CONFIG_IDF_TARGET_ESP32S3)
static const int8_t DEFAULT_SDA = 8, DEFAULT_SCL = 9;
#else
static const int8_t DEFAULT_SDA = 21, DEFAULT_SCL = 22;
#endif
struct SensorsCfg {
  bool enabled = true;
  int8_t sda = DEFAULT_SDA, scl = DEFAULT_SCL;
  uint8_t axes = 0;          // orientation du module, voir mapAxes()
  float offX = 0, offY = 0;  // calibrage : inclinaison considérée comme « à plat »
  float tempOffset = 0;      // correction de la température, °C
  int16_t altitude = 0;      // m, pour ramener la pression au niveau de la mer
};

struct GamesCfg {
  uint8_t tetrisStartLevel = 1;
  bool tetrisGhost = true;
};

struct Config {
  DisplayCfg display;
  ClockCfg clock;
  AmbientCfg ambient;
  ModesCfg modes;
  NetCfg net;
  InputCfg input;
  GamesCfg games;
  SensorsCfg sensors;

  void setDefaults();
  void toJson(JsonObject root, bool withSecrets) const;
  // Fusion partielle : seules les clés présentes sont modifiées.
  // Renvoie un masque de ce qui a changé (voir CFG_*).
  uint32_t mergeJson(JsonObjectConst root);
};

enum : uint32_t {
  CFG_DISPLAY = 1 << 0,
  CFG_CLOCK = 1 << 1,
  CFG_AMBIENT = 1 << 2,
  CFG_MODES = 1 << 3,
  CFG_NET = 1 << 4,
  CFG_INPUT = 1 << 5,
  CFG_GAMES = 1 << 6,
  CFG_SENSORS = 1 << 7,
};

String colorToHex(uint32_t c);
uint32_t hexToColor(const char* s, uint32_t def);
String u64ToHex(uint64_t v);
uint64_t hexToU64(const char* s);
