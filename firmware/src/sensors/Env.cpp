#include "Env.h"
#include <algorithm>
#include <cmath>
#include "EnvMath.h"
#include "I2c.h"

namespace Env {
namespace {
constexpr uint32_t PERIOD_MS = 5000;

EnvState st;
PressureTrend trend;

// BMP280 / BME280 : mode continu, il suffit de lire les registres.
uint8_t bmxAddr = 0;
bool bme = false;
Bmx280Calib bmxCal;
// BMP180 : mesures déclenchées puis lues après un délai.
uint8_t b180Addr = 0;
Bmp180Calib b180Cal;
enum class B180 : uint8_t { IDLE, TEMP, PRESS } b180Step = B180::IDLE;
int32_t b180Ut = 0;
uint32_t b180At = 0;
constexpr uint8_t B180_OSS = 3;
// AHT20.
bool aht = false;
bool ahtBusy = false;
uint32_t ahtAt = 0;

uint32_t lastCycle = 0;
bool cycled = false;
float fallback = NAN;

// Dernières mesures par source.
float tAht = NAN, hAht = NAN, tBmx = NAN, hBme = NAN, pBmx = NAN, t180 = NAN, p180 = NAN;

void initBmx(uint8_t addr, uint8_t id) {
  uint8_t c[24];
  if (!I2c::readN(addr, 0x88, c, 24)) return;
  bmx280ParseCalib(c, bmxCal);
  bme = id == 0x60;
  if (bme) {
    uint8_t a1 = 0, e[7];
    if (!I2c::readN(addr, 0xA1, &a1, 1) || !I2c::readN(addr, 0xE1, e, 7)) return;
    bme280ParseHumCalib(a1, e, bmxCal);
    I2c::write8(addr, 0xF2, 0x01);  // humidité ×1 (avant ctrl_meas)
  }
  I2c::write8(addr, 0xF5, (5 << 5) | (4 << 2));        // veille 1 s, filtre ×16
  I2c::write8(addr, 0xF4, (2 << 5) | (5 << 2) | 0x03);  // T ×2, P ×16, mode continu
  bmxAddr = addr;
  Serial.printf("[capteurs] %s en 0x%02X\n", bme ? "BME280" : "BMP280", addr);
}

void initB180(uint8_t addr) {
  uint8_t c[22];
  if (!I2c::readN(addr, 0xAA, c, 22)) return;
  bmp180ParseCalib(c, b180Cal);
  if (b180Cal.AC4 == 0 || b180Cal.AC5 == 0) return;
  b180Addr = addr;
  Serial.printf("[capteurs] BMP180 en 0x%02X\n", addr);
}

void readBmx() {
  uint8_t b[8];
  if (!I2c::readN(bmxAddr, 0xF7, b, bme ? 8 : 6)) return;
  const int32_t adcP = ((int32_t)b[0] << 12) | ((int32_t)b[1] << 4) | (b[2] >> 4);
  const int32_t adcT = ((int32_t)b[3] << 12) | ((int32_t)b[4] << 4) | (b[5] >> 4);
  if (adcT == 0x80000) return;  // pas encore de mesure
  float tf;
  tBmx = bmx280Temp(bmxCal, adcT, tf);
  const float pa = bmx280Press(bmxCal, adcP, tf);
  pBmx = pa > 30000 && pa < 120000 ? pa / 100.0f : NAN;
  if (bme) hBme = bme280Hum(bmxCal, ((int32_t)b[6] << 8) | b[7], tf);
}

// Étapes du BMP180 et de l'AHT20, appelées à chaque tour de boucle.
void stepB180(uint32_t now) {
  if (!b180Addr) return;
  uint8_t b[3];
  switch (b180Step) {
    case B180::IDLE: break;
    case B180::TEMP:
      if (now - b180At < 6) return;
      if (!I2c::readN(b180Addr, 0xF6, b, 2)) { b180Step = B180::IDLE; return; }
      b180Ut = (b[0] << 8) | b[1];
      I2c::write8(b180Addr, 0xF4, 0x34 + (B180_OSS << 6));
      b180At = now;
      b180Step = B180::PRESS;
      break;
    case B180::PRESS: {
      if (now - b180At < 28) return;
      b180Step = B180::IDLE;
      if (!I2c::readN(b180Addr, 0xF6, b, 3)) return;
      const int32_t up = (((int32_t)b[0] << 16) | ((int32_t)b[1] << 8) | b[2]) >> (8 - B180_OSS);
      float t;
      int32_t pa;
      bmp180Compute(b180Cal, b180Ut, up, B180_OSS, t, pa);
      t180 = t;
      p180 = pa > 30000 && pa < 120000 ? pa / 100.0f : NAN;
      break;
    }
  }
}

void stepAht(uint32_t now) {
  if (!aht || !ahtBusy || now - ahtAt < 85) return;
  uint8_t b[7];
  if (!I2c::readRaw(0x38, b, 7)) { ahtBusy = false; return; }
  if (b[0] & 0x80) {  // mesure pas finie
    if (now - ahtAt > 300) ahtBusy = false;
    return;
  }
  ahtBusy = false;
  if (!aht20Crc(b)) return;
  aht20Convert(b, tAht, hAht);
}

void startCycle(uint32_t now) {
  if (bmxAddr) readBmx();
  if (b180Addr && b180Step == B180::IDLE && I2c::write8(b180Addr, 0xF4, 0x2E)) {
    b180Step = B180::TEMP;
    b180At = now;
  }
  if (aht && !ahtBusy) {
    const uint8_t cmd[3] = {0xAC, 0x33, 0x00};
    if (I2c::write(0x38, cmd, 3)) {
      ahtBusy = true;
      ahtAt = now;
    }
  }
}

// Choix des sources : l'AHT20 est le plus juste en température (le BME280 chauffe un peu).
void publish(uint32_t now, const Config& cfg) {
  const auto& s = cfg.sensors;
  float t = NAN;
  st.tempSrc = "";
  const struct { float v; const char* src; } temps[] = {
      {tAht, "AHT20"}, {tBmx, bme ? "BME280" : "BMP280"}, {t180, "BMP180"}, {fallback, "DS3231"}};
  for (const auto& c : temps)
    if (!std::isnan(c.v)) {
      t = c.v;
      st.tempSrc = c.src;
      break;
    }
  st.hasTemp = !std::isnan(t);
  if (st.hasTemp) st.tempC = t + s.tempOffset;
  const float h = !std::isnan(hAht) ? hAht : hBme;
  st.hasHum = !std::isnan(h);
  if (st.hasHum) st.hum = h;
  const float p = !std::isnan(pBmx) ? pBmx : p180;
  st.hasPress = !std::isnan(p);
  if (st.hasPress) {
    st.pressHpa = seaLevelHpa(p, s.altitude);
    trend.add(now, p);  // tendance sur la pression mesurée (l'altitude ne change rien à la variation)
    st.trendValid = trend.get(st.trend);
  }
}
}  // namespace

void reset() {
  st = EnvState();
  trend.clear();
  bmxAddr = b180Addr = 0;
  aht = ahtBusy = false;
  b180Step = B180::IDLE;
  tAht = hAht = tBmx = hBme = pBmx = t180 = p180 = NAN;
  cycled = false;
}

void probe(const std::vector<uint8_t>& found) {
  reset();
  auto has = [&](uint8_t a) { return std::find(found.begin(), found.end(), a) != found.end(); };
  for (uint8_t a : {0x76, 0x77}) {
    if (!has(a)) continue;
    uint8_t id = 0;
    if (!I2c::readN(a, 0xD0, &id, 1)) continue;
    if ((id == 0x58 || id == 0x56 || id == 0x57 || id == 0x60) && !bmxAddr) initBmx(a, id);
    else if (id == 0x55 && !b180Addr) initB180(a);
  }
  if (has(0x38)) {
    uint8_t status = 0;
    if (I2c::readRaw(0x38, &status, 1)) {
      if (!(status & 0x08)) {  // pas calibré : initialisation
        const uint8_t init[3] = {0xBE, 0x08, 0x00};
        I2c::write(0x38, init, 3);
        delay(10);
      }
      aht = true;
      Serial.println("[capteurs] AHT20 en 0x38");
    }
  }
}

void setFallbackTemp(float c) { fallback = c; }

void poll(uint32_t now, const Config& cfg) {
  stepB180(now);
  stepAht(now);
  if (!cycled || now - lastCycle >= PERIOD_MS) {
    cycled = true;
    lastCycle = now;
    startCycle(now);
  }
  // On publie juste avant le cycle suivant, quand toutes les mesures sont rentrées.
  static uint32_t lastPub = 0;
  if (now - lastPub >= 1000) {
    lastPub = now;
    publish(now, cfg);
  }
}

const EnvState& state() { return st; }

void status(JsonObject o) {
  JsonArray m = o["modules"].to<JsonArray>();
  if (bmxAddr) m.add(bme ? "BME280" : "BMP280");
  if (b180Addr) m.add("BMP180");
  if (aht) m.add("AHT20");
  auto r1 = [](float v) { return roundf(v * 10) / 10; };
  if (st.hasTemp) {
    o["temp"] = r1(st.tempC);
    o["tempSrc"] = st.tempSrc;
  }
  if (st.hasHum) o["hum"] = (int)roundf(st.hum);
  if (st.hasPress) o["press"] = r1(st.pressHpa);
  if (st.trendValid) o["trend"] = r1(st.trend);
}
}  // namespace Env
