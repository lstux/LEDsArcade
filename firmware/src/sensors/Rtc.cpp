#include "Rtc.h"
#include <algorithm>
#include <sys/time.h>
#include <time.h>
#include "../apps/ClockApp.h"
#include "Env.h"
#include "EnvMath.h"
#include "I2c.h"

namespace Rtc {
namespace {
constexpr uint8_t ADDR = 0x68;
bool found68 = false, ok = false, valid = false;
volatile bool wantWrite = false;
uint32_t lastTemp = 0;
int64_t lastRead = 0;
String note;

bool readTime(int64_t& epoch, bool& lostPower) {
  uint8_t r[7], status = 0;
  if (!I2c::readN(ADDR, 0x00, r, 7) || !I2c::readN(ADDR, 0x0F, &status, 1)) return false;
  lostPower = status & 0x80;  // OSF : l'oscillateur s'est arrêté (pile vide ou absente)
  return ds3231Decode(r, epoch);
}

void writeTime(time_t t) {
  uint8_t b[8];
  b[0] = 0x00;
  ds3231Encode((int64_t)t, b + 1);
  if (!I2c::write(ADDR, b, 8)) return;
  uint8_t status = 0;
  if (I2c::readN(ADDR, 0x0F, &status, 1)) I2c::write8(ADDR, 0x0F, status & ~0x80);  // efface OSF
  valid = true;
  note = "";
  Serial.println("[rtc] heure enregistrée dans le DS3231");
}
}  // namespace

void reset() {
  ok = valid = false;
  note = "";
}

void probe(const std::vector<uint8_t>& found, bool mpuAt68) {
  reset();
  found68 = std::find(found.begin(), found.end(), ADDR) != found.end();
  if (!found68) return;
  if (mpuAt68) {
    note = "0x68 occupée par le MPU-6050 : relier AD0 du MPU-6050 au 3,3 V";
    return;
  }
  int64_t epoch = 0;
  bool lost = false;
  if (!readTime(epoch, lost)) return;  // autre module en 0x68
  ok = true;
  // Oscillateur activé (bit EOSC à 0), signal carré coupé.
  I2c::write8(ADDR, 0x0E, 0x1C);
  lastRead = epoch;
  valid = !lost && epoch > 1700000000;
  if (!valid) {
    note = "pas à l'heure (pile changée ou absente) : il sera réglé à la prochaine synchronisation";
  } else if (!ClockApp::timeValid()) {
    struct timeval tv = {(time_t)epoch, 0};
    settimeofday(&tv, nullptr);
    Serial.println("[rtc] heure reprise du DS3231");
  }
  Serial.printf("[rtc] DS3231 en 0x68%s\n", valid ? "" : " (pas à l'heure)");
}

bool present() { return ok; }

void timeSynced() { wantWrite = true; }

void poll(uint32_t now) {
  if (!ok) return;
  if (wantWrite && ClockApp::timeValid()) {
    wantWrite = false;
    writeTime(time(nullptr));
  }
  if (!lastTemp || now - lastTemp >= 60000) {
    lastTemp = now ? now : 1;
    uint8_t t[2];
    if (I2c::readN(ADDR, 0x11, t, 2)) Env::setFallbackTemp((int8_t)t[0] + (t[1] >> 6) * 0.25f);
  }
}

void status(JsonObject o) {
  o["present"] = ok;
  if (ok) o["valid"] = valid;
  if (note.length()) o["note"] = note;
}
}  // namespace Rtc
