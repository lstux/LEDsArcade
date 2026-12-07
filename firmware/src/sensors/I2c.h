#pragma once
// Accès élémentaires au bus I2C partagé par les pilotes de capteurs.
#include <Wire.h>

namespace I2c {
inline bool write(uint8_t addr, const uint8_t* data, size_t n) {
  Wire.beginTransmission(addr);
  Wire.write(data, n);
  return Wire.endTransmission() == 0;
}
inline bool write8(uint8_t addr, uint8_t reg, uint8_t v) {
  const uint8_t b[2] = {reg, v};
  return write(addr, b, 2);
}
inline bool readN(uint8_t addr, uint8_t reg, uint8_t* buf, size_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, (uint8_t)n) != n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}
// Lecture sans registre (AHT20).
inline bool readRaw(uint8_t addr, uint8_t* buf, size_t n) {
  if (Wire.requestFrom(addr, (uint8_t)n) != n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}
}  // namespace I2c
