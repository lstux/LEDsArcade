#include "EnvMath.h"
#include <cmath>

static uint16_t le16(const uint8_t* b) { return (uint16_t)(b[0] | (b[1] << 8)); }
static uint16_t be16(const uint8_t* b) { return (uint16_t)((b[0] << 8) | b[1]); }

void bmx280ParseCalib(const uint8_t b[24], Bmx280Calib& c) {
  c.T1 = le16(b);
  c.T2 = (int16_t)le16(b + 2);
  c.T3 = (int16_t)le16(b + 4);
  c.P1 = le16(b + 6);
  int16_t* p[] = {&c.P2, &c.P3, &c.P4, &c.P5, &c.P6, &c.P7, &c.P8, &c.P9};
  for (int i = 0; i < 8; i++) *p[i] = (int16_t)le16(b + 8 + 2 * i);
}

void bme280ParseHumCalib(uint8_t a1, const uint8_t e[7], Bmx280Calib& c) {
  c.H1 = a1;
  c.H2 = (int16_t)le16(e);
  c.H3 = e[2];
  c.H4 = (int16_t)(((int8_t)e[3] * 16) | (e[4] & 0x0F));
  c.H5 = (int16_t)(((int8_t)e[5] * 16) | (e[4] >> 4));
  c.H6 = (int8_t)e[6];
}

float bmx280Temp(const Bmx280Calib& c, int32_t adcT, float& tFine) {
  const double v1 = (adcT / 16384.0 - c.T1 / 1024.0) * c.T2;
  const double d = adcT / 131072.0 - c.T1 / 8192.0;
  const double v2 = d * d * c.T3;
  tFine = (float)(v1 + v2);
  return (float)((v1 + v2) / 5120.0);
}

float bmx280Press(const Bmx280Calib& c, int32_t adcP, float tFine) {
  double v1 = tFine / 2.0 - 64000.0;
  double v2 = v1 * v1 * c.P6 / 32768.0;
  v2 = v2 + v1 * c.P5 * 2.0;
  v2 = v2 / 4.0 + c.P4 * 65536.0;
  v1 = (c.P3 * v1 * v1 / 524288.0 + c.P2 * v1) / 524288.0;
  v1 = (1.0 + v1 / 32768.0) * c.P1;
  if (v1 == 0.0) return 0;
  double p = 1048576.0 - adcP;
  p = (p - v2 / 4096.0) * 6250.0 / v1;
  v1 = c.P9 * p * p / 2147483648.0;
  v2 = p * c.P8 / 32768.0;
  return (float)(p + (v1 + v2 + c.P7) / 16.0);
}

float bme280Hum(const Bmx280Calib& c, int32_t adcH, float tFine) {
  double h = tFine - 76800.0;
  h = (adcH - (c.H4 * 64.0 + c.H5 / 16384.0 * h)) *
      (c.H2 / 65536.0 * (1.0 + c.H6 / 67108864.0 * h * (1.0 + c.H3 / 67108864.0 * h)));
  h = h * (1.0 - c.H1 * h / 524288.0);
  return (float)(h > 100 ? 100 : h < 0 ? 0 : h);
}

void bmp180ParseCalib(const uint8_t b[22], Bmp180Calib& c) {
  c.AC1 = (int16_t)be16(b);
  c.AC2 = (int16_t)be16(b + 2);
  c.AC3 = (int16_t)be16(b + 4);
  c.AC4 = be16(b + 6);
  c.AC5 = be16(b + 8);
  c.AC6 = be16(b + 10);
  c.B1 = (int16_t)be16(b + 12);
  c.B2 = (int16_t)be16(b + 14);
  c.MB = (int16_t)be16(b + 16);
  c.MC = (int16_t)be16(b + 18);
  c.MD = (int16_t)be16(b + 20);
}

// Algorithme entier de la fiche technique du BMP180.
void bmp180Compute(const Bmp180Calib& c, int32_t ut, int32_t up, uint8_t oss, float& tempC, int32_t& pa) {
  const int32_t x1 = ((ut - (int32_t)c.AC6) * (int32_t)c.AC5) >> 15;
  const int32_t x2 = ((int32_t)c.MC * 2048) / (x1 + c.MD);
  const int32_t b5 = x1 + x2;
  tempC = ((b5 + 8) >> 4) / 10.0f;
  const int32_t b6 = b5 - 4000;
  int32_t a = (c.B2 * ((b6 * b6) >> 12)) >> 11;
  int32_t b = (c.AC2 * b6) >> 11;
  int32_t x3 = a + b;
  const int32_t b3 = ((((int32_t)c.AC1 * 4 + x3) * (1 << oss)) + 2) / 4;
  a = (c.AC3 * b6) >> 13;
  b = (c.B1 * ((b6 * b6) >> 12)) >> 16;
  x3 = ((a + b) + 2) >> 2;
  const uint32_t b4 = ((uint32_t)c.AC4 * (uint32_t)(x3 + 32768)) >> 15;
  const uint32_t b7 = ((uint32_t)up - b3) * (uint32_t)(50000 >> oss);
  int32_t p = b7 < 0x80000000u ? (int32_t)((b7 * 2) / b4) : (int32_t)((b7 / b4) * 2);
  a = (p >> 8) * (p >> 8);
  a = (a * 3038) >> 16;
  b = (-7357 * p) >> 16;
  pa = p + ((a + b + 3791) >> 4);
}

bool aht20Crc(const uint8_t b[7]) {
  uint8_t crc = 0xFF;
  for (int i = 0; i < 6; i++) {
    crc ^= b[i];
    for (int k = 0; k < 8; k++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
  }
  return crc == b[6];
}

void aht20Convert(const uint8_t b[7], float& tempC, float& hum) {
  const uint32_t rh = ((uint32_t)b[1] << 12) | ((uint32_t)b[2] << 4) | (b[3] >> 4);
  const uint32_t rt = ((uint32_t)(b[3] & 0x0F) << 16) | ((uint32_t)b[4] << 8) | b[5];
  hum = rh * 100.0f / 1048576.0f;
  tempC = rt * 200.0f / 1048576.0f - 50.0f;
}

float seaLevelHpa(float hpa, float altitudeM) {
  if (altitudeM == 0) return hpa;
  return hpa / std::pow(1.0f - altitudeM / 44330.0f, 5.255f);
}

void PressureTrend::add(uint32_t nowMs, float hpa) {
  if (started_ && nowMs - last_ < PERIOD_MS) return;
  started_ = true;
  last_ = nowMs;
  v_[head_] = hpa;
  head_ = (head_ + 1) % N;
  if (n_ < N) n_++;
}

bool PressureTrend::get(float& per3h) const {
  if (n_ < 7) return false;  // moins d'une heure
  const float newest = v_[(head_ - 1 + N) % N];
  const float oldest = v_[(head_ - n_ + N) % N];
  per3h = (newest - oldest) * 18.0f / (n_ - 1);
  return true;
}

// ---- dates : jours depuis 1970 (algorithme de H. Hinnant)
static int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

static void civilFromDays(int64_t z, int& y, unsigned& m, unsigned& d) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y = (int)(yoe + era * 400) + (m <= 2);
}

static int bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static bool bcdOk(uint8_t v) { return (v & 0x0F) <= 9 && (v >> 4) <= 9; }
static uint8_t toBcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

bool ds3231Decode(const uint8_t r[7], int64_t& epoch) {
  const uint8_t s = r[0] & 0x7F, mi = r[1] & 0x7F, dt = r[4] & 0x3F, mo = r[5] & 0x1F, yr = r[6];
  if (!bcdOk(s) || !bcdOk(mi) || !bcdOk(dt) || !bcdOk(mo) || !bcdOk(yr)) return false;
  int h;
  if (r[2] & 0x40) {  // mode 12 h
    if (!bcdOk(r[2] & 0x1F)) return false;
    h = bcd(r[2] & 0x1F) % 12 + ((r[2] & 0x20) ? 12 : 0);
  } else {
    if (!bcdOk(r[2] & 0x3F)) return false;
    h = bcd(r[2] & 0x3F);
  }
  const int sec = bcd(s), min = bcd(mi), day = bcd(dt), mon = bcd(mo);
  const int year = 2000 + bcd(yr) + ((r[5] & 0x80) ? 100 : 0);
  if (sec > 59 || min > 59 || h > 23 || day < 1 || day > 31 || mon < 1 || mon > 12) return false;
  epoch = daysFromCivil(year, (unsigned)mon, (unsigned)day) * 86400 + h * 3600 + min * 60 + sec;
  return true;
}

void ds3231Encode(int64_t epoch, uint8_t r[7]) {
  int64_t days = epoch / 86400;
  int64_t rem = epoch % 86400;
  if (rem < 0) {
    rem += 86400;
    days--;
  }
  int y;
  unsigned m, d;
  civilFromDays(days, y, m, d);
  r[0] = toBcd((int)(rem % 60));
  r[1] = toBcd((int)(rem / 60 % 60));
  r[2] = toBcd((int)(rem / 3600));  // mode 24 h
  r[3] = (uint8_t)((days + 4) % 7 + 1);  // 1 = dimanche (01/01/1970 était un jeudi)
  r[4] = toBcd((int)d);
  r[5] = (uint8_t)(toBcd((int)m) | (y >= 2100 ? 0x80 : 0));
  r[6] = toBcd((y - 2000) % 100);
}
