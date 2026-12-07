#pragma once
// Calculs portables des capteurs (testés sur PC) : compensations Bosch (BMP180, BMP280, BME280),
// conversion AHT20, tendance de la pression, codage de l'heure du DS3231.
#include <cstdint>

// ---- BMP280 / BME280 (formules en virgule flottante de la fiche technique)
struct Bmx280Calib {
  uint16_t T1 = 0; int16_t T2 = 0, T3 = 0;
  uint16_t P1 = 0; int16_t P2 = 0, P3 = 0, P4 = 0, P5 = 0, P6 = 0, P7 = 0, P8 = 0, P9 = 0;
  uint8_t H1 = 0, H3 = 0; int16_t H2 = 0, H4 = 0, H5 = 0; int8_t H6 = 0;
};
// Lit les 24 octets de 0x88 (température, pression) ; puis, pour le BME280, H1 (0xA1) et 7 octets de 0xE1.
void bmx280ParseCalib(const uint8_t b88[24], Bmx280Calib& c);
void bme280ParseHumCalib(uint8_t a1, const uint8_t e1[7], Bmx280Calib& c);
float bmx280Temp(const Bmx280Calib& c, int32_t adcT, float& tFine);
float bmx280Press(const Bmx280Calib& c, int32_t adcP, float tFine);  // Pa, 0 si invalide
float bme280Hum(const Bmx280Calib& c, int32_t adcH, float tFine);    // %

// ---- BMP180
struct Bmp180Calib {
  int16_t AC1 = 0, AC2 = 0, AC3 = 0;
  uint16_t AC4 = 0, AC5 = 0, AC6 = 0;
  int16_t B1 = 0, B2 = 0, MB = 0, MC = 0, MD = 0;
};
void bmp180ParseCalib(const uint8_t b[22], Bmp180Calib& c);
// ut, up : mesures brutes ; oss : suréchantillonnage (0..3). Température en °C, pression en Pa.
void bmp180Compute(const Bmp180Calib& c, int32_t ut, int32_t up, uint8_t oss, float& tempC, int32_t& pa);

// ---- AHT20 : 7 octets lus après une mesure (état, 5 octets de données, CRC).
bool aht20Crc(const uint8_t b[7]);
void aht20Convert(const uint8_t b[7], float& tempC, float& hum);

// ---- Pression
float seaLevelHpa(float hpa, float altitudeM);

// Historique de la pression pour la tendance sur 3 h (un point toutes les 10 min).
class PressureTrend {
 public:
  static constexpr uint32_t PERIOD_MS = 600000;
  void add(uint32_t nowMs, float hpa);
  // Variation ramenée à 3 h ; faux tant qu'on a moins d'une heure d'historique.
  bool get(float& per3h) const;
  void clear() { n_ = 0; }

 private:
  static constexpr int N = 19;  // 3 h + le point courant
  float v_[N] = {};
  int head_ = 0, n_ = 0;
  uint32_t last_ = 0;
  bool started_ = false;
};

// ---- DS3231 : registres 0x00..0x06 (BCD) <-> secondes depuis 1970 (UTC).
bool ds3231Decode(const uint8_t r[7], int64_t& epoch);
void ds3231Encode(int64_t epoch, uint8_t r[7]);
