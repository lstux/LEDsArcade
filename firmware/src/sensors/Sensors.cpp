#include "Sensors.h"
#include <Wire.h>
#include <cmath>

namespace Sensors {

namespace {
// Registres du MPU-6050.
constexpr uint8_t REG_SMPLRT_DIV = 0x19, REG_CONFIG = 0x1A, REG_GYRO_CONFIG = 0x1B, REG_ACCEL_CONFIG = 0x1C;
constexpr uint8_t REG_ACCEL_XOUT_H = 0x3B, REG_PWR_MGMT_1 = 0x6B, REG_WHO_AM_I = 0x75;
constexpr float ACCEL_LSB = 16384.0f;  // ±2 g
constexpr float GYRO_LSB = 65.5f;      // ±500 °/s
constexpr uint32_t READ_MS = 10;

MotionState state;
MotionFilter filter;
bool busUp = false, wasEnabled = false;
int8_t busSda = -1, busScl = -1;
uint8_t mpuAddr = 0;
const char* mpuName = "";
String error;
std::vector<uint8_t> found;  // adresses qui répondent sur le bus
uint32_t lastRead = 0;
int failures = 0;
volatile bool wantScan = false, wantCal = false, wantCalReset = false;
bool cfgChanged = false;

bool write8(uint8_t addr, uint8_t reg, uint8_t v) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}

bool readN(uint8_t addr, uint8_t reg, uint8_t* buf, size_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, (uint8_t)n) != n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

const char* mpuModel(uint8_t who) {
  switch (who) {
    case 0x68: return "MPU-6050";
    case 0x72: case 0x98: return "MPU-6050 (clone)";
    case 0x70: return "MPU-6500";
    case 0x71: return "MPU-9250";
    case 0x73: return "MPU-9255";
    default: return nullptr;
  }
}

bool initMpu(uint8_t addr) {
  return write8(addr, REG_PWR_MGMT_1, 0x80) && (delay(60), true) &&  // réinitialisation
         write8(addr, REG_PWR_MGMT_1, 0x01) &&                       // réveil, horloge du gyroscope X
         write8(addr, REG_SMPLRT_DIV, 9) &&                          // 100 Hz
         write8(addr, REG_CONFIG, 0x03) &&                           // filtre numérique 44 Hz
         write8(addr, REG_GYRO_CONFIG, 0x08) &&                      // ±500 °/s
         write8(addr, REG_ACCEL_CONFIG, 0x00);                       // ±2 g
}

bool pinTaken(const Config& cfg, int8_t pin) {
  if (pin == cfg.display.pin) return true;
  if (cfg.input.irEnabled && pin == cfg.input.irPin) return true;
  for (const auto& b : cfg.input.buttons)
    if (b.pin == pin) return true;
  return false;
}

void scan() {
  found.clear();
  mpuAddr = 0;
  mpuName = "";
  state = MotionState();
  filter.reset();
  failures = 0;
  if (!busUp) return;
  for (uint8_t a = 0x08; a < 0x78; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) found.push_back(a);
  }
  for (uint8_t a : {0x68, 0x69}) {
    uint8_t who = 0;
    if (!readN(a, REG_WHO_AM_I, &who, 1)) continue;
    const char* model = mpuModel(who);
    if (!model) continue;
    if (initMpu(a)) {
      mpuAddr = a;
      mpuName = model;
      state.present = true;
      Serial.printf("[capteurs] %s détecté en 0x%02X\n", model, a);
      break;
    }
  }
  String list;
  for (uint8_t a : found) list += String(list.length() ? ", 0x" : "0x") + String(a, HEX);
  Serial.printf("[capteurs] bus I2C (SDA %d, SCL %d) : %s\n", busSda, busScl,
                list.length() ? list.c_str() : "aucun module");
}

void calibrate(Config& cfg, bool reset) {
  if (reset || !state.present) {
    cfg.sensors.offX = cfg.sensors.offY = 0;
  } else {
    cfg.sensors.offX = state.rawX;
    cfg.sensors.offY = state.rawY;
  }
  cfgChanged = true;
}
}  // namespace

void begin(const Config& cfg) {
  const auto& s = cfg.sensors;
  error = "";
  if (busUp && (s.sda != busSda || s.scl != busScl || !s.enabled)) {
    Wire.end();
    busUp = false;
  }
  busSda = s.sda;
  busScl = s.scl;
  wasEnabled = s.enabled;
  if (!s.enabled) {
    scan();
    return;
  }
  if (s.sda < 0 || s.scl < 0 || s.sda == s.scl) error = "broches SDA/SCL invalides";
  else if (pinTaken(cfg, s.sda) || pinTaken(cfg, s.scl)) error = "broche SDA/SCL déjà utilisée (LEDs, bouton ou IR)";
  if (error.length()) {
    Serial.printf("[capteurs] %s\n", error.c_str());
    scan();
    return;
  }
  if (!busUp) {
    busUp = Wire.begin(s.sda, s.scl, 400000);
    Wire.setTimeOut(20);
    if (!busUp) error = "démarrage du bus I2C impossible";
  }
  scan();
}

void reconfigure(const Config& cfg) {
  const auto& s = cfg.sensors;
  if (s.enabled != wasEnabled || s.sda != busSda || s.scl != busScl) begin(cfg);
}

void poll(uint32_t now, Config& cfg) {
  if (wantScan) {
    wantScan = false;
    begin(cfg);
  }
  if (wantCal) {
    wantCal = false;
    calibrate(cfg, wantCalReset);
  }
  if (!mpuAddr || now - lastRead < READ_MS) return;
  const uint32_t dt = lastRead ? now - lastRead : READ_MS;
  lastRead = now;
  uint8_t b[14];
  if (!readN(mpuAddr, REG_ACCEL_XOUT_H, b, sizeof b)) {
    if (++failures == 50) {  // ~0,5 s sans réponse : module débranché ?
      state.present = false;
      error = "le module ne répond plus";
      Serial.println("[capteurs] le MPU-6050 ne répond plus");
    }
    return;
  }
  if (failures >= 50) {
    error = "";
    state.present = true;
  }
  failures = 0;
  auto i16 = [&](int i) { return (int16_t)((b[i] << 8) | b[i + 1]); };
  const float ax = i16(0) / ACCEL_LSB, ay = i16(2) / ACCEL_LSB, az = i16(4) / ACCEL_LSB;
  const float gx = i16(8) / GYRO_LSB, gy = i16(10) / GYRO_LSB, gz = i16(12) / GYRO_LSB;
  const float g = std::sqrt(gx * gx + gy * gy + gz * gz);
  filter.feed(ax, ay, az, g, cfg.sensors.axes, cfg.sensors.offX, cfg.sensors.offY, dt, state);
}

const MotionState& motion() { return state; }
uint32_t caps() { return motionCaps(state); }
void requestScan() { wantScan = true; }
void requestCalibrate(bool reset) {
  wantCalReset = reset;
  wantCal = true;
}
bool consumeConfigChanged() {
  bool c = cfgChanged;
  cfgChanged = false;
  return c;
}

void status(JsonObject o) {
  o["bus"] = busUp;
  if (error.length()) o["error"] = error;
  JsonArray f = o["i2c"].to<JsonArray>();
  for (uint8_t a : found) {
    char h[6];
    snprintf(h, sizeof h, "0x%02X", a);
    f.add(h);
  }
  JsonObject m = o["motion"].to<JsonObject>();
  m["present"] = state.present;
  if (mpuAddr) {
    char h[6];
    snprintf(h, sizeof h, "0x%02X", mpuAddr);
    m["model"] = mpuName;
    m["addr"] = h;
  }
  if (state.present) {
    m["x"] = roundf(state.x * 100) / 100;
    m["y"] = roundf(state.y * 100) / 100;
    m["z"] = roundf(state.z * 100) / 100;
    m["gyro"] = (int)state.gyro;
    m["shakes"] = state.shakes;
  }
}

}  // namespace Sensors
